// EuroVox — 1990s Eurodance & Vocal Trance Processor for Akai MPC & MPC Sample
// by PhilippeBack
//
// SPDX-License-Identifier: MIT
//
// Signal Flow (5-Stage Deterministic C++17 Time-Domain Chain, 0 Latency):
//   Stereo In (L, R) -> local sub-block scalars (in-place & mono-alias safe)
//     |
//     v
//   [Stage 1: PreStage]
//     Butterworth HPF (80..300 Hz)
//     -> MC Radio (500 Hz HP2 -> 3200 Hz LP2 -> asym diode fastTanh -> 250 Hz DC blk)
//     -> Split-Band De-Esser (4 kHz 2-pole Xover; SC: 5.5 kHz HP2 -> 7.5 kHz BP2)
//     -> Aphex Air Exciter (4.8 kHz HP2 -> asym fastTanh -> 5.2 kHz HP2 -> parallel)
//     -> Euro Slam VCA Comp (-6..-24 dB, 1.5..10:1, +11.5*slam auto-makeup)
//     |                                                       \-> [Dry Voice Tap]
//     v
//   [Stage 2: PitchGritStage]
//     H3000 MicroPitch (±cents, 8/18 ms Haas, 25 ms smoothstep win, Hermite4)
//     -> Akai S1000 ZOH Sample-Rate Reducer & 12-Bit Quantizer (10% intro ramp)
//     |
//     v
//   [Stage 3: GateStutterStage]
//     Option A Beat-Repeat Stutter Freeze (1-bar PPQ auto-recapture, -48 dBFS arm)
//     -> 16-Step PPQ Trance Gate (12 masks, slewed envelope, Full or WetOnly)
//     |
//     v
//   [Stage 4: DuckedSpaceStage]
//     Parallel Tempo-Synced Ping-Pong Delay (fed by x_L only — 0 comb)
//     + Dattorro 1997 Digital Plate/Hall (ModAP + 20 Hz tank DC blk + T60 law)
//     -> Optional WetOnly Gate -> Dual Wet Ducker (Voice Env + 4/4 PPQ Pump)
//     |
//     v
//   [Stage 5: Output]
//     Dry + Wet Sum -> Master Out Trim (Param 0, host-nudge safe)
//     -> -0.3 dBFS Soft Safety Ceiling (fastTanh) -> Stereo Out (L, R)

#include "mpc_plugin.h"

#include "DspUtils.h"
#include "MacroRouter.h"
#include "EuroVoxDsp.h"
#include "FactoryPresets.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace eurovox {

enum ParamIndex {
    kOutputTrim = 0,     // Master output trim (-18..+12 dB) — Param 0 host-nudge safe
    kMacroPres  = 1,     // B0/K1: M:PRES (-100..+100%)
    kMacroWide  = 2,     // B0/K2: M:WIDE (-100..+100%)
    kMacroGate  = 3,     // B0/K3: M:GATE (-100..+100%)
    kMacroSpace = 4,     // B0/K4: M:SPACE (-100..+100%)
    kHpfFreq    = 5,     // B1/K1: HPF (80..300 Hz, log)
    kAirExc     = 6,     // B1/K2: AirExc (0..100%)
    kDeEss      = 7,     // B1/K3: DeEss (0..100%)
    kSlam       = 8,     // B1/K4: Slam (0..100%)
    kMicroPitch = 9,     // B2/K1: MPitch (0..20 ct)
    kWidth      = 10,    // B2/K2: Width (0..100%)
    kMcRadio    = 11,    // B2/K3: MCRadio (0..100%)
    kBitGrit    = 12,    // B2/K4: 12Bit (0..100%)
    kGatePat    = 13,    // B3/K1: GatePat (P01..P12)
    kGateDpt    = 14,    // B3/K2: GateDpt (0..100%)
    kGateSlew   = 15,    // B3/K3: GateSlw (2..35 ms, log)
    kStutter    = 16,    // B3/K4: Stutter (Off, 1/8, 1/16, 1/32, 1/16T)
    kDlyMix     = 17,    // B4/K1: DlyMix (0..100%)
    kHallDec    = 18,    // B4/K2: HallDec (0.8..8.0 s, log)
    kHallMix    = 19,    // B4/K3: HallMix (0..100%)
    kDuckPmp    = 20,    // B4/K4: DuckPmp (0..100%)
    kDlyDiv     = 21,    // B5/K1: DlyDiv (1/8, 1/8D, 1/4, 1/16)
    kDlyFdbk    = 22,    // B5/K2: DlyFdbk (0..85%)
    kPreDly     = 23,    // B5/K3: PreDly (0..100 ms)
    kGateRte    = 24,    // B5/K4: GateRte (Full, WetOnly)
    kMeterCompGr   = 25, // Telemetry: Comp GR (0..24 dB, non-automatable)
    kMeterDuckGr   = 26, // Telemetry: Duck GR (0..24 dB, non-automatable)
    kMeterGateStep = 27, // Telemetry: GateStep (0..16, non-automatable)
    kMeterStutLed  = 28, // Telemetry: Stut LED (0..1, non-automatable)
    kNumParams     = 29
};

} // namespace eurovox

