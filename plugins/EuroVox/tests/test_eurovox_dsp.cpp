// test_eurovox_dsp.cpp — Standalone Headless Verification & Benchmark Suite
// Implements all 11 mandatory SPEC-EVX-001 tests (T1..T11) + G4 32-Preset Gain-Staging Audit.

#define EUROVOX_NO_ENTRY
#include "EuroVox.cpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
#include <vector>

namespace {

using namespace eurovox;

static int gFails = 0;

#define CHECK(cond, fmt, ...) \
    do { \
        if (!(cond)) { \
            std::printf("FAIL  " fmt "\n", ##__VA_ARGS__); \
            ++gFails; \
        } \
    } while (0)

double toDb(double lin) {
    return (lin > 1.0e-12) ? (20.0 * std::log10(lin)) : -240.0;
}

double calcRms(const float* buf, int start, int end) {
    double sum = 0.0;
    const int n = std::max(1, end - start);
    for (int i = start; i < end; ++i) {
        sum += static_cast<double>(buf[i]) * static_cast<double>(buf[i]);
    }
    return std::sqrt(sum / static_cast<double>(n));
}

void runPluginBlock(EuroVox& plug, const float* inL, const float* inR,
                    float* outL, float* outR, int n, double sr,
                    double bpm = 138.0, double ppq = 0.0, bool playing = true) {
    const float* ins[2] = { inL, inR };
    float* outs[2]      = { outL, outR };
    mpc::ProcessContext ctx;
    ctx.inputs             = ins;
    ctx.outputs            = outs;
    ctx.numInputs          = 2;
    ctx.numOutputs         = 2;
    ctx.numFrames          = n;
    ctx.sampleRate         = sr;
    ctx.transport.valid    = true;
    ctx.transport.playing  = playing;
    ctx.transport.tempoValid = true;
    ctx.transport.ppqValid = true;
    ctx.transport.bpm      = bpm;
    ctx.transport.ppqPos   = ppq;
    plug.process(ctx);
}

// ============================================================================
// T1: Zero NaN / Inf / Denormal Fuzz & DC Check (All 32 Presets)
// ============================================================================
bool testT1() {
    std::printf("=== T1: Zero NaN / Inf / Subnormal & DC Check (32 Presets x 3 SRs) ===\n");
    const int prevFails = gFails;
    auto plug = std::make_unique<EuroVox>();
    const double srs[3] = { 44100.0, 48000.0, 96000.0 };
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> dist(-0.25f, 0.25f);

    const int blk = 256;
    std::vector<float> inL(blk), inR(blk), outL(blk), outR(blk);

    for (double sr : srs) {
        const double bpm = (sr > 90000.0) ? 40.0 : 138.0; // cover 40 BPM @ 96 kHz bounds
        const int totalSamples = static_cast<int>(sr * 2.0); // 0.5s x 4 stimuli per preset (fast & exhaustive)
        const int q1 = totalSamples / 4;
        const int q2 = totalSamples / 2;
        const int q3 = (totalSamples * 3) / 4;

        for (int p = 0; p < kNumFactoryPresets; ++p) {
            plug->prepare(sr, blk);
            plug->setProgram(p);
            plug->reset();

            int nans = 0, infs = 0, subn = 0;
            float peak = 0.0f;
            double dcSum = 0.0;
            int dcCount = 0;
            double ppq = 0.0;
            const double ppqPerSamp = bpm / (60.0 * sr);

            for (int pos = 0; pos < totalSamples; pos += blk) {
                const int n = std::min(blk, totalSamples - pos);
                for (int i = 0; i < n; ++i) {
                    const int sIdx = pos + i;
                    float x = 0.0f;
                    if (sIdx < q1) {
                        x = (sIdx == 100) ? 0.8f : 0.0f; // impulse + tail
                    } else if (sIdx < q2) {
                        x = dist(rng); // white noise
                    } else if (sIdx < q3) {
                        x = 1.0e-6f * std::sin(kTwoPi * 440.0f * static_cast<float>(sIdx) / static_cast<float>(sr)); // -120 dBFS
                    } else {
                        x = 1.995f * std::sin(kTwoPi * 1000.0f * static_cast<float>(sIdx) / static_cast<float>(sr)); // +6 dBFS hot sine
                    }
                    inL[i] = x;
                    inR[i] = x;
                }

                runPluginBlock(*plug, inL.data(), inR.data(), outL.data(), outR.data(), n, sr, bpm, ppq, true);
                ppq += static_cast<double>(n) * ppqPerSamp;

                for (int i = 0; i < n; ++i) {
                    for (float y : { outL[i], outR[i] }) {
                        if (std::isnan(y)) ++nans;
                        else if (std::isinf(y)) ++infs;
                        else {
                            if (std::fpclassify(y) == FP_SUBNORMAL) ++subn;
                            const float ay = std::fabs(y);
                            if (ay > peak) peak = ay;
                        }
                    }
                    if (pos >= q1 && pos < q2) {
                        dcSum += 0.5 * (outL[i] + outR[i]);
                        ++dcCount;
                    }
                }
            }

            CHECK(nans == 0 && infs == 0 && subn == 0,
                  "T1 sr=%.0f preset %d: nan=%d inf=%d subn=%d", sr, p, nans, infs, subn);
            CHECK(peak <= 0.97f, "T1 sr=%.0f preset %d peak %.4f > 0.97", sr, p, peak);
            if (p == 6 || p == 27) {
                const double dcMean = std::fabs(dcSum / std::max(1, dcCount));
                CHECK(dcMean < 0.005, "T1 sr=%.0f MC Radio preset %d DC mean %.5f >= 0.005", sr, p, dcMean);
            }
        }
    }

    if (gFails == prevFails) std::printf("PASS  T1\n");
    return gFails == prevFails;
}

// ============================================================================
// T2: De-Esser Band Selectivity & Vowel Immunity
// ============================================================================
bool testT2() {
    std::printf("=== T2: De-Esser Band Selectivity & Vowel Immunity ===\n");
    const int prevFails = gFails;
    constexpr double sr = 48000.0;
    constexpr int n = 24000; // 0.5 s
    const float amp = 0.70795f; // -3 dBFS

    auto measureGainDb = [&](float freqHz, float deEssVal) -> double {
        auto pre = std::make_unique<PreStage>();
        pre->prepare(sr);
        DspParams p;
        p.hpfHz   = 80.0f;
        p.mcRadio = 0.0f;
        p.deEss   = deEssVal;
        p.airExc  = 0.0f;
        p.slam    = 0.0f;
        pre->reset(&p);

        std::vector<float> bufL(n), bufR(n), voxL(8), voxR(8);
        for (int i = 0; i < n; ++i) {
            const float s = amp * std::sin(kTwoPi * freqHz * static_cast<float>(i) / static_cast<float>(sr));
            bufL[i] = s;
            bufR[i] = s;
        }
        float peakGr = 0.0f;
        for (int pos = 0; pos < n; pos += 8) {
            const int cnt = std::min(8, n - pos);
            pre->processSubBlock(&bufL[pos], &bufR[pos], voxL.data(), voxR.data(), cnt, p, peakGr);
        }
        const double outRms = calcRms(bufL.data(), n / 2, n);
        const double inRms  = amp / std::sqrt(2.0);
        return toDb(outRms / inRms);
    };

    const double drop7500 = measureGainDb(7500.0f, 0.0f) - measureGainDb(7500.0f, 1.0f);
    const double diff400  = std::fabs(measureGainDb(400.0f, 0.0f) - measureGainDb(400.0f, 1.0f));
    std::printf("  7500 Hz drop = %.2f dB | 400 Hz delta = %.4f dB\n", drop7500, diff400);
    CHECK(drop7500 >= 6.0, "T2: 7500 Hz attenuation %.2f dB < 6.0 dB", drop7500);
    CHECK(diff400 < 0.5, "T2: 400 Hz vowel change %.4f dB >= 0.5 dB", diff400);

    if (gFails == prevFails) std::printf("PASS  T2\n");
    return gFails == prevFails;
}

// ============================================================================
// T3: MicroPitch Decorrelation & Zero-Comb Ping-Pong
// ============================================================================
bool testT3() {
    std::printf("=== T3: MicroPitch Decorrelation & Zero-Comb Ping-Pong ===\n");
    const int prevFails = gFails;
    constexpr double sr = 48000.0;
    constexpr int n = 48000;

    auto pg = std::make_unique<PitchGritStage>();
    pg->prepare(sr);
    DspParams p;
    p.microPitch = 10.0f;
    p.width      = 1.0f;
    p.bitGrit    = 0.0f;
    pg->reset(&p);

    std::vector<float> bufL(n), bufR(n);
    for (int i = 0; i < n; ++i) {
        const float s = 0.5f * std::sin(kTwoPi * 440.0f * static_cast<float>(i) / static_cast<float>(sr));
        bufL[i] = s;
        bufR[i] = s;
    }
    for (int pos = 0; pos < n; pos += 8) {
        pg->processSubBlock(&bufL[pos], &bufR[pos], std::min(8, n - pos), p);
    }

    double diffSq = 0.0;
    float maxStep = 0.0f;
    const int start = n / 4;
    for (int i = start + 1; i < n; ++i) {
        const double d = static_cast<double>(bufL[i] - bufR[i]);
        diffSq += d * d;
        maxStep = std::fmax(maxStep, std::fabs(bufL[i] - bufL[i - 1]));
        maxStep = std::fmax(maxStep, std::fabs(bufR[i] - bufR[i - 1]));
    }
    const double diffRmsDb = toDb(std::sqrt(diffSq / static_cast<double>(n - start)));
    std::printf("  (L-R) RMS = %.2f dBFS | max |x[n]-x[n-1]| = %.4f\n", diffRmsDb, maxStep);
    CHECK(diffRmsDb > -12.0, "T3: (L-R) RMS %.2f <= -12 dBFS", diffRmsDb);
    CHECK(maxStep < 0.25f, "T3: click spike %.4f >= 0.25", maxStep);

    // Zero-comb Ping-Pong test: 500 Hz vs 550 Hz (which would sit at the 100 Hz Haas null if summed L+R)
    auto measurePingPongEcho = [&](float freqHz) -> double {
        auto pitch = std::make_unique<PitchGritStage>();
        auto space = std::make_unique<DuckedSpaceStage>();
        pitch->prepare(sr);
        space->prepare(sr);
        DspParams dp;
        dp.microPitch = 10.0f;
        dp.width      = 1.0f;
        dp.bitGrit    = 0.0f;
        dp.dlyMix     = 1.0f;
        dp.dlyDiv     = 3; // 1/16 @ 120 BPM = 125 ms
        dp.dlyFdbk    = 0.0f;
        dp.hallMix    = 0.0f;
        dp.duckPmp    = 0.0f;
        pitch->reset(&dp);
        space->reset(&dp);

        const int total = 24000;
        const int burst = 4800; // 100 ms burst
        std::vector<float> sigL(total, 0.0f), sigR(total, 0.0f);
        std::vector<float> wetL(total, 0.0f), wetR(total, 0.0f);
        std::vector<float> voxZ(8, 0.0f), gateOne(8, 1.0f);
        for (int i = 0; i < burst; ++i) {
            const float s = 0.5f * std::sin(kTwoPi * freqHz * static_cast<float>(i) / static_cast<float>(sr));
            sigL[i] = s;
            sigR[i] = s;
        }
        float dummyDuck = 0.0f;
        const double ppqPerSamp = 120.0 / (60.0 * sr);
        for (int pos = 0; pos < total; pos += 8) {
            const int cnt = std::min(8, total - pos);
            pitch->processSubBlock(&sigL[pos], &sigR[pos], cnt, dp);
            space->processSubBlock(&wetL[pos], &wetR[pos], &sigL[pos], &sigR[pos],
                                   voxZ.data(), voxZ.data(), gateOne.data(), cnt,
                                   dp, 120.0, pos * ppqPerSamp, ppqPerSamp, dummyDuck);
        }
        // Measure echo window [140 ms .. 210 ms]
        return calcRms(wetL.data(), static_cast<int>(0.14 * sr), static_cast<int>(0.21 * sr));
    };

    const double e500 = toDb(measurePingPongEcho(500.0f));
    const double e550 = toDb(measurePingPongEcho(550.0f));
    const double combDelta = std::fabs(e500 - e550);
    std::printf("  Ping-pong echo 500 Hz=%.2f dB vs 550 Hz=%.2f dB (delta=%.2f dB)\n", e500, e550, combDelta);
    CHECK(combDelta < 1.5, "T3: ping-pong comb delta %.2f dB too large", combDelta);

    if (gFails == prevFails) std::printf("PASS  T3\n");
    return gFails == prevFails;
}

// ============================================================================
// T4: Trance Gate PPQ Lock
// ============================================================================
bool testT4() {
    std::printf("=== T4: Trance Gate PPQ Lock ===\n");
    const int prevFails = gFails;
    constexpr double sr  = 48000.0;
    constexpr double bpm = 140.0;
    const double stepSec = 60.0 / (bpm * 4.0); // 1/16 note = ~0.10714 s
    const int total      = static_cast<int>(sr * (4.0 * stepSec));

    auto gs = std::make_unique<GateStutterStage>();
    gs->prepare(sr);
    DspParams p;
    p.gatePat    = 0; // P01 (0x3333: step 0=closed, step 1=closed, step 2=open, step 3=open)
    p.gateDpt    = 1.0f;
    p.gateSlewMs = 2.0f;
    p.stutter    = 0;
    p.gateRte    = 0;
    gs->reset(&p);

    std::vector<float> bufL(total), bufR(total), gg(8);
    for (int i = 0; i < total; ++i) {
        const float s = 0.5f * std::sin(kTwoPi * 440.0f * static_cast<float>(i) / static_cast<float>(sr));
        bufL[i] = s;
        bufR[i] = s;
    }

    const double ppqPerSamp = bpm / (60.0 * sr);
    int outStep = 0;
    bool outStut = false;
    for (int pos = 0; pos < total; pos += 8) {
        const int cnt = std::min(8, total - pos);
        gs->processSubBlock(&bufL[pos], &bufR[pos], gg.data(), cnt, p, bpm,
                            pos * ppqPerSamp, ppqPerSamp, true, outStep, outStut);
    }

    // Measure inner half of closed step 0 vs open step 2 (skipping 2 ms slew edge)
    const int s0a = static_cast<int>(0.020 * sr);
    const int s0b = static_cast<int>((stepSec - 0.010) * sr);
    const int s2a = static_cast<int>((2.0 * stepSec + 0.020) * sr);
    const int s2b = static_cast<int>((3.0 * stepSec - 0.010) * sr);
    const double rms0Db = toDb(calcRms(bufL.data(), s0a, s0b));
    const double rms2Db = toDb(calcRms(bufL.data(), s2a, s2b));
    std::printf("  Closed step 0 = %.2f dBFS | Open step 2 = %.2f dBFS (diff = %.2f dB)\n",
                rms0Db, rms2Db, rms2Db - rms0Db);
    CHECK((rms2Db - rms0Db) >= 25.0, "T4: gate attenuation %.2f dB < 25 dB", rms2Db - rms0Db);

    if (gFails == prevFails) std::printf("PASS  T4\n");
    return gFails == prevFails;
}

// ============================================================================
// T5: Dual Wet Ducking & Dattorro T60 Accuracy
// ============================================================================
bool testT5() {
    std::printf("=== T5: Dual Wet Ducking & Dattorro T60 Accuracy ===\n");
    const int prevFails = gFails;
    constexpr double sr = 48000.0;

    // (a) Isolated DuckedSpaceStage unit check
    {
        auto space = std::make_unique<DuckedSpaceStage>();
        space->prepare(sr);
        DspParams p;
        p.dlyMix     = 0.0f;
        p.hallDecSec = 8.0f;
        p.hallMix    = 0.80f;
        p.preDlyMs   = 20.0f;
        p.duckPmp    = 0.50f;
        p.gateRte    = 0;
        space->reset(&p);

        const int total = static_cast<int>(2.5 * sr);
        const int burst = static_cast<int>(1.0 * sr);
        std::vector<float> wetL(total), wetR(total), inL(total, 0.0f), inR(total, 0.0f), gateOne(8, 1.0f);
        for (int i = 0; i < burst; ++i) {
            const float s = 0.5f * std::sin(kTwoPi * 1000.0f * static_cast<float>(i) / static_cast<float>(sr));
            inL[i] = inR[i] = s;
        }
        float peakDuck = 0.0f;
        const double ppqPerSamp = 138.0 / (60.0 * sr);
        for (int pos = 0; pos < total; pos += 8) {
            const int cnt = std::min(8, total - pos);
            space->processSubBlock(&wetL[pos], &wetR[pos], &inL[pos], &inR[pos],
                                   &inL[pos], &inR[pos], gateOne.data(), cnt,
                                   p, 138.0, pos * ppqPerSamp, ppqPerSamp, peakDuck);
        }
        const double duckedDb = toDb(calcRms(wetL.data(), static_cast<int>(0.3 * sr), static_cast<int>(0.8 * sr)));
        const double bloomDb  = toDb(calcRms(wetL.data(), static_cast<int>(1.1 * sr), static_cast<int>(1.5 * sr)));
        std::printf("  (a) Isolated wet: ducked [0.3..0.8s]=%.2f dBFS, bloom [1.1..1.5s]=%.2f dBFS (+%.2f dB)\n",
                    duckedDb, bloomDb, bloomDb - duckedDb);
        CHECK((bloomDb - duckedDb) >= 6.0, "T5(a): wet bloom rise %.2f dB < 6.0 dB", bloomDb - duckedDb);
    }

    // (b) Integrated Engine check on Preset 2 (99 Trance Float)
    {
        auto plug = std::make_unique<EuroVox>();
        plug->prepare(sr, 128);
        plug->setProgram(2); // 99 Trance Float
        plug->setNormalised(kHallDec, 1.0f);
        plug->setNormalised(kHallMix, 0.80f);
        plug->setNormalised(kDuckPmp, 0.50f);
        plug->reset();

        const int total = static_cast<int>(1.6 * sr);
        const int burst = static_cast<int>(1.0 * sr);
        std::vector<float> inL(128), inR(128), outL(total), outR(total);
        double maxDuckMid = 0.0;
        double duckAt145  = 99.0;
        const double ppqPerSamp = 138.0 / (60.0 * sr);

        for (int pos = 0; pos < total; pos += 128) {
            const int n = std::min(128, total - pos);
            for (int i = 0; i < n; ++i) {
                const int sIdx = pos + i;
                const float s = (sIdx < burst)
                    ? 0.45f * std::sin(kTwoPi * 1000.0f * static_cast<float>(sIdx) / static_cast<float>(sr))
                    : 0.0f;
                inL[i] = inR[i] = s;
            }
            runPluginBlock(*plug, inL.data(), inR.data(), &outL[pos], &outR[pos], n, sr, 138.0, pos * ppqPerSamp, true);
            const double t = static_cast<double>(pos + n) / sr;
            const double gr = plug->get(kMeterDuckGr);
            if (t >= 0.3 && t <= 0.8) maxDuckMid = std::max(maxDuckMid, gr);
            if (t >= 1.44 && t <= 1.47) duckAt145 = gr;
        }
        const double rms102 = toDb(calcRms(outL.data(), static_cast<int>(1.01 * sr), static_cast<int>(1.03 * sr)));
        const double rms125 = toDb(calcRms(outL.data(), static_cast<int>(1.22 * sr), static_cast<int>(1.28 * sr)));
        std::printf("  (b) Integrated: maxDuck[0.3..0.8]=%.2f dB, duck@1.45s=%.2f dB, rms@1.02=%.2f vs rms@1.25=%.2f\n",
                    maxDuckMid, duckAt145, rms102, rms125);
        CHECK(maxDuckMid >= 10.0, "T5(b): maxDuckMid %.2f < 10.0 dB", maxDuckMid);
        CHECK(duckAt145 <= 2.0, "T5(b): duckAt145 %.2f > 2.0 dB", duckAt145);
        CHECK(rms125 > rms102, "T5(b): wet bloom at 1.25s (%.2f) did not exceed 1.02s (%.2f)", rms125, rms102);
    }

    // (c) Dattorro T60 accuracy at HallDec = 4.0 s
    {
        auto space = std::make_unique<DuckedSpaceStage>();
        space->prepare(sr);
        DspParams p;
        p.dlyMix     = 0.0f;
        p.hallDecSec = 4.0f;
        p.hallMix    = 1.0f;
        p.preDlyMs   = 0.0f;
        p.duckPmp    = 0.0f;
        p.gateRte    = 0;
        space->reset(&p);

        const int total = static_cast<int>(6.0 * sr);
        std::vector<float> wetL(total), wetR(total), inL(total, 0.0f), inR(total, 0.0f), gateOne(8, 1.0f);
        // Unit impulse at sample 0
        inL[0] = 1.0f;
        inR[0] = 1.0f;
        float dummy = 0.0f;
        const double ppqPerSamp = 138.0 / (60.0 * sr);
        for (int pos = 0; pos < total; pos += 8) {
            const int cnt = std::min(8, total - pos);
            space->processSubBlock(&wetL[pos], &wetR[pos], &inL[pos], &inR[pos],
                                   &inL[pos], &inR[pos], gateOne.data(), cnt,
                                   p, 138.0, pos * ppqPerSamp, ppqPerSamp, dummy);
        }

        // Compute sliding 100 ms RMS envelope (4800 samples) to measure T60 cleanly
        const int win = static_cast<int>(0.10 * sr);
        double peakEnvDb = -200.0;
        double t60Sec = 0.0;
        std::vector<double> envDb(total / win, -200.0);
        for (size_t b = 0; b < envDb.size(); ++b) {
            const double r = calcRms(wetL.data(), static_cast<int>(b * win), static_cast<int>((b + 1) * win));
            envDb[b] = toDb(r);
            if (b >= 1 && b < 5) peakEnvDb = std::max(peakEnvDb, envDb[b]);
        }
        // Linear regression on decay slope from -10 dB to -45 dB below peak for exact T60 extrapolation
        double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0;
        int cntPts = 0;
        for (size_t b = 2; b < envDb.size(); ++b) {
            const double rel = envDb[b] - peakEnvDb;
            if (rel <= -10.0 && rel >= -45.0) {
                const double t = (static_cast<double>(b) + 0.5) * 0.10;
                sx += t; sy += rel; sxx += t * t; sxy += t * rel;
                ++cntPts;
            }
        }
        if (cntPts >= 4) {
            const double slope = (cntPts * sxy - sx * sy) / (cntPts * sxx - sx * sx); // dB / sec
            t60Sec = -60.0 / slope;
        }
        std::printf("  (c) Dattorro measured T60 (target 4.00 s) = %.2f s\n", t60Sec);
        CHECK(t60Sec >= 3.0 && t60Sec <= 5.0, "T5(c): T60 %.2f s outside 4.0s +/- 25%%", t60Sec);
    }

    if (gFails == prevFails) std::printf("PASS  T5\n");
    return gFails == prevFails;
}

// ============================================================================
// T6: Stutter Seam Continuity & Option A Auto-Recapture / Silence-Arm
// ============================================================================
bool testT6() {
    std::printf("=== T6: Stutter Seam Continuity & Option A Silence-Arm ===\n");
    const int prevFails = gFails;
    constexpr double sr = 44100.0;

    // (a) Trigger Stutter = 1/16 mid-sine wave across 8+ loop reps and bar recapture
    {
        auto gs = std::make_unique<GateStutterStage>();
        gs->prepare(sr);
        DspParams p;
        p.gateDpt    = 0.0f;
        p.gateSlewMs = 5.0f;
        p.stutter    = 0; // start Off
        p.gateRte    = 0;
        gs->reset(&p);

        const int total = static_cast<int>(2.5 * sr); // > 1 bar at 120 BPM (2.0 s)
        std::vector<float> bufL(total), bufR(total), gg(8);
        for (int i = 0; i < total; ++i) {
            const float s = 0.25f * std::sin(kTwoPi * 440.0f * static_cast<float>(i) / static_cast<float>(sr));
            bufL[i] = bufR[i] = s;
        }

        const double ppqPerSamp = 120.0 / (60.0 * sr);
        int outStep = 0;
        bool outStut = false;
        const int triggerSample = static_cast<int>(0.35 * sr);
        for (int pos = 0; pos < total; pos += 8) {
            if (pos >= triggerSample) p.stutter = 2; // 1/16
            const int cnt = std::min(8, total - pos);
            gs->processSubBlock(&bufL[pos], &bufR[pos], gg.data(), cnt, p, 120.0,
                                pos * ppqPerSamp, ppqPerSamp, true, outStep, outStut);
        }

        float maxJump = 0.0f;
        for (int i = 1; i < total; ++i) {
            maxJump = std::fmax(maxJump, std::fabs(bufL[i] - bufL[i - 1]));
            maxJump = std::fmax(maxJump, std::fabs(bufR[i] - bufR[i - 1]));
        }
        std::printf("  (a) Stutter seam max |y[n]-y[n-1]| = %.4f (limit 0.35)\n", maxJump);
        CHECK(maxJump < 0.35f, "T6(a): seam click jump %.4f >= 0.35", maxJump);
    }

    // (b) Presets 24, 25, 26 in 1.0 s silence -> then -12 dBFS 440 Hz tone
    for (int preset : { 24, 25, 26 }) {
        auto plug = std::make_unique<EuroVox>();
        plug->prepare(sr, 128);
        plug->setProgram(preset);
        plug->reset();

        const int silSamples  = static_cast<int>(1.0 * sr);
        const int toneSamples = static_cast<int>(1.0 * sr);
        std::vector<float> inL(128), inR(128), outL(128), outR(128);
        double ppq = 0.0;
        const double ppqPerSamp = 120.0 / (60.0 * sr);

        for (int pos = 0; pos < silSamples; pos += 128) {
            const int n = std::min(128, silSamples - pos);
            std::fill(inL.begin(), inL.begin() + n, 0.0f);
            std::fill(inR.begin(), inR.begin() + n, 0.0f);
            runPluginBlock(*plug, inL.data(), inR.data(), outL.data(), outR.data(), n, sr, 120.0, ppq, true);
            ppq += n * ppqPerSamp;
        }
        CHECK(plug->get(kMeterStutLed) < 0.5f, "T6(b): preset %d latched during silence!", preset);

        double entrySumSq = 0.0;
        int entryCnt = 0;
        bool latched = false;
        for (int pos = 0; pos < toneSamples; pos += 128) {
            const int n = std::min(128, toneSamples - pos);
            for (int i = 0; i < n; ++i) {
                const float s = 0.251f * std::sin(kTwoPi * 440.0f * static_cast<float>(pos + i) / static_cast<float>(sr));
                inL[i] = inR[i] = s;
            }
            runPluginBlock(*plug, inL.data(), inR.data(), outL.data(), outR.data(), n, sr, 120.0, ppq, true);
            ppq += n * ppqPerSamp;
            if (pos < 4096) {
                for (int i = 0; i < n; ++i) entrySumSq += outL[i] * outL[i];
                entryCnt += n;
            }
            if (plug->get(kMeterStutLed) >= 0.5f) latched = true;
        }
        const double entryDb = toDb(std::sqrt(entrySumSq / std::max(1, entryCnt)));
        std::printf("  (b) Preset %d: entry RMS = %.2f dBFS, latched = %s\n",
                    preset, entryDb, latched ? "YES" : "NO");
        CHECK(entryDb > -24.0, "T6(b): preset %d muted on entry (%.2f dBFS)", preset, entryDb);
        CHECK(latched, "T6(b): preset %d failed to latch on active tone", preset);
    }

    if (gFails == prevFails) std::printf("PASS  T6\n");
    return gFails == prevFails;
}

// ============================================================================
// T7: In-Place / Mono-Alias Safety & MPCP+EVXB Chunk Round-Trip
// ============================================================================
bool testT7() {
    std::printf("=== T7: In-Place / Mono-Alias Safety & Chunk Round-Trip ===\n");
    const int prevFails = gFails;
    constexpr double sr = 48000.0;
    constexpr int n = 256;

    std::vector<float> srcL(n), srcR(n);
    for (int i = 0; i < n; ++i) {
        srcL[i] = 0.3f * std::sin(kTwoPi * 330.0f * static_cast<float>(i) / static_cast<float>(sr));
        srcR[i] = 0.25f * std::cos(kTwoPi * 510.0f * static_cast<float>(i) / static_cast<float>(sr));
    }

    auto runCase = [&](bool inPlace, bool monoAlias) -> std::pair<std::vector<float>, std::vector<float>> {
        auto plug = std::make_unique<EuroVox>();
        plug->prepare(sr, n);
        plug->setProgram(3);
        plug->reset();
        std::vector<float> bufL = srcL;
        std::vector<float> bufR = monoAlias ? srcL : srcR;
        std::vector<float> outL(n, 0.0f), outR(n, 0.0f);
        const float* ins[2] = { bufL.data(), monoAlias ? bufL.data() : bufR.data() };
        float* outs[2]      = { inPlace ? bufL.data() : outL.data(),
                                inPlace ? (monoAlias ? outR.data() : bufR.data()) : outR.data() };
        mpc::ProcessContext ctx;
        ctx.inputs = ins; ctx.outputs = outs; ctx.numInputs = 2; ctx.numOutputs = 2;
        ctx.numFrames = n; ctx.sampleRate = sr;
        ctx.transport.valid = true; ctx.transport.tempoValid = true; ctx.transport.bpm = 138.0;
        plug->process(ctx);
        if (inPlace) {
            return { bufL, monoAlias ? outR : bufR };
        }
        return { outL, outR };
    };

    const auto oop = runCase(false, false);
    const auto ip  = runCase(true, false);
    double maxIpDiff = 0.0;
    for (int i = 0; i < n; ++i) {
        maxIpDiff = std::max(maxIpDiff, std::fabs(static_cast<double>(oop.first[i] - ip.first[i])));
        maxIpDiff = std::max(maxIpDiff, std::fabs(static_cast<double>(oop.second[i] - ip.second[i])));
    }
    const auto maOop = runCase(false, true);
    const auto maIp  = runCase(true, true);
    double maxMaDiff = 0.0;
    for (int i = 0; i < n; ++i) {
        maxMaDiff = std::max(maxMaDiff, std::fabs(static_cast<double>(maOop.first[i] - maIp.first[i])));
        maxMaDiff = std::max(maxMaDiff, std::fabs(static_cast<double>(maOop.second[i] - maIp.second[i])));
    }
    CHECK(maxIpDiff == 0.0, "T7: in-place diff %.3e != 0", maxIpDiff);
    CHECK(maxMaDiff == 0.0, "T7: mono-alias diff %.3e != 0", maxMaDiff);

    // Randomized 25-param state round-trip
    auto pA = std::make_unique<EuroVox>();
    auto pB = std::make_unique<EuroVox>();
    pA->prepare(sr, 128);
    pB->prepare(sr, 128);
    std::mt19937 rng(777);
    std::uniform_real_distribution<float> uni(0.0f, 1.0f);
    for (int i = kFirstDspParam; i <= kLastDspParam; ++i) {
        pA->setNormalised(i, uni(rng));
    }
    pA->setNormalised(kOutputTrim, uni(rng));
    for (int i = kFirstMacroParam; i <= kLastMacroParam; ++i) {
        pA->setNormalised(i, uni(rng));
    }
    const auto chunk = pA->internalSaveState();
    CHECK(pB->internalLoadState(chunk.data(), chunk.size()), "T7: internalLoadState returned false");
    for (int i = 0; i < kNumPresetParams; ++i) {
        const float diff = std::fabs(pA->getNormalised(i) - pB->getNormalised(i));
        CHECK(diff < 1.0e-6f, "T7: param %d round-trip diff %.2e", i, diff);
    }

    if (gFails == prevFails) std::printf("PASS  T7\n");
    return gFails == prevFails;
}

// ============================================================================
// T8: Offline Real-Time ARM-Safe Fast-Math Benchmark
// ============================================================================
bool testT8() {
    std::printf("=== T8: Offline Real-Time Fast-Math Benchmark (60 s @ 48 kHz) ===\n");
    const int prevFails = gFails;
    constexpr double sr = 48000.0;
    constexpr int blk   = 128;
    constexpr int totalBlocks = (60 * 48000) / blk;

    auto plug = std::make_unique<EuroVox>();
    plug->prepare(sr, blk);
    plug->setProgram(3); // 01 Uplifting Diva
    plug->setNormalised(kBitGrit, 0.50f);
    plug->setNormalised(kGateDpt, 1.00f);
    plug->reset();

    std::vector<float> inL(blk), inR(blk), outL(blk), outR(blk);
    for (int i = 0; i < blk; ++i) {
        inL[i] = 0.2f * std::sin(kTwoPi * 440.0f * static_cast<float>(i) / static_cast<float>(sr));
        inR[i] = 0.2f * std::cos(kTwoPi * 440.0f * static_cast<float>(i) / static_cast<float>(sr));
    }

    const double ppqPerBlk = (138.0 / (60.0 * sr)) * blk;
    double ppq = 0.0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < totalBlocks; ++b) {
        runPluginBlock(*plug, inL.data(), inR.data(), outL.data(), outR.data(), blk, sr, 138.0, ppq, true);
        ppq += ppqPerBlk;
    }
    const auto t1 = std::chrono::steady_clock::now();
    const double elapsedSec = std::chrono::duration<double>(t1 - t0).count();
    const double speedup    = 60.0 / std::max(elapsedSec, 1.0e-6);
    std::printf("  60 s @ 48 kHz processed in %.3f s -> %.1fx realtime (CPU %.2f%%)\n",
                elapsedSec, speedup, 100.0 / speedup);
    CHECK(speedup >= 25.0, "T8: speedup %.1fx < 25.0x realtime", speedup);

    if (gFails == prevFails) std::printf("PASS  T8\n");
    return gFails == prevFails;
}

// ============================================================================
// T9: Macro Neutral Invariance & Param 0 Host-Nudge Immunity
// ============================================================================
bool testT9() {
    std::printf("=== T9: Macro Neutral Invariance & Param 0 Host-Nudge Immunity ===\n");
    const int prevFails = gFails;
    auto plug = std::make_unique<EuroVox>();
    plug->prepare(48000.0, 128);

    for (int p = 0; p < kNumFactoryPresets; ++p) {
        plug->setProgram(p);
        for (int m = kFirstMacroParam; m <= kLastMacroParam; ++m) {
            CHECK(std::fabs(plug->getNormalised(m) - 0.5f) < 1.0e-6f,
                  "T9: preset %d macro %d != 0.5", p, m);
        }
        for (int d = kFirstDspParam; d <= kLastDspParam; ++d) {
            CHECK(std::fabs(plug->getBaseNorm(d) - plug->getNormalised(d)) < 1.0e-6f,
                  "T9: preset %d param %d baseNorm != active", p, d);
        }
    }

    // Param 0 toggle quirk (0 -> 1 -> 0 -> 0.6)
    plug->setProgram(2);
    float snapParams[kNumTotalParams];
    float snapBase[kNumPresetParams];
    for (int i = 0; i < kNumTotalParams; ++i) snapParams[i] = plug->getNormalised(i);
    for (int i = 0; i < kNumPresetParams; ++i) snapBase[i] = plug->getBaseNorm(i);

    for (float v : { 0.0f, 1.0f, 0.0f, 0.6f }) {
        plug->setNormalised(kOutputTrim, v);
    }
    for (int i = 1; i < kNumTotalParams; ++i) {
        CHECK(std::fabs(plug->getNormalised(i) - snapParams[i]) < 1.0e-6f,
              "T9: Param 0 nudge mutated param %d", i);
    }
    for (int i = 1; i < kNumPresetParams; ++i) {
        CHECK(std::fabs(plug->getBaseNorm(i) - snapBase[i]) < 1.0e-6f,
              "T9: Param 0 nudge mutated baseNorm %d", i);
    }

    if (gFails == prevFails) std::printf("PASS  T9\n");
    return gFails == prevFails;
}

// ============================================================================
// T10: Bidirectional Macro Reflection, ActiveProp & Anti-Recursion
// ============================================================================
static EuroVox* gEchoPlug = nullptr;
static int gEchoDepth = 0;
static int gMaxEchoDepth = 0;
static VstIntPtr mockEchoHost(AEffect* /*e*/, VstInt32 opcode, VstInt32 index,
                                        VstIntPtr /*value*/, void* /*ptr*/, float opt) {
    if (opcode == audioMasterVersion) return 2400;
    if (opcode == audioMasterAutomate && gEchoPlug != nullptr) {
        ++gEchoDepth;
        if (gEchoDepth > gMaxEchoDepth) gMaxEchoDepth = gEchoDepth;
        if (gEchoDepth <= 4) {
            gEchoPlug->setNormalised(index, opt);
        }
        --gEchoDepth;
    }
    return 0;
}

bool testT10() {
    std::printf("=== T10: Bidirectional Macro Reflection, ActiveProp & Anti-Recursion ===\n");
    const int prevFails = gFails;
    auto plug = std::make_unique<EuroVox>();
    plug->prepare(48000.0, 128);

    // (a) Preset 2: sweep M:SPACE 0.5 -> 1.0 -> 0.0 -> 0.5
    plug->setProgram(2);
    const int spaceTargets[5] = { kDlyMix, kHallDec, kHallMix, kDuckPmp, kDlyFdbk };
    float orig[5];
    for (int k = 0; k < 5; ++k) orig[k] = plug->getNormalised(spaceTargets[k]);
    for (float mv : { 1.0f, 0.0f, 0.5f }) {
        plug->setNormalised(kMacroSpace, mv);
        for (int k = 0; k < 5; ++k) {
            const float val = plug->getNormalised(spaceTargets[k]);
            CHECK(val >= 0.0f && val <= 1.0f, "T10(a): target %d out of [0,1]", spaceTargets[k]);
        }
    }
    for (int k = 0; k < 5; ++k) {
        CHECK(std::fabs(plug->getNormalised(spaceTargets[k]) - orig[k]) < 1.0e-6f,
              "T10(a): target %d failed to return", spaceTargets[k]);
    }

    // (b) Live inverseBaseNorm edit while M:PRES = 0.85
    plug->setProgram(2);
    plug->setNormalised(kMacroPres, 0.85f);
    plug->setNormalised(kAirExc, 0.72f);
    CHECK(std::fabs(plug->getNormalised(kAirExc) - 0.72f) < 1.0e-6f, "T10(b): AirExc jumped");
    const float expectedBase = clamp01(0.72f - 0.38f * 0.70f);
    CHECK(std::fabs(plug->getBaseNorm(kAirExc) - expectedBase) < 1.0e-6f, "T10(b): baseNorm mismatch");
    plug->setNormalised(kMacroPres, 0.50f);
    CHECK(std::fabs(plug->getNormalised(kAirExc) - expectedBase) < 1.0e-6f, "T10(b): return to neutral mismatch");

    // (c) Continuous ActiveProp isolation & continuity
    plug->setProgram(2); // MCRadio=0, 12Bit=0
    plug->setNormalised(kMacroWide, 1.0f);
    CHECK(plug->getNormalised(kMcRadio) == 0.0f && plug->getNormalised(kBitGrit) == 0.0f,
          "T10(c): clean preset gained grit when M:WIDE pushed");

    plug->setProgram(7); // Rave S1000 Hook: 12Bit=0.72
    plug->setNormalised(kMacroWide, 1.0f);
    CHECK(std::fabs(plug->getNormalised(kBitGrit) - 1.0f) < 1.0e-6f, "T10(c): 12Bit did not scale up to 1.0");
    plug->setNormalised(kMacroWide, 0.50f);
    CHECK(std::fabs(plug->getNormalised(kBitGrit) - 0.72f) < 1.0e-6f, "T10(c): 12Bit did not return to 0.72");

    // Zero discontinuity across MCRadio = 0.006 (with M:WIDE = 0.8 -> scale 1.3)
    plug->setProgram(2);
    plug->setNormalised(kMacroWide, 0.8f);
    plug->setNormalised(kMcRadio, 0.004f);
    const float bBelow = plug->getBaseNorm(kMcRadio);
    plug->setNormalised(kMcRadio, 0.006f);
    const float bAbove = plug->getBaseNorm(kMcRadio);
    CHECK(std::fabs(bAbove - bBelow - (0.002f / 1.3f)) < 1.0e-5f,
          "T10(c): discontinuity near 0.005 (%f vs %f)", bBelow, bAbove);

    // (d) Mock host callback echoing setParameter back from audioMasterAutomate
    AEffect dummyEff{};
    gEchoPlug = plug.get();
    gEchoDepth = 0;
    gMaxEchoDepth = 0;
    plug->effect_ = &dummyEff;
    plug->host_   = &mockEchoHost;
    plug->setProgram(2);
    const float preAir = plug->getBaseNorm(kAirExc);
    plug->setNormalised(kMacroPres, 0.90f);
    plug->setNormalised(kMacroPres, 0.50f);
    plug->host_   = nullptr;
    plug->effect_ = nullptr;
    gEchoPlug     = nullptr;
    CHECK(gMaxEchoDepth <= 1, "T10(d): recursion depth %d > 1", gMaxEchoDepth);
    CHECK(std::fabs(plug->getBaseNorm(kAirExc) - preAir) < 1.0e-6f,
          "T10(d): host echo drifted baseNorm");

    if (gFails == prevFails) std::printf("PASS  T10\n");
    return gFails == prevFails;
}

// ============================================================================
// T11: EVXB Chunk Round-Trip With Offset Macros
// ============================================================================
bool testT11() {
    std::printf("=== T11: EVXB Chunk Round-Trip With Offset Macros ===\n");
    const int prevFails = gFails;
    auto pA = std::make_unique<EuroVox>();
    auto pB = std::make_unique<EuroVox>();
    pA->prepare(48000.0, 128);
    pB->prepare(48000.0, 128);

    pA->setProgram(1);
    pA->setNormalised(kMacroPres,  0.80f);
    pA->setNormalised(kMacroWide,  0.25f);
    pA->setNormalised(kMacroGate,  0.70f);
    pA->setNormalised(kMacroSpace, 0.65f);
    pA->setNormalised(kAirExc,     0.77f);
    pA->setNormalised(kMicroPitch, 0.42f);
    pA->setNormalised(kHallMix,    0.58f);

    std::vector<uint8_t> extra;
    pA->saveExtraState(extra);
    CHECK(extra.size() == 112, "T11: EVXB extra size %zu != 112", extra.size());
    CHECK(extra.size() >= 4 && std::memcmp(extra.data(), "EVXB", 4) == 0, "T11: bad EVXB magic");

    float origBase[kNumPresetParams];
    float origActive[kNumPresetParams];
    for (int i = 0; i < kNumPresetParams; ++i) {
        origBase[i]   = pA->getBaseNorm(i);
        origActive[i] = pA->getNormalised(i);
    }

    const auto chunk = pA->internalSaveState();
    CHECK(pB->internalLoadState(chunk.data(), chunk.size()), "T11: load failed");
    for (int i = 0; i < kNumPresetParams; ++i) {
        CHECK(std::fabs(pB->getNormalised(i) - origActive[i]) < 1.0e-6f,
              "T11: restored active param %d mismatch", i);
    }

    // Return all 4 macros to neutral 0.5f and confirm exact restoration of original baseNorm_[5..24]
    for (int m = kFirstMacroParam; m <= kLastMacroParam; ++m) {
        pB->setNormalised(m, 0.5f);
    }
    for (int d = kFirstDspParam; d <= kLastDspParam; ++d) {
        CHECK(std::fabs(pB->getNormalised(d) - origBase[d]) < 1.0e-6f,
              "T11: returned param %d != origBase", d);
    }

    if (gFails == prevFails) std::printf("PASS  T11\n");
    return gFails == prevFails;
}

// ============================================================================
// G4: 32-Preset Gain-Staging Audit (-18 dBFS Synthetic Vocal/Broadband Phrase)
// ============================================================================
bool testG4Audit() {
    std::printf("=== G4: 32-Preset Gain-Staging Audit (-18.0 dBFS Vocal Phrase) ===\n");
    const int prevFails = gFails;
    constexpr double sr = 48000.0;
    constexpr int total = static_cast<int>(2.0 * sr);
    constexpr int blk   = 128;

    // Generate deterministic vocal-like broadband harmonic phrase normalized to -18.0 dBFS RMS
    std::vector<float> inL(total), inR(total);
    double sumSq = 0.0;
    for (int i = 0; i < total; ++i) {
        const double t = static_cast<double>(i) / sr;
        // 300 Hz fundamental + formants (900, 2400, 6200 Hz) + gentle 2 Hz phrase envelope
        const double env = (t < 1.5) ? (0.4 + 0.6 * std::sin(kPi * (t / 1.5))) : 0.0;
        const double v = env * (
            0.55 * std::sin(kTwoPi * 260.0 * t)
          + 0.30 * std::sin(kTwoPi * 780.0 * t)
          + 0.18 * std::sin(kTwoPi * 2340.0 * t)
          + 0.10 * std::sin(kTwoPi * 6500.0 * t)
        );
        inL[i] = static_cast<float>(v);
        inR[i] = static_cast<float>(v);
        sumSq += v * v;
    }
    const double curRms = std::sqrt(sumSq / static_cast<double>(total));
    const double targetRms = std::pow(10.0, -18.0 / 20.0);
    const float scale = static_cast<float>(targetRms / std::max(curRms, 1.0e-9));
    for (int i = 0; i < total; ++i) {
        inL[i] *= scale;
        inR[i] *= scale;
    }

    auto plug = std::make_unique<EuroVox>();
    std::vector<float> outL(total), outR(total);
    const double ppqPerSamp = 138.0 / (60.0 * sr);

    for (int p = 0; p < kNumFactoryPresets; ++p) {
        plug->prepare(sr, blk);
        plug->setProgram(p);
        plug->reset();

        float peak = 0.0f;
        for (int pos = 0; pos < total; pos += blk) {
            const int n = std::min(blk, total - pos);
            runPluginBlock(*plug, &inL[pos], &inR[pos], &outL[pos], &outR[pos],
                           n, sr, 138.0, pos * ppqPerSamp, true);
            for (int i = 0; i < n; ++i) {
                peak = std::fmax(peak, std::fmax(std::fabs(outL[pos + i]), std::fabs(outR[pos + i])));
            }
        }
        const double rmsDb  = toDb(calcRms(outL.data(), 0, static_cast<int>(1.5 * sr)));
        const double peakDb = toDb(peak);
        std::printf("  [%02d] %-19s | RMS %+6.2f dBFS | Peak %+6.2f dBFS\n",
                    p, kFactoryPresets[p].name, rmsDb, peakDb);
        CHECK(peak <= 0.97f, "G4: preset %d peak %.2f dBFS > -0.26 dBFS", p, peakDb);
    }

    if (gFails == prevFails) std::printf("PASS  G4\n");
    return gFails == prevFails;
}

} // namespace

int main() {
    testT1();
    testT2();
    testT3();
    testT4();
    testT5();
    testT6();
    testT7();
    testT8();
    testT9();
    testT10();
    testT11();
    testG4Audit();

    std::printf("\nSummary: %d failure(s)\n", gFails);
    return (gFails == 0) ? 0 : 1;
}
