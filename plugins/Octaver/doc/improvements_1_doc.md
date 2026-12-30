# Octaver Update 1 — What Changed & Why (Plain-Language Guide)

This update focuses on making Octaver's **Macros** feel more musical and making **synths, pads, and basses** sound rock-solid without unwanted wobbles, phasing, or sputters. All of your existing presets and saved MPC projects continue to load identically.

---

## 1. Smoother, More Musical Macro Knobs

* **Natural frequency and time sweeps:**
  * *What changed:* Macros that control tone cutoffs (`SUB -1/-2`, `OCT +1/HM`, `ENV WAH`) and time controls (`PAD SWELL`, `ROTARY`, `SPACE WID`, `FREEZE PAD`) now sweep smoothly by octaves/ratios instead of jumping by fixed numbers.
  * *Why:* Our ears hear pitch, brightness, and echo times on a musical scale—doubling a frequency sounds like one octave up. Before, a fixed jump could barely move a bright sound while slamming a dark sound all the way to the bottom. Now the sweep feels even across the entire knob.
* **`SPACE WID` no longer pulls voices out of tune:**
  * *What changed:* Turning up `SPACE WID` no longer shifts the global fine tuning of the octave voices.
  * *Why:* Previously, widening the stereo image subtly detuned the octaves against your dry sound, causing an unwanted pitch drift.
* **Cleaner `FUZZ CORE` when turned down:**
  * *What changed:* Turning `FUZZ CORE` below zero no longer pushes the fuzz bias into negative "velcro sputter" territory.
  * *Why:* Negative `FUZZ CORE` is meant to tame and clean up the drive, not gate or sputter the sound.
* **`ENV WAH` tames resonance when turned down:**
  * *What changed:* Turning `ENV WAH` below zero now reduces filter resonance instead of accidentally boosting it.
  * *Why:* Negative `ENV WAH` should make the filter smoother and mellower, not peakier.
* **`ROTARY` macro automatically engages the Leslie effect:**
  * *What changed:* Turning `ROTARY` up past `+10%` automatically switches the modulation mode to **Rotary** (free-running), and returns to the preset's original mode when turned back down.
  * *Why:* You shouldn't have to dive into the Mod & FX page to switch modes just to hear the `ROTARY` macro do its job.
* **`FREEZE PAD` blends smoothly into the frozen drone:**
  * *What changed:* Turning up `FREEZE PAD` gently lowers the dry signal level and drops redundant swell logic while frozen.
  * *Why:* This lets your playing sink smoothly into the sustained pad instead of having the dry signal sit on top of it.

---

## 2. Cleaner, Wobble-Free Sound on Synths & Basses

* **No default stereo detune wobble:**
  * *What changed:* The default `Detune` setting is now `0 ct` (was `8 ct`).
  * *Why:* An 8-cent spread out of the box caused slow beating (*battement*) on steady synth chords and basses. You can still dial in detune whenever you want chorus-style width.
* **Pure harmonic intervals (`Harm Int`):**
  * *What changed:* Harmonic intervals (`+5th`, `+12th`, `-4th`, `Sub 5th`) now use pure harmonic ratios instead of slightly rounded equal-tempered steps.
  * *Why:* Synth oscillators are rich in exact harmonics. Even a tiny 2-cent difference between the octave generator and a synth's natural overtones creates a steady pulsing beat. Pure ratios lock the voices together in tune.
* **Steadier analog tracking on stereo synths:**
  * *What changed:* When feeding a stereo signal into the Analog/Fuzz/Hybrid/Synth tracker, Octaver now listens to a single clean channel instead of summing Left + Right together.
  * *Why:* Stereo chorus or wide synth patches can cancel themselves out at zero-crossings when summed to mono, confusing the pitch tracker. Listening to one channel keeps tracking steady.

---

## 3. Rock-Solid Pitch Tracking & Smooth Poly Shifting

* **Fewer octave glitches on complex tones:**
  * *What changed:* The analog pitch tracker's pre-filter now focuses tightly on the fundamental (`180–220 Hz`) with a slightly firmer noise/ripple threshold.
  * *Why:* Bright upper harmonics and beating partials won't trick the sub-octave divider into jumping up or double-triggering.
* **Smoother Poly mode on sustained notes:**
  * *What changed:* The polyphonic pitch shifter now aligns its audio grains to single-sample precision within a tight `±64`-sample window.
  * *Why:* Previously, coarse 4-sample alignment steps could leave a faint rhythmic ripple on steady synth pads and organs. Single-sample alignment keeps sustained notes smooth and even.
