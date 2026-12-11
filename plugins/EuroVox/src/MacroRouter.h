#pragma once
#include <cstdint>

namespace eurovox {

static constexpr int kNumPresetParams     = 25; // 0: OutTrim, 1..4: Macros, 5..24: DSP
static constexpr int kFirstMacroParam     = 1;
static constexpr int kLastMacroParam      = 4;
static constexpr int kFirstDspParam       = 5;
static constexpr int kLastDspParam        = 24;
static constexpr int kFirstTelemetryParam = 25;
static constexpr int kNumTotalParams      = 29;

enum class MacroMode : uint8_t { None, Additive, ActiveProp };

struct MacroBinding {
    int8_t    macroParamIdx; // 1..4, or -1 if unbound
    MacroMode mode;
    float     weight;
};

// Indexed strictly by ParamIndex 0..24
static constexpr MacroBinding kMacroBindings[kNumPresetParams] = {
    {-1, MacroMode::None,        0.00f}, // 0:  Out Trim (Param 0 host-nudge safe)
    {-1, MacroMode::None,        0.00f}, // 1:  M:PRES
    {-1, MacroMode::None,        0.00f}, // 2:  M:WIDE
    {-1, MacroMode::None,        0.00f}, // 3:  M:GATE
    {-1, MacroMode::None,        0.00f}, // 4:  M:SPACE
    { 1, MacroMode::Additive,   +0.12f}, // 5:  HPF
    { 1, MacroMode::Additive,   +0.38f}, // 6:  AirExc
    { 1, MacroMode::Additive,   +0.18f}, // 7:  DeEss
    { 1, MacroMode::Additive,   +0.32f}, // 8:  Slam
    { 2, MacroMode::Additive,   +0.35f}, // 9:  MPitch
    { 2, MacroMode::Additive,   +0.45f}, // 10: Width
    { 2, MacroMode::ActiveProp, +0.50f}, // 11: MCRadio (continuous, zero deadzone)
    { 2, MacroMode::ActiveProp, +0.50f}, // 12: 12Bit   (continuous, zero deadzone)
    {-1, MacroMode::None,        0.00f}, // 13: GatePat (discrete)
    { 3, MacroMode::Additive,   +0.95f}, // 14: GateDpt
    { 3, MacroMode::Additive,   -0.25f}, // 15: GateSlw
    {-1, MacroMode::None,        0.00f}, // 16: Stutter (discrete)
    { 4, MacroMode::Additive,   +0.35f}, // 17: DlyMix
    { 4, MacroMode::Additive,   +0.30f}, // 18: HallDec
    { 4, MacroMode::Additive,   +0.40f}, // 19: HallMix
    { 4, MacroMode::Additive,   +0.30f}, // 20: DuckPmp
    {-1, MacroMode::None,        0.00f}, // 21: DlyDiv  (discrete)
    { 4, MacroMode::Additive,   +0.25f}, // 22: DlyFdbk
    {-1, MacroMode::None,        0.00f}, // 23: PreDly
    {-1, MacroMode::None,        0.00f}, // 24: GateRte (discrete)
};

inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

inline float macroBipolar(float macroNorm) {
    return (macroNorm - 0.5f) * 2.0f; // [-1.0, +1.0], 0.0 at neutral 0.5
}

inline float projectParamNorm(int idx, const float baseNorm[kNumPresetParams], float macroNorm) {
    if (idx < 0 || idx >= kNumPresetParams) return 0.0f;
    const auto& b = kMacroBindings[idx];
    const float base = baseNorm[idx];
    if (b.macroParamIdx < 0 || b.mode == MacroMode::None) return base;
    const float m = macroBipolar(macroNorm);
    if (b.mode == MacroMode::Additive) {
        return clamp01(base + b.weight * m);
    }
    // ActiveProp (Audit 2.1): strictly continuous on [0, 1]; base == 0 stays 0 identically.
    return clamp01(base * (1.0f + b.weight * m));
}

inline float inverseBaseNorm(int idx, float targetEffNorm, float macroNorm) {
    if (idx < 0 || idx >= kNumPresetParams) return clamp01(targetEffNorm);
    const auto& b = kMacroBindings[idx];
    if (b.macroParamIdx < 0 || b.mode == MacroMode::None) return clamp01(targetEffNorm);
    const float m = macroBipolar(macroNorm);
    if (b.mode == MacroMode::Additive) {
        return clamp01(targetEffNorm - b.weight * m);
    }
    const float scale = 1.0f + b.weight * m; // guaranteed in [0.5f, 1.5f]
    return clamp01(targetEffNorm / scale);
}

} // namespace eurovox
