// Octaver - Multi-Mode Octaver Beast for Akai MPC Standalone & MPC Sample
// by PhilippeBack
//
// SPDX-License-Identifier: MIT
//
// Signal Flow:
//   Stereo In (L, R) -> DC Block -> Noise Gate & Dynamics Envelope / Attack Swell
//        |
//        +---> [Dry Path] -------------------------------------------------------+
//        |                                                                       |
//        +---> [Freeze Looper (95 ms seamless Hann loop, 45 ms crossfade)]       |
//                    |                                                           |
//                    +---> [Range Router: Full / Low<250 / Low<450 / Split]      |
//                              |                                                 |
//              +---------------+---------------+                                 |
//              v                               v                                 |
//        [Sub Input Bus]                 [High Input Bus]                        |
//              |                               |                                 |
//   +----------+-------------------------------+----------+                      |
//   |             5 SELECTABLE OCTAVER ENGINES            |                      |
//   |  0. Analog : Boss OC-2 / Mu-Tron flip-flop -1/-2,   |                      |
//   |              full-wave Ringer +1, tracked PLL Harm  |                      |
//   |  1. Poly   : 4-voice SOLA-lite Hermite poly shifter |                      |
//   |  2. Fuzz   : Octavia diode +1, Blue Box CMOS -1/-2, |                      |
//   |              Super-Fuzz intermod Harm & Mid Scoop   |                      |
//   |  3. Hybrid : Zero-latency Analog -1/-2 + Poly +1/Hm |                      |
//   |  4. Synth  : Tracked PolyBLEP Octa-Synth + Glide    |                      |
//   +-----------------------------------------------------+                      |
//              |                               |                                 |
//       [Sub Tone LP + Sub Mono]      [Hi Tone LP + Width]                       |
//              |                               |                                 |
//              +---------------+---------------+                                 |
//                              v                                                 |
//               [Wet Bus: Drive/Fuzz Scoop -> Cytomic SVF + Env Filt]            |
//                              |                                                 |
//               [Tilt EQ -> 4-Mode Mod (Chorus/Rotary/Vib/Trem)]                 |
//                              |                                                 |
//               [Diffused Stereo Octave-Up Shimmer Cloud]                        |
//                              |                                                 |
//                              +-----------> [Dry + Wet Mix -> Volume -> SoftCeil] -> Out

#include "mpc_plugin.h"
#include "dsp/biquad.h"
#include "dsp/math.h"
#include "dsp/onepole.h"
#include "dsp/smoother.h"
#include "dsp/svf.h"
#include "dsp/tempo.h"

#include "OctaverDsp.h"
#include "OctaverPresets.h"

#include <cmath>
#include <cstdio>

namespace {

using namespace mpc::dsp;
using namespace octdsp;

// ---------------------------------------------------------------------------
// PERMANENT Parameter Indices (0..35)
// Never reorder or rename IDs once released. Append new parameters at the end.
// MPC Sample Knob FX (plugin.json) points directly to these 0-based indices:
//   Normal: [2] Sub -1, [3] Oct +1, [14] Mix
//   SHIFT:  [5] Engine, [8] Drive,  [1]  Sub -2
// ---------------------------------------------------------------------------
enum ParamIndex
{
    kVolume = 0,   // Master output gain (-24..+12 dB) — Param 0 host-nudge safe
    kSub2,         // -2 Octave voice level (0..100%)
    kSub1,         // -1 Octave voice level (0..100%)
    kOct1,         // +1 Octave voice level (0..100%)
    kHarm,         // 4th Harmonic voice level (0..100%)
    kEngine,       // 0:Analog, 1:Poly, 2:Fuzz, 3:Hybrid, 4:Synth
    kHarmInt,      // 0:+5th, 1:+2 Oct, 2:+12th, 3:-4th, 4:Sub 5th, 5:Detune
    kSubShape,     // Sub wave/grit morph (0..100%)
    kDrive,        // Saturation / Fuzz gain (0..100%)
    kSubTone,      // Sub bus LPF cutoff (80..2500 Hz)
    kHiTone,       // Upper bus LPF cutoff (800..16000 Hz)
    kDetune,       // Stereo voice detune spread (0..50 ct)
    kSwell,        // POG2-style wet attack swell (0..500 ms)
    kDry,          // Direct dry level in mixer (0..100%)
    kMix,          // Global Dry/Wet crossfade (0..100%)
    kWidth,        // Upper voice stereo width (0..200%)
    kResonance,    // Wet SVF resonance (0..90%)
    kEnvFilt,      // Bipolar envelope filter modulation (-100..+100%)
    kEnvDecay,     // Envelope follower decay time (20..600 ms)
    kTilt,         // Wet spectral tilt EQ (-6..+6 dB)
    kFuzzBias,     // Bipolar rectifier/clipper asymmetry (-100..+100%)
    kFuzzScoop,    // Post-fuzz 700 Hz mid scoop (0..100%)
    kGate,         // Noise gate threshold (-80..-20 dB)
    kSubMono,      // Collapse sub bus to tight mono (Off/On)
    kRange,        // 0:Full, 1:Low<250, 2:Low<450, 3:Split
    kTightness,    // Poly grain tightness / Analog track speed (0..100%)
    kGlide,        // Pitch portamento in Synth & Analog PLL (0..250 ms)
    kFine,         // Fine tune on shifted voices (-50..+50 ct)
    kModMode,      // 0:Chorus, 1:Rotary, 2:Vibrato, 3:Tremolo
    kModRate,      // Free modulation LFO rate (0.1..10.0 Hz)
    kModDepth,     // Modulation depth (0..100%)
    kModSync,      // 0:Free, 1:1/2, 2:1/4, 3:1/8, 4:1/16, 5:1/8T
    kShimmer,      // Diffused octave-up shimmer feedback (0..85%)
    kShimTime,     // Shimmer delay time (20..400 ms)
    kShimTone,     // Shimmer feedback damping LP (800..14000 Hz)
    kFreeze,       // Smooth 45 ms infinite freeze drone (Off/On)
    // ---- Appended in v1.1.0: 8 Space: 1999 Non-Destructive Macros (36..43) ----
    kFirstMacro,
    kMacroSub    = kFirstMacro, // 36: SUB THRUST  (-100..+100%)
    kMacroUpper,                // 37: EAGLE SHIM  (-100..+100%)
    kMacroFuzz,                 // 38: REACTOR     (-100..+100%)
    kMacroFilt,                 // 39: ALPHA WAH   (-100..+100%)
    kMacroSwell,                // 40: ORBIT SWL   (-100..+100%)
    kMacroRotary,               // 41: CENTRIFUGE  (-100..+100%)
    kMacroSpace,                // 42: DEEP SPACE  (-100..+100%)
    kMacroStasis,               // 43: STASIS      (-100..+100%)
    kNumParams
};

constexpr int kNumBaseParams = kFirstMacro; // 36 base parameters (0..35)

enum EngineMode { kEngAnalog = 0, kEngPoly = 1, kEngFuzz = 2, kEngHybrid = 3, kEngSynth = 4 };
enum RangeMode  { kRangeFull = 0, kRangeLow250 = 1, kRangeLow450 = 2, kRangeSplit = 3 };

// Pitch ratios for Harm Int choices: +5th, +2 Oct, +12th, -4th, Sub 5th, Detune
// Just-intonation ratios so stacked voices lock phase with synth harmonics
static constexpr float kHarmRatios[6] = {
    1.50000000f, // +7 st  (Perfect 5th up, 3:2)
    4.00000000f, // +24 st (+2 Octaves, 4:1)
    3.00000000f, // +19 st (Octave + 5th, 3:1)
    0.75000000f, // -5 st  (Perfect 4th down, 3:4)
    0.33333333f, // -19 st (Sub-Octave + 5th down, 1:3)
    1.00000000f  //  0 st  (Unison Detune Chorus)
};

// Beat lengths for Mod Sync (1..5): 1/2, 1/4, 1/8, 1/16, 1/8T
static constexpr float kModSyncBeats[6] = { 0.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.3333333f };

} // namespace