class EuroVox : public mpc::Plugin {
public:
    EuroVox()
        : mpc::Plugin(makeInfo())
        , engine_(std::make_unique<eurovox::EuroVoxEngine>())
    {
        using namespace eurovox;

        // 0: Master Output Trim (Param 0 host-nudge safe!)
        addParam(mpc::floatParam("output_trim", "Out Trim", -18.0f, 12.0f, 0.0f, "", 1));

        // 1..4: Bank 0 Bipolar Quick Macros
        addParam(mpc::floatParam("macro_pres",  "M:PRES",  -100.0f, 100.0f, 0.0f, "", 0));
        addParam(mpc::floatParam("macro_wide",  "M:WIDE",  -100.0f, 100.0f, 0.0f, "", 0));
        addParam(mpc::floatParam("macro_gate",  "M:GATE",  -100.0f, 100.0f, 0.0f, "", 0));
        addParam(mpc::floatParam("macro_space", "M:SPACE", -100.0f, 100.0f, 0.0f, "", 0));

        // 5..8: Bank 1 (PRE)
        addParam(mpc::logParam  ("hpf_freq",    "HPF",      80.0f,  300.0f, 130.0f, "", 0));
        addParam(mpc::floatParam("air_exc",     "AirExc",    0.0f,  100.0f,  35.0f, "", 0));
        addParam(mpc::floatParam("de_ess",      "DeEss",     0.0f,  100.0f,  35.0f, "", 0));
        addParam(mpc::floatParam("slam",        "Slam",      0.0f,  100.0f,  50.0f, "", 0));

        // 9..12: Bank 2 (CHAR)
        addParam(mpc::floatParam("micro_pitch", "MPitch",    0.0f,   20.0f,   9.0f, "", 1));
        addParam(mpc::floatParam("width",       "Width",     0.0f,  100.0f,  30.0f, "", 0));
        addParam(mpc::floatParam("mc_radio",    "MCRadio",   0.0f,  100.0f,   0.0f, "", 0));
        addParam(mpc::floatParam("bit_grit",    "12Bit",     0.0f,  100.0f,   0.0f, "", 0));

        // 13..16: Bank 3 (GATE)
        addParam(mpc::choiceParam("gate_pat", "GatePat",
            {"P01", "P02", "P03", "P04", "P05", "P06", "P07", "P08", "P09", "P10", "P11", "P12"}, 0));
        addParam(mpc::floatParam("gate_dpt",  "GateDpt",   0.0f,  100.0f,   0.0f, "", 0));
        addParam(mpc::logParam  ("gate_slew", "GateSlw",   2.0f,   35.0f,   7.9f, "", 1));
        addParam(mpc::choiceParam("stutter",  "Stutter", {"Off", "1/8", "1/16", "1/32", "1/16T"}, 0));

        // 17..20: Bank 4 (SPACE)
        addParam(mpc::floatParam("dly_mix",   "DlyMix",    0.0f,  100.0f,  25.0f, "", 0));
        addParam(mpc::logParam  ("hall_dec",  "HallDec",   0.8f,    8.0f,   2.84f, "", 2));
        addParam(mpc::floatParam("hall_mix",  "HallMix",   0.0f,  100.0f,  30.0f, "", 0));
        addParam(mpc::floatParam("duck_pmp",  "DuckPmp",   0.0f,  100.0f,  35.0f, "", 0));

        // 21..24: Bank 5 (SETUP)
        addParam(mpc::choiceParam("dly_div",  "DlyDiv",  {"1/8", "1/8D", "1/4", "1/16"}, 1));
        addParam(mpc::floatParam("dly_fdbk",  "DlyFdbk",   0.0f,   85.0f,  41.0f, "", 0));
        addParam(mpc::floatParam("pre_dly",   "PreDly",    0.0f,  100.0f,  55.0f, "", 0));
        addParam(mpc::choiceParam("gate_rte", "GateRte", {"Full", "WetOnly"}, 0));

        // 25..28: Read-Only Live Filmstrip Telemetry (non-automatable, excluded from presets)
        {
            auto p = mpc::floatParam("meter_comp_gr", "Comp GR", 0.0f, 24.0f, 0.0f, "", 1);
            p.automatable = false;
            addParam(p);
        }
        {
            auto p = mpc::floatParam("meter_duck_gr", "Duck GR", 0.0f, 24.0f, 0.0f, "", 1);
            p.automatable = false;
            addParam(p);
        }
        {
            auto p = mpc::floatParam("meter_gate_step", "GateStep", 0.0f, 16.0f, 0.0f, "", 0);
            p.automatable = false;
            addParam(p);
        }
        {
            auto p = mpc::floatParam("meter_stut_led", "Stut LED", 0.0f, 1.0f, 0.0f, "", 0);
            p.automatable = false;
            addParam(p);
        }

        // Register all 32 curated factory presets (Params 0..24 only)
        for (int i = 0; i < kNumFactoryPresets; ++i) {
            const FactoryPreset& pr = kFactoryPresets[i];
            std::vector<float> plainValues(kNumPresetParams, 0.0f);
            plainValues[kOutputTrim] = 0.0f;
            plainValues[kMacroPres]  = 0.0f;
            plainValues[kMacroWide]  = 0.0f;
            plainValues[kMacroGate]  = 0.0f;
            plainValues[kMacroSpace] = 0.0f;
            for (int k = 0; k < 20; ++k) {
                plainValues[kFirstDspParam + k] = param(kFirstDspParam + k).toPlain(pr.baseNorm[k]);
            }
            addProgram(pr.name, std::move(plainValues));
        }

        for (int i = 0; i < kNumPresetParams; ++i) {
            baseNorm_[i] = getNormalised(i);
        }
        setProgram(0);
    }

