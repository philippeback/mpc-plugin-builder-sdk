#pragma once

#include "DspUtils.h"
#include "mpc_plugin.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace eurovox {

struct DspParams {
    float outTrimDb  = 0.0f;    // Param 0: -18..+12 dB
    float hpfHz      = 130.0f;  // Param 5: 80..300 Hz
    float airExc     = 0.35f;   // Param 6: 0..1
    float deEss      = 0.35f;   // Param 7: 0..1
    float slam       = 0.50f;   // Param 8: 0..1
    float microPitch = 9.0f;    // Param 9: 0..20 ct
    float width      = 0.30f;   // Param 10: 0..1
    float mcRadio    = 0.0f;    // Param 11: 0..1
    float bitGrit    = 0.0f;    // Param 12: 0..1
    int   gatePat    = 0;       // Param 13: 0..11
    float gateDpt    = 0.0f;    // Param 14: 0..1
    float gateSlewMs = 7.9f;    // Param 15: 2..35 ms
    int   stutter    = 0;       // Param 16: 0..4
    float dlyMix     = 0.25f;   // Param 17: 0..1
    float hallDecSec = 2.84f;   // Param 18: 0.8..8.0 s
    float hallMix    = 0.30f;   // Param 19: 0..1
    float duckPmp    = 0.35f;   // Param 20: 0..1
    int   dlyDiv     = 1;       // Param 21: 0..3
    float dlyFdbk    = 0.41f;   // Param 22: 0..0.85
    float preDlyMs   = 55.0f;   // Param 23: 0..100 ms
    int   gateRte    = 0;       // Param 24: 0=Full, 1=WetOnly
};

struct DspTelemetry {
    float compGrDb   = 0.0f;
    float duckGrDb   = 0.0f;
    int   gateStep   = 0;       // 0=idle, 1..16=step 0..15
    bool  stutActive = false;
};

// ============================================================================
// Stage 1: PreStage (HPF -> MC Radio -> Split De-Esser -> Air Exciter -> Slam)
// ============================================================================
class PreStage {
public:
    void prepare(double sampleRate) {
        sr_ = (sampleRate > 1000.0) ? sampleRate : 44100.0;

        smHpfHz_.setTimeMs(15.0f, sr_);
        smMcRadio_.setTimeMs(15.0f, sr_);
        smDeEss_.setTimeMs(15.0f, sr_);
        smAirExc_.setTimeMs(15.0f, sr_);
        smSlam_.setTimeMs(15.0f, sr_);

        hpf_.setHighpass(sr_, 130.0f, kInvSqrt2);
        lastHpfHz_ = 130.0f;

        mcHpf_.setHighpass(sr_, 500.0f, kInvSqrt2);
        mcLpf_.setLowpass(sr_, 3200.0f, 0.90f);
        mcDcLpL_.setCutoff(250.0f, sr_);
        mcDcLpR_.setCutoff(250.0f, sr_);
        kDiodeBias_ = fastTanh(0.18f);

        deEssLp1L_.setCutoff(4000.0f, sr_);
        deEssLp2L_.setCutoff(4000.0f, sr_);
        deEssLp1R_.setCutoff(4000.0f, sr_);
        deEssLp2R_.setCutoff(4000.0f, sr_);
        deEssScHpf_.setHighpass(sr_, 5500.0f, kInvSqrt2);
        deEssScBpf_.setBandpassPeak0dB(sr_, 7500.0f, 1.40f);
        deEssAlphaA_ = std::exp(-1.0f / (0.0008f * static_cast<float>(sr_)));
        deEssAlphaR_ = std::exp(-1.0f / (0.0350f * static_cast<float>(sr_)));

        airPreHpf_.setHighpass(sr_, 4800.0f, kInvSqrt2);
        airPostHpf_.setHighpass(sr_, 5200.0f, kInvSqrt2);

        slamAlphaA_ = std::exp(-1.0f / (0.0060f * static_cast<float>(sr_)));
        slamAlphaR_ = std::exp(-1.0f / (0.0850f * static_cast<float>(sr_)));

        reset();
    }

    void reset(const DspParams* p = nullptr) {
        hpf_.reset();
        mcHpf_.reset();
        mcLpf_.reset();
        mcDcLpL_.reset();
        mcDcLpR_.reset();
        deEssLp1L_.reset();
        deEssLp2L_.reset();
        deEssLp1R_.reset();
        deEssLp2R_.reset();
        deEssScHpf_.reset();
        deEssScBpf_.reset();
        airPreHpf_.reset();
        airPostHpf_.reset();

        deEssEnv_    = 0.0f;
        curDeEssG_   = 1.0f;
        slamEnv_     = 0.0f;
        curSlamG_    = 1.0f;

        if (p) {
            smHpfHz_.snap(p->hpfHz);
            smMcRadio_.snap(p->mcRadio);
            smDeEss_.snap(p->deEss);
            smAirExc_.snap(p->airExc);
            smSlam_.snap(p->slam);
            hpf_.setHighpass(sr_, p->hpfHz, kInvSqrt2);
            lastHpfHz_ = p->hpfHz;
        } else {
            smHpfHz_.snap(130.0f);
            smMcRadio_.snap(0.0f);
            smDeEss_.snap(0.35f);
            smAirExc_.snap(0.35f);
            smSlam_.snap(0.50f);
        }
    }