class Octaver : public mpc::Plugin
{
public:
    Octaver() : mpc::Plugin(makeInfo())
    {
        // Page 1 — OCTAVER
        addParam(mpc::floatParam ("volume",     "Volume",     -24.0f, 12.0f,    0.0f,  "dB", 1));
        addParam(mpc::floatParam ("sub2",       "Sub -2",       0.0f, 100.0f,   0.0f,  "%",  0));
        addParam(mpc::floatParam ("sub1",       "Sub -1",       0.0f, 100.0f,  75.0f,  "%",  0));
        addParam(mpc::floatParam ("oct1",       "Oct +1",       0.0f, 100.0f,  40.0f,  "%",  0));
        addParam(mpc::floatParam ("harm",       "Harm",         0.0f, 100.0f,   0.0f,  "%",  0));
        addParam(mpc::choiceParam("engine",     "Engine",     {"Analog", "Poly", "Fuzz", "Hybrid", "Synth"}, 3));
        addParam(mpc::choiceParam("harm_int",   "Harm Int",   {"+5th", "+2 Oct", "+12th", "-4th", "Sub 5th", "Detune"}, 0));
        addParam(mpc::floatParam ("sub_shape",  "Sub Shape",    0.0f, 100.0f,  25.0f,  "%",  0));
        addParam(mpc::floatParam ("drive",      "Drive",        0.0f, 100.0f,  15.0f,  "%",  0));
        addParam(mpc::logParam   ("sub_tone",   "Sub Tone",    80.0f, 2500.0f, 420.0f, "Hz", 0));
        addParam(mpc::logParam   ("hi_tone",    "Hi Tone",    800.0f, 16000.0f, 6800.0f, "Hz", 0));
        addParam(mpc::floatParam ("detune",     "Detune",       0.0f, 50.0f,    0.0f,  "ct", 0));
        addParam(mpc::floatParam ("swell",      "Swell",        0.0f, 500.0f,   0.0f,  "ms", 0));
        addParam(mpc::floatParam ("dry",        "Dry",          0.0f, 100.0f,  75.0f,  "%",  0));
        addParam(mpc::floatParam ("mix",        "Mix",          0.0f, 100.0f, 100.0f,  "%",  0));
        addParam(mpc::floatParam ("width",      "Width",        0.0f, 200.0f, 100.0f,  "%",  0));

        // Page 2 — SHAPER
        addParam(mpc::floatParam ("reso",       "Resonance",    0.0f, 90.0f,   12.0f,  "%",  0));
        addParam(mpc::floatParam ("env_filt",   "Env Filt",  -100.0f, 100.0f,   0.0f,  "%",  0));
        addParam(mpc::logParam   ("env_decay",  "Env Decay",   20.0f, 600.0f, 140.0f,  "ms", 0));
        addParam(mpc::floatParam ("tilt",       "Tilt EQ",     -6.0f,  6.0f,    0.0f,  "dB", 1));
        addParam(mpc::floatParam ("fuzz_bias",  "Fuzz Bias", -100.0f, 100.0f,   0.0f,  "%",  0));
        addParam(mpc::floatParam ("fuzz_scoop", "Fuzz Scoop",   0.0f, 100.0f,  20.0f,  "%",  0));
        addParam(mpc::floatParam ("gate",       "Gate",       -80.0f, -20.0f, -64.0f,  "dB", 0));
        addParam(mpc::boolParam  ("sub_mono",   "Sub Mono",   true));
        addParam(mpc::choiceParam("range",      "Range",      {"Full", "Low<250", "Low<450", "Split"}, 0));
        addParam(mpc::floatParam ("tightness",  "Tightness",    0.0f, 100.0f,  55.0f,  "%",  0));
        addParam(mpc::floatParam ("glide",      "Glide",        0.0f, 250.0f,   0.0f,  "ms", 0));
        addParam(mpc::floatParam ("fine",       "Fine Tune",  -50.0f, 50.0f,    0.0f,  "ct", 0));

        // Page 3 — MOD & FX
        addParam(mpc::choiceParam("mod_mode",   "Mod Mode",   {"Chorus", "Rotary", "Vibrato", "Tremolo"}, 0));
        addParam(mpc::logParam   ("mod_rate",   "Mod Rate",     0.1f, 10.0f,    1.2f,  "Hz", 2));
        addParam(mpc::floatParam ("mod_depth",  "Mod Depth",    0.0f, 100.0f,   0.0f,  "%",  0));
        addParam(mpc::choiceParam("mod_sync",   "Mod Sync",   {"Free", "1/2", "1/4", "1/8", "1/16", "1/8T"}, 0));
        addParam(mpc::floatParam ("shimmer",    "Shimmer",      0.0f, 85.0f,    0.0f,  "%",  0));
        addParam(mpc::logParam   ("shim_time",  "Shim Time",   20.0f, 400.0f, 140.0f,  "ms", 0));
        addParam(mpc::logParam   ("shim_tone",  "Shim Tone",  800.0f, 14000.0f, 5500.0f, "Hz", 0));
        addParam(mpc::boolParam  ("freeze",     "Freeze",     false));

        // Page 1 — MACROS (v1.1.0, appended at indices 36..43 for ABI stability)
        addParam(mpc::floatParam ("macro_sub",    "SUB -1/-2",  -100.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("macro_upper",  "OCT +1/HM",  -100.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("macro_fuzz",   "FUZZ CORE",  -100.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("macro_filt",   "ENV WAH",    -100.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("macro_swell",  "PAD SWELL",  -100.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("macro_rotary", "ROTARY",     -100.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("macro_space",  "SPACE WID",  -100.0f, 100.0f, 0.0f, "%", 0));
        addParam(mpc::floatParam ("macro_stasis", "FREEZE PAD", -100.0f, 100.0f, 0.0f, "%", 0));

        // Capture initial baseline before presets load
        for (int k = 0; k < kNumBaseParams; ++k) baseParams_[k] = get(k);

        // Load all 36 categorized factory presets
        for (int i = 0; i < octpresets::kNumFactoryPresets; ++i)
        {
            const auto& pr = octpresets::kFactoryPresets[i];
            std::vector<float> vals(pr.p, pr.p + kNumParams);
            addProgram(pr.name, vals);
        }
    }

    void prepare(double sampleRate, int maxBlockSize) override
    {
        (void)maxBlockSize;
        sr_ = (float)sampleRate;

        // Allocate all delay/ring buffers HERE only
        const int ringSamples = (int)(sampleRate * 0.16) + 64;
        subRing_.prepare(ringSamples);
        hiRing_.prepare(ringSamples);
        freeze_.prepare(sampleRate);
        analog_.prepare(sampleRate);
        mod_.prepare(sampleRate);
        shimmer_.prepare(sampleRate);

        for (int ch = 0; ch < 2; ++ch)
        {
            inDc_[ch].prepare(sampleRate, 10.0f);
            fuzzDc_[ch].prepare(sampleRate, 42.0f);
            subSplit1_[ch].setSampleRate(sampleRate);
            subSplit2_[ch].setSampleRate(sampleRate);
            hiSplit1_[ch].setSampleRate(sampleRate);
            hiSplit2_[ch].setSampleRate(sampleRate);
            subTone_[ch].setSampleRate(sampleRate);
            hiTone_[ch].setSampleRate(sampleRate);
            envSvf_[ch].setSampleRate(sampleRate);
            fuzzPreHp_[ch].setCutoff(120.0f, sampleRate);
            fuzzPreLp_[ch].setCutoff(3000.0f, sampleRate);
            hiAaLp_[ch].setCutoff(9000.0f, sampleRate);
            tiltLp_[ch].setCutoff(650.0f, sampleRate);
        }

        // Smoothers
        smVol_.setTime(15.0f, sampleRate);
        smSub2_.setTime(12.0f, sampleRate);
        smSub1_.setTime(12.0f, sampleRate);
        smOct1_.setTime(12.0f, sampleRate);
        smHarm_.setTime(12.0f, sampleRate);
        smDry_.setTime(12.0f, sampleRate);
        smMix_.setTime(12.0f, sampleRate);
        smDrive_.setTime(15.0f, sampleRate);
        smModDepth_.setTime(18.0f, sampleRate);
        smShimmer_.setTime(20.0f, sampleRate);
        smShimTime_.setTime(40.0f, sampleRate);
        smEnvMix_.setTime(18.0f, sampleRate);

        gateAtk_ = onePoleCoeff(2.0f, sampleRate);
        gateRel_ = onePoleCoeff(45.0f, sampleRate);
        envAtk_  = onePoleCoeff(2.5f, sampleRate);
        swellFastAtk_ = onePoleCoeff(2.0f, sampleRate);
        swellFastRel_ = onePoleCoeff(45.0f, sampleRate);
        swellGainSm_.setTime(5.0f, sampleRate);

        reset();
    }

    void reset() override
    {
        subRing_.reset();
        hiRing_.reset();
        polySub2_.reset();
        polySub1_.reset();
        polyOct1_.reset();
        polyHarm_.reset();
        freeze_.reset();
        analog_.reset();
        mod_.reset();
        shimmer_.reset();
        scoopEq_.reset();

        for (int ch = 0; ch < 2; ++ch)
        {
            inDc_[ch].reset();
            fuzzDc_[ch].reset();
            subSplit1_[ch].reset();
            subSplit2_[ch].reset();
            hiSplit1_[ch].reset();
            hiSplit2_[ch].reset();
            subTone_[ch].reset();
            hiTone_[ch].reset();
            envSvf_[ch].reset();
            fuzzPreHp_[ch].reset();
            fuzzPreLp_[ch].reset();
            hiAaLp_[ch].reset();
            tiltLp_[ch].reset();
        }

        gateEnv_ = 0.0f;
        gateGain_ = 0.0f;
        dynEnv_ = 0.0f;
        swellFast_ = 0.0f;
        swellSlow_ = 0.0f;
        swellGainSm_.snap(1.0f);
        svfTick_ = 0;

        smVol_.snap(dbToGain(get(kVolume)));
        smSub2_.snap(get(kSub2) * 0.01f);
        smSub1_.snap(get(kSub1) * 0.01f);
        smOct1_.snap(get(kOct1) * 0.01f);
        smHarm_.snap(get(kHarm) * 0.01f);
        smDry_.snap(get(kDry) * 0.01f);
        smMix_.snap(get(kMix) * 0.01f);
        smDrive_.snap(get(kDrive) * 0.01f);
        smModDepth_.snap(get(kModDepth) * 0.01f);
        smShimmer_.snap(get(kShimmer) * 0.01f);
        smShimTime_.snap(get(kShimTime));
        smEnvMix_.snap(0.0f);
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int numFrames = ctx.numFrames;
        const int numOut = mpc::clamp(ctx.numOutputs, 0, 2);
        if (numFrames <= 0 || numOut <= 0) return;

        // ---- Block-rate parameter snapshot ----
        const int   engine    = mpc::clamp(getInt(kEngine), 0, 4);
        const int   harmIdx   = mpc::clamp(getInt(kHarmInt), 0, 5);
        const float subShape  = get(kSubShape) * 0.01f;
        const float subToneHz = get(kSubTone);
        const float hiToneHz  = get(kHiTone);
        const float detuneCt  = get(kDetune);
        const float swellMs   = get(kSwell);
        const float width     = get(kWidth) * 0.01f;
        const float reso      = get(kResonance) * 0.01f;
        const float envFilt   = get(kEnvFilt) * 0.01f;
        const float envDecMs  = get(kEnvDecay);
        const float tiltDb    = get(kTilt);
        const float fuzzBias  = get(kFuzzBias) * 0.01f;
        const float fuzzScoop = get(kFuzzScoop) * 0.01f;
        const float gateThresh = dbToGain(get(kGate));
        const bool  subMono   = getBool(kSubMono);
        const int   rangeMode = mpc::clamp(getInt(kRange), 0, 3);
        const float tight01   = get(kTightness) * 0.01f;
        const float glideMs   = get(kGlide);
        const float fineCt    = get(kFine);
        const int   modMode   = mpc::clamp(getInt(kModMode), 0, 3);
        const int   modSync   = mpc::clamp(getInt(kModSync), 0, 5);
        const float shimToneHz = get(kShimTone);
        const bool  freezeOn  = getBool(kFreeze);

        // Smooth targets
        smVol_.setTarget(dbToGain(get(kVolume)));
        smSub2_.setTarget(get(kSub2) * 0.01f);
        smSub1_.setTarget(get(kSub1) * 0.01f);
        smOct1_.setTarget(get(kOct1) * 0.01f);
        smHarm_.setTarget(get(kHarm) * 0.01f);
        smDry_.setTarget(get(kDry) * 0.01f);
        smMix_.setTarget(get(kMix) * 0.01f);
        smDrive_.setTarget(get(kDrive) * 0.01f);
        smModDepth_.setTarget(get(kModDepth) * 0.01f);
        smShimmer_.setTarget(get(kShimmer) * 0.01f);
        smShimTime_.setTarget(get(kShimTime));

        const bool useEnvSvf = (std::fabs(envFilt) > 0.015f) || (reso > 0.16f);
        smEnvMix_.setTarget(useEnvSvf ? 1.0f : 0.0f);

        // Block-rate filter & tracking coefficients
        analog_.updateBlock(tight01, subShape, envDecMs, glideMs);
        shimmer_.setTone(shimToneHz);

        const float envRelCoeff = onePoleCoeff(envDecMs, sr_);
        const float swellSlowAtk = swellMs > 1.0f ? onePoleCoeff(swellMs, sr_) : 1.0f;

        // Range crossover filters
        if (rangeMode != kRangeFull)
        {
            const float subCut = (rangeMode == kRangeLow250) ? 250.0f
                               : (rangeMode == kRangeLow450) ? 450.0f : 320.0f;
            for (int ch = 0; ch < 2; ++ch)
            {
                subSplit1_[ch].set(subCut, 0.12f);
                subSplit2_[ch].set(subCut, 0.12f);
                if (rangeMode == kRangeSplit)
                {
                    hiSplit1_[ch].set(220.0f, 0.12f);
                    hiSplit2_[ch].set(220.0f, 0.12f);
                }
            }
        }

        // Sub & High Tone filters
        for (int ch = 0; ch < 2; ++ch)
        {
            subTone_[ch].set(subToneHz, 0.10f);
            hiTone_[ch].set(hiToneHz, 0.08f);
        }

        // Post-fuzz mid scoop EQ (active in Fuzz or when Drive > 18%)
        const bool useScoop = (fuzzScoop > 0.01f) && (engine == kEngFuzz || get(kDrive) > 18.0f);
        if (useScoop)
        {
            const float cutDb = -13.5f * fuzzScoop * (engine == kEngFuzz ? 1.0f : 0.65f);
            scoopEq_.setCoeffs(BiquadCoeffs::peak(sr_, 720.0f, 1.05f, cutDb));
        }

        // Tilt EQ gains around 650 Hz
        const float tiltLowGain = dbToGain(-tiltDb * 0.55f);
        const float tiltHiGain  = dbToGain(+tiltDb * 0.55f);

        // Modulation rate (free or tempo-synced)
        float modRateHz = get(kModRate);
        if (modSync > 0)
            modRateHz = beatsToHz(kModSyncBeats[modSync], ctx.transport.bpm);

        // Pitch ratios for Poly & Synth voices
        const float fineRatio = centsToRatio(fineCt);
        const float detRatioL = centsToRatio(-0.5f * detuneCt);
        const float detRatioR = centsToRatio(+0.5f * detuneCt);
        const bool  detuneOff = (detuneCt < 0.25f);
        const float harmBase  = kHarmRatios[harmIdx];
        // For Unison Detune choice (harmIdx == 5), give an organic minimum chorus offset
        const float harmDetL  = (harmIdx == 5) ? centsToRatio(-std::max(10.0f, detuneCt * 0.85f)) : detRatioL;
        const float harmDetR  = (harmIdx == 5) ? centsToRatio(+std::max(10.0f, detuneCt * 0.85f)) : detRatioR;
        const bool  harmLock  = (harmIdx != 5) && detuneOff;

        // Grain window length from Tightness: 48 ms (smooth) -> 18 ms (tight)
        const float grainHi   = msToSamples(lerp(48.0f, 18.0f, tight01), sr_);
        const float grainSub1 = msToSamples(lerp(56.0f, 22.0f, tight01), sr_);
        const float grainSub2 = msToSamples(lerp(72.0f, 28.0f, tight01), sr_);

        const bool hiNeedsAa = (harmIdx == 1 || harmIdx == 2); // +2 Oct / +12th anti-alias
        // Base cutoff for resonant SVF: tracks Hi Tone when Env Filt=0; starts warm for +Env sweep, bright for -Env duck
        const float absEnvFilt = std::fabs(envFilt);
        const float baseEnvCut = (envFilt >= 0.0f)
            ? clamp(hiToneHz * lerp(0.95f, 0.12f, absEnvFilt), 150.0f, 14000.0f)
            : clamp(hiToneHz * 0.90f, 350.0f, 14000.0f);

        // Determine which polyphonic voices are needed this block
        const bool needPolySub2 = (engine == kEngPoly) && (smSub2_.value() > 0.001f || smSub2_.target() > 0.001f);
        const bool needPolySub1 = (engine == kEngPoly) && (smSub1_.value() > 0.001f || smSub1_.target() > 0.001f);
        const bool needPolyOct1 = (engine == kEngPoly || engine == kEngHybrid) && (smOct1_.value() > 0.001f || smOct1_.target() > 0.001f);
        const bool needPolyHarm = (engine == kEngPoly || engine == kEngHybrid || engine == kEngFuzz) && (smHarm_.value() > 0.001f || smHarm_.target() > 0.001f);
        const bool needRings    = needPolySub2 || needPolySub1 || needPolyOct1 || needPolyHarm;
        const bool needAnalog   = (engine != kEngPoly);

        const float* inPtrL = (ctx.inputs && ctx.numInputs > 0) ? ctx.inputs[0] : nullptr;
        const float* inPtrR = (ctx.inputs && ctx.numInputs > 1) ? ctx.inputs[1] : inPtrL;
        float* outPtrL = ctx.outputs[0];
        float* outPtrR = (numOut > 1) ? ctx.outputs[1] : nullptr;

        for (int i = 0; i < numFrames; ++i)
        {
            const float rawL = inPtrL ? inPtrL[i] : 0.0f;
            const float rawR = inPtrR ? inPtrR[i] : rawL;
            const float dryL = inDc_[0].process(rawL);
            const float dryR = inDc_[1].process(rawR);

            // Smooth parameters
            const float volGain  = smVol_.process();
            const float lvSub2   = smSub2_.process();
            const float lvSub1   = smSub1_.process();
            const float lvOct1   = smOct1_.process();
            const float lvHarm   = smHarm_.process();
            const float lvDry    = smDry_.process();
            const float mix      = smMix_.process();
            const float drive01  = smDrive_.process();
            const float modDepth = smModDepth_.process();
            const float shimAmt  = smShimmer_.process();
            const float shimTime = smShimTime_.process();
            const float envMix   = smEnvMix_.process();

            // Freeze feeds the wet octaver chain while live dry passes cleanly
            float srcL, srcR;
            freeze_.process(dryL, dryR, freezeOn, hann_, srcL, srcR);
            const float srcMono = 0.5f * (srcL + srcR);
            const float absSrc  = std::fabs(srcMono);

            // Dynamics & noise gate
            gateEnv_ += (absSrc > gateEnv_ ? gateAtk_ : gateRel_) * (absSrc - gateEnv_);
            const float targetGate = (gateEnv_ >= gateThresh)
                ? 1.0f
                : clamp(gateEnv_ / std::max(1.0e-5f, gateThresh), 0.0f, 1.0f);
            gateGain_ += (targetGate > gateGain_ ? gateAtk_ : gateRel_) * (targetGate - gateGain_);

            dynEnv_ += (absSrc > dynEnv_ ? envAtk_ : envRelCoeff) * (absSrc - dynEnv_);

            // POG2-style Attack Swell on wet voices
            float swellGain = 1.0f;
            if (swellMs > 1.0f && !freezeOn)
            {
                const float prevFast = swellFast_;
                swellFast_ += (absSrc > swellFast_ ? swellFastAtk_ : swellFastRel_) * (absSrc - swellFast_);
                // Detect fresh note onset after a dip
                if (swellFast_ > prevFast * 1.40f + 0.012f && swellSlow_ > 0.35f * swellFast_)
                    swellSlow_ *= 0.20f;
                swellSlow_ += (swellFast_ > swellSlow_ ? swellSlowAtk : swellFastRel_) * (swellFast_ - swellSlow_);
                const float rawSwell = clamp(swellSlow_ / (swellFast_ + 1.0e-4f), 0.0f, 1.0f);
                swellGainSm_.setTarget(rawSwell);
                swellGain = swellGainSm_.process();
            }
            else
            {
                swellGainSm_.setTarget(1.0f);
                swellGain = swellGainSm_.process();
            }

            // Boss OC-5 style Range Routing
            float subInL = srcL, subInR = srcR;
            float hiInL  = srcL, hiInR  = srcR;
            if (rangeMode != kRangeFull)
            {
                subInL = subSplit2_[0].process(subSplit1_[0].process(srcL, SVF::Mode::Lowpass), SVF::Mode::Lowpass);
                subInR = subSplit2_[1].process(subSplit1_[1].process(srcR, SVF::Mode::Lowpass), SVF::Mode::Lowpass);
                if (rangeMode == kRangeSplit)
                {
                    hiInL = hiSplit2_[0].process(hiSplit1_[0].process(srcL, SVF::Mode::Highpass), SVF::Mode::Highpass);
                    hiInR = hiSplit2_[1].process(hiSplit1_[1].process(srcR, SVF::Mode::Highpass), SVF::Mode::Highpass);
                }
            }
            const float subInMono = 0.5f * (subInL + subInR);
            const float hiInMono  = 0.5f * (hiInL  + hiInR);

            // Feed polyphonic ring buffers if any poly voice is active
            if (needRings)
            {
                subRing_.write(subInL, subInR);
                const float hWriteL = hiNeedsAa ? hiAaLp_[0].process(hiInL) : hiInL;
                const float hWriteR = hiNeedsAa ? hiAaLp_[1].process(hiInR) : hiInR;
                hiRing_.write(hWriteL, hWriteR);
            }

            // Voice accumulators
            float s2L = 0.0f, s2R = 0.0f;
            float s1L = 0.0f, s1R = 0.0f;
            float o1L = 0.0f, o1R = 0.0f;
            float hmL = 0.0f, hmR = 0.0f;

            // Analog tracker (runs for Analog, Fuzz, Hybrid, Synth)
            // Pass single channel (subInL) on stereo inputs to prevent comb-filtering cancellations
            float anSub2 = 0.0f, anSub1 = 0.0f, anRinger = 0.0f;
            if (needAnalog)
            {
                const float trackerSub = (ctx.numInputs > 1) ? subInL : subInMono;
                analog_.tickTracker(trackerSub, hiInMono, subShape, gateGain_, anSub2, anSub1, anRinger);
            }

            // ---- Engine Dispatch ----
            if (engine == kEngAnalog)
            {
                s2L = s2R = anSub2;
                s1L = s1R = anSub1;
                o1L = o1R = anRinger;
                if (lvHarm > 0.001f)
                    analog_.tickSynthVoice(3, harmBase, fineRatio, harmDetL, harmDetR,
                                           clamp(subShape * 0.65f, 0.0f, 1.0f), gateGain_, hmL, hmR);
            }
            else if (engine == kEngPoly)
            {
                if (needPolySub2)
                    polySub2_.process(subRing_, hann_, 0.25f * fineRatio, 0.25f * fineRatio, grainSub2, true, s2L, s2R);
                if (needPolySub1)
                    polySub1_.process(subRing_, hann_, 0.50f * fineRatio, 0.50f * fineRatio, grainSub1, true, s1L, s1R);
                if (needPolyOct1)
                    polyOct1_.process(hiRing_, hann_, 2.0f * fineRatio * detRatioL, 2.0f * fineRatio * detRatioR, grainHi, detuneOff, o1L, o1R);
                if (needPolyHarm)
                    polyHarm_.process(hiRing_, hann_, harmBase * fineRatio * harmDetL, harmBase * fineRatio * harmDetR, grainHi, harmLock, hmL, hmR);

                // In Poly mode, Sub Shape adds warm even/odd harmonic sub thickness
                if (subShape > 0.01f)
                {
                    const float sg = 1.0f + subShape * 2.8f;
                    const float inv = 1.0f / fastTanh(sg);
                    s1L = fastTanh(s1L * sg) * inv;
                    s1R = fastTanh(s1R * sg) * inv;
                    s2L = fastTanh(s2L * sg) * inv;
                    s2R = fastTanh(s2R * sg) * inv;
                }
                // Gate poly subs gently so idle silence stays spotless
                s2L *= gateGain_; s2R *= gateGain_;
                s1L *= gateGain_; s1R *= gateGain_;
                o1L *= gateGain_; o1R *= gateGain_;
                hmL *= gateGain_; hmR *= gateGain_;
            }
            else if (engine == kEngFuzz)
            {
                // MXR Blue Box CMOS Sub-Fuzz (-2 and -1) — gain-matched to other engines
                const float cmosGain = 2.0f + drive01 * 8.5f + subShape * 5.0f;
                // Negative Fuzz Bias creates starved velcro sputter gate!
                const float velcroThresh = fuzzBias < -0.05f ? (-fuzzBias * 0.14f) : 0.0f;
                const float velcroGate = (analog_.env() > velcroThresh)
                    ? 1.0f
                    : clamp(analog_.env() / std::max(1.0e-4f, velcroThresh), 0.0f, 1.0f);
                const float fzSub2 = fastTanh((anSub2 + 0.10f * fuzzBias * analog_.env()) * cmosGain) * 0.44f * velcroGate;
                const float fzSub1 = fastTanh((anSub1 + 0.10f * fuzzBias * analog_.env()) * cmosGain) * 0.44f * velcroGate;
                s2L = s2R = fzSub2;
                s1L = s1R = fzSub1;

                // Tycobrahe Octavia Full-Wave Diode Rectifier (+1 Oct Fuzz)
                // Wide 120Hz..3kHz focus lets bass & guitar fundamentals double strongly!
                const float octGain = 2.5f + drive01 * 14.0f;
                const float biasDC  = fuzzBias * 0.14f;
                const float knee    = 1.0e-4f;
                const float baseRef = std::sqrt(biasDC * biasDC + knee);
                const float bpL = fuzzPreLp_[0].process(fuzzPreHp_[0].process(hiInL));
                const float bpR = fuzzPreLp_[1].process(fuzzPreHp_[1].process(hiInR));
                const float rL  = std::sqrt((bpL * octGain + biasDC) * (bpL * octGain + biasDC) + knee) - baseRef;
                const float rR  = std::sqrt((bpR * octGain + biasDC) * (bpR * octGain + biasDC) + knee) - baseRef;
                o1L = fastTanh(fuzzDc_[0].process(rL) * 1.9f) * 0.60f * gateGain_ * velcroGate;
                o1R = fastTanh(fuzzDc_[1].process(rR) * 1.9f) * 0.60f * gateGain_ * velcroGate;

                // Super-Fuzz Intermod Harm voice
                if (needPolyHarm)
                {
                    polyHarm_.process(hiRing_, hann_, harmBase * fineRatio * harmDetL, harmBase * fineRatio * harmDetR, grainHi, harmLock, hmL, hmR);
                    const float hg = 2.4f + drive01 * 9.5f;
                    hmL = fastTanh((hmL + 0.12f * hiInL) * hg) * 0.48f * gateGain_ * velcroGate;
                    hmR = fastTanh((hmR + 0.12f * hiInR) * hg) * 0.48f * gateGain_ * velcroGate;
                }
            }
            else if (engine == kEngHybrid)
            {
                // Zero-latency Analog OC-2 Subs + Crystal Polyphonic POG Uppers!
                s2L = s2R = anSub2;
                s1L = s1R = anSub1;
                if (needPolyOct1)
                    polyOct1_.process(hiRing_, hann_, 2.0f * fineRatio * detRatioL, 2.0f * fineRatio * detRatioR, grainHi, detuneOff, o1L, o1R);
                if (needPolyHarm)
                    polyHarm_.process(hiRing_, hann_, harmBase * fineRatio * harmDetL, harmBase * fineRatio * harmDetR, grainHi, harmLock, hmL, hmR);
                o1L *= gateGain_; o1R *= gateGain_;
                hmL *= gateGain_; hmR *= gateGain_;
            }
            else // kEngSynth — Tracked PolyBLEP Octa-Synth (Deep Impact / SYB-3)
            {
                if (lvSub2 > 0.001f)
                    analog_.tickSynthVoice(0, 0.25f, fineRatio, 1.0f, 1.0f, subShape * 0.85f, gateGain_, s2L, s2R);
                if (lvSub1 > 0.001f)
                    analog_.tickSynthVoice(1, 0.50f, fineRatio, detRatioL, detRatioR, subShape, gateGain_, s1L, s1R);
                if (lvOct1 > 0.001f)
                    analog_.tickSynthVoice(2, 2.00f, fineRatio, detRatioL, detRatioR, subShape, gateGain_, o1L, o1R);
                if (lvHarm > 0.001f)
                    analog_.tickSynthVoice(3, harmBase, fineRatio, harmDetL, harmDetR, subShape, gateGain_, hmL, hmR);
            }

            // ---- Dual-Bus Mix, Tone & Stereo Imaging ----
            const float voiceScale = 0.72f;
            float subBusL = (s2L * lvSub2 + s1L * lvSub1) * voiceScale;
            float subBusR = (s2R * lvSub2 + s1R * lvSub1) * voiceScale;
            if (subMono)
            {
                const float m = 0.5f * (subBusL + subBusR);
                subBusL = subBusR = m;
            }
            subBusL = subTone_[0].process(subBusL, SVF::Mode::Lowpass);
            subBusR = subTone_[1].process(subBusR, SVF::Mode::Lowpass);

            // Upper bus with gentle stereo voice fan when Width > 100%
            const float fan = clamp(width - 1.0f, 0.0f, 1.0f) * 0.28f;
            float hiBusL = (o1L * lvOct1 * (1.0f + fan) + hmL * lvHarm * (1.0f - fan)) * voiceScale;
            float hiBusR = (o1R * lvOct1 * (1.0f - fan) + hmR * lvHarm * (1.0f + fan)) * voiceScale;
            hiBusL = hiTone_[0].process(hiBusL, SVF::Mode::Lowpass);
            hiBusR = hiTone_[1].process(hiBusR, SVF::Mode::Lowpass);

            // M/S Width on upper bus
            const float hiMid  = 0.5f * (hiBusL + hiBusR);
            const float hiSide = 0.5f * (hiBusL - hiBusR) * width;
            hiBusL = hiMid + hiSide;
            hiBusR = hiMid - hiSide;

            // Combine Wet Bus & apply Attack Swell
            float wetL = (subBusL + hiBusL) * swellGain;
            float wetR = (subBusR + hiBusR) * swellGain;

            // Warm Overdrive (in non-Fuzz modes; Fuzz already drove its stages hard)
            if (engine != kEngFuzz && drive01 > 0.005f)
            {
                const float dg = 1.0f + drive01 * 5.5f;
                const float asym = fuzzBias * 0.12f * drive01;
                const float comp = 1.0f / (1.0f + drive01 * 0.75f);
                wetL = (fastTanh((wetL + asym) * dg) - fastTanh(asym * dg)) * comp;
                wetR = (fastTanh((wetR + asym) * dg) - fastTanh(asym * dg)) * comp;
            }

            // Classic Post-Fuzz 700 Hz Mid Scoop
            if (useScoop)
                scoopEq_.process(wetL, wetR);

            // Mu-Tron / Synth Resonant Envelope Filter (coeff update every 8 samples)
            if (envMix > 0.001f)
            {
                if ((svfTick_++ & 7) == 0)
                {
                    const float envNorm = clamp(dynEnv_ * 3.8f, 0.0f, 1.0f);
                    const float octShift = envFilt * 4.2f * envNorm;
                    const float cutHz = clamp(baseEnvCut * std::pow(2.0f, octShift), 85.0f, 15000.0f);
                    const float rClamp = clamp(reso, 0.0f, 0.88f);
                    envSvf_[0].set(cutHz, rClamp);
                    envSvf_[1].set(cutHz, rClamp);
                }
                const float fL = envSvf_[0].process(wetL, SVF::Mode::Lowpass);
                const float fR = envSvf_[1].process(wetR, SVF::Mode::Lowpass);
                wetL = wetL + envMix * (fL - wetL);
                wetR = wetR + envMix * (fR - wetR);
            }

            // Wet Tilt EQ
            if (std::fabs(tiltDb) > 0.05f)
            {
                const float loL = tiltLp_[0].process(wetL);
                const float loR = tiltLp_[1].process(wetR);
                wetL = loL * tiltLowGain + (wetL - loL) * tiltHiGain;
                wetR = loR * tiltLowGain + (wetR - loR) * tiltHiGain;
            }

            // 4-Mode Stereo Modulation (Chorus / Leslie Rotary / Vibrato / Tremolo)
            if (modDepth > 0.001f)
                mod_.process(modMode, modRateHz, modDepth, wetL, wetR);

            // Diffused Octave-Up Shimmer Cloud
            if (shimAmt > 0.001f)
            {
                const float sInL = hiBusL * swellGain + 0.25f * wetL;
                const float sInR = hiBusR * swellGain + 0.25f * wetR;
                float shL, shR;
                shimmer_.process(sInL, sInR, shimAmt, shimTime, hann_, shL, shR);
                wetL += shL;
                wetR += shR;
            }

            // Final Mix, Master Volume & Transparent Ceiling
            const float mixedL = dryL * lvDry + wetL;
            const float mixedR = dryR * lvDry + wetR;
            const float outL = softCeil(lerp(dryL, mixedL, mix) * volGain);
            const float outR = softCeil(lerp(dryR, mixedR, mix) * volGain);

            outPtrL[i] = sanitize(outL);
            if (outPtrR) outPtrR[i] = sanitize(outR);
        }
    }

    void parameterChanged(int index, float plainValue) override
    {
        if (applyingMacros_) return;

        // Preset / state chunk load: record exact clean baseline without triggering macro cascade
        if (isBulkLoading())
        {
            if (index >= 0 && index < kNumBaseParams)
                baseParams_[index] = plainValue;
            return;
        }

        // Param 0 (Volume) is nudged on load — strictly side-effect free!
        if (index == kVolume)
        {
            baseParams_[kVolume] = clamp(plainValue - macroDelta(kVolume), -24.0f, 12.0f);
            return;
        }

        // Direct user edit on base parameter: back-solve baseline so returning macros to 0% keeps edit
        if (index > 0 && index < kNumBaseParams)
        {
            const float base = isLogMacroParam(index)
                ? (plainValue / std::max(1.0e-6f, macroScale(index)))
                : (plainValue - macroDelta(index));
            baseParams_[index] = clampParam(index, base);
            return;
        }

        // Macro edit (36..43): apply combined non-destructive delta across baseParams_
        if (index >= kFirstMacro && index < kNumParams)
        {
            applyMacros();
            if (prepared_) requestDisplayUpdate();
        }
    }

    void saveExtraState(std::vector<uint8_t>& out) override
    {
        // Magic "OCTB" + uint32 count (36) + 36 IEEE-754 floats (macro baseline)
        out.clear();
        out.reserve(8 + kNumBaseParams * 4);
        const char magic[4] = {'O', 'C', 'T', 'B'};
        out.insert(out.end(), magic, magic + 4);
        uint32_t count = (uint32_t)kNumBaseParams;
        for (int b = 0; b < 4; ++b) out.push_back((uint8_t)((count >> (8 * b)) & 0xFF));
        for (int k = 0; k < kNumBaseParams; ++k)
        {
            uint32_t bits = 0;
            std::memcpy(&bits, &baseParams_[k], 4);
            for (int b = 0; b < 4; ++b) out.push_back((uint8_t)((bits >> (8 * b)) & 0xFF));
        }
    }

    void loadExtraState(const uint8_t* data, size_t size) override
    {
        if (!data || size < 8 || std::memcmp(data, "OCTB", 4) != 0) return;
        uint32_t count = 0;
        for (int b = 0; b < 4; ++b) count |= (uint32_t)data[4 + b] << (8 * b);
        if (count > (uint32_t)kNumBaseParams || size < 8 + (size_t)count * 4) return;
        for (uint32_t k = 0; k < count; ++k)
        {
            uint32_t bits = 0;
            for (int b = 0; b < 4; ++b) bits |= (uint32_t)data[8 + k * 4 + b] << (8 * b);
            float v = 0.0f;
            std::memcpy(&v, &bits, 4);
            if (std::isfinite(v)) baseParams_[k] = clampParam((int)k, v);
        }
    }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name         = "Octaver";
        info.vendor       = "PhilippeBack";
        info.uniqueId     = MPC_FOURCC(kUid[0], kUid[1], kUid[2], kUid[3]);
        info.version      = 1100;   // 1.1.0.0 — Space: 1999 Macros Edition
        info.isInstrument = false;
        info.numInputs    = 2;
        info.numOutputs   = 2;
        info.tailSamples  = 66150;  // ~1.5 s tail for Shimmer trails
        return info;
    }

    static float clampParam(int idx, float v)
    {
        switch (idx)
        {
            case kVolume:    return clamp(v, -24.0f, 12.0f);
            case kSub2:
            case kSub1:
            case kOct1:
            case kHarm:
            case kSubShape:
            case kDrive:
            case kDry:
            case kMix:
            case kFuzzScoop:
            case kTightness:
            case kModDepth:  return clamp(v, 0.0f, 100.0f);
            case kSubTone:   return clamp(v, 80.0f, 2500.0f);
            case kHiTone:    return clamp(v, 800.0f, 16000.0f);
            case kDetune:    return clamp(v, 0.0f, 50.0f);
            case kSwell:     return clamp(v, 0.0f, 500.0f);
            case kWidth:     return clamp(v, 0.0f, 200.0f);
            case kResonance: return clamp(v, 0.0f, 90.0f);
            case kEnvFilt:
            case kFuzzBias:  return clamp(v, -100.0f, 100.0f);
            case kEnvDecay:  return clamp(v, 20.0f, 600.0f);
            case kTilt:      return clamp(v, -6.0f, 6.0f);
            case kGate:      return clamp(v, -80.0f, -20.0f);
            case kGlide:     return clamp(v, 0.0f, 250.0f);
            case kFine:      return clamp(v, -50.0f, 50.0f);
            case kModRate:   return clamp(v, 0.1f, 10.0f);
            case kShimmer:   return clamp(v, 0.0f, 85.0f);
            case kShimTime:  return clamp(v, 20.0f, 400.0f);
            case kShimTone:  return clamp(v, 800.0f, 14000.0f);
            case kFreeze:
            case kSubMono:   return v >= 0.5f ? 1.0f : 0.0f;
            default:         return v;
        }
    }

    static bool isLogMacroParam(int idx)
    {
        return idx == kSubTone || idx == kHiTone || idx == kEnvDecay ||
               idx == kModRate || idx == kShimTime;
    }

    // Returns multiplicative (octave/log) macro scale for frequency/time parameters
    float macroScale(int idx) const
    {
        const float mSub    = get(kMacroSub)    * 0.01f;
        const float mUpper  = get(kMacroUpper)  * 0.01f;
        const float mFilt   = get(kMacroFilt)   * 0.01f;
        const float mSwell  = get(kMacroSwell)  * 0.01f;
        const float mRotary = get(kMacroRotary) * 0.01f;
        const float mSpace  = get(kMacroSpace)  * 0.01f;
        const float mStasis = get(kMacroStasis) * 0.01f;

        switch (idx)
        {
            case kSubTone:
                return std::pow(2.0f, (mSub >= 0.0f ? -0.65f : -1.0f) * mSub);
            case kHiTone:
                return std::pow(2.0f, (mUpper >= 0.0f ? 1.1f : 1.0f) * mUpper + (mFilt < 0.0f ? 0.65f * mFilt : 0.0f));
            case kEnvDecay:
                return std::pow(2.0f, 0.68f * std::max(0.0f, mFilt) + (mSwell < 0.0f ? 1.0f * mSwell : 0.0f));
            case kModRate:
                return std::pow(2.0f, 2.0f * std::max(0.0f, mRotary));
            case kShimTime:
                return std::pow(2.0f, 0.85f * std::max(0.0f, mSpace) + 0.45f * std::max(0.0f, mStasis));
            default:
                return 1.0f;
        }
    }

    // Returns additive macro delta for parameter idx based on current macro positions (-1..+1)
    float macroDelta(int idx) const
    {
        const float mSub    = get(kMacroSub)    * 0.01f;
        const float mUpper  = get(kMacroUpper)  * 0.01f;
        const float mFuzz   = get(kMacroFuzz)   * 0.01f;
        const float mFilt   = get(kMacroFilt)   * 0.01f;
        const float mSwell  = get(kMacroSwell)  * 0.01f;
        const float mRotary = get(kMacroRotary) * 0.01f;
        const float mSpace  = get(kMacroSpace)  * 0.01f;
        const float mStasis = get(kMacroStasis) * 0.01f;

        const float posSub  = mSub  > 0.0f ? mSub  : 0.0f;
        const float posFuzz = mFuzz > 0.0f ? mFuzz : 0.0f;
        const float posRot  = mRotary > 0.0f ? mRotary : 0.0f;
        const float negRot  = mRotary < 0.0f ? -mRotary : 0.0f;

        switch (idx)
        {
            // Auto-level compensation when slamming SUB THRUST or REACTOR
            case kVolume:    return -2.4f * posFuzz - 0.8f * posSub;
            case kSub2:      return (mSub >= 0.0f ? 55.0f : 70.0f) * mSub;
            case kSub1:      return (mSub >= 0.0f ? 45.0f : 60.0f) * mSub;
            case kOct1:      return (mUpper >= 0.0f ? 55.0f : 65.0f) * mUpper;
            case kHarm:      return (mUpper >= 0.0f ? 50.0f : 65.0f) * mUpper;
            case kSubShape:  return 30.0f * mSub + (mFuzz >= 0.0f ? 55.0f : 45.0f) * mFuzz;
            case kDrive:     return (mFuzz >= 0.0f ? 65.0f : 50.0f) * mFuzz + 18.0f * std::max(0.0f, mFilt) + 14.0f * posRot;
            case kDetune:    return 16.0f * std::max(0.0f, mSwell) + 30.0f * mSpace - 20.0f * negRot;
            case kSwell:     return (mSwell >= 0.0f ? 340.0f : 300.0f) * mSwell;
            case kDry:       return (mSwell >= 0.0f ? -55.0f : -30.0f) * mSwell - 35.0f * std::max(0.0f, mStasis);
            case kWidth:     return 55.0f * std::max(0.0f, mUpper) + 55.0f * posRot + (mSpace >= 0.0f ? 85.0f : 95.0f) * mSpace + 50.0f * std::max(0.0f, mStasis);
            case kResonance: return (mFilt >= 0.0f ? 48.0f : 35.0f) * mFilt;
            case kEnvFilt:   return 75.0f * mFilt;
            case kTilt:      return -2.5f * mSub + 1.2f * mUpper;
            case kFuzzBias:  return 45.0f * posFuzz;
            case kFuzzScoop: return (mFuzz >= 0.0f ? 45.0f : 40.0f) * mFuzz;
            case kGate:      return mStasis < 0.0f ? -14.0f * mStasis : 0.0f;
            case kTightness: return -35.0f * mSwell - 25.0f * mSpace - 35.0f * std::min(0.0f, mStasis);
            case kModDepth:  return (mRotary >= 0.0f ? 78.0f : 70.0f) * mRotary;
            case kShimmer:   return 45.0f * mUpper + 38.0f * std::max(0.0f, mSwell) + (mSpace >= 0.0f ? 52.0f : 60.0f) * mSpace + (mStasis >= 0.0f ? 45.0f : 65.0f) * mStasis;
            default:         return 0.0f;
        }
    }

    void applyMacros()
    {
        static const int kTargets[] = {
            kVolume, kSub2, kSub1, kOct1, kHarm, kSubShape, kDrive,
            kSubTone, kHiTone, kDetune, kSwell, kDry, kWidth,
            kResonance, kEnvFilt, kEnvDecay, kTilt, kFuzzBias, kFuzzScoop,
            kGate, kTightness, kModRate, kModDepth, kShimmer, kShimTime
        };
        applyingMacros_ = true;
        for (int idx : kTargets)
        {
            const float raw = isLogMacroParam(idx)
                ? baseParams_[idx] * macroScale(idx)
                : baseParams_[idx] + macroDelta(idx);
            const float val = clampParam(idx, raw);
            set(idx, val);
        }
        // ROTARY macro >= +10% forces Rotary (1) & Free sync (0); otherwise restores baseline
        if (get(kMacroRotary) >= 10.0f)
        {
            set(kModMode, 1.0f);
            set(kModSync, 0.0f);
        }
        else
        {
            set(kModMode, baseParams_[kModMode]);
            set(kModSync, baseParams_[kModSync]);
        }
        // STASIS macro latches Freeze > +35%, forces Off < -25%, else baseline
        const float stasis = get(kMacroStasis);
        float frz = baseParams_[kFreeze];
        if (stasis >= 35.0f) frz = 1.0f;
        else if (stasis <= -25.0f) frz = 0.0f;
        set(kFreeze, frz);
        applyingMacros_ = false;
    }

    static constexpr char kUid[5] = "PsPJ";

    float baseParams_[kNumBaseParams] = {};
    bool  applyingMacros_ = false;

    float sr_ = 44100.0f;
    HannLut hann_;
    StereoRingBuffer subRing_, hiRing_;
    StereoPolyVoice polySub2_, polySub1_, polyOct1_, polyHarm_;
    FreezeLooper freeze_;
    AnalogEngine analog_;
    WetModulator mod_;
    ShimmerEngine shimmer_;

    DCBlocker inDc_[2], fuzzDc_[2];
    SVF subSplit1_[2], subSplit2_[2];
    SVF hiSplit1_[2], hiSplit2_[2];
    SVF subTone_[2], hiTone_[2];
    SVF envSvf_[2];
    OnePoleHP fuzzPreHp_[2];
    OnePoleLP fuzzPreLp_[2];
    OnePoleLP hiAaLp_[2], tiltLp_[2];
    StereoBiquad scoopEq_;

    Smoother smVol_, smSub2_, smSub1_, smOct1_, smHarm_, smDry_, smMix_;
    Smoother smDrive_, smModDepth_, smShimmer_, smShimTime_, smEnvMix_;
    Smoother swellGainSm_;

    float gateEnv_ = 0.0f, gateGain_ = 0.0f;
    float gateAtk_ = 0.01f, gateRel_ = 0.0005f;
    float dynEnv_ = 0.0f, envAtk_ = 0.01f;
    float swellFast_ = 0.0f, swellSlow_ = 0.0f;
    float swellFastAtk_ = 0.01f, swellFastRel_ = 0.0005f;
    int   svfTick_ = 0;
};

MPC_PLUGIN_ENTRY(Octaver)