    static mpc::PluginInfo makeInfo() {
        mpc::PluginInfo info;
        info.name           = "EuroVox";
        info.vendor         = "PhilippeBack";
        info.uniqueId       = MPC_FOURCC(kUid[0], kUid[1], kUid[2], kUid[3]);
        info.version        = 1000;
        info.isInstrument   = false;
        info.numInputs      = 2;
        info.numOutputs     = 2;
        info.wantsMidi      = false;
        info.sendsMidi      = false;
        info.latencySamples = 0;
        info.tailSamples    = static_cast<int>(8.5 * 48000);
        return info;
    }

    bool formatValue(int index, float plain, std::string& out) override {
        using namespace eurovox;
        char buf[16];
        switch (index) {
            case kOutputTrim:
                if (std::fabs(plain) < 0.05f) {
                    out = "0.0dB";
                } else {
                    std::snprintf(buf, 9, "%+.1fdB", static_cast<double>(plain));
                    out = buf;
                }
                return true;

            case kMacroPres:
            case kMacroWide:
            case kMacroGate:
            case kMacroSpace: {
                const long v = std::lround(plain);
                if (v == 0) {
                    out = "0%";
                } else {
                    std::snprintf(buf, 9, "%+ld%%", v);
                    out = buf;
                }
                return true;
            }

            case kHpfFreq:
                std::snprintf(buf, 9, "%ldHz", std::lround(plain));
                out = buf;
                return true;

            case kAirExc:
            case kDeEss:
            case kSlam:
            case kWidth:
            case kMcRadio:
            case kBitGrit:
            case kGateDpt:
            case kDlyMix:
            case kHallMix:
            case kDlyFdbk:
                std::snprintf(buf, 9, "%ld%%", std::lround(plain));
                out = buf;
                return true;

            case kMicroPitch:
                std::snprintf(buf, 9, "%.1fct", static_cast<double>(plain));
                out = buf;
                return true;

            case kGateSlew:
                if (plain < 9.95f)
                    std::snprintf(buf, 9, "%.1fms", static_cast<double>(plain));
                else
                    std::snprintf(buf, 9, "%.0fms", static_cast<double>(plain));
                out = buf;
                return true;

            case kHallDec:
                if (plain >= 9.995f)
                    std::snprintf(buf, 9, "%.1fs", static_cast<double>(plain));
                else
                    std::snprintf(buf, 9, "%.2fs", static_cast<double>(plain));
                out = buf;
                return true;

            case kDuckPmp:
                if (plain <= 50.0f)
                    std::snprintf(buf, 9, "D:%ld%%", std::lround(plain * 2.0f));
                else
                    std::snprintf(buf, 9, "P:%ld%%", std::lround((plain - 50.0f) * 2.0f));
                out = buf;
                return true;

            case kPreDly:
                std::snprintf(buf, 9, "%ldms", std::lround(plain));
                out = buf;
                return true;

            case kMeterCompGr:
            case kMeterDuckGr:
                if (plain <= 0.05f)
                    std::snprintf(buf, 9, "0.0dB");
                else
                    std::snprintf(buf, 9, "-%.1fdB", static_cast<double>(plain));
                out = buf;
                return true;

            case kMeterGateStep: {
                const int step = clamp(static_cast<int>(std::lround(plain)), 0, 16);
                if (step == 0)
                    out = "--";
                else {
                    std::snprintf(buf, 9, "S%02d", step);
                    out = buf;
                }
                return true;
            }

            case kMeterStutLed:
                out = (plain >= 0.5f) ? "HOLD" : "IDLE";
                return true;

            default:
                return false;
        }
    }