    // Processes `n <= 8` samples in-place on `bufL, bufR` and writes post-VCA tap to `voxL, voxR`.
    void processSubBlock(float* bufL, float* bufR, float* voxL, float* voxR,
                         int n, const DspParams& p, float& peakCompGrDb) {
        if (n <= 0) return;

        smHpfHz_.setTarget(clamp(p.hpfHz, 80.0f, 300.0f));
        smMcRadio_.setTarget(clamp(p.mcRadio, 0.0f, 1.0f));
        smDeEss_.setTarget(clamp(p.deEss, 0.0f, 1.0f));
        smAirExc_.setTarget(clamp(p.airExc, 0.0f, 1.0f));
        smSlam_.setTarget(clamp(p.slam, 0.0f, 1.0f));

        const float prevMc   = smMcRadio_.value;
        const float prevDe   = smDeEss_.value;
        const float prevAir  = smAirExc_.value;
        const float prevSlam = smSlam_.value;

        const float curHpf  = smHpfHz_.advance(n);
        const float curMc   = smMcRadio_.advance(n);
        const float curDe   = smDeEss_.advance(n);
        const float curAir  = smAirExc_.advance(n);
        const float curSlam = smSlam_.advance(n);

        if (std::fabs(curHpf - lastHpfHz_) > 0.05f) {
            hpf_.setHighpass(sr_, curHpf, kInvSqrt2);
            lastHpfHz_ = curHpf;
        }

        const float invN    = 1.0f / static_cast<float>(n);
        const bool  runMc   = (curMc >= 0.001f || prevMc >= 0.001f);
        const bool  runDe   = (curDe >= 0.005f || prevDe >= 0.005f || curDeEssG_ < 0.9995f);
        const bool  runAir  = (curAir >= 0.005f || prevAir >= 0.005f);
        const bool  runSlam = (curSlam >= 0.001f || prevSlam >= 0.001f || std::fabs(curSlamG_ - 1.0f) > 0.0005f);

        // Compute sub-block De-Esser target gain from current envelope, then ramp over n samples
        float targetDeG = 1.0f;
        if (curDe >= 0.005f) {
            const float threshDb = -10.0f - 26.0f * curDe;
            const float envDb    = fastGainToDb(std::fmax(deEssEnv_, 1.0e-6f));
            const float overDb   = std::fmax(0.0f, envDb - threshDb);
            const float grDb     = std::fmin(14.0f, overDb * 0.75f);
            targetDeG = fastDbToGain(-grDb);
        }
        const float dgDe = (targetDeG - curDeEssG_) * invN;

        // Compute sub-block VCA Slam target gain from current envelope, then ramp over n samples
        float targetSlamG = 1.0f;
        float subCompGrDb = 0.0f;
        if (curSlam >= 0.001f) {
            const float threshDb = -6.0f - 18.0f * curSlam;
            const float ratio    = 1.5f + 8.5f * curSlam;
            constexpr float kW   = 4.0f;
            const float makeupDb = 11.5f * curSlam;
            const float lvlDb    = fastGainToDb(std::fmax(slamEnv_, 1.0e-6f));
            const float d        = lvlDb - threshDb;
            const float slope    = 1.0f - 1.0f / ratio;
            float grDb = 0.0f;
            if (2.0f * d < -kW) {
                grDb = 0.0f;
            } else if (2.0f * std::fabs(d) <= kW) {
                const float xk = d + 0.5f * kW;
                grDb = slope * (xk * xk) / (2.0f * kW);
            } else {
                grDb = slope * d;
            }
            subCompGrDb = clamp(grDb, 0.0f, 24.0f);
            targetSlamG = fastDbToGain(makeupDb - grDb);
        }
        peakCompGrDb = std::fmax(peakCompGrDb, subCompGrDb);
        const float dgSlam = (targetSlamG - curSlamG_) * invN;

        const float dMc  = (curMc - prevMc) * invN;
        const float dAir = (curAir - prevAir) * invN;
        float mcMix  = prevMc;
        float airAmt = prevAir;
        float deG    = curDeEssG_;
        float slamG  = curSlamG_;

        for (int i = 0; i < n; ++i) {
            mcMix  += dMc;
            airAmt += dAir;
            deG    += dgDe;
            slamG  += dgSlam;

            float xl = bufL[i];
            float xr = bufR[i];

            // 1. Input Butterworth HPF (80..300 Hz)
            hpf_.process(xl, xr);

            // 2. MC Radio Bandpass + Asymmetric Diode + 250 Hz DC Blocker
            if (runMc) {
                float rL = xl, rR = xr;
                mcHpf_.process(rL, rR);
                mcLpf_.process(rL, rR);
                const float rawL = fastTanh(3.2f * rL + 0.18f) - kDiodeBias_;
                const float rawR = fastTanh(3.2f * rR + 0.18f) - kDiodeBias_;
                const float dcL  = 0.75f * (rawL - mcDcLpL_.process(rawL));
                const float dcR  = 0.75f * (rawR - mcDcLpR_.process(rawR));
                xl = lerp(xl, dcL, mcMix);
                xr = lerp(xr, dcR, mcMix);
            }

            // 3. Split-Band De-Esser (complementary 4 kHz 2-pole crossover; 5.5 kHz HP2 -> 7.5 kHz BP2 SC)
            if (runDe) {
                float scL = xl, scR = xr;
                deEssScHpf_.process(scL, scR);
                deEssScBpf_.process(scL, scR);
                const float eIn = std::fmax(std::fabs(scL), std::fabs(scR));
                const float alpha = (eIn > deEssEnv_) ? deEssAlphaA_ : deEssAlphaR_;
                deEssEnv_ = flushDenormal(alpha * deEssEnv_ + (1.0f - alpha) * eIn);

                const float loL = deEssLp2L_.process(deEssLp1L_.process(xl));
                const float loR = deEssLp2R_.process(deEssLp1R_.process(xr));
                const float hiL = xl - loL;
                const float hiR = xr - loR;
                xl = loL + deG * hiL;
                xr = loR + deG * hiR;
            } else {
                deEssEnv_ = flushDenormal(deEssAlphaR_ * deEssEnv_);
            }

            // 4. Aphex-Style High-Frequency Air Exciter
            if (runAir) {
                float hL = xl, hR = xr;
                airPreHpf_.process(hL, hR);
                const float gDrv = 1.0f + 5.0f * airAmt;
                float sL = fastTanh(gDrv * hL);
                float sR = fastTanh(gDrv * hR);
                if (hL < 0.0f) sL *= 0.35f;
                if (hR < 0.0f) sR *= 0.35f;
                airPostHpf_.process(sL, sR);
                const float blend = 0.65f * airAmt;
                xl += blend * sL;
                xr += blend * sR;
            }

            // 5. Euro Slam Feed-Forward VCA Compressor + Dry-Voice Ducker Tap
            if (runSlam) {
                const float det = std::fmax(std::fabs(xl), std::fabs(xr));
                const float alpha = (det > slamEnv_) ? slamAlphaA_ : slamAlphaR_;
                slamEnv_ = flushDenormal(alpha * slamEnv_ + (1.0f - alpha) * det);
                xl *= slamG;
                xr *= slamG;
            } else {
                slamEnv_ = flushDenormal(slamAlphaR_ * slamEnv_);
            }

            bufL[i] = xl;
            bufR[i] = xr;
            voxL[i] = xl;
            voxR[i] = xr;
        }

        curDeEssG_ = targetDeG;
        curSlamG_  = targetSlamG;
    }

private:
    double sr_ = 44100.0;

    ParamSmoother smHpfHz_;
    ParamSmoother smMcRadio_;
    ParamSmoother smDeEss_;
    ParamSmoother smAirExc_;
    ParamSmoother smSlam_;

    StereoRbjBiquad hpf_;
    float lastHpfHz_ = 130.0f;

    StereoRbjBiquad mcHpf_;
    StereoRbjBiquad mcLpf_;
    OnePoleLP mcDcLpL_, mcDcLpR_;
    float kDiodeBias_ = 0.0f;

    OnePoleLP deEssLp1L_, deEssLp2L_, deEssLp1R_, deEssLp2R_;
    StereoRbjBiquad deEssScHpf_, deEssScBpf_;
    float deEssAlphaA_ = 0.0f, deEssAlphaR_ = 0.0f;
    float deEssEnv_    = 0.0f;
    float curDeEssG_   = 1.0f;

    StereoRbjBiquad airPreHpf_, airPostHpf_;

    float slamAlphaA_ = 0.0f, slamAlphaR_ = 0.0f;
    float slamEnv_    = 0.0f;
    float curSlamG_   = 1.0f;
};

// ============================================================================
// Stage 2: PitchGritStage (H3000 MicroPitch + Akai S1000 ZOH SRR / 12-Bit)
// ============================================================================
class PitchGritStage {
public:
    static constexpr int kBufSize = 8192;
    static constexpr int kBufMask = kBufSize - 1;

    void prepare(double sampleRate) {
        sr_ = (sampleRate > 1000.0) ? sampleRate : 44100.0;
        winLen_ = 0.025f * static_cast<float>(sr_);
        invWinLen_ = 1.0f / winLen_;
        dBaseL_ = 0.008f * static_cast<float>(sr_);
        dBaseR_ = 0.018f * static_cast<float>(sr_);

        smCents_.setTimeMs(15.0f, sr_);
        smWidth_.setTimeMs(15.0f, sr_);
        smGrit_.setTimeMs(15.0f, sr_);
        reset();
    }

