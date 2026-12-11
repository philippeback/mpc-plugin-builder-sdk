# Daily Wrap-Up — EuroVox v1.0.0 (2026-12-11)

**Branch:** `feat/eurovox`  
**Latest Commit:** `0e07bab` (`Eurobox plugin`, 37 files)  
**Plugin Identity:** `PhilippeBack - VST - EuroVox` · UID `PAq0` · `effect` (`2 in / 2 out`, `0`-sample latency)

---

## 1. Summary of Work Completed

### DSP Engine & Parameters (`plugins/EuroVox/src/`)
Implemented the 5-stage, zero-latency Eurodance & Vocal Trance insert effect against `framework/mpc_plugin.h`:
- **Stage 1 (`PRE`):** Butterworth `HPF` (`80..300 Hz`), diode `MCRadio` with `250 Hz` DC blocker, complementary `4 kHz` split-band `DeEss` (`5.5 kHz HP2 -> 7.5 kHz BP2` sidechain), Aphex-style asymmetric `AirExc`, and `Euro Slam` VCA compressor (`+11.5 dB` auto-makeup) with post-VCA dry voice envelope tap.
- **Stage 2 (`CHAR`):** Eventide H3000/SPX90 `MicroPitch` (`±cents`, `8/18 ms` Haas spread, `25 ms` smoothstep window, 4-point Hermite interpolation) and Akai S1000 `12Bit` fractional ZOH sample-rate reducer + mid-tread quantizer.
- **Stage 3 (`GATE & STUTTER`):** Option A Beat-Repeat `Stutter` (`-48 dBFS` silence-arm guard, 1-bar PPQ auto-recapture, `2 ms` pre-roll wrap crossfade) and 16-step PPQ Trance Gate (`P01–P12`, `GateRte` `Full` / `WetOnly`).
- **Stage 4 (`DUCKED SPACE`):** Zero-comb `x_L`-only Ping-Pong Delay + Dattorro (1997) Hall with symplectic quadrature LFOs + dual-zone `DuckPmp` (`D:0..100%` dry-voice duck / `P:0..100%` voice duck + 4/4 PPQ pump).
- **Stage 5 (`OUTPUT`):** Master `Out Trim` (Param `0`, host-nudge safe) and `-0.3 dBFS` soft safety ceiling (`fastTanh`).
- **Macros, Presets & Knob FX (`MacroRouter.h`, `FactoryPresets.h`, `plugin.json`):**
  - 4 bidirectional Bank 0 macros (`M:PRES`, `M:WIDE`, `M:GATE`, `M:SPACE`) with continuous `ActiveProp` protection and `112`-byte `"EVXB"` shadow baseline chunk.
  - 32 curated factory presets (`#00–#15` Core, `#16–#31` Creative).
  - MPC Sample 3+3 Knob FX mapping (`knobs`: `[1: M:PRES, 2: M:WIDE, 4: M:SPACE]`; `shiftKnobs`: `[3: M:GATE, 16: Stutter, 13: GatePat]`).

### Armada-Themed Skin, UI Fix & Previews (`plugins/EuroVox/tools/`, `plugins/EuroVox/skins/`)
- Built pure-Python skin generator [gen_eurovox_skin.py](file:///C:/Dev/github/inmusic-software/mpc-plugin-builder-sdk-eurovox/plugins/EuroVox/tools/gen_eurovox_skin.py) using an Armada Music / ASOT 2000s palette (`#0A0F1D`, `#00C8FF`, `#FFA620`, `#FF2E7A`) across 3 tabs (`MAIN`, `SCULPT`, `SETUP`).
- **Hardware UI Bug Fix:** On `MAIN`, turning `GatePat` (Row 2 Col 3 / Param `13`) did not update the 16-step chaser bar because `gate_playhead.png` was an opaque single strip driven only by Param `27`. Added `gate_pattern.png` (`12` frames synced to DSP `kGateMasks`, driven by Param `13`) underneath a transparent `gate_playhead.png` step-highlight overlay.
- Built [render_doc_previews.py](file:///C:/Dev/github/inmusic-software/mpc-plugin-builder-sdk-eurovox/plugins/EuroVox/tools/render_doc_previews.py) to render `1280 × 628` composite previews (`main_preview.png`, `sculpt_preview.png`, `setup_preview.png`), updated to reflect the layered `gate_pattern.png` + `gate_playhead.png` (`P05` on step 5).

### Training Deck & PowerShell MARP Generator (`plugins/EuroVox/doc/`, `plugins/EuroVox/bin/`)
- Authored the 31-slide 16:9 Marp training deck [COURSE.marp.md](file:///C:/Dev/github/inmusic-software/mpc-plugin-builder-sdk-eurovox/plugins/EuroVox/doc/COURSE.marp.md) with dark Armada table CSS overrides and embedded UI previews.
- Created Windows PowerShell 5.1 generator script [render_marp.ps1](file:///C:/Dev/github/inmusic-software/mpc-plugin-builder-sdk-eurovox/plugins/EuroVox/bin/render_marp.ps1) (`-Format pdf|html|pptx|all`, `-Output`, `-RefreshPreviews`, `--no-stdin --html --allow-local-files`, Chrome/Edge auto-detection).
- Rendered [EUROVOX COURSE.marp.pdf](file:///C:/Dev/github/inmusic-software/mpc-plugin-builder-sdk-eurovox/plugins/EuroVox/doc/EUROVOX%20COURSE.marp.pdf) and visually inspected all 31 pages (adjusted image heights on Slides 8 & 16 and switched busy `bg_setup.png` backgrounds on Slides 17 & 31 to `bg_sculpt.png` / `bg_main.png` for legibility).

---

## 2. Verification & Hardware Deployment

| Check / Action | Result | Notes |
|---|---|---|
| `tools/build.py plugins/EuroVox` (post-skin fix) | **PASS** (`0 errors, 0 warnings`) | `eurovox.dll` (`532 KB`), `eurovox-arm32.so` (`242 KB`), `eurovox-arm64.so` (`293 KB`), `20` bundle files validated |
| `test_eurovox_dsp` (`T1..T11` + `G4` 32 presets) | **PASS** (`0 failures`) | `148.3x` realtime (`0.67%` x86 CPU); run before the skin-only edit |
| `host_sim` (`44.1 kHz` & `48 kHz`) | **PASS** (`20 passed, 0 warnings, 0 failures`) | Run before the skin-only edit |
| `render_marp.ps1` | **PASS** (`EUROVOX COURSE.marp.pdf`) | 31 slides at 16:9, visually verified |
| `mpc_remote.py 192.168.87.32 update plugins/EuroVox --drive 4` | **PASS** (`20 files match`) | Deployed updated `arm32`/`arm64` + `Plugin Skins` to `/media/32/VST2 Plugins/PhilippeBack - VST - EuroVox` |

---

## 3. Open Follow-Ups
- **MPC Restart after `update`:** The `update` to Drive 4 (`20 files match`) ran after the earlier `restart`; restart the MPC app (or power-cycle) if you have not already done so for the MPC to reload the updated `Plugin Skins` (`gate_pattern.png` + `TUI.json`), and remove/re-add EuroVox on existing tracks if needed.
- **Optional Release Zip:** Run `python tools/package.py plugins/EuroVox` to generate a distributable `.zip` in `plugins/EuroVox/dist/`.
