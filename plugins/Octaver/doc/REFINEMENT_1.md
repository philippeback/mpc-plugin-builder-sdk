### Octaver C++ Refactor Spec (Copy-Paste for Coding Agent)

**Constraints:** Keep `ParamIndex` (0..43), `baseParams_`, `saveExtraState`/`loadExtraState`, and existing factory presets 100% ABI/state-compatible.

---

#### 1. `Octaver.cpp` — Logarithmic Macro Scaling & Macro Fixes

1. **Add `isLogMacroParam(int idx)` and `macroScale(int idx)`:**
* Treat `kSubTone`, `kHiTone`, `kEnvDecay`, `kModRate`, and `kShimTime` as multiplicative (log/octave) macro targets instead of additive linear offsets:
* `kSubTone`: `pow(2.0f, (mSub >= 0.0f ? -0.65f : -1.0f) * mSub)`
* `kHiTone`: `pow(2.0f, (mUpper >= 0.0f ? 1.1f : 1.0f) * mUpper + (mFilt < 0.0f ? 0.65f * mFilt : 0.0f))`
* `kEnvDecay`: `pow(2.0f, 0.68f * max(0.0f, mFilt) + (mSwell < 0.0f ? 1.0f * mSwell : 0.0f))`
* `kModRate`: `pow(2.0f, 2.0f * max(0.0f, mRotary))`
* `kShimTime`: `pow(2.0f, 0.85f * max(0.0f, mSpace) + 0.45f * max(0.0f, mStasis))`




2. **Update `macroDelta(int idx)`:**
* Remove the 5 log parameters above and remove `kFine` (eliminates `SPACE WID` global pitch drift against Dry).
* `kFuzzBias`: change to `45.0f * posFuzz` (positive only, so negative `FUZZ CORE` does not trigger the `fuzzBias < -0.05` velcro sputter gate in `kEngFuzz`).
* `kSwell`: remove `+ 150.0f * max(0.0f, mStasis)` (dead code once Freeze latches, since `process()` bypasses Swell when `freezeOn` is true).
* `kDry`: append `- 35.0f * max(0.0f, mStasis)` so `FREEZE PAD` sinks smoothly into the frozen drone.
* `kResonance`: change to `(mFilt >= 0.0f ? 48.0f : 35.0f) * mFilt` so negative `ENV WAH` reduces resonance instead of boosting it.


3. **Update `applyMacros()`:**
* Remove `kFine` from `kTargets[]`.
* Compute `raw = isLogMacroParam(idx) ? baseParams_[idx] * macroScale(idx) : baseParams_[idx] + macroDelta(idx)`.
* For `kMacroRotary`: when `get(kMacroRotary) >= 10.0f`, force `kModMode = 1` (Rotary) and `kModSync = 0` (Free); otherwise restore `baseParams_[kModMode]` and `baseParams_[kModSync]`.


4. **Update `parameterChanged()` back-solving:**
* For direct user edits on `index > 0 && index < kNumBaseParams`, back-solve `baseParams_[index]` using `plainValue / macroScale(index)` when `isLogMacroParam(index)` is true, else `plainValue - macroDelta(index)`.



---

#### 2. `Octaver.cpp` — Eliminate Default Synth *Battement* (Beating)

1. **Zero default `kDetune`:** Change default from `8.0f` to `0.0f` in `addParam(mpc::floatParam("detune", ...))`.
2. **Just-intonation `kHarmRatios[6]`:** Replace equal-tempered ratios with exact integer ratios so stacked voices lock phase with synth harmonics:
* `{ 1.50000000f, 4.00000000f, 3.00000000f, 0.75000000f, 0.33333333f, 1.00000000f }`


3. **Prevent stereo comb-filtering into Analog tracker:** In `process()`, pass `subInL` (single channel) instead of `subInMono` to `analog_.tickTracker()` when `ctx.numInputs > 1` so chorused/detuned stereo synths don't cause cyclic zero-crossing cancellations.

---

#### 3. `OctaverDsp.h` — Tracker Hysteresis & Poly Grain Ripple

1. **`AnalogEngine::tickTracker`:** Ensure the zero-crossing detector sits behind a ~180–220 Hz low-pass filter and uses a Schmitt-trigger hysteresis band (`±0.003f` scaled by `env_`) to stop upper-partial beating from double-triggering the flip-flop.
2. **`StereoPolyVoice::process`:** Eliminate periodic Hann grain wrap-around ripple on steady synth tones using either:
* **Preferred (SOLA zero-crossing lock):** On grain wrap past `1.0`, search within `±64` samples to align the new read pointer to a matching sign/slope positive-going zero-crossing.
* **Low-CPU fallback:** Apply deterministic LCG micro-jitter (`±4%` of `grainSamples`) to each grain length on wrap.