    void reset(const DspParams* p = nullptr) {
        std::memset(bufL_, 0, sizeof(bufL_));
        std::memset(bufR_, 0, sizeof(bufR_));
        wIdx_     = 0;
        phiL_     = 0.0f;
        phiR_     = 0.0f;
        srrPhase_ = 0.0f;
        holdL_    = 0.0f;
        holdR_    = 0.0f;

        if (p) {
            smCents_.snap(p->microPitch);
            smWidth_.snap(p->width);
            smGrit_.snap(p->bitGrit);
        } else {
            smCents_.snap(9.0f);
            smWidth_.snap(0.30f);
            smGrit_.snap(0.0f);
        }
    }

    void processSubBlock(float* bufL, float* bufR, int n, const DspParams& p) {
        if (n <= 0) return;

        smCents_.setTarget(clamp(p.microPitch, 0.0f, 20.0f));
        smWidth_.setTarget(clamp(p.width, 0.0f, 1.0f));
        smGrit_.setTarget(clamp(p.bitGrit, 0.0f, 1.0f));

        const float prevW = smWidth_.value;
        const float curCents = smCents_.advance(n);
        const float curW     = smWidth_.advance(n);
        const float curGrit  = smGrit_.advance(n);

        const float invN = 1.0f / static_cast<float>(n);
        const bool runPitch = (curW >= 0.005f || prevW >= 0.005f);
        const bool runGrit  = (curGrit >= 0.005f);

        const float rL = fastExp2( curCents * (1.0f / 1200.0f));
        const float rR = fastExp2(-curCents * (1.0f / 1200.0f));
        const float dPhiL = (1.0f - rL) * invWinLen_;
        const float dPhiR = (1.0f - rR) * invWinLen_;

        const float phaseInc = 1.0f - 0.54f * curGrit;
        const float Q        = fastExp2(16.0f - 6.0f * curGrit);
        const float invQ     = 1.0f / Q;
        const float gritMix  = std::fmin(1.0f, curGrit * 10.0f);

        const float dW = (curW - prevW) * invN;
        float w = prevW;

        for (int i = 0; i < n; ++i) {
            w += dW;
            float xl = bufL[i];
            float xr = bufR[i];

            // Always write ring buffers so enabling Width mid-phrase never reads stale silence
            bufL_[wIdx_] = xl;
            bufR_[wIdx_] = xr;

            if (runPitch) {
                phiL_ += dPhiL;
                phiL_ -= std::floor(phiL_);
                phiR_ += dPhiR;
                phiR_ -= std::floor(phiR_);

                float phiL2 = phiL_ + 0.5f;
                phiL2 -= std::floor(phiL2);
                float phiR2 = phiR_ + 0.5f;
                phiR2 -= std::floor(phiR2);

                float wL1, wL2, wR1, wR2;
                smoothstepWindow(phiL_, wL1, wL2);
                smoothstepWindow(phiR_, wR1, wR2);

                const float dL1 = dBaseL_ + phiL_ * winLen_;
                const float dL2 = dBaseL_ + phiL2 * winLen_;
                const float dR1 = dBaseR_ + phiR_ * winLen_;
                const float dR2 = dBaseR_ + phiR2 * winLen_;

                const float vL = wL1 * hermite4Ring(bufL_, kBufMask, wIdx_, dL1)
                               + wL2 * hermite4Ring(bufL_, kBufMask, wIdx_, dL2);
                const float vR = wR1 * hermite4Ring(bufR_, kBufMask, wIdx_, dR1)
                               + wR2 * hermite4Ring(bufR_, kBufMask, wIdx_, dR2);

                xl = lerp(xl, vL, w);
                xr = lerp(xr, vR, w);
            }

            wIdx_ = (wIdx_ + 1) & kBufMask;

            if (runGrit) {
                srrPhase_ += phaseInc;
                if (srrPhase_ >= 1.0f) {
                    srrPhase_ -= 1.0f;
                    holdL_ = xl;
                    holdR_ = xr;
                }
                const float qL = std::round(holdL_ * Q) * invQ;
                const float qR = std::round(holdR_ * Q) * invQ;
                xl = lerp(xl, qL, gritMix);
                xr = lerp(xr, qR, gritMix);
            }

            bufL[i] = xl;
            bufR[i] = xr;
        }
    }

private:
    double sr_ = 44100.0;
    float winLen_    = 1102.5f;
    float invWinLen_ = 1.0f / 1102.5f;
    float dBaseL_    = 352.8f;
    float dBaseR_    = 793.8f;

    ParamSmoother smCents_;
    ParamSmoother smWidth_;
    ParamSmoother smGrit_;

    float bufL_[kBufSize] = {};
    float bufR_[kBufSize] = {};
    int   wIdx_ = 0;

    float phiL_ = 0.0f, phiR_ = 0.0f;
    float srrPhase_ = 0.0f;
    float holdL_ = 0.0f, holdR_ = 0.0f;
};

// ============================================================================
// Stage 3: GateStutterStage (Option A Beat-Repeat Stutter + 16-Step PPQ Gate)
// ============================================================================
class GateStutterStage {
public:
    static constexpr int kHistSize     = 131072; // 1.36 s @ 96 kHz (covers 1/8 @ 40 BPM)
    static constexpr int kHistMask     = kHistSize - 1;
    static constexpr int kMaxFadeN     = 512;
    static constexpr float kArmThresh  = 0.00398107f; // -48 dBFS

    static constexpr uint16_t kGateMasks[12] = {
        0x3333, // P01 (0):  Offbeat 8th (Euro Pump)
        0xAAAA, // P02 (1):  16th Machine
        0x5555, // P03 (2):  16th Off-Grid
        0xB6B6, // P04 (3):  Classic Trance 1
        0xADAD, // P05 (4):  Classic Trance 2
        0x9249, // P06 (5):  Dotted 16th Roll
        0x9496, // P07 (6):  Euro Syncopated Stab
        0xBBBB, // P08 (7):  Anthem Gallop
        0xE3E2, // P09 (8):  Breakdown Breath
        0xCA3A, // P10 (9):  Half-Time Chop
        0x9292, // P11 (10): 3-3-2 Club Chop
        0xF0AE  // P12 (11): Rapid Phrase Burst
    };

    void prepare(double sampleRate) {
        sr_ = (sampleRate > 1000.0) ? sampleRate : 44100.0;
        fadeN_ = clamp(static_cast<int>(std::lround(0.002 * sr_)), 16, kMaxFadeN);
        sigEnvDecay_ = std::exp(-1.0f / (0.050f * static_cast<float>(sr_)));
        smGateDpt_.setTimeMs(15.0f, sr_);
        smGateSlewMs_.setTimeMs(15.0f, sr_);
        reset();
    }

