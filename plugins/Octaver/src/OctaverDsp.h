// OctaverDsp.h - Multi-mode DSP building blocks for PhilippeBack Octaver
//
// SPDX-License-Identifier: MIT
//
// Contains:
//   1. HannWindowLut         - 512-entry precomputed sin^2(pi*x) lookup (zero trig per sample)
//   2. RingBufStereo         - Power-of-2 stereo circular buffer with 4-point Hermite read
//   3. StereoPolyShifter     - Dual-tap Hann pitch shifter with SOLA-lite zero-crossing phase
//                              alignment (locked stereo when detune == 0, dual L/R when detuned)
//   4. FreezeLooper          - 95 ms seamless Hann-crossfaded stereo freeze drone capture
//   5. AnalogDividerTracker  - Boss OC-2 / Mu-Tron style hysteresis Schmitt flip-flop /2 & /4
//                              dividers, 3-point median period tracker, waveshaping SVFs,
//                              full-wave Ringer +1, and bandlimited PolyBLEP Synth voices
//   6. WetModulator          - 4-mode stereo modulation (Chorus, Leslie Rotary, Vibrato, Tremolo)
//   7. ShimmerEngine         - Diffused stereo octave-up shimmer feedback cloud (auto-bypassed at 0)
//
// Realtime rules: ALL buffers allocated in prepare() only. Zero allocation, locks, or I/O in process.

#ifndef PHILIPPEBACK_OCTAVER_DSP_H
#define PHILIPPEBACK_OCTAVER_DSP_H

#include "dsp/biquad.h"
#include "dsp/delay_line.h"
#include "dsp/math.h"
#include "dsp/onepole.h"
#include "dsp/svf.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace octdsp {

using namespace mpc::dsp;

// ---------------------------------------------------------------------------
// Utility: transparent soft ceiling (linear below 0.85, rational knee -> +-0.99)
// ---------------------------------------------------------------------------
inline float softCeil(float x)
{
    const float ax = std::fabs(x);
    if (ax <= 0.85f) return x;
    const float over = ax - 0.85f;
    const float y = 0.85f + (0.14f * over) / (over + 0.14f);
    return x >= 0.0f ? y : -y;
}

// ---------------------------------------------------------------------------
// Precomputed Hann sin^2(pi * p) LUT (512 points)
// ---------------------------------------------------------------------------
struct HannLut
{
    static constexpr int kSize = 512;
    float table[kSize + 1];

    HannLut()
    {
        for (int i = 0; i <= kSize; ++i)
        {
            const float s = std::sin(kPi * (float)i / (float)kSize);
            table[i] = s * s;
        }
    }

    inline float lookup(float p) const
    {
        if (p <= 0.0f) return 0.0f;
        if (p >= 1.0f) return 0.0f;
        const float f = p * (float)kSize;
        const int idx = (int)f;
        const float frac = f - (float)idx;
        return table[idx] + frac * (table[idx + 1] - table[idx]);
    }
};

// ---------------------------------------------------------------------------
// Power-of-2 stereo ring buffer with 4-point Catmull-Rom / Hermite interpolation
// ---------------------------------------------------------------------------
class StereoRingBuffer
{
public:
    void prepare(int minSamples)
    {
        int sz = 64;
        while (sz < minSamples + 16) sz <<= 1;
        bufL_.assign((size_t)sz, 0.0f);
        bufR_.assign((size_t)sz, 0.0f);
        mask_ = sz - 1;
        size_ = sz;
        write_ = 0;
    }

    void reset()
    {
        if (!bufL_.empty())
        {
            std::memset(bufL_.data(), 0, sizeof(float) * bufL_.size());
            std::memset(bufR_.data(), 0, sizeof(float) * bufR_.size());
        }
        write_ = 0;
    }

    inline void write(float l, float r)
    {
        bufL_[(size_t)write_] = l;
        bufR_[(size_t)write_] = r;
        write_ = (write_ + 1) & mask_;
    }

    inline float readMonoInt(int delay) const
    {
        const int idx = (write_ - delay) & mask_;
        return 0.5f * (bufL_[(size_t)idx] + bufR_[(size_t)idx]);
    }