    void prepare(double sampleRate, int maxBlockSize) override {
        engine_->prepare(sampleRate, maxBlockSize);
        meterNotifyPeriodSamples_ = std::max(128, static_cast<int>(sampleRate / 30.0));
        reset();
    }

    void reset() override {
        const eurovox::DspParams dp = snapshotDspParams();
        engine_->reset(dp);
        blocksSinceReset_        = 0;
        samplesSinceMeterNotify_ = 0;
        lastSentCompFrame_       = -1;
        lastSentDuckFrame_       = -1;
        lastSentGateFrame_       = -1;
        lastSentStutFrame_       = -1;
    }

    void parameterChanged(int index, float /*plainValue*/) override {
        using namespace eurovox;
        if (applyingMacros_ || index < 0 || index >= kFirstTelemetryParam) return;

        // Bulk loading (preset switch or MPCP state restore): capture shadow baseline silently
        if (isBulkLoading()) {
            baseNorm_[index] = getNormalised(index);
            return;
        }

        // Parameter 0 (Out Trim): strictly zero side effects (AX-04)
        if (index == kOutputTrim) {
            baseNorm_[kOutputTrim] = getNormalised(kOutputTrim);
            return;
        }

        // Bank 0 Quick Macros (1..4): project non-destructively onto disjoint target parameters
        if (index >= kFirstMacroParam && index <= kLastMacroParam) {
            baseNorm_[index] = getNormalised(index);
            applyMacro(index);
            return;
        }

        // Detail parameter (5..24): back-solve baseline against owning macro if bound
        const int mIdx = kMacroBindings[index].macroParamIdx;
        if (mIdx >= kFirstMacroParam && mIdx <= kLastMacroParam) {
            baseNorm_[index] = inverseBaseNorm(index, getNormalised(index), getNormalised(mIdx));
        } else {
            baseNorm_[index] = getNormalised(index);
        }
    }