    void reset(const DspParams* p = nullptr) {
        std::memset(histL_, 0, sizeof(histL_));
        std::memset(histR_, 0, sizeof(histR_));
        std::memset(sliceL_, 0, sizeof(sliceL_));
        std::memset(sliceR_, 0, sizeof(sliceR_));
        std::memset(preRollL_, 0, sizeof(preRollL_));
        std::memset(preRollR_, 0, sizeof(preRollR_));
        std::memset(xfadeFromL_, 0, sizeof(xfadeFromL_));
        std::memset(xfadeFromR_, 0, sizeof(xfadeFromR_));

        histW_        = 0;
        sigEnv_       = 0.0f;
        stutState_    = StutState::Off;
        lastStutMode_ = 0;
        loopLen_      = 5512;
        loopPos_      = 0;
        captureCount_ = 0;
        lastBar_      = 0;
        xfadeTotal_   = 0;
        xfadeRem_     = 0;
        xfadeDir_     = XfadeDir::None;

        gateGain_ = 1.0f;
        if (p) {
            smGateDpt_.snap(p->gateDpt);
            smGateSlewMs_.snap(p->gateSlewMs);
        } else {
            smGateDpt_.snap(0.0f);
            smGateSlewMs_.snap(7.9f);
        }
        lastSlewMs_ = -1.0f;
        updateGateCoeff(smGateSlewMs_.value);
    }

    void processSubBlock(float* bufL, float* bufR, float* gateGainOut, int n,
                         const DspParams& p, double tempo, double ppqStart,
                         double ppqPerSample, bool transportPlaying,
                         int& outGateStep, bool& outStutActive) {
        if (n <= 0) return;

        const int stutMode = clamp(p.stutter, 0, 4);
        const int pat      = clamp(p.gatePat, 0, 11);
        const int rte      = clamp(p.gateRte, 0, 1);

        smGateDpt_.setTarget(clamp(p.gateDpt, 0.0f, 1.0f));
        smGateSlewMs_.setTarget(clamp(p.gateSlewMs, 2.0f, 35.0f));

        const float prevDpt  = smGateDpt_.value;
        const float curDpt   = smGateDpt_.advance(n);
        const float curSlew  = smGateSlewMs_.advance(n);
        if (std::fabs(curSlew - lastSlewMs_) > 0.05f) {
            updateGateCoeff(curSlew);
        }

        const float dDpt = (curDpt - prevDpt) / static_cast<float>(n);
        float dpt = prevDpt;

        static constexpr double kStutBeats[5] = { 0.0, 0.50, 0.25, 0.125, 1.0 / 6.0 };
        const int targetLoopLen = (stutMode == 0)
            ? loopLen_
            : clamp(static_cast<int>(std::lround(kStutBeats[stutMode] * 60.0 / tempo * sr_)),
                    64, kHistSize - kMaxFadeN - 4);
        const int curFadeN = clamp(fadeN_, 16, std::max(16, targetLoopLen / 4));

        // Handle Stutter mode changes on sub-block boundary
        if (stutMode != lastStutMode_) {
            if (stutMode == 0) {
                if (stutState_ == StutState::Looping) {
                    fillOutgoingLoopTail(curFadeN);
                    xfadeTotal_ = curFadeN;
                    xfadeRem_   = curFadeN;
                    xfadeDir_   = XfadeDir::OldToDry;
                }
                stutState_ = StutState::Off;
            } else {
                const int64_t barNow = static_cast<int64_t>(std::floor(ppqStart / 4.0));
                if (sigEnv_ >= kArmThresh) {
                    if (stutState_ == StutState::Looping) {
                        fillOutgoingLoopTail(curFadeN);
                        xfadeDir_ = XfadeDir::OldToLoop;
                    } else {
                        xfadeDir_ = XfadeDir::DryToLoop;
                    }
                    loopLen_ = targetLoopLen;
                    latchSliceFromHistory(loopLen_, curFadeN);
                    loopPos_    = 0;
                    lastBar_    = barNow;
                    xfadeTotal_ = curFadeN;
                    xfadeRem_   = curFadeN;
                    stutState_  = StutState::Looping;
                } else {
                    if (stutState_ == StutState::Looping) {
                        fillOutgoingLoopTail(curFadeN);
                        xfadeTotal_ = curFadeN;
                        xfadeRem_   = curFadeN;
                        xfadeDir_   = XfadeDir::OldToDry;
                    }
                    loopLen_      = targetLoopLen;
                    captureCount_ = 0;
                    lastBar_      = barNow;
                    stutState_    = StutState::WaitingForSignal;
                }
            }
            lastStutMode_ = stutMode;
        }

        double ppq = ppqStart;
        int lastStep = 0;

        for (int i = 0; i < n; ++i) {
            dpt += dDpt;
            const float dryL = bufL[i];
            const float dryR = bufR[i];

            // Record live ring unconditionally and update fast -48 dBFS activity detector
            histL_[histW_] = dryL;
            histR_[histW_] = dryR;
            histW_ = (histW_ + 1) & kHistMask;

            const float inPeak = std::fmax(std::fabs(dryL), std::fabs(dryR));
            sigEnv_ = (inPeak > sigEnv_) ? inPeak : flushDenormal(sigEnv_ * sigEnvDecay_);

            // Option A Stutter state machine
            float postStutL = dryL;
            float postStutR = dryR;

            if (stutMode != 0) {
                const int64_t barNow = static_cast<int64_t>(std::floor(ppq / 4.0));
                if (stutState_ == StutState::WaitingForSignal) {
                    if (inPeak >= kArmThresh) {
                        loopLen_      = targetLoopLen;
                        captureCount_ = 1;
                        lastBar_      = barNow;
                        stutState_    = StutState::CapturingFirstSlice;
                    }
                } else if (stutState_ == StutState::CapturingFirstSlice) {
                    ++captureCount_;
                    if (captureCount_ >= loopLen_) {
                        latchSliceFromHistory(loopLen_, curFadeN);
                        loopPos_    = 0;
                        lastBar_    = barNow;
                        xfadeTotal_ = curFadeN;
                        xfadeRem_   = curFadeN;
                        xfadeDir_   = XfadeDir::DryToLoop;
                        stutState_  = StutState::Looping;
                    }
                } else if (stutState_ == StutState::Looping) {
                    if (barNow != lastBar_) {
                        lastBar_ = barNow;
                        if (sigEnv_ < kArmThresh) {
                            fillOutgoingLoopTail(curFadeN);
                            xfadeTotal_ = curFadeN;
                            xfadeRem_   = curFadeN;
                            xfadeDir_   = XfadeDir::OldToDry;
                            stutState_  = StutState::WaitingForSignal;
                        } else {
                            fillOutgoingLoopTail(curFadeN);
                            loopLen_ = targetLoopLen;
                            latchSliceFromHistory(loopLen_, curFadeN);
                            loopPos_    = 0;
                            xfadeTotal_ = curFadeN;
                            xfadeRem_   = curFadeN;
                            xfadeDir_   = XfadeDir::OldToLoop;
                        }
                    }
                }
            }

            if (stutState_ == StutState::Looping) {
                float sL = 0.0f, sR = 0.0f;
                readLoopSample(loopPos_, curFadeN, sL, sR);
                loopPos_ = (loopPos_ + 1 >= loopLen_) ? 0 : (loopPos_ + 1);

                if (xfadeRem_ > 0) {
                    const int idx = xfadeTotal_ - xfadeRem_;
                    const float alpha = static_cast<float>(idx + 1) / static_cast<float>(xfadeTotal_ + 1);
                    if (xfadeDir_ == XfadeDir::DryToLoop) {
                        postStutL = lerp(dryL, sL, alpha);
                        postStutR = lerp(dryR, sR, alpha);
                    } else if (xfadeDir_ == XfadeDir::OldToLoop) {
                        postStutL = lerp(xfadeFromL_[idx], sL, alpha);
                        postStutR = lerp(xfadeFromR_[idx], sR, alpha);
                    } else {
                        postStutL = sL;
                        postStutR = sR;
                    }
                    --xfadeRem_;
                    if (xfadeRem_ == 0) xfadeDir_ = XfadeDir::None;
                } else {
                    postStutL = sL;
                    postStutR = sR;
                }
            } else if (xfadeRem_ > 0 && xfadeDir_ == XfadeDir::OldToDry) {
                const int idx = xfadeTotal_ - xfadeRem_;
                const float alpha = static_cast<float>(idx + 1) / static_cast<float>(xfadeTotal_ + 1);
                postStutL = lerp(xfadeFromL_[idx], dryL, alpha);
                postStutR = lerp(xfadeFromR_[idx], dryR, alpha);
                --xfadeRem_;
                if (xfadeRem_ == 0) xfadeDir_ = XfadeDir::None;
            }

            // 16-Step PPQ Trance Gate
            const int step = static_cast<int>(std::floor(ppq * 4.0)) & 15;
            lastStep = step;
            float targetGate = 1.0f;
            if (dpt >= 0.005f) {
                const bool open = ((kGateMasks[pat] >> (15 - step)) & 1u) != 0u;
                targetGate = open ? 1.0f : (1.0f - dpt);
            }
            gateGain_ = flushDenormal(gateCoeff_ * gateGain_ + (1.0f - gateCoeff_) * targetGate);
            if (std::fabs(targetGate - gateGain_) < 1.0e-6f) gateGain_ = targetGate;

            gateGainOut[i] = gateGain_;
            if (rte == 0) {
                bufL[i] = postStutL * gateGain_;
                bufR[i] = postStutR * gateGain_;
            } else {
                bufL[i] = postStutL;
                bufR[i] = postStutR;
            }

            ppq += ppqPerSample;
        }

        outGateStep   = (curDpt >= 0.005f || transportPlaying) ? (lastStep + 1) : 0;
        outStutActive = (stutState_ == StutState::Looping);
    }

private:
    enum class StutState : uint8_t { Off, WaitingForSignal, CapturingFirstSlice, Looping };
    enum class XfadeDir  : uint8_t { None, DryToLoop, OldToLoop, OldToDry };