    inline float readChInt(int ch, int delay) const
    {
        const int idx = (write_ - delay) & mask_;
        return ch == 0 ? bufL_[(size_t)idx] : bufR_[(size_t)idx];
    }

    inline float readHermite(const float* buf, float delay) const
    {
        if (delay < 2.0f) delay = 2.0f;
        const float maxD = (float)(size_ - 4);
        if (delay > maxD) delay = maxD;
        const int d = (int)delay;
        const float t = delay - (float)d;
        // Going backwards in time: y0 is newer (d-1), y1 is d, y2 is d+1, y3 is d+2
        const float y0 = buf[(write_ - (d - 1)) & mask_];
        const float y1 = buf[(write_ - d)       & mask_];
        const float y2 = buf[(write_ - (d + 1)) & mask_];
        const float y3 = buf[(write_ - (d + 2)) & mask_];
        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + c0;
    }

    inline void readStereoHermite(float delay, float& outL, float& outR) const
    {
        outL = readHermite(bufL_.data(), delay);
        outR = readHermite(bufR_.data(), delay);
    }

    inline float readLeftHermite(float delay) const  { return readHermite(bufL_.data(), delay); }
    inline float readRightHermite(float delay) const { return readHermite(bufR_.data(), delay); }

    int size() const { return size_; }

private:
    std::vector<float> bufL_, bufR_;
    int mask_ = 0;
    int size_ = 0;
    int write_ = 0;
};

// ---------------------------------------------------------------------------
// SOLA-Lite Dual-Tap Pitch Shifter Voice
// Supports locked-stereo mode (zero inter-channel drift) or dual-detuned stereo.
// ---------------------------------------------------------------------------
class StereoPolyVoice
{
public:
    void reset()
    {
        phaseL_ = 0.0f;
        phaseR_ = 0.0f;
        offAL_ = offBL_ = 0.0f;
        offAR_ = offBR_ = 0.0f;
    }

