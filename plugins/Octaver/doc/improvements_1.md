# Octaver Refinement 1 — Technical Notes

This document summarizes the DSP and macro adjustments implemented from [REFINEMENT_1.md](REFINEMENT_1.md) in [Octaver.cpp](../src/Octaver.cpp) and [OctaverDsp.h](../src/OctaverDsp.h). All `ParamIndex` assignments (`0..43`), `baseParams_` state layout, `saveExtraState` / `loadExtraState` chunk format (`OCTB`), and factory presets remain ABI- and state-compatible.

---

## 1. Logarithmic Macro Scaling & Macro Fixes (`Octaver.cpp`)

### Multiplicative Scaling for Frequency and Time Parameters

- **What changed:** Added `isLogMacroParam(int idx)` and `macroScale(int idx)` for `kSubTone`, `kHiTone`, `kEnvDecay`, `kModRate`, and `kShimTime`. Removed those five parameters from `macroDelta(int idx)`. Updated `applyMacros()` to compute `baseParams_[idx] * macroScale(idx)` and `parameterChanged()` to back-solve `baseParams_[index]` via `plainValue / std::max(1.0e-6f, macroScale(index))`.
- **Why it was needed:** Frequency cutoffs (`kSubTone`, `kHiTone`, `kModRate`) and decay/delay times (`kEnvDecay`, `kShimTime`) are perceived logarithmically (in octaves or musical ratios). Adding a fixed linear delta (e.g., `+4500 Hz` or `-400 Hz`) either barely moved high settings or clamped low settings to their floor (`80 Hz` / `800 Hz`). Scaling by `pow(2.0f, ...)` gives uniform, musical octave-based sweeps regardless of the user's baseline setting, and dividing by `macroScale()` preserves clean round-trip back-solving when a user edits a base parameter while macros are active.

### Macro Behaviour Corrections

- **`kFine` removed from `macroDelta()` and `kTargets[]`:**
  - *Why:* `SPACE WID` (`kMacroSpace`) previously added `+8.0f * mSpace` cents to `kFine`, detuning all shifted voices against the dry signal and creating unwanted pitch drift / beating when widening the stereo field.
- **`kFuzzBias` positive-only (`45.0f * posFuzz`):**
  - *Why:* Previously `45.0f * mFuzz` drove `kFuzzBias` negative when `FUZZ CORE` (`kMacroFuzz`) was turned below zero, unintentionally engaging the negative-bias velcro sputter gate (`fuzzBias < -0.05`) in `kEngFuzz`. Restricting to `posFuzz` keeps negative `FUZZ CORE` clean.
- **`kSwell` and `kDry` under `FREEZE PAD` (`kMacroStasis`):**
  - *Why:* Removing `+ 150.0f * std::max(0.0f, mStasis)` from `kSwell` eliminates dead code, because `process()` bypasses Swell whenever `freezeOn` is active (`swellMs > 1.0f && !freezeOn`). Appending `- 35.0f * std::max(0.0f, mStasis)` to `kDry` smoothly ducks the dry path so the signal sinks into the frozen drone pad as `FREEZE PAD` increases.
- **`kResonance` sign fix (`(mFilt >= 0.0f ? 48.0f : 35.0f) * mFilt`):**
  - *Why:* The previous formula `(mFilt >= 0.0f ? 48.0f : -35.0f) * mFilt` multiplied a negative constant by a negative `mFilt`, resulting in a positive resonance boost when `ENV WAH` (`kMacroFilt`) was turned negative. Using `35.0f * mFilt` for negative values reduces resonance as intended.
- **`kMacroRotary` mode and sync latching:**
  - *Why:* When `kMacroRotary >= 10.0f`, `applyMacros()` now forces `kModMode = 1` (Rotary) and `kModSync = 0` (Free), and restores `baseParams_[kModMode]` and `baseParams_[kModSync]` when below `10.0f`. This ensures turning up the `ROTARY` macro always engages a free-running Leslie rotary effect even if the preset defaulted to Chorus or tempo-synced modulation.

---

## 2. Eliminating Default Synth *Battement* (Beating) (`Octaver.cpp`)

- **Default `kDetune` set to `0.0f` ct (was `8.0f` ct):**
  - *Why:* An 8-cent stereo spread on the default preset introduced slow phase beating (*battement*) on steady synth chords and basses out of the box. Setting the default to `0.0f` keeps `detuneOff` (`detuneCt < 0.25f`) true by default so L/R stay phase-locked until the user dials in detune.
- **Just-intonation `kHarmRatios[6]`:**
  - *Why:* Equal-tempered ratios (`1.49830708f` for +5th, `2.99661415f` for +12th, `0.74915354f` for -4th, `0.33370996f` for Sub 5th) differ by ~2 cents from pure integer ratios (`3:2`, `3:1`, `3:4`, `1:3`). Against harmonic-rich synth oscillators, that 2-cent offset creates continuous beating between the shifted harmonic voice and the source's natural partials. Replacing them with `{ 1.50000000f, 4.00000000f, 3.00000000f, 0.75000000f, 0.33333333f, 1.00000000f }` locks the harmonic voice in phase with the source partials.
- **Single-channel feed into `analog_.tickTracker()` on stereo inputs:**
  - *Why:* Summing stereo L+R into `subInMono` before the analog flip-flop tracker caused cyclic zero-crossing cancellations when feeding chorused or stereo-detuned synths. Passing `subInL` when `ctx.numInputs > 1` gives the tracker a clean, un-cancelled waveform.

---

## 3. Tracker Hysteresis & Poly Grain Ripple (`OctaverDsp.h`)

- **`AnalogEngine::updateBlock` & `tickTracker`:**
  - *What changed:* Lowered the 4th-order pre-filter cutoff (`trackCut`) from `260–1050 Hz` to `180–220 Hz` (`180.0f + tightness01 * 40.0f`) and raised the Schmitt-trigger hysteresis floor from `0.0022f` to `0.003f` (`std::max(0.003f, 0.16f * env_)`).
  - *Why:* Upper partials and beating transients in synth/guitar signals could leak past a higher pre-filter cutoff and double-trigger the zero-crossing flip-flop. Tightening the 4th-order low-pass to `180–220 Hz` and raising the `env_`-scaled hysteresis floor keeps the divider locked to the fundamental.
- **`StereoPolyVoice::process` & `findBestOffset`:**
  - *What changed:* Clamped `searchMax` to `±64` samples (`clamp((int)(W * 0.10f), 16, 64)`) and added a 1-sample fine refinement pass (`[bestOff - 3, bestOff + 3]`) around the coarse step-4 normalized correlation peak.
  - *Why:* The previous step-4 search could leave up to 2 samples of phase error at each grain wrap, producing a periodic amplitude ripple at the Hann grain rate on steady synth tones. Refining the alignment to 1-sample precision minimizes phase mismatch across overlapping grains.

---

## Verification

- **Build (`python tools/build.py plugins/Octaver`):** 0 errors, 0 warnings across native (`octaver.dll`), 32-bit ARM (`octaver-arm32.so`), 64-bit ARM (`octaver-arm64.so`), `Plugin Skins/`, `version.xml`, and `validate.py`.
- **Host Simulator (`.sdk-tools/host_sim.exe plugins/Octaver/build/native/octaver.dll test`):** 20 passed, 0 warnings, 0 failures (0.35% average desktop CPU, 880-byte state chunk round-trip byte-identical).