    void updateGateCoeff(float slewMs) {
        const float tauSec = clamp(slewMs, 2.0f, 35.0f) * 0.001f;
        gateCoeff_  = std::exp(-1.0f / (tauSec * static_cast<float>(sr_)));
        lastSlewMs_ = slewMs;
    }

    void readLoopSample(int pos, int fadeN, float& outL, float& outR) const {
        if (pos >= loopLen_ - fadeN) {
            const int k = pos - (loopLen_ - fadeN);
            const float alpha = static_cast<float>(k + 1) / static_cast<float>(fadeN + 1);
            outL = lerp(sliceL_[pos], preRollL_[k], alpha);
            outR = lerp(sliceR_[pos], preRollR_[k], alpha);
        } else {
            outL = sliceL_[pos];
            outR = sliceR_[pos];
        }
    }

    void fillOutgoingLoopTail(int fadeN) {
        const int count = clamp(fadeN, 1, kMaxFadeN);
        int pos = loopPos_;
        for (int k = 0; k < count; ++k) {
            readLoopSample(pos, fadeN, xfadeFromL_[k], xfadeFromR_[k]);
            pos = (pos + 1 >= loopLen_) ? 0 : (pos + 1);
        }
    }

    void latchSliceFromHistory(int len, int fadeN) {
        for (int k = 0; k < len; ++k) {
            const int r = (histW_ - len + k) & kHistMask;
            sliceL_[k] = histL_[r];
            sliceR_[k] = histR_[r];
        }
        for (int k = 0; k < fadeN; ++k) {
            const int r = (histW_ - len - fadeN + k) & kHistMask;
            preRollL_[k] = histL_[r];
            preRollR_[k] = histR_[r];
        }
    }

    double sr_          = 44100.0;
    int    fadeN_       = 88;
    float  sigEnvDecay_ = 0.999f;

    ParamSmoother smGateDpt_;
    ParamSmoother smGateSlewMs_;
    float lastSlewMs_ = -1.0f;
    float gateCoeff_  = 0.99f;
    float gateGain_   = 1.0f;

    float histL_[kHistSize]       = {};
    float histR_[kHistSize]       = {};
    float sliceL_[kHistSize]      = {};
    float sliceR_[kHistSize]      = {};
    float preRollL_[kMaxFadeN]    = {};
    float preRollR_[kMaxFadeN]    = {};
    float xfadeFromL_[kMaxFadeN]  = {};
    float xfadeFromR_[kMaxFadeN]  = {};

    int       histW_        = 0;
    float     sigEnv_       = 0.0f;
    StutState stutState_    = StutState::Off;
    int       lastStutMode_ = 0;
    int       loopLen_      = 5512;
    int       loopPos_      = 0;
    int       captureCount_ = 0;
    int64_t   lastBar_      = 0;
    int       xfadeTotal_   = 0;
    int       xfadeRem_     = 0;
    XfadeDir  xfadeDir_     = XfadeDir::None;
};

// ============================================================================
// Stage 4: DuckedSpaceStage (Ping-Pong Delay + Dattorro 1997 Hall + Dual Ducker)
// ============================================================================
class DuckedSpaceStage {
public:
    static constexpr int kDlySize = 262144; // covers 1/4 @ 40 BPM / 96 kHz (144,000 samples)
    static constexpr int kDlyMask = kDlySize - 1;

    static constexpr int kPreDlySize = 16384;
    static constexpr int kPreDlyMask = kPreDlySize - 1;

    template <int N>
    struct FixedAP {
        static_assert((N & (N - 1)) == 0, "Size must be power of 2");
        static constexpr int kMask = N - 1;
        float buf[N] = {};
        int   w      = 0;
        int   len    = 1;

        void reset() {
            std::memset(buf, 0, sizeof(buf));
            w = 0;
        }

        void setLength(int l) {
            len = clamp(l, 1, N - 2);
        }

        float process(float x, float g) {
            const float d = buf[(w - len) & kMask];
            const float v = flushDenormal(x - g * d);
            buf[w] = v;
            w = (w + 1) & kMask;
            return g * v + d;
        }

        float tap(int offset) const {
            const int t = clamp(offset, 1, N - 2);
            return buf[(w - t) & kMask];
        }
    };

    template <int N>
    struct ModAP {
        static_assert((N & (N - 1)) == 0, "Size must be power of 2");
        static constexpr int kMask = N - 1;
        float buf[N]  = {};
        int   w       = 0;
        float baseLen = 100.0f;
        float exc     = 8.0f;

        void reset() {
            std::memset(buf, 0, sizeof(buf));
            w = 0;
        }

        void setGeometry(float base, float excursion) {
            baseLen = clamp(base, excursion + 4.0f, static_cast<float>(N) - excursion - 4.0f);
            exc     = excursion;
        }

        float process(float x, float g, float lfoVal) {
            const float dLen = baseLen + exc * lfoVal;
            const float d    = lerpRing(buf, kMask, w, dLen);
            const float v    = flushDenormal(x - g * d);
            buf[w] = v;
            w = (w + 1) & kMask;
            return g * v + d;
        }
    };

    template <int N>
    struct DelayLine {
        static_assert((N & (N - 1)) == 0, "Size must be power of 2");
        static constexpr int kMask = N - 1;
        float buf[N] = {};
        int   w      = 0;
        int   len    = 1;