    // Read one stereo sample shifted by ratioL / ratioR from shared ring buffer.
    // windowSamples: grain length in samples (e.g. 800..2400).
    void process(const StereoRingBuffer& rb, const HannLut& hann,
                 float ratioL, float ratioR, float windowSamples,
                 bool lockedStereo, float& outL, float& outR)
    {
        const float dMin = 4.0f;
        const float maxSafe = (float)(rb.size() - 12);
        const float W = clamp(windowSamples, 128.0f, maxSafe * 0.55f);
        const int searchMax = clamp((int)(W * 0.10f), 16, 64);

        // --- Left (or locked stereo) ---
        {
            const float diff = 1.0f - ratioL; // >0 down, <0 up
            const float inc = std::fabs(diff) / W;
            const float prevA = phaseL_;
            const float prevB = wrapPhase(prevA + 0.5f);
            phaseL_ = wrapPhase(phaseL_ + inc);
            const float pA = phaseL_;
            const float pB = wrapPhase(pA + 0.5f);

            const bool pitchDown = (diff >= 0.0f);
            auto calcDelay = [&](float p, float off) -> float {
                float d = pitchDown ? (dMin + p * W + off) : (dMin + (1.0f - p) * W + off);
                return clamp(d, dMin, maxSafe);
            };

            // SOLA-lite alignment ONLY on wrap (once per grain cycle)
            if (pA < prevA && inc > 1.0e-6f)
            {
                const float dRef = calcDelay(pB, offBL_);
                const float dNom = pitchDown ? dMin : (dMin + W);
                offAL_ = findBestOffset(rb, lockedStereo ? -1 : 0, dRef, dNom, W, pitchDown, searchMax, dMin, maxSafe);
            }
            if (pB < prevB && inc > 1.0e-6f)
            {
                const float dRef = calcDelay(pA, offAL_);
                const float dNom = pitchDown ? dMin : (dMin + W);
                offBL_ = findBestOffset(rb, lockedStereo ? -1 : 0, dRef, dNom, W, pitchDown, searchMax, dMin, maxSafe);
            }

            const float dA = calcDelay(pA, offAL_);
            const float dB = calcDelay(pB, offBL_);
            const float wA = hann.lookup(pA);
            const float wB = hann.lookup(pB);

            if (lockedStereo)
            {
                float aL, aR, bL, bR;
                rb.readStereoHermite(dA, aL, aR);
                rb.readStereoHermite(dB, bL, bR);
                outL = aL * wA + bL * wB;
                outR = aR * wA + bR * wB;
                // Keep R state synced for smooth transition if detune is turned up later
                phaseR_ = phaseL_;
                offAR_ = offAL_;
                offBR_ = offBL_;
                return;
            }
            else
            {
                outL = rb.readLeftHermite(dA) * wA + rb.readLeftHermite(dB) * wB;
            }
        }

        // --- Right (detuned stereo) ---
        {
            const float diff = 1.0f - ratioR;
            const float inc = std::fabs(diff) / W;
            const float prevA = phaseR_;
            const float prevB = wrapPhase(prevA + 0.5f);
            phaseR_ = wrapPhase(phaseR_ + inc);
            const float pA = phaseR_;
            const float pB = wrapPhase(pA + 0.5f);

            const bool pitchDown = (diff >= 0.0f);
            auto calcDelay = [&](float p, float off) -> float {
                float d = pitchDown ? (dMin + p * W + off) : (dMin + (1.0f - p) * W + off);
                return clamp(d, dMin, maxSafe);
            };

            if (pA < prevA && inc > 1.0e-6f)
            {
                const float dRef = calcDelay(pB, offBR_);
                const float dNom = pitchDown ? dMin : (dMin + W);
                offAR_ = findBestOffset(rb, 1, dRef, dNom, W, pitchDown, searchMax, dMin, maxSafe);
            }
            if (pB < prevB && inc > 1.0e-6f)
            {
                const float dRef = calcDelay(pA, offAR_);
                const float dNom = pitchDown ? dMin : (dMin + W);
                offBR_ = findBestOffset(rb, 1, dRef, dNom, W, pitchDown, searchMax, dMin, maxSafe);
            }

            const float dA = calcDelay(pA, offAR_);
            const float dB = calcDelay(pB, offBR_);
            const float wA = hann.lookup(pA);
            const float wB = hann.lookup(pB);
            outR = rb.readRightHermite(dA) * wA + rb.readRightHermite(dB) * wB;
        }
    }

private:
    // Tiny sparse correlation search (±searchMax, step 4, 6-point template) -> negligible CPU.
    static float findBestOffset(const StereoRingBuffer& rb, int ch,
                                float dRef, float dNom, float W, bool pitchDown,
                                int searchMax, float dMin, float maxSafe)
    {
        // Safe offset bounds so neither start nor end of grain violates [dMin, maxSafe]
        const float dEnd = pitchDown ? (dNom + W) : (dNom - W);
        const float loBound = std::max((float)(-searchMax), dMin - std::min(dNom, dEnd));
        const float hiBound = std::min((float)(searchMax),  maxSafe - std::max(dNom, dEnd));
        if (hiBound <= loBound) return 0.0f;

        const int refInt = (int)dRef;
        float refSample[6];
        float refEnergy = 0.0f;
        for (int m = 0; m < 6; ++m)
        {
            const float s = (ch < 0) ? rb.readMonoInt(refInt + m * 6)
                                     : rb.readChInt(ch, refInt + m * 6);
            refSample[m] = s;
            refEnergy += s * s;
        }
        if (refEnergy < 1.0e-7f) return 0.0f;

        const int lo = (int)std::ceil(loBound);
        const int hi = (int)std::floor(hiBound);
        float bestScore = -1.0e30f;
        int bestOff = 0;

        auto scoreOffset = [&](int off) -> float {
            const int candBase = (int)dNom + off;
            float dot = 0.0f;
            float candEnergy = 1.0e-7f;
            for (int m = 0; m < 6; ++m)
            {
                const float c = (ch < 0) ? rb.readMonoInt(candBase + m * 6)
                                         : rb.readChInt(ch, candBase + m * 6);
                dot += refSample[m] * c;
                candEnergy += c * c;
            }
            // Normalized correlation favors phase match regardless of tiny level slope
            return dot / std::sqrt(candEnergy);
        };

        // Coarse search (step 4) within +-64 samples
        for (int off = lo; off <= hi; off += 4)
        {
            const float score = scoreOffset(off);
            if (score > bestScore)
            {
                bestScore = score;
                bestOff = off;
            }
        }
        // Fine 1-sample refinement around best coarse match to eliminate grain-wrap ripple
        const int fineLo = std::max(lo, bestOff - 3);
        const int fineHi = std::min(hi, bestOff + 3);
        for (int off = fineLo; off <= fineHi; ++off)
        {
            const float score = scoreOffset(off);
            if (score > bestScore)
            {
                bestScore = score;
                bestOff = off;
            }
        }
        return (float)bestOff;
    }