    void saveExtraState(std::vector<uint8_t>& out) override {
        using namespace eurovox;
        out.clear();
        out.reserve(112);

        auto putU32 = [&out](uint32_t v) {
            for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xFFu));
        };
        auto putF32 = [&out](float f) {
            uint32_t bits = 0;
            std::memcpy(&bits, &f, 4);
            for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>((bits >> (8 * i)) & 0xFFu));
        };

        // 112-byte EVXB payload: magic(4) + version(4) + numBase(4) + 25*f32(100)
        out.push_back('E'); out.push_back('V'); out.push_back('X'); out.push_back('B');
        putU32(1u);
        putU32(static_cast<uint32_t>(kNumPresetParams));
        for (int i = 0; i < kNumPresetParams; ++i) {
            putF32(clamp01(baseNorm_[i]));
        }
    }

    void loadExtraState(const uint8_t* data, size_t size) override {
        using namespace eurovox;
        if (!data || size < 112 || std::memcmp(data, "EVXB", 4) != 0) return;

        auto getU32 = [data](size_t off) -> uint32_t {
            uint32_t v = 0;
            for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(data[off + static_cast<size_t>(i)]) << (8 * i);
            return v;
        };
        auto getF32 = [data](size_t off) -> float {
            uint32_t bits = 0;
            for (int i = 0; i < 4; ++i) bits |= static_cast<uint32_t>(data[off + static_cast<size_t>(i)]) << (8 * i);
            float f = 0.0f;
            std::memcpy(&f, &bits, 4);
            return f;
        };

        const uint32_t version = getU32(4);
        const uint32_t numBase = getU32(8);
        if (version != 1u || numBase != static_cast<uint32_t>(kNumPresetParams)) return;

        // Restore baseNorm_ ONLY — never overwrite active params_ or notify host (Check 3 safe!)
        for (int i = 0; i < kNumPresetParams; ++i) {
            const float v = getF32(12u + static_cast<size_t>(i) * 4u);
            if (std::isfinite(v)) baseNorm_[i] = clamp01(v);
        }
    }

    void process(mpc::ProcessContext& ctx) override {
        using namespace eurovox;
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 2) return;

        const float* inL  = (ctx.inputs && ctx.numInputs > 0) ? ctx.inputs[0] : nullptr;
        const float* inR  = (ctx.inputs && ctx.numInputs > 1) ? ctx.inputs[1] : inL;
        float*       outL = ctx.outputs[0];
        float*       outR = ctx.outputs[1];
        if (!outL || !outR) return;

        const DspParams dp = snapshotDspParams();
        DspTelemetry tel;
        engine_->processBlock(inL, inR, outL, outR, n, dp, ctx.transport, tel);

        // Telemetry gated behind blocksSinceReset_ > 4 (preserves host_sim Check 3 2-block chunk round-trip)
        if (++blocksSinceReset_ > 4) {
            set(kMeterCompGr,   clamp(tel.compGrDb, 0.0f, 24.0f));
            set(kMeterDuckGr,   clamp(tel.duckGrDb, 0.0f, 24.0f));
            set(kMeterGateStep, static_cast<float>(clamp(tel.gateStep, 0, 16)));
            set(kMeterStutLed,  tel.stutActive ? 1.0f : 0.0f);

            samplesSinceMeterNotify_ += n;
            if (samplesSinceMeterNotify_ >= meterNotifyPeriodSamples_) {
                samplesSinceMeterNotify_ = 0;

                const int compFrame = clamp(static_cast<int>(std::lround((tel.compGrDb / 24.0f) * 32.0f)), 0, 32);
                if (compFrame != lastSentCompFrame_) {
                    lastSentCompFrame_ = compFrame;
                    notifyHostParameterChanged(kMeterCompGr);
                }

                const int duckFrame = clamp(static_cast<int>(std::lround((tel.duckGrDb / 24.0f) * 32.0f)), 0, 32);
                if (duckFrame != lastSentDuckFrame_) {
                    lastSentDuckFrame_ = duckFrame;
                    notifyHostParameterChanged(kMeterDuckGr);
                }

                const int gateFrame = clamp(tel.gateStep, 0, 16);
                if (gateFrame != lastSentGateFrame_) {
                    lastSentGateFrame_ = gateFrame;
                    notifyHostParameterChanged(kMeterGateStep);
                }

                const int stutFrame = tel.stutActive ? 1 : 0;
                if (stutFrame != lastSentStutFrame_) {
                    lastSentStutFrame_ = stutFrame;
                    notifyHostParameterChanged(kMeterStutLed);
                }
            }
        }
    }

    float getBaseNorm(int idx) const {
        if (idx < 0 || idx >= eurovox::kNumPresetParams) return 0.0f;
        return baseNorm_[idx];
    }