        void reset() {
            std::memset(buf, 0, sizeof(buf));
            w = 0;
        }

        void setLength(int l) {
            len = clamp(l, 1, N - 2);
        }

        float read() const {
            return buf[(w - len) & kMask];
        }

        void write(float x) {
            buf[w] = flushDenormal(x);
            w = (w + 1) & kMask;
        }

        float tap(int offset) const {
            const int t = clamp(offset, 1, N - 2);
            return buf[(w - t) & kMask];
        }
    };

    void prepare(double sampleRate) {
        sr_ = (sampleRate > 1000.0) ? sampleRate : 44100.0;
        const double scale = sr_ / 29761.0;
        auto sc = [scale](int base) {
            return std::max(1, static_cast<int>(std::lround(static_cast<double>(base) * scale)));
        };

        // Smoothers
        smDlyMix_.setTimeMs(15.0f, sr_);
        smDlyFdbk_.setTimeMs(15.0f, sr_);
        smDlySamples_.setTimeMs(30.0f, sr_);
        smHallDec_.setTimeMs(15.0f, sr_);
        smHallMix_.setTimeMs(15.0f, sr_);
        smPreDlyMs_.setTimeMs(20.0f, sr_);
        smDuckPmp_.setTimeMs(15.0f, sr_);

        // Ping-pong feedback tone shaping
        fbHpfL_.setCutoff(450.0f, sr_);
        fbHpfR_.setCutoff(450.0f, sr_);
        fbLpfL_.setCutoff(3500.0f, sr_);
        fbLpfR_.setCutoff(3500.0f, sr_);

        // Dattorro geometry scaled from 29761 Hz reference
        bwLpf_.setCutoff(11000.0f, sr_);
        apIn1_.setLength(sc(142));
        apIn2_.setLength(sc(107));
        apIn3_.setLength(sc(379));
        apIn4_.setLength(sc(277));

        const float exc = static_cast<float>(8.0 * scale);
        modApA_.setGeometry(static_cast<float>(672.0 * scale), exc);
        modApB_.setGeometry(static_cast<float>(908.0 * scale), exc);
        lfoA_.prepare(0.95f, sr_);
        lfoB_.prepare(0.71f, sr_);

        dA1_.setLength(sc(4453));
        apA2_.setLength(sc(1800));
        dA2_.setLength(sc(3720));

        dB1_.setLength(sc(4217));
        apB2_.setLength(sc(2656));
        dB2_.setLength(sc(3163));

        dampA_.setCutoff(6500.0f, sr_);
        dampB_.setCutoff(6500.0f, sr_);
        dcBlkA_.setCutoff(20.0f, sr_);
        dcBlkB_.setCutoff(20.0f, sr_);

        // Output matrix scaled tap offsets
        tL_[0] = sc(266);  tL_[1] = sc(2974); tL_[2] = sc(1913); tL_[3] = sc(1996);
        tL_[4] = sc(1990); tL_[5] = sc(187);  tL_[6] = sc(1066);
        tR_[0] = sc(353);  tR_[1] = sc(3627); tR_[2] = sc(1228); tR_[3] = sc(2673);
        tR_[4] = sc(2111); tR_[5] = sc(335);  tR_[6] = sc(121);

        wetHpf_.setHighpass(sr_, 350.0f, kInvSqrt2);

        // Voice ducker follower: 8 ms attack, 80 ms tau_r (240 ms 3*tau recovery)
        voiceAlphaA_ = std::exp(-1.0f / (0.0080f * static_cast<float>(sr_)));
        voiceAlphaR_ = std::exp(-1.0f / (0.0800f * static_cast<float>(sr_)));

        reset();
    }

    void reset(const DspParams* p = nullptr) {
        std::memset(dlyL_, 0, sizeof(dlyL_));
        std::memset(dlyR_, 0, sizeof(dlyR_));
        dlyW_ = 0;
        fbHpfL_.reset(); fbHpfR_.reset();
        fbLpfL_.reset(); fbLpfR_.reset();

        std::memset(preDlyBuf_, 0, sizeof(preDlyBuf_));
        preDlyW_ = 0;
        bwLpf_.reset();
        apIn1_.reset(); apIn2_.reset(); apIn3_.reset(); apIn4_.reset();
        modApA_.reset(); modApB_.reset();
        lfoA_.reset(); lfoB_.reset();
        dA1_.reset(); apA2_.reset(); dA2_.reset();
        dB1_.reset(); apB2_.reset(); dB2_.reset();
        dampA_.reset(); dampB_.reset();
        dcBlkA_.reset(); dcBlkB_.reset();
        tankOutA_ = 0.0f;
        tankOutB_ = 0.0f;
        wetHpf_.reset();

        voiceEnv_   = 0.0f;
        curWetGain_ = 1.0f;

        if (p) {
            smDlyMix_.snap(p->dlyMix);
            smDlyFdbk_.snap(p->dlyFdbk);
            static constexpr double kDivBeats[4] = { 0.50, 0.75, 1.00, 0.25 };
            const int div = clamp(p->dlyDiv, 0, 3);
            smDlySamples_.snap(clamp(static_cast<float>(kDivBeats[div] * 60.0 / 138.0 * sr_), 64.0f, 260000.0f));
            smHallDec_.snap(p->hallDecSec);
            smHallMix_.snap(p->hallMix);
            smPreDlyMs_.snap(p->preDlyMs);
            smDuckPmp_.snap(p->duckPmp);
        } else {
            smDlyMix_.snap(0.25f);
            smDlyFdbk_.snap(0.41f);
            smDlySamples_.snap(clamp(static_cast<float>(0.75 * 60.0 / 138.0 * sr_), 64.0f, 260000.0f));
            smHallDec_.snap(2.84f);
            smHallMix_.snap(0.30f);
            smPreDlyMs_.snap(55.0f);
            smDuckPmp_.snap(0.35f);
        }
    }

    void reset(const DspParams& p) { reset(&p); }

    void renormalizeLfos() {
        lfoA_.renormalize();
        lfoB_.renormalize();
    }