    float phaseL_ = 0.0f, phaseR_ = 0.0f;
    float offAL_ = 0.0f, offBL_ = 0.0f;
    float offAR_ = 0.0f, offBR_ = 0.0f;
};

// ---------------------------------------------------------------------------
// Seamless 95 ms Stereo Freeze Drone Looper (smooth 45 ms crossfade)
// ---------------------------------------------------------------------------
class FreezeLooper
{
public:
    void prepare(double sr)
    {
        sr_ = (float)sr;
        loopLen_ = clamp((int)(sr * 0.095), 512, 8192);
        int sz = 2048;
        while (sz < loopLen_ * 2 + 16) sz <<= 1;
        bufL_.assign((size_t)sz, 0.0f);
        bufR_.assign((size_t)sz, 0.0f);
        mask_ = sz - 1;
        fadeCoeff_ = 1.0f / std::max(1.0f, 0.045f * sr_);
        reset();
    }

    void reset()
    {
        if (!bufL_.empty())
        {
            std::memset(bufL_.data(), 0, sizeof(float) * bufL_.size());
            std::memset(bufR_.data(), 0, sizeof(float) * bufR_.size());
        }
        write_ = 0;
        frozen_ = false;
        blend_ = 0.0f;
        playPos_ = 0;
        freezeStart_ = 0;
    }

    inline void process(float inL, float inR, bool freezeOn, const HannLut& hann,
                        float& outL, float& outR)
    {
        if (freezeOn && !frozen_)
        {
            frozen_ = true;
            // Capture the most recent loopLen_ samples right behind write_
            freezeStart_ = (write_ - loopLen_) & mask_;
            playPos_ = 0;
        }
        else if (!freezeOn && frozen_)
        {
            frozen_ = false;
        }

        if (!frozen_)
        {
            bufL_[(size_t)write_] = inL;
            bufR_[(size_t)write_] = inR;
            write_ = (write_ + 1) & mask_;
            blend_ = std::max(0.0f, blend_ - fadeCoeff_);
        }
        else
        {
            blend_ = std::min(1.0f, blend_ + fadeCoeff_);
        }

        if (blend_ <= 1.0e-5f)
        {
            outL = inL;
            outR = inR;
            return;
        }

        // Dual-tap overlapping Hann loop inside the captured window
        const int half = loopLen_ >> 1;
        const int pA = playPos_;
        const int pB = (playPos_ + half) % loopLen_;
        const float wA = hann.lookup((float)pA / (float)loopLen_);
        const float wB = hann.lookup((float)pB / (float)loopLen_);
        const int idxA = (freezeStart_ + pA) & mask_;
        const int idxB = (freezeStart_ + pB) & mask_;
        const float fL = bufL_[(size_t)idxA] * wA + bufL_[(size_t)idxB] * wB;
        const float fR = bufR_[(size_t)idxA] * wA + bufR_[(size_t)idxB] * wB;

        if (++playPos_ >= loopLen_) playPos_ = 0;

        outL = inL + blend_ * (fL - inL);
        outR = inR + blend_ * (fR - inR);
    }

private:
    std::vector<float> bufL_, bufR_;
    int mask_ = 0;
    int loopLen_ = 4096;
    int write_ = 0;
    int freezeStart_ = 0;
    int playPos_ = 0;
    bool frozen_ = false;
    float blend_ = 0.0f;
    float fadeCoeff_ = 0.0005f;
    float sr_ = 44100.0f;
};