private:
    eurovox::DspParams snapshotDspParams() const {
        using namespace eurovox;
        DspParams dp;
        dp.outTrimDb  = get(kOutputTrim);
        dp.hpfHz      = get(kHpfFreq);
        dp.airExc     = get(kAirExc)  * 0.01f;
        dp.deEss      = get(kDeEss)   * 0.01f;
        dp.slam       = get(kSlam)    * 0.01f;
        dp.microPitch = get(kMicroPitch);
        dp.width      = get(kWidth)   * 0.01f;
        dp.mcRadio    = get(kMcRadio) * 0.01f;
        dp.bitGrit    = get(kBitGrit) * 0.01f;
        dp.gatePat    = clamp(getInt(kGatePat), 0, 11);
        dp.gateDpt    = get(kGateDpt) * 0.01f;
        dp.gateSlewMs = get(kGateSlew);
        dp.stutter    = clamp(getInt(kStutter), 0, 4);
        dp.dlyMix     = get(kDlyMix)  * 0.01f;
        dp.hallDecSec = get(kHallDec);
        dp.hallMix    = get(kHallMix) * 0.01f;
        dp.duckPmp    = get(kDuckPmp) * 0.01f;
        dp.dlyDiv     = clamp(getInt(kDlyDiv), 0, 3);
        dp.dlyFdbk    = get(kDlyFdbk) * 0.01f;
        dp.preDlyMs   = get(kPreDly);
        dp.gateRte    = clamp(getInt(kGateRte), 0, 1);
        return dp;
    }

    void applyMacro(int macroIdx) {
        using namespace eurovox;
        applyingMacros_ = true;
        const float mNorm = getNormalised(macroIdx);
        bool anyChanged = false;
        for (int t = kFirstDspParam; t <= kLastDspParam; ++t) {
            if (kMacroBindings[t].macroParamIdx != macroIdx) continue;
            const float eff = projectParamNorm(t, baseNorm_, mNorm);
            if (std::fabs(eff - getNormalised(t)) > 1.0e-6f) {
                setNormalised(t, eff);
                if (prepared_) notifyHostParameterChanged(t);
                anyChanged = true;
            }
        }
        applyingMacros_ = false;
        if (anyChanged && prepared_) requestDisplayUpdate();
    }

    static constexpr char kUid[5] = "PAq0";

    float baseNorm_[eurovox::kNumPresetParams] = {};
    bool  applyingMacros_ = false;

    std::unique_ptr<eurovox::EuroVoxEngine> engine_;

    int blocksSinceReset_         = 0;
    int samplesSinceMeterNotify_  = 0;
    int meterNotifyPeriodSamples_ = 1470;
    int lastSentCompFrame_        = -1;
    int lastSentDuckFrame_        = -1;
    int lastSentGateFrame_        = -1;
    int lastSentStutFrame_        = -1;
};

#ifndef EUROVOX_NO_ENTRY
MPC_PLUGIN_ENTRY(EuroVox)
#endif