    void processSubBlock(float* wetOutL, float* wetOutR,
                         const float* inL, const float* inR,
                         const float* voxL, const float* voxR,
                         const float* gateGainBuf, int n,
                         const DspParams& p, double tempo, double ppqStart,
                         double ppqPerSample, float& peakDuckGrDb) {
        if (n <= 0) return;

        static constexpr double kDivBeats[4] = { 0.50, 0.75, 1.00, 0.25 };
        const int div = clamp(p.dlyDiv, 0, 3);
        const float dTarget = clamp(static_cast<float>(kDivBeats[div] * 60.0 / tempo * sr_), 64.0f, 260000.0f);

        smDlyMix_.setTarget(clamp(p.dlyMix, 0.0f, 1.0f));
        smDlyFdbk_.setTarget(clamp(p.dlyFdbk, 0.0f, 0.85f));
        smDlySamples_.setTarget(dTarget);
        smHallDec_.setTarget(clamp(p.hallDecSec, 0.8f, 8.0f));
        smHallMix_.setTarget(clamp(p.hallMix, 0.0f, 1.0f));
        smPreDlyMs_.setTarget(clamp(p.preDlyMs, 0.0f, 100.0f));
        smDuckPmp_.setTarget(clamp(p.duckPmp, 0.0f, 1.0f));

        const float prevDlyMix  = smDlyMix_.value;
        const float prevHallMix = smHallMix_.value;
        const float prevFdbk    = smDlyFdbk_.value;

        const float curDlyMix  = smDlyMix_.advance(n);
        const float curFdbk    = smDlyFdbk_.advance(n);
        const float curT60     = smHallDec_.advance(n);
        const float curHallMix = smHallMix_.advance(n);
        const float curPreMs   = smPreDlyMs_.advance(n);
        const float curDuckPmp = smDuckPmp_.advance(n);

        // Corrected Dattorro T60 decay law: decay applied twice per half-loop (0.3627 s)
        // decay = 10^(-1.5 * 0.3627 / T60) = 2^(-1.80729498 / T60)
        const float decay      = clamp(fastExp2(-1.80729498f / curT60), 0.20f, 0.945f);
        const float preDlySamp = clamp(curPreMs * 0.001f * static_cast<float>(sr_), 0.0f, 16000.0f);

        const float invN = 1.0f / static_cast<float>(n);
        const float dDlyMix  = (curDlyMix - prevDlyMix) * invN;
        const float dHallMix = (curHallMix - prevHallMix) * invN;
        const float dFdbk    = (curFdbk - prevFdbk) * invN;
        float dlyMix  = prevDlyMix;
        float hallMix = prevHallMix;
        float fdbk    = prevFdbk;

        // Dual Wet Ducker sub-block evaluation
        float voiceDuckMaxDb = 0.0f;
        float pumpDepthDb    = 0.0f;
        if (curDuckPmp <= 0.50f) {
            voiceDuckMaxDb = 16.0f * (curDuckPmp * 2.0f);
        } else {
            voiceDuckMaxDb = 16.0f;
            pumpDepthDb    = 18.0f * ((curDuckPmp - 0.50f) * 2.0f);
        }

        const float eDb       = fastGainToDb(std::fmax(voiceEnv_, 1.0e-5f));
        const float u         = clamp((eDb + 34.0f) / 22.0f, 0.0f, 1.0f);
        const float voiceGrDb = u * voiceDuckMaxDb;

        float pumpGrDb = 0.0f;
        if (pumpDepthDb > 0.01f) {
            const double midPpq = ppqStart + 0.5 * static_cast<double>(n) * ppqPerSample;
            const float beta    = static_cast<float>(midPpq - std::floor(midPpq));
            const float gMin    = fastDbToGain(-pumpDepthDb);
            float gPump = 1.0f;
            if (beta < 0.985f) {
                const float r = 1.0f - beta / 0.985f;
                gPump = 1.0f - (1.0f - gMin) * (r * r * std::sqrt(r));
            } else {
                const float f = (beta - 0.985f) / 0.015f;
                gPump = 1.0f - (1.0f - gMin) * f;
            }
            pumpGrDb = -fastGainToDb(std::fmax(gPump, 1.0e-4f));
        }

        const float totalWetGrDb = std::fmin(24.0f, voiceGrDb + pumpGrDb);
        peakDuckGrDb = std::fmax(peakDuckGrDb, totalWetGrDb);
        const float targetWetGain = fastDbToGain(-totalWetGrDb);
        const float dWetGain      = (targetWetGain - curWetGain_) * invN;
        float wetGain = curWetGain_;

        const int rte = clamp(p.gateRte, 0, 1);

        for (int i = 0; i < n; ++i) {
            dlyMix  += dDlyMix;
            hallMix += dHallMix;
            fdbk    += dFdbk;
            wetGain += dWetGain;

            const float xl = inL[i];
            const float xr = inR[i];

            // Dry-voice envelope follower (post-compressor tap)
            const float vPeak = std::fmax(std::fabs(voxL[i]), std::fabs(voxR[i]));
            const float vAlpha = (vPeak > voiceEnv_) ? voiceAlphaA_ : voiceAlphaR_;
            voiceEnv_ = flushDenormal(vAlpha * voiceEnv_ + (1.0f - vAlpha) * vPeak);

            // 1. Tempo-Synced Filtered Ping-Pong Delay (fed from x_L ONLY — zero comb)
            const float dSamp = smDlySamples_.next();
            const float tL = lerpRing(dlyL_, kDlyMask, dlyW_, dSamp);
            const float tR = lerpRing(dlyR_, kDlyMask, dlyW_, dSamp);
            const float fL = flushDenormal(fbLpfL_.process(tL - fbHpfL_.process(tL)));
            const float fR = flushDenormal(fbLpfR_.process(tR - fbHpfR_.process(tR)));
            dlyL_[dlyW_] = flushDenormal(xl + fdbk * fR);
            dlyR_[dlyW_] = flushDenormal(fdbk * fL);
            dlyW_ = (dlyW_ + 1) & kDlyMask;

            // 2. Dattorro 1997 Hall
            const float monoIn = bwLpf_.process(0.5f * (xl + xr));
            preDlyBuf_[preDlyW_] = flushDenormal(monoIn);
            const float pdOut = lerpRing(preDlyBuf_, kPreDlyMask, preDlyW_, preDlySamp);
            preDlyW_ = (preDlyW_ + 1) & kPreDlyMask;

            float dif = apIn1_.process(pdOut, 0.750f);
            dif = apIn2_.process(dif, 0.750f);
            dif = apIn3_.process(dif, 0.625f);
            dif = apIn4_.process(dif, 0.625f);

            const float lfoValA = lfoA_.next();
            const float lfoValB = lfoB_.next();

            // Tank A
            float a = modApA_.process(dif + decay * tankOutB_, -0.70f, lfoValA);
            dA1_.write(a);
            a = dampA_.process(dA1_.read());
            a = a - dcBlkA_.process(a); // 20 Hz Tank DC Blocker
            a = flushDenormal(a * decay);
            a = apA2_.process(a, 0.50f);
            dA2_.write(a);
            const float nextTankOutA = dA2_.read();

            // Tank B
            float b = modApB_.process(dif + decay * tankOutA_, -0.70f, lfoValB);
            dB1_.write(b);
            b = dampB_.process(dB1_.read());
            b = b - dcBlkB_.process(b); // 20 Hz Tank DC Blocker
            b = flushDenormal(b * decay);
            b = apB2_.process(b, 0.50f);
            dB2_.write(b);
            tankOutB_ = dB2_.read();
            tankOutA_ = nextTankOutA;

            // Stereo Multi-Tap Output Matrix
            float hL = 0.6f * (
                dB1_.tap(tL_[0]) + dB1_.tap(tL_[1]) - apB2_.tap(tL_[2]) + dB2_.tap(tL_[3])
                - dA1_.tap(tL_[4]) - apA2_.tap(tL_[5]) - dA2_.tap(tL_[6])
            );
            float hR = 0.6f * (
                dA1_.tap(tR_[0]) + dA1_.tap(tR_[1]) - apA2_.tap(tR_[2]) + dA2_.tap(tR_[3])
                - dB1_.tap(tR_[4]) - apB2_.tap(tR_[5]) - dB2_.tap(tR_[6])
            );
            wetHpf_.process(hL, hR);

            float wL = dlyMix * tL + hallMix * hL;
            float wR = dlyMix * tR + hallMix * hR;

            if (rte == 1) {
                const float gg = gateGainBuf[i];
                wL *= gg;
                wR *= gg;
            }

            wetOutL[i] = wL * wetGain;
            wetOutR[i] = wR * wetGain;
        }

        curWetGain_ = targetWetGain;
    }

private:
    double sr_ = 44100.0;