// ---------------------------------------------------------------------------
// Bandlimited PolyBLEP helper for Synth & Analog PLL oscillators
// ---------------------------------------------------------------------------
inline float polyBlep(float t, float dt)
{
    if (dt <= 0.0f) return 0.0f;
    if (t < dt)
    {
        const float x = t / dt;
        return x + x - x * x - 1.0f;
    }
    if (t > 1.0f - dt)
    {
        const float x = (t - 1.0f) / dt;
        return x * x + x + x + 1.0f;
    }
    return 0.0f;
}

// Morphing Sine -> Triangle -> Saw -> Pulse oscillator (shape01 in 0..1)
struct MorphOsc
{
    float phase = 0.0f;

    void reset() { phase = 0.0f; }

    inline float tick(float freqHz, float sr, float shape01)
    {
        const float f = clamp(freqHz, 16.0f, 0.43f * sr);
        const float dt = f / sr;
        phase += dt;
        if (phase >= 1.0f) phase -= 1.0f;

        // Cheap pure-ish sine via parabolic/cubic or sin approx (smooth low-THD sine)
        const float p2 = phase * 2.0f - 1.0f;                   // -1..1
        const float tri = 1.0f - 2.0f * std::fabs(p2);          // -1..1
        // Smooth sine from triangle (Bhaskara/cubic curve, <0.5% THD, zero trig!)
        const float sine = tri * (1.5f - 0.5f * tri * tri);

        // Bandlimited Saw
        float saw = p2 - polyBlep(phase, dt);

        // Bandlimited Pulse (35% duty for punchy acid/synth cut)
        const float pw = 0.35f;
        float sq = (phase < pw ? 1.0f : -1.0f);
        sq += polyBlep(phase, dt);
        sq -= polyBlep(wrapPhase(phase - pw + 1.0f), dt);

        if (shape01 < 0.333f)
            return lerp(sine, tri, shape01 * 3.0f);
        if (shape01 < 0.667f)
            return lerp(tri, saw, (shape01 - 0.333f) * 3.0f);
        return lerp(saw, sq, (shape01 - 0.667f) * 3.0f);
    }
};

// ---------------------------------------------------------------------------
// Analog Divider (Boss OC-2 / Mu-Tron) + Median Pitch Tracker + Synth Oscs
// ---------------------------------------------------------------------------
class AnalogEngine
{
public:
    void prepare(double sr)
    {
        sr_ = (float)sr;
        preHp_.setCutoff(32.0f, sr);
        preLp1_.setSampleRate(sr);
        preLp2_.setSampleRate(sr);
        sub1Filt_.setSampleRate(sr);
        sub2Filt_.setSampleRate(sr);
        ringerHp_.setCutoff(110.0f, sr);
        ringerPreLp_.setCutoff(2800.0f, sr);
        ringerDc_.prepare(sr, 45.0f);
        ringerLp_.setCutoff(5200.0f, sr);
        envAtk_ = onePoleCoeff(2.5f, sr);
        envRel_ = onePoleCoeff(110.0f, sr);
        reset();
    }

    void reset()
    {
        preHp_.reset();
        preLp1_.reset();
        preLp2_.reset();
        sub1Filt_.reset();
        sub2Filt_.reset();
        ringerHp_.reset();
        ringerPreLp_.reset();
        ringerDc_.reset();
        ringerLp_.reset();
        ff1_ = 1.0f;
        ff2_ = 1.0f;
        armed_ = false;
        samplesSinceEdge_ = 0;
        periodHist_[0] = periodHist_[1] = periodHist_[2] = sr_ / 110.0f;
        histIdx_ = 0;
        trackedHz_ = 110.0f;
        glideHz_ = 110.0f;
        env_ = 0.0f;
        sub1Tri_ = 0.0f;
        sub2Tri_ = 0.0f;
        for (int i = 0; i < 4; ++i) { oscL_[i].reset(); oscR_[i].reset(); }
    }

    void updateBlock(float tightness01, float subShape01, float envDecayMs, float glideMs)
    {
        // Pre-filter isolates fundamental: 180 Hz (rock-solid bass) -> 220 Hz (rejects upper-partial beating)
        const float trackCut = 180.0f + tightness01 * 40.0f;
        preLp1_.set(trackCut, 0.15f);
        preLp2_.set(trackCut, 0.15f);
        envRel_ = onePoleCoeff(clamp(envDecayMs, 20.0f, 600.0f), sr_);
        glideCoeff_ = glideMs <= 0.5f ? 1.0f : onePoleCoeff(glideMs, sr_);

        // OC-2 wave-shaping SVF cutoff tracks the detected fundamental
        const float shapeMult = lerp(1.55f, 11.0f, subShape01 * subShape01);
        const float f1 = clamp(glideHz_ * 0.5f * shapeMult, 45.0f, 0.42f * sr_);
        const float f2 = clamp(glideHz_ * 0.25f * shapeMult, 32.0f, 0.42f * sr_);
        sub1Filt_.set(f1, 0.18f + 0.15f * subShape01);
        sub2Filt_.set(f2, 0.18f + 0.12f * subShape01);
    }

    // Processes one sample; computes analog sub1/sub2/ringer + updates trackedHz
    inline void tickTracker(float subMono, float hiMono, float subShape01, float gateGain,
                            float& outSub2, float& outSub1, float& outRinger)
    {
        // Track dynamics of subMono
        const float ax = std::fabs(subMono);
        env_ += (ax > env_ ? envAtk_ : envRel_) * (ax - env_);

        // 4th-order fundamental isolation pre-filter
        float f = preHp_.process(subMono);
        f = preLp1_.process(f, SVF::Mode::Lowpass);
        f = preLp2_.process(f, SVF::Mode::Lowpass);

        ++samplesSinceEdge_;
        const float hyst = std::max(0.003f, 0.16f * env_);
        const int minPer = std::max(12, (int)(sr_ / 1100.0f));
        const int maxPer = (int)(sr_ / 26.0f);

        if (!armed_)
        {
            if (f < -hyst) armed_ = true;
        }
        else if (f > hyst && samplesSinceEdge_ >= minPer)
        {
            armed_ = false;
            ff1_ = -ff1_;
            if (ff1_ > 0.0f) ff2_ = -ff2_;

            if (samplesSinceEdge_ <= maxPer)
            {
                periodHist_[histIdx_] = (float)samplesSinceEdge_;
                histIdx_ = (histIdx_ + 1) % 3;
                // 3-point median rejects single-cycle harmonic glitches
                float a = periodHist_[0], b = periodHist_[1], c = periodHist_[2];
                if (a > b) std::swap(a, b);
                if (b > c) std::swap(b, c);
                if (a > b) std::swap(a, b);
                trackedHz_ = clamp(sr_ / std::max(12.0f, b), 28.0f, 1100.0f);
            }
            samplesSinceEdge_ = 0;
        }
        else if (samplesSinceEdge_ > maxPer * 2)
        {
            samplesSinceEdge_ = maxPer * 2;
        }

        // Portamento / glide smoothing
        glideHz_ += glideCoeff_ * (trackedHz_ - glideHz_);

        // Shape flip-flop squares: OC-2 smooth woody LP + subtle square bite at high Sub Shape
        const float s1Clean = sub1Filt_.process(ff1_, SVF::Mode::Lowpass);
        const float s2Clean = sub2Filt_.process(ff2_, SVF::Mode::Lowpass);
        const float rawMix = subShape01 * subShape01 * 0.35f;
        const float dyn = env_ * gateGain * 1.20f;
        outSub1 = (s1Clean + rawMix * (ff1_ - s1Clean)) * dyn;
        outSub2 = (s2Clean + rawMix * (ff2_ - s2Clean)) * dyn;

        // Analog Full-Wave Ringer (+1 Oct organic frequency doubler: 110Hz..2.8kHz focus)
        const float bp = ringerPreLp_.process(ringerHp_.process(hiMono));
        const float rect = std::sqrt(bp * bp + 1.0e-5f) - 0.0031623f;
        outRinger = ringerLp_.process(ringerDc_.process(rect)) * 2.45f * gateGain;
    }

    // Generate tracked PolyBLEP voice (idx 0=Sub2, 1=Sub1, 2=Oct1, 3=Harm)
    inline void tickSynthVoice(int idx, float mult, float fineRatio, float detuneRatioL, float detuneRatioR,
                               float shape01, float gateGain, float& outL, float& outR)
    {
        const float baseF = glideHz_ * mult * fineRatio;
        const float envScale = env_ * gateGain * 1.55f;
        outL = oscL_[idx].tick(baseF * detuneRatioL, sr_, shape01) * envScale;
        outR = oscR_[idx].tick(baseF * detuneRatioR, sr_, shape01) * envScale;
    }