    ParamSmoother smDlyMix_, smDlyFdbk_, smDlySamples_;
    ParamSmoother smHallDec_, smHallMix_, smPreDlyMs_, smDuckPmp_;

    float dlyL_[kDlySize] = {};
    float dlyR_[kDlySize] = {};
    int   dlyW_ = 0;
    OnePoleLP fbHpfL_, fbHpfR_, fbLpfL_, fbLpfR_;

    float preDlyBuf_[kPreDlySize] = {};
    int   preDlyW_ = 0;
    OnePoleLP bwLpf_;
    FixedAP<1024> apIn1_, apIn2_;
    FixedAP<2048> apIn3_, apIn4_;

    ModAP<4096>      modApA_, modApB_;
    SymplecticLfo    lfoA_, lfoB_;
    DelayLine<16384> dA1_, dA2_, dB1_, dB2_;
    FixedAP<8192>    apA2_;
    FixedAP<16384>   apB2_;
    OnePoleLP        dampA_, dampB_, dcBlkA_, dcBlkB_;
    float            tankOutA_ = 0.0f, tankOutB_ = 0.0f;
    int              tL_[7] = {}, tR_[7] = {};
    StereoRbjBiquad  wetHpf_;

    float voiceAlphaA_ = 0.0f, voiceAlphaR_ = 0.0f;
    float voiceEnv_    = 0.0f;
    float curWetGain_  = 1.0f;
};

// ============================================================================
// EuroVoxEngine: Master 5-Stage Processor (4.1 MB — heap-allocate via unique_ptr)
// ============================================================================
class EuroVoxEngine {
public:
    void prepare(double sampleRate, int /*maxBlockSize*/) {
        sr_ = (sampleRate > 1000.0) ? sampleRate : 44100.0;
        pre_.prepare(sr_);
        pitchGrit_.prepare(sr_);
        gateStut_.prepare(sr_);
        space_.prepare(sr_);
        smOutTrimDb_.setTimeMs(15.0f, sr_);
        reset();
    }

    void reset(const DspParams* p = nullptr) {
        pre_.reset(p);
        pitchGrit_.reset(p);
        gateStut_.reset(p);
        space_.reset(p);
        freeRunPpq_ = 0.0;
        smOutTrimDb_.snap(p ? p->outTrimDb : 0.0f);
        curOutGain_ = fastDbToGain(smOutTrimDb_.value);
    }

    void reset(const DspParams& p) { reset(&p); }

    void processBlock(const float* inL, const float* inR,
                      float* outL, float* outR,
                      int numFrames, const DspParams& p,
                      const mpc::Transport& transport,
                      DspTelemetry& telemetry) {
        if (numFrames <= 0 || !outL || !outR) return;

        // Host tempo & PPQ sync (continuous free-running PPQ fallback when stopped)
        const double tempo = (transport.tempoValid && transport.bpm >= 40.0 && transport.bpm <= 300.0)
            ? transport.bpm : 138.0;
        const double ppqPerSample = tempo / (60.0 * sr_);
        double subPpq = 0.0;
        if (transport.ppqValid && transport.playing) {
            subPpq      = transport.ppqPos;
            freeRunPpq_ = subPpq + static_cast<double>(numFrames) * ppqPerSample;
        } else {
            subPpq      = freeRunPpq_;
            freeRunPpq_ += static_cast<double>(numFrames) * ppqPerSample;
        }

        // Gentle block-rate LFO radius renormalization
        space_.renormalizeLfos();

        float peakCompGrDb = 0.0f;
        float peakDuckGrDb = 0.0f;
        int   lastGateStep = 0;
        bool  lastStutAct  = false;

        smOutTrimDb_.setTarget(clamp(p.outTrimDb, -18.0f, 12.0f));

        int pos = 0;
        while (pos < numFrames) {
            const int n = std::min(kCtrlSubBlock, numFrames - pos);

            float bufL[kCtrlSubBlock];
            float bufR[kCtrlSubBlock];
            float voxL[kCtrlSubBlock];
            float voxR[kCtrlSubBlock];
            float wetL[kCtrlSubBlock];
            float wetR[kCtrlSubBlock];
            float gateGainBuf[kCtrlSubBlock];

            // Copy inputs into local sub-block buffers FIRST (in-place & mono-alias safe)
            for (int i = 0; i < n; ++i) {
                bufL[i] = inL ? inL[pos + i] : 0.0f;
                bufR[i] = inR ? inR[pos + i] : 0.0f;
            }

            // Stage 1: PreStage (HPF -> MC Radio -> De-Esser -> Air Exciter -> VCA Slam)
            pre_.processSubBlock(bufL, bufR, voxL, voxR, n, p, peakCompGrDb);

            // Stage 2: PitchGritStage (H3000 MicroPitch -> Akai S1000 12-Bit Grit)
            pitchGrit_.processSubBlock(bufL, bufR, n, p);

            // Stage 3: GateStutterStage (Option A Beat-Repeat Stutter -> 16-Step PPQ Trance Gate)
            gateStut_.processSubBlock(bufL, bufR, gateGainBuf, n, p, tempo, subPpq,
                                      ppqPerSample, transport.playing, lastGateStep, lastStutAct);

            // Stage 4: DuckedSpaceStage (Ping-Pong Delay + Dattorro Hall + Dual Wet Ducker)
            space_.processSubBlock(wetL, wetR, bufL, bufR, voxL, voxR, gateGainBuf,
                                   n, p, tempo, subPpq, ppqPerSample, peakDuckGrDb);

            // Stage 5: Dry+Wet Sum -> Master Out Trim (Param 0) -> -0.3 dBFS Soft Safety Ceiling
            const float targetOutDb   = smOutTrimDb_.advance(n);
            const float targetOutGain = fastDbToGain(targetOutDb);
            const float dOutGain      = (targetOutGain - curOutGain_) / static_cast<float>(n);
            float outGain = curOutGain_;

            for (int i = 0; i < n; ++i) {
                outGain += dOutGain;
                const float sL = (bufL[i] + wetL[i]) * outGain;
                const float sR = (bufR[i] + wetR[i]) * outGain;
                outL[pos + i] = sanitizeAudio(softCeiling(sL));
                outR[pos + i] = sanitizeAudio(softCeiling(sR));
            }
            curOutGain_ = targetOutGain;

            subPpq += static_cast<double>(n) * ppqPerSample;
            pos += n;
        }

        telemetry.compGrDb   = clamp(peakCompGrDb, 0.0f, 24.0f);
        telemetry.duckGrDb   = clamp(peakDuckGrDb, 0.0f, 24.0f);
        telemetry.gateStep   = lastGateStep;
        telemetry.stutActive = lastStutAct;
    }

    PreStage&         preStage()         { return pre_; }
    PitchGritStage&   pitchGritStage()   { return pitchGrit_; }
    GateStutterStage& gateStutterStage() { return gateStut_; }
    DuckedSpaceStage& duckedSpaceStage() { return space_; }

private:
    double sr_         = 44100.0;
    double freeRunPpq_ = 0.0;

    PreStage         pre_;
    PitchGritStage   pitchGrit_;
    GateStutterStage gateStut_;
    DuckedSpaceStage space_;

    ParamSmoother smOutTrimDb_;
    float         curOutGain_ = 1.0f;
};

} // namespace eurovox