    float trackedHz() const { return glideHz_; }
    float env() const { return env_; }

private:
    float sr_ = 44100.0f;
    OnePoleHP preHp_;
    SVF preLp1_, preLp2_;
    SVF sub1Filt_, sub2Filt_;
    OnePoleHP ringerHp_;
    OnePoleLP ringerPreLp_;
    DCBlocker ringerDc_;
    OnePoleLP ringerLp_;

    float ff1_ = 1.0f, ff2_ = 1.0f;
    bool armed_ = false;
    int samplesSinceEdge_ = 0;
    float periodHist_[3] = { 400.0f, 400.0f, 400.0f };
    int histIdx_ = 0;
    float trackedHz_ = 110.0f;
    float glideHz_ = 110.0f;
    float glideCoeff_ = 1.0f;
    float env_ = 0.0f;
    float envAtk_ = 0.01f, envRel_ = 0.0002f;
    float sub1Tri_ = 0.0f, sub2Tri_ = 0.0f;
    MorphOsc oscL_[4], oscR_[4];
};

// ---------------------------------------------------------------------------
// 4-Mode Stereo Wet Modulation (Chorus, Leslie Rotary, Vibrato, Tremolo)
// ---------------------------------------------------------------------------
class WetModulator
{
public:
    void prepare(double sr)
    {
        sr_ = (float)sr;
        const int maxD = (int)(sr * 0.035) + 8;
        dlL_.prepare(maxD);
        dlR_.prepare(maxD);
        hornLpL_.setCutoff(800.0f, sr);
        hornLpR_.setCutoff(800.0f, sr);
        reset();
    }

    void reset()
    {
        dlL_.reset();
        dlR_.reset();
        hornLpL_.reset();
        hornLpR_.reset();
        phase_ = 0.0f;
        drumPhase_ = 0.0f;
    }

    // mode: 0=Chorus, 1=Rotary, 2=Vibrato, 3=Tremolo
    inline void process(int mode, float rateHz, float depth01, float& l, float& r)
    {
        if (depth01 <= 0.001f) return;

        const float inc = clamp(rateHz, 0.05f, 16.0f) / sr_;
        phase_ += inc;
        if (phase_ >= 1.0f) phase_ -= 1.0f;
        drumPhase_ += inc * 0.72f;
        if (drumPhase_ >= 1.0f) drumPhase_ -= 1.0f;

        // Cheap quadrature sine/cosine via fastSin01 (no trig per sample)
        const float sL = fastSin01(phase_);
        const float sR = fastSin01(wrapPhase(phase_ + 0.25f));

        if (mode == 3) // Tremolo (stereo auto-pan chop)
        {
            const float gL = 1.0f - depth01 * (0.48f - 0.48f * sL);
            const float gR = 1.0f - depth01 * (0.48f + 0.48f * sL);
            l *= gL;
            r *= gR;
            return;
        }

        if (mode == 1) // Leslie Rotary (dual-band horn Doppler + drum AM)
        {
            const float lowL = hornLpL_.process(l);
            const float lowR = hornLpR_.process(r);
            const float hiL  = l - lowL;
            const float hiR  = r - lowR;

            const float baseD = 0.0055f * sr_;
            const float swing = 0.0028f * sr_ * depth01;
            const float hL = dlL_.process(hiL, baseD + swing * sL);
            const float hR = dlR_.process(hiR, baseD - swing * sL);

            const float hornAmL = 1.0f + depth01 * 0.36f * sR;
            const float hornAmR = 1.0f - depth01 * 0.36f * sR;
            const float dS = fastSin01(drumPhase_);
            const float drumAmL = 1.0f + depth01 * 0.22f * dS;
            const float drumAmR = 1.0f - depth01 * 0.22f * dS;

            l = lowL * drumAmL + hL * hornAmL;
            r = lowR * drumAmR + hR * hornAmR;
            return;
        }

        if (mode == 2) // Vibrato (100% wet pitch modulation)
        {
            const float baseD = 0.005f * sr_;
            const float swing = 0.0038f * sr_ * depth01;
            l = dlL_.process(l, baseD + swing * sL);
            r = dlR_.process(r, baseD + swing * sR);
            return;
        }

        // mode == 0: Stereo POG Chorus
        const float baseD = 0.0095f * sr_;
        const float swing = 0.0045f * sr_ * depth01;
        const float dL = dlL_.process(l, baseD + swing * sL);
        const float dR = dlR_.process(r, baseD + swing * sR);
        const float wet = 0.55f * depth01;
        l = l * (1.0f - 0.3f * wet) + dL * wet;
        r = r * (1.0f - 0.3f * wet) + dR * wet;
    }

private:
    float sr_ = 44100.0f;
    DelayLine dlL_, dlR_;
    OnePoleLP hornLpL_, hornLpR_;
    float phase_ = 0.0f, drumPhase_ = 0.0f;
};

// ---------------------------------------------------------------------------
// Diffused Stereo Octave-Up Shimmer Delay Engine
// Auto-bypassed when shimmer == 0 for zero idle CPU.
// ---------------------------------------------------------------------------
class ShimmerEngine
{
public:
    void prepare(double sr)
    {
        sr_ = (float)sr;
        const int maxD = (int)(sr * 0.50) + 16;
        dlL_.prepare(maxD);
        dlR_.prepare(maxD);
        shiftBuf_.prepare((int)(sr * 0.14) + 16);
        lpL_.setCutoff(5500.0f, sr);
        lpR_.setCutoff(5500.0f, sr);
        hpL_.setCutoff(160.0f, sr);
        hpR_.setCutoff(160.0f, sr);
        reset();
    }

    void reset()
    {
        dlL_.reset();
        dlR_.reset();
        shiftBuf_.reset();
        upVoice_.reset();
        lpL_.reset();
        lpR_.reset();
        hpL_.reset();
        hpR_.reset();
    }

    void setTone(float hz)
    {
        lpL_.setCutoff(hz, sr_);
        lpR_.setCutoff(hz, sr_);
    }

    inline void process(float inL, float inR, float amount01, float timeMs,
                        const HannLut& hann, float& outL, float& outR)
    {
        if (amount01 <= 0.001f)
        {
            outL = outR = 0.0f;
            return;
        }

        const float dL = clamp(msToSamples(timeMs, sr_), 64.0f, (float)dlL_.maxDelay() - 4.0f);
        const float dR = clamp(msToSamples(timeMs * 1.13f, sr_), 64.0f, (float)dlR_.maxDelay() - 4.0f);

        const float tapL = dlL_.readLinear(dL);
        const float tapR = dlR_.readLinear(dR);

        // Octave-up shimmer pitch feedback (+12 st inside feedback return)
        shiftBuf_.write(tapL, tapR);
        float shL, shR;
        upVoice_.process(shiftBuf_, hann, 2.0f, 2.0f, 0.036f * sr_, true, shL, shR);

        // Cross-coupled damped stereo feedback (safe ceiling <= 0.78)
        const float fb = clamp(amount01 * 0.78f, 0.0f, 0.78f);
        const float mixL = 0.55f * tapR + 0.45f * shL;
        const float mixR = 0.55f * tapL + 0.45f * shR;
        const float filtL = fastTanh(hpL_.process(lpL_.process(inL * 0.55f + mixL * fb)));
        const float filtR = fastTanh(hpR_.process(lpR_.process(inR * 0.55f + mixR * fb)));

        dlL_.write(flushDenormal(filtL));
        dlR_.write(flushDenormal(filtR));

        outL = (tapL * 0.55f + shL * 0.45f) * amount01 * 0.85f;
        outR = (tapR * 0.55f + shR * 0.45f) * amount01 * 0.85f;
    }

private:
    float sr_ = 44100.0f;
    DelayLine dlL_, dlR_;
    StereoRingBuffer shiftBuf_;
    StereoPolyVoice upVoice_;
    OnePoleLP lpL_, lpR_;
    OnePoleHP hpL_, hpR_;
};

} // namespace octdsp

#endif // PHILIPPEBACK_OCTAVER_DSP_H
