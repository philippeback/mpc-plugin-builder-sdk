# Technical Specification: EuroVox — 1990s Eurodance & Vocal Trance Processor

| Field | Value |
|---|---|
| **Document ID** | `SPEC-EVX-001` |
| **Revision** | `1.3.0` (Canonical Master Specification — Consolidated v1.0 + v1.1 + v1.2 + 14 Audit Fixes + ARM Fast-Math & SDK Anchoring) |
| **Plugin Name** | `EuroVox` (must match `plugin.json`, `PluginInfo::name`, and deployable bundle folder) |
| **Manufacturer** | `PhilippeBack` |
| **Plugin Kind** | `effect` (VST2 Stereo-In / Stereo-Out Insert Effect; `isInstrument = false`, `numInputs = 2`, `numOutputs = 2`) |
| **Permanent FourCC (`uid`)** | `PAq0` (`MPC_FOURCC('P','A','q','0')`) — **IMMUTABLE** (matches already-scaffolded `plugins/EuroVox/plugin.json` and `src/EuroVox.cpp`) |
| **Extra-State Chunk Magic** | `EVXB` (serialized inside `mpc::Plugin`'s `"MPCP"` state envelope via `saveExtraState` / `loadExtraState`) |
| **Target Platforms** | Standalone Akai MPC (ARM32 `armhf` Cortex-A17 & ARM64 `aarch64` Cortex-A55, MPC OS $\ge$ `3.10.1`), MPC Sample Knob FX (ARM64, Firmware $\ge$ `1.4.0`), Native Host Simulator (`x86_64` / `arm64`) |
| **Source Basis** | [`eurovox_research.md`](eurovox_research.md), [`framework/mpc_plugin.h`](../../../framework/mpc_plugin.h), [`Azathoth.cpp`](../../Azathoth/src/Azathoth.cpp), [`MACROS_FUNDAMENTALS.md`](../../Mushin/doc/MACROS_FUNDAMENTALS.md), [`ENGINEERING_CHRONOLOGY_AND_LESSONS.md`](../../Mushin/doc/ENGINEERING_CHRONOLOGY_AND_LESSONS.md), [`docs/knob-fx.md`](../../../docs/knob-fx.md) |

> **Canonical Dispatch Notice:** This single self-contained document supersedes all incremental drafts (`v1.0`, `v1.1`, `v1.2`, and audit patches) in [`eurovox_research.md`](eurovox_research.md). Every parameter index (`0..28`), preset slot (`00..31`), DSP formula, fast-math constraint, stutter rule, state chunk layout, and SDK/UI binding is fully resolved here with zero open design forks.

---

## 0. Purpose, System Axioms & Hard Platform Invariants

`EuroVox` is a self-contained, single-slot stereo vocal and lead-synth processing plugin engineered for **standalone Akai MPC** hardware and **MPC Sample** (Knob FX). It collapses the complete 1992–2002 Eurodance (Snap!, La Bouche, Corona, Culture Beat) and Vocal Trance (ATB, Chicane, OceanLab, Lasgo) hardware vocal chain into one deterministic C++17 VST2 effect:

- **Stage 1 (`PreStage`):** Butterworth HPF $\rightarrow$ MC Radio bandpass/diode drive (with post-shaper DC blocker) $\rightarrow$ Split-Band De-Esser (with cascaded `5500 Hz` HPF + `7500 Hz` BPF sidechain) $\rightarrow$ Aphex-style high-band harmonic Air Exciter $\rightarrow$ Euro Slam feed-forward VCA compressor (tapping the dry voice envelope for Stage 4 wet ducking).
- **Stage 2 (`PitchGritStage`):** Eventide H3000 / Yamaha SPX90 dual-tap MicroPitch stereo detuner ($\pm$cents + `8/18 ms` Haas spread, 4-point Hermite cubic interpolation) $\rightarrow$ Akai S1000 zero-order-hold sample-rate reducer & 12-bit quantizer.
- **Stage 3 (`GateStutterStage`):** Host PPQ-synced Beat-Repeat Stutter Freeze (`Off`, `1/8`, `1/16`, `1/32`, `1/16T`) $\rightarrow$ 16-step PPQ Trance Gate (12 musical masks, slewed envelope, `Full` or `WetOnly` routing).
- **Stage 4 (`DuckedSpaceStage`):** Parallel tempo-synced filtered Ping-Pong Delay (fed from `x_L` only to eliminate MicroPitch comb-filtering) + Dattorro 1997 Digital Plate/Hall (modulated allpasses + tank DC blockers + corrected $T_{60}$ law) $\rightarrow$ Dual Wet Ducker (Dry-Voice envelope ducker + 4/4 PPQ wet pump).
- **Stage 5 (Output):** Dry + Wet sum $\rightarrow$ Master `Output Trim` (Param 0) $\rightarrow$ `-0.3 dBFS` soft safety ceiling.

### Hard Architectural Axioms

| Axiom ID | Constraint | Mandatory Engineering Consequence |
|---|---|---|
| `AX-01` | **Native MPC Plugin SDK (No JUCE, no raw X11/Win32 editor).** | Subclass `mpc::Plugin` (`framework/mpc_plugin.h`), finish with `MPC_PLUGIN_ENTRY(EuroVox)`, build via `python tools/build.py plugins/EuroVox`. Touchscreen UI is declarative `Plugin Skins/` (`TUI.json` + `Q-Links.json` + PNG filmstrips); there is **no** C++ `effEditOpen` window. Anchor all boilerplate and skin tooling to [`Azathoth`](../../Azathoth/src/Azathoth.cpp). |
| `AX-02` | **Zero real-time allocations, locks, I/O, or logging.** | Zero calls to `new`, `delete`, `malloc`, `free`, `std::vector::push_back`, `std::mutex`, or I/O inside `process()`. All delay lines and circular buffers are fixed power-of-2 arrays sized for up to `96 kHz` / `40 BPM`, pre-allocated in the plugin/engine object (or `prepare()`). |
| `AX-03` | **Zero per-sample transcendental calls (`< 4.0%` ARM CPU).** | Never call `tanhf`, `sinf`, `cosf`, `expf`, `log10f`, or `powf` per sample inside `process()`. Use Padé `fastTanh()`, smoothstep MicroPitch windows, symplectic ("magic circle") quadrature LFOs, and `8`-sample sub-block dynamics/filter coefficient evaluation with linear gain ramping. |
| `AX-04` | **Parameter 0 host-nudge safety.** | The MPC host toggles Parameter `0` (`0 -> 1 -> 0`) on every plugin load. Index `0` MUST be `output_trim` (`Out Trim`, `-18..+12 dB`, default `0.0 dB`) with **zero side effects** in `parameterChanged()` (never triggers `applyMacros()`, resets, or host automation). Bank 0 Quick Macros occupy Indices `1..4` and map to **Hardware Q-Link Bank 0 (`MAIN` Row 0)** via `ui.json` / `Q-Links.json`. |
| `AX-05` | **Variable host block size & in-place/aliased buffers.** | `prepare(sampleRate, maxBlockSize)` provides an upper bound only; `process()` MUST handle arbitrary `ctx.numFrames` (`1..maxBlockSize`, typically `32..512`). Copy `inL`, `inR` to local scalars before writing `outputs[0][i]`, `outputs[1][i]` so in-place (`inputs == outputs`) and mono-aliased (`inputs[0] == inputs[1]`) calls never corrupt audio. |
| `AX-06` | **Zero latency & denormal immunity.** | `info.latencySamples = 0` (strictly time-domain DSP, no FFT/overlap-add). `mpc::ScopedDenormalsOff` sets FTZ/DAZ on ARM64/ARM32/x86 around every `process()`; additionally apply explicit `flushDenormal()` on every feedback/filter/envelope node. |
| `AX-07` | **Sample rate support (`44.1 / 48 / 96 kHz`).** | All filter coefficients, envelope rates, smoother times, and Dattorro delay tap lengths recompute deterministically inside `prepare(sampleRate, maxBlockSize)` and clear state inside `reset()`. |
| `AX-08` | **Permanent identity & parameter ABI.** | `uid` (`PAq0`), parameter `id` strings, 0-based indices `0..28`, and MPC Sample Knob FX index bindings are immutable once shipped. Future additions may only append at `>= 29`. |
| `AX-09` | **Effects receive no MIDI and send no MIDI.** | `info.wantsMidi = false`, `info.sendsMidi = false`. Rhythmic sync uses `ctx.transport` (`audioMasterGetTime` via `mpc::Plugin::fetchTransport()`), with a continuous free-running PPQ fallback when transport is stopped. |
| `AX-10` | **MPC Sample 6-knob surface (`plugin.json`).** | Ship permanent `shortName`, `knobs` (3), and `shiftKnobs` (3) in `plugin.json`. Program `0` (`93 Euro Diva Lead`) loads at init on MPC Sample, where `Plugin Skins/` is ignored. |
| `AX-11` | **32-bit OpenGL ES FilmStrip height ceiling (`<= 4096 px`).** | Verified on MPC Live Mk II (`MPC OS 3.10.1.12`, ARMv7): every vertical `FilmStrip` PNG MUST have `height <= 4096 px`. |
| `AX-12` | **`TUI.json` duplicate-key preservation & telemetry gating.** | Manipulate `TUI.json` exclusively via `tools/gen_ui.py` (`gen_ui.Obj` + `gen_ui.dump_json`, testing `isinstance(o, gen_ui.Obj)` before `isinstance(o, list)`). Gate read-only telemetry parameter updates behind `blocksSinceReset_ > 4` and throttle to `~30 Hz` so `host_sim` Check 3 chunk round-trip stays 100% clean. |

### SDK Reconciliation Summary (Research Draft $\rightarrow$ Real Repository)

| Research Draft Item | Reconciled Canonical Design in This Repo |
|---|---|
| `CMakeLists.txt` + `aeffect_min.h` + raw `VSTPluginMain` | `framework/mpc_plugin.h` (`mpc::Plugin` + `MPC_PLUGIN_ENTRY(EuroVox)`) built by `python tools/build.py plugins/EuroVox` (Zig/GCC native + `arm32` Cortex-A17 NEON + `arm64` Cortex-A55). |
| C++ `EuroVoxEditor.cpp` (X11/framebuffer blitting, `800×480`) | Declarative MPC `Plugin Skins/` (`TUI.json` + `Q-Links.json` + Pillow-generated PNG strips `<= 4096 px` on `1280×628` canvas) via `ui.json` + `tools/gen_eurovox_skin.py` + `tools/gen_ui.py`. |
| `uid = 'EVX1'`, vendor `"PBK Audio"` | Already-scaffolded `uid = "PAq0"`, vendor `"PhilippeBack"` in `plugins/EuroVox/plugin.json` and `src/EuroVox.cpp`. |
| Bank 0 Macros at raw indices `0..3` | `Param 0 = Out Trim` (`AX-04` host-nudge safe); Bank 0 Macros at `1..4` mapped to Hardware Q-Link Bank 0 (`MAIN` Row 0) via `ui.json`/`Q-Links.json`; DSP params at `5..24`; read-only telemetry at `25..28`. |
| Raw `effGetChunk` / `effSetChunk` `204`-byte struct | `mpc::Plugin` `"MPCP"` envelope (saves all active `params[0..28]`) + `saveExtraState`/`loadExtraState` `"EVXB"` 112-byte shadow baseline payload (`baseNorm[0..24]`). |
| Unresolved Stutter fork (Option A vs Option B) | **Locked to Option A (Beat-Repeat Auto-Recapture + `-48 dBFS` silence-arm guard)** so Presets `24..26` work live out of the box and never freeze dead silence. |

---

## 1. Repository, Module Layout & Build Pipeline

`tools/build.py` compiles every `.cpp` file directly in `plugins/EuroVox/src/` and includes `framework/` automatically. Keep the `.cpp` entry point flat in `src/` and organize modular DSP/macro/preset headers alongside it (matching `Azathoth`, `Octaver`, and `Vocoder`):

```text
plugins/EuroVox/
├── plugin.json                    # Manifest (uid "PAq0", vendor "PhilippeBack", MPC Sample 3+3 Knob FX)
├── ui.json                        # Declarative 3-tab UI layout (MAIN / SCULPT / SETUP, qlinkGroups: "rows")
├── README.md                      # Honest user/developer README (incl. .xpl multi-instance quirk & CPU notes)
├── doc/
│   ├── eurovox_research.md        # Archival 7-turn design conversation
│   └── SPEC.md                    # This canonical v1.3.0 specification
├── src/
│   ├── EuroVox.cpp                # mpc::Plugin subclass, parameter registration, macro glue, EVXB extra state, telemetry
│   ├── DspUtils.h                 # fastTanh, fastLog2/fastExp2, smoothstep, magic-circle LFO, RBJ biquad, Hermite4, flushDenormal
│   ├── MacroRouter.h              # Disjoint Bank 0 macro table, projectParam(), inverseBaseParam()
│   ├── EuroVoxDsp.h               # PreStage, PitchGritStage, GateStutterStage, DuckedSpaceStage, EuroVoxEngine
│   └── FactoryPresets.h           # 32 curated factory presets (16 Core + 16 Creative) in normalized baseNorm[20]
├── tools/
│   └── gen_eurovox_skin.py        # Deterministic Pillow + gen_ui.Obj skin generator -> skins/ (all PNGs <= 4096 px)
├── skins/                         # Generated TUI.json, Q-Links.json, and PNG filmstrips (copied to Plugin Skins/)
└── tests/
    └── test_eurovox_dsp.cpp       # Standalone headless C++17 verification & benchmark suite (Tests 1..11)
```

### Build & Verification Commands

- **Full SDK Build (native + `arm32` + `arm64` + skin assembly + `validate.py`):**
  ```bash
  python tools/build.py plugins/EuroVox
  ```
- **SDK Host Simulator (load sequence, Param 0 nudge, variable blocks, chunk round-trip, sweeps, WAV render):**
  ```bash
  .sdk-tools/host_sim plugins/EuroVox/build/native/eurovox.<dll|so|dylib> test --wav plugins/EuroVox/build/test.wav
  ```
- **Headless DSP / Macro Verification & Benchmark Suite (`Tests 1..11`):**
  Compile `plugins/EuroVox/tests/test_eurovox_dsp.cpp` with `-std=c++17 -O2 -Iframework -Iplugins/EuroVox/src` (strictly zero x86-only flags like `-march=native` or `-mavx` in shared build scripts) and run to exit code `0`.

---

## 2. Canonical Permanent Parameter Specification (`0..28`)

### 2.1 Complete Parameter Table (`enum ParamIndex`)

- **Indices `0..24` (`kNumPresetParams = 25`):** Interactive automatable parameters saved in built-in presets (`addProgram()`) and shadowed in `baseNorm_[0..24]`.
  - **`0`:** Master `Output Trim` (host-nudge safe).
  - **`1..4`:** **Bank 0 Bipolar Quick Macros** (`-100..+100 %`, neutral `0 %` $\equiv p = 0.50\text{f}$).
  - **`5..20`:** **Core 16-Knob Vocal Rack** (Banks 1–4: `PRE`, `CHAR`, `GATE`, `SPACE`).
  - **`21..24`:** **Spatial & Gate Config** (Bank 5: `SETUP`).
- **Indices `25..28` (`kFirstTelemetryParam = 25`, `kNumParams = 29`):** Read-only live filmstrip telemetry parameters (`automatable = false`, excluded from `addProgram()` and preset-load host notifications, gated behind `blocksSinceReset_ > 4` and `~30 Hz` throttle).

All continuous audio-affecting parameters pass through a 1-pole exponential smoother ($\tau = 15\text{ ms}$) updated at audio/sub-block rate. Discrete parameters snap cleanly with `2 ms` crossfade ramps on state transitions.

| Idx | Enum | Permanent `id` | UI `name` | `mpc::Param` Kind & Range | Mapping ($p \in [0, 1]$) | Default (Plain / $p$) | Bank / Role |
|---:|---|---|---|---|---|---|---|
| `0` | `kOutputTrim` | `output_trim` | `Out Trim` | `floatParam` `-18.0 .. +12.0` dB | $-18 + 30p$ | `0.0 dB` (`0.60`) | **Master (Param 0 Safe)** |
| **`1`** | `kMacroPres` | `macro_pres` | `M:PRES` | `floatParam` `-100 .. +100` % | $m_0 = 2(p - 0.5)$ | `0 %` (`0.50`) | **B0 / K1 Macro** |
| **`2`** | `kMacroWide` | `macro_wide` | `M:WIDE` | `floatParam` `-100 .. +100` % | $m_1 = 2(p - 0.5)$ | `0 %` (`0.50`) | **B0 / K2 Macro** |
| **`3`** | `kMacroGate` | `macro_gate` | `M:GATE` | `floatParam` `-100 .. +100` % | $m_2 = 2(p - 0.5)$ | `0 %` (`0.50`) | **B0 / K3 Macro** |
| **`4`** | `kMacroSpace` | `macro_space` | `M:SPACE` | `floatParam` `-100 .. +100` % | $m_3 = 2(p - 0.5)$ | `0 %` (`0.50`) | **B0 / K4 Macro** |
| `5` | `kHpfFreq` | `hpf_freq` | `HPF` | `logParam` `80.0 .. 300.0` Hz | $80 \cdot (300/80)^p$ | `130 Hz` (`0.37`) | B1 / K1 (`PRE`) |
| `6` | `kAirExc` | `air_exc` | `AirExc` | `floatParam` `0.0 .. 100.0` % | $p$ | `35 %` (`0.35`) | B1 / K2 (`PRE`) |
| `7` | `kDeEss` | `de_ess` | `DeEss` | `floatParam` `0.0 .. 100.0` % | $p$ | `35 %` (`0.35`) | B1 / K3 (`PRE`) |
| `8` | `kSlam` | `slam` | `Slam` | `floatParam` `0.0 .. 100.0` % | $p$ | `50 %` (`0.50`) | B1 / K4 (`PRE`) |
| `9` | `kMicroPitch` | `micro_pitch` | `MPitch` | `floatParam` `0.0 .. 20.0` ct | $20.0 \cdot p$ | `9.0 ct` (`0.45`) | B2 / K1 (`CHAR`) |
| `10` | `kWidth` | `width` | `Width` | `floatParam` `0.0 .. 100.0` % | $p$ | `30 %` (`0.30`) | B2 / K2 (`CHAR`) |
| `11` | `kMcRadio` | `mc_radio` | `MCRadio` | `floatParam` `0.0 .. 100.0` % | $p$ | `0 %` (`0.00`) | B2 / K3 (`CHAR`) |
| `12` | `kBitGrit` | `bit_grit` | `12Bit` | `floatParam` `0.0 .. 100.0` % | $p$ | `0 %` (`0.00`) | B2 / K4 (`CHAR`) |
| `13` | `kGatePat` | `gate_pat` | `GatePat` | `choiceParam` `P01 .. P12` (12) | $\text{lround}(11p)$ *(discrete)* | `P01` (`0`) | B3 / K1 (`GATE`) |
| `14` | `kGateDpt` | `gate_dpt` | `GateDpt` | `floatParam` `0.0 .. 100.0` % | $p$ (`< 0.005` = bypass) | `0 %` (`0.00`) | B3 / K2 (`GATE`) |
| `15` | `kGateSlew` | `gate_slew` | `GateSlw` | `logParam` `2.0 .. 35.0` ms | $2.0 \cdot (35/2)^p$ | `7.9 ms` (`0.48`) | B3 / K3 (`GATE`) |
| `16` | `kStutter` | `stutter` | `Stutter` | `choiceParam` `Off, 1/8, 1/16, 1/32, 1/16T` (5) | $\text{lround}(4p)$ *(discrete)* | `Off` (`0`) | B3 / K4 (`GATE`) |
| `17` | `kDlyMix` | `dly_mix` | `DlyMix` | `floatParam` `0.0 .. 100.0` % | $p$ (wet send level) | `25 %` (`0.25`) | B4 / K1 (`SPACE`) |
| `18` | `kHallDec` | `hall_dec` | `HallDec` | `logParam` `0.8 .. 8.0` s | $0.8 \cdot (8.0/0.8)^p$ | `2.84 s` (`0.55`) | B4 / K2 (`SPACE`) |
| `19` | `kHallMix` | `hall_mix` | `HallMix` | `floatParam` `0.0 .. 100.0` % | $p$ (wet send level) | `30 %` (`0.30`) | B4 / K3 (`SPACE`) |
| `20` | `kDuckPmp` | `duck_pmp` | `DuckPmp` | `floatParam` `0.0 .. 100.0` % | `0..50`: Duck; `50..100`: +4x4 Pump | `35 %` (`0.35`) | B4 / K4 (`SPACE`) |
| `21` | `kDlyDiv` | `dly_div` | `DlyDiv` | `choiceParam` `1/8, 1/8D, 1/4, 1/16` (4) | $\text{lround}(3p)$ *(discrete)* | `1/8D` (`1`) | B5 / K1 (`SETUP`) |
| `22` | `kDlyFdbk` | `dly_fdbk` | `DlyFdbk` | `floatParam` `0.0 .. 85.0` % | $85.0 \cdot p$ | `41 %` (`0.48`) | B5 / K2 (`SETUP`) |
| `23` | `kPreDly` | `pre_dly` | `PreDly` | `floatParam` `0.0 .. 100.0` ms | $100.0 \cdot p$ | `55 ms` (`0.55`) | B5 / K3 (`SETUP`) |
| `24` | `kGateRte` | `gate_rte` | `GateRte` | `choiceParam` `Full, WetOnly` (2) | $\text{lround}(p)$ *(discrete)* | `Full` (`0`) | B5 / K4 (`SETUP`) |
| `25` | `kMeterCompGr` | `meter_comp_gr` | `Comp GR` | `floatParam` `0.0 .. 24.0` dB (`automatable=false`) | Linear dB | `0.0 dB` | Telemetry (33f strip) |
| `26` | `kMeterDuckGr` | `meter_duck_gr` | `Duck GR` | `floatParam` `0.0 .. 24.0` dB (`automatable=false`) | Linear dB | `0.0 dB` | Telemetry (33f strip) |
| `27` | `kMeterGateStep` | `meter_gate_step` | `GateStep` | `floatParam` `0.0 .. 16.0` (`automatable=false`) | `0`=idle, `1..16`=step `0..15` | `0.0` | Telemetry (17f strip) |
| `28` | `kMeterStutLed` | `meter_stut_led` | `Stut LED` | `floatParam` `0.0 .. 1.0` (`automatable=false`) | `0`=off, `1`=capturing/active | `0.0` | Telemetry (2f lamp) |

### 2.2 Explicit `formatValue()` / Q-Link OLED Display Contract (`<= 8` Chars)

Implement `EuroVox::formatValue(int index, float plain, std::string& out)` using `snprintf(buf, 9, ...)` (strictly $\le 8$ characters + NUL) so MPC Q-Link OLEDs, touchscreen labels, and MPC Sample Knob FX never overflow or display raw unformatted floats. Set `param.unit = ""` on parameters whose `formatValue()` already embeds the unit (avoiding duplicate units like `"130Hz Hz"` on the MPC screen).

| Indices | Parameters | `formatValue()` Format (`buf[9]`) | Example Outputs |
|---|---|---|---|
| `0` | `Out Trim` | `fabs(plain) < 0.05f ? "0.0dB" : "%+.1fdB"` | `0.0dB`, `+3.5dB`, `-12.0dB` |
| `1..4` | `M:PRES`, `M:WIDE`, `M:GATE`, `M:SPACE` | `lround(plain) == 0 ? "0%" : "%+d%%"` | `-100%`, `0%`, `+45%` |
| `5` | `HPF` | `"%dHz"` (`lround(plain)`) | `80Hz`, `130Hz`, `300Hz` |
| `6, 7, 8, 10, 11, 12, 14, 17, 19, 22` | `AirExc`, `DeEss`, `Slam`, `Width`, `MCRadio`, `12Bit`, `GateDpt`, `DlyMix`, `HallMix`, `DlyFdbk` | `"%d%%"` (`lround(plain)`) | `0%`, `35%`, `85%`, `100%` |
| `9` | `MPitch` | `"%.1fct"` | `0.0ct`, `9.0ct`, `20.0ct` |
| `13` | `GatePat` | Choice strings `"P01"` .. `"P12"` (or `"P01 Off8"` in menu overlay) | `P01`, `P04`, `P12` |
| `15` | `GateSlw` | `plain < 10.0f ? "%.1fms" : "%.0fms"` | `2.0ms`, `8.0ms`, `35ms` |
| `16` | `Stutter` | Choice strings: `"Off"`, `"1/8"`, `"1/16"`, `"1/32"`, `"1/16T"` | `Off`, `1/16`, `1/16T` |
| `18` | `HallDec` | `"%.2fs"` (or `"%.1fs"` if $\ge 10$) | `0.80s`, `2.84s`, `8.00s` |
| `20` | `DuckPmp` | If `plain <= 50.0f`: `"D:%d%%"` (`lround(plain * 2.0f)`); else `"P:%d%%"` (`lround((plain - 50.0f) * 2.0f)`) | `D:0%`, `D:70%`, `P:64%`, `P:100%` |
| `21` | `DlyDiv` | Choice strings: `"1/8"`, `"1/8D"`, `"1/4"`, `"1/16"` | `1/8`, `1/8D`, `1/4`, `1/16` |
| `23` | `PreDly` | `"%dms"` (`lround(plain)`) | `0ms`, `55ms`, `100ms` |
| `24` | `GateRte` | Choice strings: `"Full"`, `"WetOnly"` | `Full`, `WetOnly` |
| `25, 26` | `Comp GR`, `Duck GR` | `"%.1fdB"` (or `"-%.1fdB"` when `> 0.05f`) | `0.0dB`, `-6.4dB`, `-18.0dB` |
| `27` | `GateStep` | `step == 0 ? "--" : "S%02d"` (`step`) | `--`, `S01`, `S16` |
| `28` | `Stut LED` | `plain >= 0.5f ? "HOLD" : "IDLE"` | `IDLE`, `HOLD` |

---

## 3. Bank 0 Bidirectional Macro Architecture (`src/MacroRouter.h`)

Matches the **Non-Destructive Bidirectional Macro Pattern** proven in `Mushin`, `Didje`, `Octaver`, and `Azathoth`:

1. **Center-Neutral Bipolar Macros (`Params 1..4`):** `norm = 0.50f` (`0 %`) $\Rightarrow m_k = 0.0$. Macros are invisible until touched; returning to `0.50f` restores exact `baseNorm_[]` with zero floating-point drift.
2. **Strict Disjoint Target Ownership:** Every modulated detail parameter belongs to **at most one** macro, guaranteeing a closed-form conflict-free inverse. Discrete selectors (`13:GatePat`, `16:Stutter`, `21:DlyDiv`, `24:GateRte`), `23:PreDly`, `0:Out Trim`, and telemetry `25..28` are never modulated by macros.
3. **Continuous `ActiveProp` Mode (Audit 2.1 Fixed):** No `0.005f` deadzone! When `base == 0.0f`, `0.0f * (1 + w * m)` is identically `0.0f` for all $m \in [-1, +1]$ (clean vocal presets stay 100% free of megaphone distortion or 12-bit aliasing when `M:WIDE` is pushed), while any active `base > 0` scales continuously over `[0.5x .. 1.5x]` with an exact continuous inverse across `[0, 1]`.
4. **Control-Rate Execution Only:** `process()` never reads macro parameters `1..4` directly; it reads only the already-projected effective detail parameters `5..24`.

### 3.1 Macro Routing Matrix

Let $m_k = (\text{norm}[1 + k] - 0.5\text{f}) \cdot 2.0\text{f} \in [-1.0, +1.0]$ for $k \in \{0, 1, 2, 3\}$ (`M:PRES`, `M:WIDE`, `M:GATE`, `M:SPACE`). Projection operates in **normalized `[0, 1]` space** so log-mapped parameters (`HPF`, `GateSlw`, `HallDec`) sweep by musical ratios.

| Macro (Param Idx) | Target Param | Mode | Weight $w$ | Musical Role |
|---|---|---|---|---|
| **`M:PRES` (`1`)** | `5: HPF` | `Additive` | `+0.12f` | Tightens low-end cut as vocal pushes forward |
| | `6: AirExc` | `Additive` | `+0.38f` | Pushes 90s Aphex high-band sheen / darkens below neutral |
| | `7: DeEss` | `Additive` | `+0.18f` | Auto-tracks `AirExc` so sibilance stays controlled |
| | `8: Slam` | `Additive` | `+0.32f` | Drives VCA slam forward / relaxes dynamics down |
| **`M:WIDE` (`2`)** | `9: MPitch` | `Additive` | `+0.35f` | Expands H3000 $\pm$cents detune spread |
| | `10: Width` | `Additive` | `+0.45f` | Blends stereo MicroPitch Haas width |
| | `11: MCRadio` | `ActiveProp` | `+0.50f` | Scales radio grit `0.5x..1.5x` when active; `0.0` stays `0.0` |
| | `12: 12Bit` | `ActiveProp` | `+0.50f` | Scales S1000 grit `0.5x..1.5x` when active; `0.0` stays `0.0` |
| **`M:GATE` (`3`)** | `14: GateDpt` | `Additive` | `+0.95f` | Sweeps armed patch into full chop (`+`) or opens gated patch (`-`) |
| | `15: GateSlw` | `Additive` | `-0.25f` | Tightens chop snap as depth rises; softens slew as pulled back |
| **`M:SPACE` (`4`)** | `17: DlyMix` | `Additive` | `+0.35f` | Throws vocal into ping-pong repeats |
| | `18: HallDec` | `Additive` | `+0.30f` | Lengthens Dattorro hall tail |
| | `19: HallMix` | `Additive` | `+0.40f` | Opens wet cavernous trance wash |
| | `20: DuckPmp` | `Additive` | `+0.30f` | Deepens wet ducking/pump as space grows so lyrics stay dry-clear |
| | `22: DlyFdbk` | `Additive` | `+0.25f` | Sustains ping-pong trails |

### 3.2 Canonical C++17 Reference (`src/MacroRouter.h`)

```cpp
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
```

### 3.3 Bidirectional `parameterChanged()` & Re-Entrancy Control Flow (`src/EuroVox.cpp`)

Maintain `float baseNorm_[kNumPresetParams]` and `bool applyingMacros_ = false;` on `EuroVox`:

1. **Guard:** If `applyingMacros_` is true, or `index < 0 || index >= kFirstTelemetryParam`, return immediately.
2. **Bulk Loading (`isBulkLoading() == true` — preset switch or `"MPCP"` state restore):**
   - Store `baseNorm_[index] = getNormalised(index);` and return (never project or emit `audioMasterAutomate` during bulk load).
3. **Parameter 0 (`index == kOutputTrim`):**
   - Store `baseNorm_[0] = getNormalised(0);` and return immediately — strictly zero side effects (`AX-04`).
4. **Macro Edited (`1 <= index <= 4`):**
   - Store `baseNorm_[index] = getNormalised(index);` (kept for completeness; neutral on preset load is `0.50f`).
   - Run `applyMacro(index)`:
     ```cpp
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
     ```
5. **Detail Parameter Edited (`5 <= index <= 24`):**
   - Look up `int mIdx = kMacroBindings[index].macroParamIdx;`.
   - If `mIdx >= 1`, compute `baseNorm_[index] = inverseBaseNorm(index, getNormalised(index), getNormalised(mIdx));`.
   - Else store `baseNorm_[index] = getNormalised(index);`.
6. **Preset Selection (`mpc::Plugin::setProgram(int prog)`):**
   - Every `addProgram()` entry supplies `25` plain values (`0..24`), with `Param 0 = 0.0 dB` (`norm = 0.60f`) and `Params 1..4 = 0.0 %` (`norm = 0.50f`), stopping strictly before telemetry `25..28`.
   - `mpc::Plugin::setProgram()` sets `bulkLoading_ = true`, writes `0..24` (updating `baseNorm_[0..24]` cleanly), sets `bulkLoading_ = false`, flags `stateLoadPending_ = true` (triggering `reset()`), and calls `requestDisplayUpdate()` when `prepared_`.

---

## 4. DSP Signal Flow, Fast-Math Contract & Mathematical Specification

### 4.1 Overall Signal Routing

```text
Stereo In (L, R)  [read into local scalars before writing outputs — in-place/mono-alias safe]
   │
   ▼
[Stage 1: PreStage]
   HPF (80..300Hz) ──► MC Radio Blend (500Hz HP -> 3200Hz LP -> diode fastTanh -> 250Hz DC-block HP)
                   ──► Split-Band De-Esser (5500Hz 1-pole Xover; SC: 5500Hz HP2 -> 7500Hz BP2)
                   ──► Aphex Air Exciter (4800Hz HP2 -> asym fastTanh -> 5200Hz HP2 -> parallel blend)
                   ──► Euro Slam VCA Comp (-6..-24dB, 1.5..10:1, +11.5*slam auto-makeup)
   │                                                                                        │
   │                                                           (Tap: Dry Voice Envelope) ───┼──────┐
   ▼                                                                                        │      │
[Stage 2: PitchGritStage]                                                                   │      │
   H3000 MicroPitch (±cents, 8/18ms Haas, 25ms smoothstep win, Hermite4)                    │      │
   ──► Akai S1000 ZOH SRR & 12-Bit Quantizer (10% click-free intro blend)                   │      │
   │                                                                                        │      │
   ▼                                                                                        │      │
[Stage 3a: Beat-Repeat Stutter Freeze (Option A)]                                           │      │
   (Applied before space split so stutters feed delay/reverb tails;                         │      │
    auto-recaptures at 1-bar PPQ boundary; passes dry until > -48 dBFS on arm/load)         │      │
   │                                                                                        │      │
   ├──► (if GateRte == Full):    [Stage 3b: 16-Step PPQ Trance Gate] ──┐                    │      │
   └──► (if GateRte == WetOnly): Dry bypasses gate ────────────────────┤                    │      │
                                                                       ▼                    │      │
                                                  ┌────────────────────┴──────────────────┐ │      │
                                                  ▼ (Dry Path)                            ▼ (Wet)  │
                                                  │                    [Stage 4: DuckedSpaceStage] │
                                                  │                    ├─ Filtered Ping-Pong Delay │
                                                  │                    │  (fed by x_L ONLY — 0 comb│
                                                  │                    └─ Dattorro 1997 Hall       │
                                                  │                       (LinInterp ModAP + 20Hz  │
                                                  │                        tank DC blk + fixed T60)│
                                                  │                                       │        │
                                                  │                    (if WetOnly: Gate) │        │
                                                  │                                       ▼        │
                                                  │                    [Dual Wet Ducker] ◄─────────┘
                                                  │                    (Voice Env + 4/4 PPQ Pump)
                                                  │                                       │
                                                  └───────────────────► (+) ◄─────────────┘
                                                                         │
                                                                         ▼
                                                          [Master Out Trim (Param 0)]
                                                                         │
                                                                         ▼
                                                       [Soft Safety Ceiling (-0.3 dBFS)]
                                                                         │
                                                                         ▼
                                                                 Stereo Out (L, R)
```

### 4.2 Fast-Math & 8-Sample Sub-Block Contract (`src/DspUtils.h`)

To stay strictly **$< 4.0\%$ single-core CPU on ARM Cortex-A17 / Cortex-A53** at `48 kHz` (`>= 25x` realtime on x86 host), the inner sample loop MUST obey these four mandatory rules:

1. **Zero `tanhf` — Padé Rational `fastTanh(float x)`:**
   ```cpp
   inline float fastTanh(float x) {
       if (x <= -3.0f) return -1.0f;
       if (x >=  3.0f) return  1.0f;
       const float x2 = x * x;
       return x * (27.0f + x2) / (27.0f + 9.0f * x2);
   }
   ```
   ($C^1$-continuous at $\pm 3$, unity slope at $0$, 0 `expf` calls; used in MC Radio diode, Aphex Exciter, and Safety Ceiling.)
2. **Zero `sinf` in MicroPitch — Smoothstep Triangle Window:**
   Given phase $\phi \in [0, 1)$, let $t = 1.0 - |2.0\phi - 1.0| \in [0, 1]$:
   $$w_1(\phi) = t^2(3.0 - 2.0t), \qquad w_2(\phi) = 1.0 - w_1(\phi)$$
   (Identically $w_1 + w_2 \equiv 1.0$, zero derivative at wrap boundaries $\phi = 0, 0.5, 1$, 4 FLOPs, zero trig.)
3. **Zero `sinf`/`cosf` in Dattorro LFOs — Symplectic ("Magic Circle") Quadrature Oscillator:**
   In `prepare(sr)`: $\omega = 2.0 \sin(\pi f_{\text{lfo}} / f_s)$, initial state $(s, c) = (0, 1)$ (Tank A: $f_{\text{lfo}} = 0.95\text{ Hz}$; Tank B: $f_{\text{lfo}} = 0.71\text{ Hz}$).
   Per sample:
   ```cpp
   s += w * c;
   c -= w * s;
   ```
   Once per audio block (not per sample!), renormalize radius gently (`float invR = 1.0f / std::sqrt(s*s + c*c); s *= invR; c *= invR;`) to eliminate long-run floating-point amplitude drift.
4. **8-Sample Sub-Block Control Decimation (`kCtrlSubBlock = 8`, `0.167 ms` at `48 kHz`):**
   - Subdivide every `process(ctx)` call into sub-blocks of at most `8` frames.
   - At sub-block boundaries only:
     - Advance smoothers for biquad/delay targets (`HPF`, `DlySamples`, `HallDec`) and recompute RBJ biquad / decay coefficients only when changed by $> 10^{-5}$.
     - Evaluate dB/gain conversions (`log10f`/`powf` or IEEE-754 `fastLog2`/`fastExp2`) for **De-Esser**, **VCA Slam Comp**, and **Dual Wet Ducker** once per 8-sample sub-block, then **linearly ramp** the scalar gain across the 8 samples (`g += dg`).
     - This reduces dynamics/ducker transcendental CPU by **~8x** with zero audible artifacts.
5. **Denormal Flush & Sanitization:**
   ```cpp
   inline float flushDenormal(float x) {
       return (std::fabs(x) < 1.0e-18f) ? 0.0f : x;
   }
   inline float sanitizeAudio(float x) {
       return std::isfinite(x) ? flushDenormal(x) : 0.0f;
   }
   ```

---

### 4.3 Stage 1: `PreStage`

1. **Input HPF (`HPF`, Param `5`, `80..300 Hz`):**
   - 2nd-order RBJ Butterworth HPF ($Q = 0.70710678\text{f}$), Transposed Direct Form II, independent L/R state, updated at 8-sample sub-block rate when smoothed frequency changes.
2. **MC Radio Bandpass + Asymmetric Diode + DC Blocker (`MCRadio`, Param `11`, Audit 1.3 Fixed):**
   - Bypass computation when smoothed $m < 0.001\text{f}$.
   - Parallel wet branch:
     1. 2nd-order RBJ HPF at `500 Hz` ($Q = 0.70710678\text{f}$)
     2. 2nd-order RBJ LPF at `3200 Hz` ($Q = 0.90\text{f}$, vocal mid-honk) $\rightarrow b[n]$
     3. Asymmetric diode waveshaper (using `fastTanh`, precomputing `kBias = fastTanh(0.18f)`):
        $$r_{\text{raw}}[n] = \text{fastTanh}(3.2 \cdot b[n] + 0.18) - \text{fastTanh}(0.18)$$
     4. **Post-Shaper 1-Pole High-Pass / DC Blocker at `250 Hz` (Audit 1.3):**
        Removes all rectified negative DC offset before the De-Esser and VCA detector:
        $$a_{\text{dc}} = e^{-2\pi \cdot 250.0 / f_s}, \qquad r_{\text{lp}}[n] = (1 - a_{\text{dc}}) r_{\text{raw}}[n] + a_{\text{dc}} r_{\text{lp}}[n-1], \qquad r[n] = 0.75 \cdot \big(r_{\text{raw}}[n] - r_{\text{lp}}[n]\big)$$
     5. Crossfade with dry: $y[n] = (1 - m)x[n] + m \cdot r[n]$.
3. **Split-Band De-Esser (`DeEss`, Param `7`, Audit 1.4 Fixed):**
   - Bypass gain reduction when smoothed `deEss < 0.005f` (still advance crossover state or hard-bypass cleanly with smooth `g -> 1.0f` ramp).
   - **Complementary 1-Pole Crossover at `5500 Hz`** (guarantees exact flat reconstruction $x_{\text{lo}} + x_{\text{hi}} \equiv x$ when $g_{\text{deess}} = 1$):
     $$a = e^{-2\pi \cdot 5500.0 / f_s}, \qquad x_{\text{lo}}[n] = (1 - a)x[n] + a \cdot x_{\text{lo}}[n-1], \qquad x_{\text{hi}}[n] = x[n] - x_{\text{lo}}[n]$$
   - **Cascaded Sidechain Detector (Audit 1.4 — `-74 dB` rejection at `400 Hz`):**
     2nd-order RBJ Butterworth HPF at `5500 Hz` ($Q = 0.70710678$) $\rightarrow$ 2nd-order RBJ Bandpass at $f_0 = 7500\text{ Hz}$, $Q = 1.4$, on both channels $\rightarrow (s_L, s_R)$.
   - Stereo-linked rectified peak: $e_{\text{in}} = \max(|s_L|, |s_R|)$.
   - Per-sample 1-pole envelope follower: attack $\tau_a = 0.8\text{ ms}$, release $\tau_r = 35.0\text{ ms}$ ($\alpha = e^{-1 / (\tau f_s)}$).
   - **Sub-block (8-sample) gain computer** (ramped linearly across 8 samples):
     $$T_{\text{dB}} = -10.0 - 26.0 \cdot \text{deEss} \quad (\text{-10 dB down to -36 dB})$$
     $$\text{over}_{\text{dB}} = \max\!\left(0.0,\; 20\log_{10}(\max(e, 10^{-6})) - T_{\text{dB}}\right)$$
     $$\text{gr}_{\text{dB}} = \min(14.0,\; \text{over}_{\text{dB}} \cdot 0.75), \qquad g_{\text{deess}} = 10^{-\text{gr}_{\text{dB}} / 20}$$
   - High-band attenuation only: $y_c[n] = x_{\text{lo},c}[n] + g_{\text{deess}} \cdot x_{\text{hi},c}[n]$.
4. **Aphex-Style High-Frequency Air Exciter (`AirExc`, Param `6`):**
   - Bypass when smoothed `airExc < 0.005f`.
   - Extract high band via 2nd-order RBJ Butterworth HPF at `4800 Hz` $\rightarrow h[n]$.
   - Asymmetric soft harmonic generator (warm 2nd + crisp 3rd harmonics, zero `tanhf`):
     $$g_{\text{drv}} = 1.0 + 5.0 \cdot \text{airExc}, \qquad s[n] = \begin{cases} \text{fastTanh}(g_{\text{drv}} \cdot h[n]) & h[n] \ge 0 \\ 0.35 \cdot \text{fastTanh}(g_{\text{drv}} \cdot h[n]) & h[n] < 0 \end{cases}$$
   - Post-shaper 2nd-order RBJ Butterworth HPF at `5200 Hz` removes DC & sub-5 kHz intermodulation $\rightarrow h_{\text{clean}}[n]$.
   - Parallel blend: $y[n] = x[n] + (0.65 \cdot \text{airExc}) \cdot h_{\text{clean}}[n]$.
5. **Euro Slam Feed-Forward VCA Compressor (`Slam`, Param `8`, Audit 2.3 Calibrated):**
   - Stereo-linked detector: $x_{\text{det}} = \max(|x_L|, |x_R|)$, per-sample 1-pole follower with $\tau_a = 6.0\text{ ms}$, $\tau_r = 85.0\text{ ms}$.
   - Calibrated macro scaling from smoothed `slam` $\in [0, 1]$:
     - Threshold: $T_{\text{dB}} = -6.0 - 18.0 \cdot \text{slam}$ (`-6 dB` to `-24 dB`)
     - Ratio: $R = 1.5 + 8.5 \cdot \text{slam}$ (`1.5:1` to `10:1`)
     - Soft knee width: $W = 4.0\text{ dB}$
     - Auto-makeup gain: $M_{\text{dB}} = 11.5 \cdot \text{slam}$ (`0.0 dB` to `+11.5 dB` — lifts `-18 dBFS` quiet phrases to `-11.9 dBFS` while pinning `-6 dBFS` peaks at `-10.7 dBFS` at `slam = 1.0`).
   - **Sub-block (8-sample) quadratic soft-knee gain computer** ($L_{\text{dB}} = 20\log_{10}(\max(e, 10^{-6}))$, $d = L_{\text{dB}} - T_{\text{dB}}$):
     $$\text{gr}_{\text{dB}} = \begin{cases} 0 & 2d < -W \\ \dfrac{(1 - 1/R)(d + W/2)^2}{2W} & 2|d| \le W \\ (1 - 1/R)\cdot d & 2d > W \end{cases}$$
     $$g_{\text{comp}} = 10^{(M_{\text{dB}} - \text{gr}_{\text{dB}})/20}$$
     Linearly ramp $g_{\text{comp}}$ across the 8 samples: $y_c[n] = x_c[n] \cdot g_{\text{comp}}[n]$.
   - Track block-peak $\text{gr}_{\text{dB}}$ clamped to `[0, 24]` for telemetry `kMeterCompGr` (`Param 25`).
   - **Dry Voice Envelope Tap:** Immediately after the VCA compressor, pass $(y_L, y_R)$ to Stage 4's Dry-Voice Ducker detector.

---

### 4.4 Stage 2: `PitchGritStage`

1. **Eventide H3000 / Yamaha SPX90 Micro-Pitch Detuner (`MPitch` Param `9`, `Width` Param `10`):**
   - Always write input into `bufL[8192]` / `bufR[8192]` (mask `8191`; holds `85.3 ms` at `96 kHz` so enabling `Width` mid-phrase never reads stale silence); bypass tap reads/blending when smoothed `width < 0.005f`.
   - Window length: $W = 0.025 \cdot f_s$ samples (`25 ms`).
   - Stereo Haas base offsets: $d_{\text{base}, L} = 0.008 \cdot f_s$ (`8 ms`), $d_{\text{base}, R} = 0.018 \cdot f_s$ (`18 ms`).
   - Shift ratios (updated at 8-sample sub-block rate from $\Delta c \in [0, 20]$ cents):
     $$r_L = 2^{+\Delta c / 1200}, \qquad r_R = 2^{-\Delta c / 1200}$$
   - Per-sample phase update (**MUST use `std::floor`**, never `fmodf`, because $1 - r_L < 0$ — Audit 2.5):
     $$\phi \leftarrow \phi + \frac{1.0 - r}{W}, \qquad \phi \leftarrow \phi - \lfloor \phi \rfloor \in [0, 1)$$
   - Dual taps offset by `0.5`:
     $$\phi_1 = \phi, \qquad \phi_2 = (\phi + 0.5) - \lfloor \phi + 0.5 \rfloor$$
     $$d_1 = d_{\text{base}} + \phi_1 \cdot W, \qquad d_2 = d_{\text{base}} + \phi_2 \cdot W$$
   - Smoothstep triangle window (zero trig, exact unity sum):
     $$t = 1.0 - |2.0\phi_1 - 1.0|, \qquad w_1 = t^2(3.0 - 2.0t), \qquad w_2 = 1.0 - w_1$$
   - Read $v_1 = \text{buf}[wIdx - d_1]$ and $v_2 = \text{buf}[wIdx - d_2]$ using **4-point Catmull-Rom / Hermite cubic interpolation** to keep vocal top-end crisp.
   - Output blend: $y_c = (1 - \text{width}) x_c + \text{width} \cdot (w_1 v_1 + w_2 v_2)$.
2. **Akai S1000 / Rave Sample-Rate & 12-Bit Grit (`12Bit`, Param `12`):**
   - Bypass when smoothed `grit < 0.005f`.
   - Fractional zero-order-hold (ZOH) sample-rate reducer:
     - $f_{\text{virt}} = f_s \cdot (1.0 - 0.54 \cdot \text{grit})$ (`~22.08 kHz` at `48 kHz`, `grit = 1.0`).
     - Phase accumulator `srrPhase += f_virt / sr`; when `>= 1.0f`, wrap `srrPhase -= 1.0f` and latch `(holdL, holdR)`.
   - Mid-tread bit quantizer (compute `Q` and `invQ = 1.0f / Q` at 8-sample sub-block rate):
     - $Q = 2^{16.0 - 6.0 \cdot \text{grit}}$ (hits 12-bit at `grit = 0.67`, 10-bit at `1.0`).
     - $q_c = \text{roundf}(\text{hold}_c \cdot Q) \cdot \text{invQ}$.
   - Click-free intro ramp over bottom 10% of knob: $\text{mix} = \min(1.0\text{f}, \text{grit} \cdot 10.0\text{f})$; $y_c = (1 - \text{mix}) x_c + \text{mix} \cdot q_c$.

---

### 4.5 Stage 3: `GateStutterStage`

1. **Host Tempo & PPQ Synchronization (`ctx.transport`):**
   - Read `ctx.transport` at block start.
   - If `ctx.transport.tempoValid && ctx.transport.bpm >= 40.0 && ctx.transport.bpm <= 300.0`, use `tempo = ctx.transport.bpm`; else default `tempo = 138.0`.
   - `ppqPerSample = tempo / (60.0 * sr)`.
   - If `ctx.transport.ppqValid && ctx.transport.playing`, anchor block start `ppq = ctx.transport.ppqPos` and keep `freeRunPpq = ppq + numFrames * ppqPerSample`; otherwise advance `freeRunPpq` continuously per sample so Gate and 4/4 Pump audition live even when transport is stopped.
2. **Beat-Repeat Auto-Recapture Stutter Freeze (`Stutter` Param `16` — LOCKED OPTION A, Audit 1.2 + 1.5 + Trap 3):**
   - Pre-allocated ring buffers: `float stutL[131072]`, `float stutR[131072]` (`mask = 131071`, `1 MB` stereo — supports `1/8` down to `40 BPM` at `96 kHz` without clamping).
   - Division lengths in beats:
     - `0` (`Off`): inactive
     - `1` (`1/8`): `0.50` beats
     - `2` (`1/16`): `0.25` beats
     - `3` (`1/32`): `0.125` beats
     - `4` (`1/16T`): `1.0 / 6.0` beats (`0.166667`)
   - **Locked Option A Behavior (Zero Dead-Silence Freeze + Live Playability):**
     - Ring buffer continuously records incoming audio whenever `stutterMode == 0` **OR** `stutterState == WaitingForSignal`.
     - **On Preset Load / `reset()` / `Off -> Active`:**
       - Compute `loopLen = clamp(lround(divBeats * 60.0 / tempo * sr), 64, 130000)`.
       - Check recent audio activity (fast peak detector over incoming audio, threshold `-48 dBFS` $\equiv 0.003981\text{f}$).
       - If input is currently **below `-48 dBFS`** (e.g., loading Presets `24–26` in silence): enter `WaitingForSignal` (pass dry audio through cleanly, keep recording ring buffer, `stutterActive = false`). The instant input exceeds `-48 dBFS`, wait `loopLen` samples to capture a clean initial slice (passing dry during the first slice) and latch into `Looping`!
       - If input is currently **above `-48 dBFS`** (e.g., performer twists `Stutter` Q-Link live mid-vocal): latch **immediately** from the already-recorded trailing `loopLen` samples into `Looping`!
     - **1-Bar Auto-Recapture:** While `stutterMode != 0` and `Looping`, monitor `barIndex = (int64_t)std::floor(ppq / 4.0)`. Whenever `barIndex` changes, refresh the capture slice cleanly (`captureEnd = writeIdx` after updating live ring buffer on the recapture window, or seamlessly capture the next `loopLen` samples while crossfading `2 ms` into the fresh slice) — and if input at the bar boundary is silent (`< -48 dBFS`), return to `WaitingForSignal` so empty bars stay silent instead of infinitely looping stale audio.
     - **Click-Free Loop & Toggle Crossfade (`2 ms`, `fadeN = clamp(lround(0.002 * sr), 16, loopLen / 4)`):**
       - Within the last `fadeN` samples of each loop repetition, cosine/linear-crossfade the tail of `[loopStart .. loopStart + loopLen)` with the `fadeN` pre-roll samples immediately preceding `loopStart` (`(loopStart - fadeN + k) & 131071`).
       - Apply a `2 ms` dry/stutter crossfade ramp on every `Dry <-> Looping` transition.
     - Expose `stutterActive = (state == Looping)` for telemetry `kMeterStutLed` (`Param 28`).
3. **16-Step PPQ Trance Gate (`GatePat` Param `13`, `GateDpt` Param `14`, `GateSlw` Param `15`, `GateRte` Param `24`):**
   - Current 16th-note step index in a 4/4 bar:
     $$\text{step} = \left\lfloor \text{ppq} \cdot 4.0 \right\rfloor \bmod 16 \in [0, 15]$$
     (Use `int step = ((int)std::floor(ppq * 4.0)) & 15;` — automatically handles negative pre-roll PPQ cleanly in two's complement!)
   - **12 Hardcoded 16-Bit Step Masks** (MSB = step `0`, LSB = step `15`; `bool open = (kGateMasks[pat] >> (15 - step)) & 1`):
     ```cpp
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
     ```
   - Bypass gate multiplication when smoothed `gateDpt < 0.005f` (let gate gain glide to `1.0f`).
   - Target gain: `target = open ? 1.0f : (1.0f - gateDpt)`.
   - Slewed envelope: 1-pole filter with $\tau = \text{gateSlewMs} \times 10^{-3}$ (`2..35 ms`), coefficient updated at 8-sample sub-block rate.
   - Routing (`GateRte`, Param `24`):
     - `0` (`Full`): multiply both dry and wet send by `gateGain`.
     - `1` (`WetOnly`): dry path bypasses gate; multiply Stage 4's wet bus by `gateGain` before the Dual Wet Ducker.
   - Publish `(gateDpt >= 0.005f || ctx.transport.playing) ? (step + 1) : 0` to `kMeterGateStep` (`Param 27`, `0..16`).

---

### 4.6 Stage 4: `DuckedSpaceStage`

Ping-Pong Delay and Dattorro Hall run **in parallel** fed from the post-Stutter (and, when `GateRte == Full`, post-Gate) stereo signal, sum into a unified **Wet Bus** (optionally gated if `GateRte == WetOnly`), and pass through the **Dual Wet Ducker** before summing with Dry.

1. **Tempo-Synced Filtered Ping-Pong Delay (`DlyMix` Param `17`, `DlyDiv` Param `21`, `DlyFdbk` Param `22` — Audits 1.5, 2.2, 3.2 Fixed):**
   - Pre-allocated circular buffers: `float dlyL[262144]`, `float dlyR[262144]` (`mask = 262143`, `2 MB` stereo — covers `1/4` at `40 BPM / 96 kHz` = `144,000` samples without clamping).
   - Exact Beat Map (`DlyDiv` `0..3`):
     - `0` (`1/8`): `0.50` beats
     - `1` (`1/8D`): `0.75` beats (the vocal trance signature)
     - `2` (`1/4`): `1.00` beats
     - `3` (`1/16`): `0.25` beats (slapback)
   - Target delay samples: `dTarget = clamp(divBeats * 60.0 / tempo * sr, 64.0f, 260000.0f)`, smoothed with a `30 ms` 1-pole filter.
   - **Zero-Comb Ping-Pong Topology (Audit 2.2):**
     - Feed **`x_L` alone** (the shorter `8 ms` MicroPitch tap — NEVER `0.5 * (x_L + x_R)`, which comb-filters the `10 ms` Haas differential!).
     - Read delayed taps $t_L, t_R$ via linear interpolation.
     - Apply feedback loop 1-pole HPF (`450 Hz`) + 1-pole LPF (`3500 Hz`) to $(t_L, t_R) \rightarrow (f_L, f_R)$, flushing denormals.
     - Cross-feed writes (`fdbk` $\in [0, 0.85]$):
       $$\text{dlyL}[w] = x_L + \text{fdbk} \cdot f_R, \qquad \text{dlyR}[w] = \text{fdbk} \cdot f_L$$
     - First echo lands Left at $1T$, second Right at $2T$, third Left at $3T$.
   - Delay output: `(dlyMix * t_L, dlyMix * t_R)`.
2. **Dattorro (1997) 90s Digital Plate / Hall (`HallDec` Param `18`, `HallMix` Param `19`, `PreDly` Param `23` — Audits 1.1, 2.4, Trap 1 Fixed):**
   - Reference sample rate: $f_{\text{ref}} = 29761.0\text{ Hz}$. Scale every base tap length on `prepare(sr)` via `len = std::max(1, (int)std::lround(baseLen * (sr / 29761.0)))`.
   - Mono feed into reverb: $u = 0.5 \cdot (x_L + x_R)$ (for diffuse hall input, mono feed is standard in Dattorro 1997; pre-tank bandwidth LPF at `11000 Hz`).
   - Pre-allocated power-of-2 buffers (sized safely for up to `96 kHz`):
     - Pre-delay line: `16384` samples (`0..100 ms`, linear interpolated read smoothed over `20 ms`).
     - 4 Series Input Diffusers:
       - `AP_in1`: base `142`, $g = 0.75$ (`buf[1024]`)
       - `AP_in2`: base `107`, $g = 0.75$ (`buf[1024]`)
       - `AP_in3`: base `379`, $g = 0.625$ (`buf[2048]`)
       - `AP_in4`: base `277`, $g = 0.625$ (`buf[2048]`)
     - Figure-8 Cross-Coupled Tank (Halves A and B):
       - Input to Tank A: `diffused + decay * outTankB`; Input to Tank B: `diffused + decay * outTankA`.
       - **Tank A:** Modulated AP (`base 672`, excursion $\pm 8 \cdot (f_s / 29761)$ driven by `0.95 Hz` symplectic quadrature LFO, **linear interpolation** on read tap [Audit 2.4], $g = -0.70$, `buf[4096]`) $\rightarrow$ `D_A1` (`base 4453`, `buf[16384]`) $\rightarrow$ 1-pole damping LPF (`6500 Hz`) $\rightarrow$ **1-pole `20 Hz` Tank DC Blocker** [Audit 2.4] $\rightarrow \times \text{decay} \rightarrow$ `AP_A2` (`base 1800`, $g = 0.50$, `buf[8192]`) $\rightarrow$ `D_A2` (`base 3720`, `buf[16384]`).
       - **Tank B:** Modulated AP (`base 908`, excursion $\pm 8 \cdot (f_s / 29761)$ driven by `0.71 Hz` symplectic quadrature LFO, **linear interpolation** on read tap [Audit 2.4], $g = -0.70$, `buf[4096]`) $\rightarrow$ `D_B1` (`base 4217`, `buf[16384]`) $\rightarrow$ 1-pole damping LPF (`6500 Hz`) $\rightarrow$ **1-pole `20 Hz` Tank DC Blocker** [Audit 2.4] $\rightarrow \times \text{decay} \rightarrow$ `AP_B2` (`base 2656`, $g = 0.50$, `buf[16384]`) $\rightarrow$ `D_B2` (`base 3163`, `buf[16384]`).
   - **Allpass Recurrence Formula (unconditionally stable for $|g| < 1$):**
     $$v[n] = \text{flushDenormal}(x[n] - g \cdot d[n]), \qquad y[n] = g \cdot v[n] + d[n]$$
     (Write $v[n]$ into the delay line; $d[n]$ is the delayed read sample.)
   - **Corrected Decay Law (Audit 1.1 Fixed — `decay` is applied twice per half-loop, $L_{\text{half}} \approx 0.3627\text{ s}$):**
     Computed at 8-sample sub-block rate from smoothed $T_{60} \in [0.8, 8.0]\text{ s}$:
     $$\text{decay} = \text{clamp}\!\left(10^{-1.5 \cdot (0.3627 / T_{60})},\; 0.20,\; 0.945\right)$$
     (Yields `0.209` at $T_{60} = 0.8\text{ s}$ and `0.855` at $T_{60} = 8.0\text{ s}$.)
   - **Stereo Multi-Tap Output Matrix** (all base tap offsets scaled by $f_s / 29761.0$, clamped within buffer bounds):
     $$Y_L = 0.6 \cdot \big( D_{B1}[266] + D_{B1}[2974] - AP_{B2}[1913] + D_{B2}[1996] - D_{A1}[1990] - AP_{A2}[187] - D_{A2}[1066] \big)$$
     $$Y_R = 0.6 \cdot \big( D_{A1}[353] + D_{A1}[3627] - AP_{A2}[1228] + D_{A2}[2673] - D_{B1}[2111] - AP_{B2}[335] - D_{B2}[121] \big)$$
   - **Post-Tank Wet HPF:** 2nd-order RBJ Butterworth HPF at `350 Hz` ($Q = 0.70710678$) on $(Y_L, Y_R)$ to keep vocal trance halls airy over 909 kicks and rolling octave basslines.
   - Hall output: `(hallMix * Y_L, hallMix * Y_R)`.
3. **Dual Wet Ducker (`DuckPmp`, Param `20`, normalized $p \in [0, 1]$):**
   - Continuous split across `0.50` (`50%`):
     - If $p \le 0.50$: `voiceDuckMaxDb = 16.0f * (p * 2.0f)`, `pumpDepthDb = 0.0f`.
     - If $p > 0.50$: `voiceDuckMaxDb = 16.0f`, `pumpDepthDb = 18.0f * ((p - 0.50f) * 2.0f)`.
   - **Dry-Voice Envelope Ducker:**
     - Envelope follower on post-compressor dry vocal tap $\max(|d_L|, |d_R|)$, attack `8 ms`, release `240 ms`.
     - Evaluated at 8-sample sub-block rate:
       $$E_{\text{dB}} = 20\log_{10}(\max(e, 10^{-5})), \qquad u = \text{clamp}\!\left(\frac{E_{\text{dB}} + 34.0}{22.0},\; 0.0,\; 1.0\right), \qquad \text{voiceGrDb} = u \cdot \text{voiceDuckMaxDb}$$
   - **4/4 PPQ Wet Pump:**
     - Quarter-note phase $\beta = \text{ppq} - \lfloor \text{ppq} \rfloor \in [0, 1)$, evaluated at 8-sample sub-block rate (smoothly ramped across 8 samples):
     - Let $g_{\min} = 10^{-\text{pumpDepthDb}/20}$.
     - Click-free curve (`~7 ms` fall ramp at `138 BPM`):
       - For $\beta < 0.985$: let $r = 1.0 - \beta / 0.985$; $g_{\text{pump}} = 1.0 - (1.0 - g_{\min}) \cdot r^2 \sqrt{r}$ (exact $r^{2.5}$ using one `sqrtf` at sub-block rate, zero `powf`!).
       - For $\beta \ge 0.985$: linear ramp from `1.0` down to $g_{\min}$ across $[0.985, 1.0)$.
     - $\text{pumpGrDb} = -20.0 \log_{10}(\max(g_{\text{pump}}, 10^{-4}))$.
   - **Combined Wet Gain:**
     $$\text{totalWetGrDb} = \min(24.0,\; \text{voiceGrDb} + \text{pumpGrDb}), \qquad g_{\text{wet}} = 10^{-\text{totalWetGrDb} / 20}$$
     Linearly ramp $g_{\text{wet}}$ across the 8-sample sub-block, multiply `(wetL, wetR) *= g_wet`, and track block-peak `totalWetGrDb` for telemetry `kMeterDuckGr` (`Param 26`).

---

### 4.7 Stage 5: Output Summing, Master `Out Trim` (`Param 0`) & `-0.3 dBFS` Soft Safety Ceiling

1. Sum dry + wet: $s_c = \text{dry}_c + \text{wet}_c$.
2. Apply smoothed Master `Out Trim` (`Param 0`, `10^(trimDb / 20)`): $z_c = s_c \cdot g_{\text{trim}}$.
3. Apply transparent `-0.3 dBFS` soft safety ceiling (using `fastTanh` — zero `tanhf` calls):
   ```cpp
   inline float softCeiling(float x) {
       constexpr float kThresh   = 0.89125f; // -1.0 dBFS
       constexpr float kHeadroom = 0.07480f; // asymptotically -0.3 dBFS (0.96605)
       const float ax = std::fabs(x);
       if (ax <= kThresh) return x;
       const float over = (ax - kThresh) / kHeadroom;
       const float limited = kThresh + kHeadroom * fastTanh(over);
       return (x >= 0.0f) ? limited : -limited;
   }
   ```
4. Write `outputs[0][i] = sanitizeAudio(softCeiling(zL))` and `outputs[1][i] = sanitizeAudio(softCeiling(zR))`.

---

## 5. State Serialization (`MPCP` + `EVXB`), Telemetry & Host Contract

### 5.1 Extra-State Shadow Persistence (`EVXB` — 112 Bytes)

`mpc::Plugin` handles VST2 `effGetChunk`/`effSetChunk` automatically via its `"MPCP"` v2 format (saving all `29` parameters by `id`, `plain`, and `normalised`), then invokes `saveExtraState()` / `loadExtraState()` for the shadow macro baselines:

- **Binary Layout (`EVXB`, little-endian, exact `112` bytes):**
  - Bytes `0..3`: Magic `{'E', 'V', 'X', 'B'}`
  - Bytes `4..7`: `uint32_t version = 1`
  - Bytes `8..11`: `uint32_t numBase = 25`
  - Bytes `12..111`: `25` IEEE-754 `float32` values `baseNorm_[0..24]` clamped to `[0.0f, 1.0f]`
- **CRITICAL `loadExtraState()` Invariant (`host_sim` Check 3 Safe — proven in `Azathoth.cpp`):**
  - Validate `size >= 112`, `memcmp(data, "EVXB", 4) == 0`, `version == 1`, and `numBase == 25`.
  - Restore `baseNorm_[0..24]` (clamping finite values to `[0.0f, 1.0f]`).
  - **Do NOT overwrite `params_[0..24]` or fire `audioMasterAutomate` inside `loadExtraState()`!** `"MPCP"` has ALREADY restored the exact active parameter values verbatim; restoring `baseNorm_[0..24]` alone guarantees both exact macro-offset restoration (returning macros to `0.50f` lands identically on `baseNorm_`) AND bit-exact `host_sim` Check 3 round-trip even when `host_sim` randomizes parameters into clamped corners!

### 5.2 Live Telemetry Gating & Throttling (`Params 25..28`)

Matches `Azathoth.cpp` and `Mushin` Hardware Lessons #2 & #7:

- `info.tailSamples = (int)(8.5 * 48000)` (`408000` samples, matching max `8.0 s` Dattorro hall decay).
- Telemetry parameters `25..28` have `automatable = false` and are **never** written in `reset()` or `addProgram()`.
- Maintain `blocksSinceReset_` (reset to `0` in `reset()`) and `samplesSinceMeterNotify_`:
  - Only update and notify telemetry when `++blocksSinceReset_ > 4` (keeps `host_sim` Check 3 two-block chunk verification 100% deterministic!).
  - Throttle host notifications to `~30 Hz` (`meterNotifyPeriodSamples_ = std::max(128, (int)(sampleRate / 30.0))`).
  - Quantize to FilmStrip frame index before notifying (`33` frames for `Comp GR` / `Duck GR`, `17` frames for `Gate Step`, `2` frames for `Stut LED`), and call `notifyHostParameterChanged(idx)` **only when the frame index changes** — zero queue flooding on silent tracks.

### 5.3 Known MPC OS Multi-Instance `.xpl` Quirk

Document in `plugins/EuroVox/README.md`: built-in programs (`effSetProgram`) are 100% isolated per instance even on the same track, whereas loading a `.xpl` file from disk on MPC OS `3.10.1.x` applies to all same-`uid` instances on the same track (workaround: use built-in programs on same-track stacks or place a second instance on a Submix/separate track).

---

## 6. Declarative UI (`ui.json` / `TUI.json` / `Q-Links.json`), Filmstrips & MPC Sample Knob FX

### 6.1 Touchscreen Layout (`1280 × 628`, `"qlinkGroups": "rows"`)

Strict **blocks of 4** across **3 tabs**, zero generic `slider` widgets (knobs, bipolar knobs, menu-overlay choice knobs, and switches exclusively):

#### Tab 1: `MAIN` (Perform Surface & Live Telemetry — 2 Rows × 4 = 8 Controls)
- **Top Visual Telemetry Zone (`acceptsHWFocus: "No"`, declared BEFORE interactive widgets in draw order):**
  - `16-LED Trance Gate Playhead Strip` (`Param 27`, `17` frames: frame `0` idle, frames `1..16` playhead step highlight) + `STUT` status lamp (`Param 28`, `2` frames).
  - Dual vertical segmented LED meters on right strip: `COMP GR` (`Param 25`, `33` frames, amber/cyan `0..24 dB`) and `DUCK GR` (`Param 26`, `33` frames, magenta `0..24 dB`).
- **Row 0 — Hardware Q-Link Bank 0 (Bipolar Quick Macros):**
  1. `M:PRES` (`Param 1`, bipolar knob)
  2. `M:WIDE` (`Param 2`, bipolar knob)
  3. `M:GATE` (`Param 3`, bipolar knob)
  4. `M:SPACE` (`Param 4`, bipolar knob)
- **Row 1 — Hardware Q-Link Bank 1 (Live Performance & Master Trim):**
  1. `Stutter` (`Param 16`, knob + `overlay: "menu"`)
  2. `DuckPmp` (`Param 20`, knob — `0..50%` Voice Duck / `50..100%` +4x4 Pump)
  3. `GatePat` (`Param 13`, knob + `overlay: "menu"`)
  4. `Out Trim` (`Param 0`, bipolar knob)

#### Tab 2: `SCULPT` (Full 16-Knob 1990s Vocal Rack — 4 Rows × 4 = 16 Controls)
Maps 1:1 to all 16 knobs on **MPC X** simultaneously (zero paging) and 4 clean Q-Link pages on **MPC Live II**:

| Row / Q-Link Bank | Col 1 | Col 2 | Col 3 | Col 4 |
|---|---|---|---|---|
| **Row 0 (`PRE`)** | `HPF` (`5`, knob) | `AirExc` (`6`, knob) | `DeEss` (`7`, knob) | `Slam` (`8`, knob) |
| **Row 1 (`CHAR`)** | `MPitch` (`9`, knob) | `Width` (`10`, knob) | `MCRadio` (`11`, knob) | `12Bit` (`12`, knob) |
| **Row 2 (`GATE`)** | `GatePat` (`13`, knob+menu) | `GateDpt` (`14`, knob) | `GateSlw` (`15`, knob) | `Stutter` (`16`, knob+menu) |
| **Row 3 (`SPACE`)** | `DlyMix` (`17`, knob) | `HallDec` (`18`, knob) | `HallMix` (`19`, knob) | `DuckPmp` (`20`, knob) |

#### Tab 3: `SETUP` (Spatial & Routing Configuration — 1 Row × 4 = 4 Controls)
- **Row 0 (`SPACE & GATE CFG`):**
  1. `DlyDiv` (`Param 21`, knob + `overlay: "menu"`)
  2. `DlyFdbk` (`Param 22`, knob)
  3. `PreDly` (`Param 23`, knob)
  4. `GateRte` (`Param 24`, switch / 2-state toggle)

### 6.2 FilmStrip Asset Manifest & Hardware Skinning Invariants (`tools/gen_eurovox_skin.py`)

Late-90s dark Euro-trance rack palette: `#11141C` brushed slate faceplate, `#00E5FF` electric cyan arcs/LEDs, `#FF2A85` magenta ducking/stutter accents, `#FFB020` amber negative-macro sweep, `#E8EDF5` crisp labels.

Every vertical PNG strip MUST obey **`height <= 4096 px`** (`AX-11`):

| Asset File | Type | Frame (`W × H`) | Frames | Total PNG (`W × H`) | Purpose |
|---|---|---|---:|---|---|
| `bg_main.png` / `bg_sculpt.png` / `bg_setup.png` | `Regular` | `1280 × 628` | `1` | `1280 × 628` | Static tab backdrops with section frames |
| `knob_macro_bi.png` | `FilmStrip` | `128 × 128` | `31` | `128 × 3968` | Bipolar Bank 0 macro knobs (frame `15` = neutral) |
| `knob_cyan.png` | `FilmStrip` | `96 × 96` | `41` | `96 × 3936` | Standard unipolar DSP knobs (`PRE`/`CHAR`/`GATE`/`SPACE`) |
| `knob_magenta.png` | `FilmStrip` | `96 × 96` | `41` | `96 × 3936` | Accent knobs (`Stutter`, `DuckPmp`) |
| `knob_trim_bi.png` | `FilmStrip` | `96 × 96` | `41` | `96 × 3936` | Bipolar `Out Trim` knob (frame `20` = `0.0 dB`) |
| `meter_comp_gr.png` | `FilmStrip` | `36 × 120` | `33` | `36 × 3960` | Top-down amber/cyan `COMP GR` segmented meter |
| `meter_duck_gr.png` | `FilmStrip` | `36 × 120` | `33` | `36 × 3960` | Top-down magenta `DUCK GR` segmented meter |
| `gate_playhead.png` | `FilmStrip` | `880 × 72` | `17` | `880 × 1224` | 16-LED horizontal PPQ step chaser (`0`=idle, `1..16`=step) |
| `stut_lamp.png` | `FilmStrip` | `72 × 32` | `2` | `72 × 64` | `STUT` active indicator lamp (`IDLE`/`HOLD`) |
| `switch_route.png` | `FilmStrip` | `96 × 48` | `2` | `96 × 96` | `GateRte` (`Full` / `WetOnly`) illuminated toggle |

**Mandatory `TUI.json` Hygiene Rules (Hardware-Verified on MPC Live Mk II):**
1. Generate/patch `TUI.json` exclusively via `tools/gen_ui.py` (`gen_ui.Obj` + `gen_ui.dump_json`) to preserve duplicate `"version"` keys in menu overlays.
2. Any recursive tree walker MUST test `isinstance(o, gen_ui.Obj)` **before** `isinstance(o, list)`.
3. Static `Text` labels MUST set `"handleName": "Invalid"` and `"showWhenDataModelInvalid": "Show"`.
4. Read-only meter/lamp `Image` widgets MUST set `"acceptsHWFocus": "No"` and precede interactive controls in `componentsData`.
5. Keep `stringReplacements` for `"Parameter 13"` (`GatePat`), `"Parameter 16"` (`Stutter`), `"Parameter 21"` (`DlyDiv`), and `"Parameter 24"` (`GateRte`) strictly synchronized with `EuroVox.cpp` choice arrays.

### 6.3 Permanent MPC Sample Knob FX Mapping (`plugin.json`)

```json
{
  "shortName": "EuroVox",
  "knobs": [
    { "parameter": 1, "label": "M:PRES" },
    { "parameter": 2, "label": "M:WIDE" },
    { "parameter": 4, "label": "M:SPACE" }
  ],
  "shiftKnobs": [
    { "parameter": 3,  "label": "M:GATE" },
    { "parameter": 16, "label": "Stutter" },
    { "parameter": 13, "label": "GatePat" }
  ]
}
```

- On MPC Sample (Firmware $\ge$ `1.4.0`), Program `0` (`93 Euro Diva Lead`) loads immediately; the 3 normal knobs give instant bipolar control over Tone/Slam, Stereo Width, and Ducked Delay+Hall, while SHIFT exposes Trance Gate depth, live Stutter rolls, and all 12 Gate Patterns. All labels are $\le 7$ characters.

---

## 7. Factory Presets Specification (`src/FactoryPresets.h` — 32 Presets)

### 7.1 Bank Design Rules

- `kNumFactoryPresets = 32`: **Bank A (`00..15`) = 16 Core Presets**, **Bank B (`16..31`) = 16 Creative Presets**.
- Every preset initializes **`Param 0` (`Out Trim`) = `0.0 dB`** and **Bank 0 Macros (`1..4`) = `0.0 %` (`0.50f` neutral)**.
- **Macro-Armed Gate Patterns:** Even on non-gated Core presets (`GateDpt = 0.00f`), `GatePat` (`Param 13`) is pre-selected to a musically matching pattern so sweeping `M:GATE` clockwise drops directly into a genre-accurate chop.
- **Clean `ActiveProp` Isolation:** Clean diva/trance presets set `MCRadio = 0.00f` and `12Bit = 0.00f` so sweeping `M:WIDE` never introduces distortion or aliasing; MC/Rave/Lo-Fi presets set them `> 0.0f` so `M:WIDE` scales character intensity cleanly.
- **Presets `24`, `25`, `26` (`Stutter` Armed):** Safe out of the box under **Locked Option A** (dry pass-through while silent `< -48 dBFS`; live 1-bar beat-repeat auto-recapture as soon as audio enters).
- **Centered Discrete Bins:** All normalized discrete values map unambiguously under `mpc::Param::Kind::Choice` (`lround(norm * (N - 1))`):
  - `GatePat` (`0..11`): `0.04, 0.12, 0.21, 0.29, 0.38, 0.46, 0.54, 0.62, 0.71, 0.79, 0.88, 0.96`
  - `Stutter` (`0..4`): `0.00` (`Off`), `0.30` (`1/8`), `0.50` (`1/16`), `0.70` (`1/32`), `0.90` (`1/16T`)
  - `DlyDiv` (`0..3`): `0.12` (`1/8`), `0.38` (`1/8D`), `0.62` (`1/4`), `0.88` (`1/16`)
  - `GateRte` (`0..1`): `0.00` (`Full`), `1.00` (`WetOnly`)
- All preset names are $\le 19$ ASCII characters (safe under `kVstMaxProgNameLen = 24`).

### 7.2 Bank A: 16 Core Presets (`00–15`)

| # | Preset Name | Sonic Role & Era Target | Armed `M:GATE` Mask |
|---:|---|---|---|
| `00` | `93 Euro Diva Lead` | Snap! / La Bouche forward lead: crisp Aphex air, firm slam, $\pm 9\text{ ct}$ H3000 width, tight plate + `1/8D` echo | `P01` Offbeat 8th |
| `01` | `95 Anthem Chorus` | Bigger Corona / Culture Beat hook: wider detune, heavier slam, lush `3.2 s` hall | `P07` Euro Syncopated |
| `02` | `99 Trance Float` | ATB / Chicane / Lasgo signature float: high air + de-ess, `4.8 s` pre-delayed hall, deep voice duck | `P04` Classic Trance 1 |
| `03` | `01 Uplifting Diva` | Peak-time OceanLab / Dutch trance: `6.0 s` hall, `1/8D` ping-pong, full voice duck + 4/4 wet pump | `P05` Classic Trance 2 |
| `04` | `Ibiza Sunset Vox` | Warm Balearic breakdown vocal: lower HPF, gentle slam, `1/4` ping-pong, soft hall bloom | `P09` Breakdown Breath |
| `05` | `MC Euro Rap Lead` | Forward 90s Eurodance male MC verse: tight HPF, heavy slam, light radio focus, tight `1/16` slap | `P11` 3-3-2 Club Chop |
| `06` | `MC Radio Megaphone` | Bandpassed breakdown / intro MC voice: heavy diode radio grit, subtle 12-bit bite, `1/8` echo | `P02` 16th Machine |
| `07` | `Rave S1000 Hook` | Early-90s Akai S1000 sampled diva stab: 12-bit / `~28 kHz` crunch, bright plate, `1/8` ping-pong | `P07` Euro Syncopated |
| `08` | `Clean Pop Strip` | Mix-ready vocal channel strip: HPF, de-ess, glossy air, controlled VCA, minimal space (`M:SPACE` ready) | `P01` Offbeat 8th |
| `09` | `Intimate Verse` | Close, dry-leaning pre-drop verse: soft compression, subtle width, short pre-delayed plate | `P09` Breakdown Breath |
| `10` | `Wide Ad-Lib Throw` | High-passed stereo ad-lib vocal pushed wide into high-feedback `1/8D` echoes and ducked hall | `P05` Classic Trance 2 |
| `11` | `Club Backing Stack` | Thick SPX90/H3000 chorused backing doubles sitting outside the mono center lead | `P08` Anthem Gallop |
| `12` | `Dutch Trance Air` | Hyper-bright 2000s trance shimmer: aggressive de-ess + high air, `6.5 s` hall, `75 ms` pre-delay, strong pump | `P04` Classic Trance 1 |
| `13` | `Hard House MC` | High-slam UK/Euro club MC cut: heavy compression, mid-honk radio punch, crisp `1/16` slapback | `P12` Rapid Phrase |
| `14` | `Euro Slapback Lead` | 1991–92 Hi-NRG / early Euro lead with prominent filtered `1/16` ping-pong slap and tight bright plate | `P01` Offbeat 8th |
| `15` | `Ducked Delay Vox` | Dry-front diva with minimal reverb and loud `1/8D` ping-pong echoes blooming strictly in phrase gaps | `P06` Dotted 16th Roll |

### 7.3 Bank B: 16 Creative Presets (`16–31`)

| # | Preset Name | Sonic Role & Sound-Design Hook | Active Engine Feature |
|---:|---|---|---|
| `16` | `Gated Trance Pad` | Classic 16-step trance vocal pad over wide detune, `4.5 s` hall, and 4/4 wet pump | `P04` Full (`95%`) |
| `17` | `Wet Tail Gate` | Dry lyrics stay untouched while massive `5.5 s` hall + `1/8D` echoes chop on the grid | `P05` **WetOnly** |
| `18` | `Euro Offbeat Pump` | Hard 8th-note offbeat Euro chop with snappy `4 ms` slew and `1/8` ping-pong | `P01` Full (`92%`) |
| `19` | `16th Machine Vox` | Relentless 16th-note trance machine-gun gate with ultra-tight `2.5 ms` slew | `P02` Full (`96%`) |
| `20` | `Dotted 16th Roll` | Polyrhythmic 3-step trance chop feeding a `6.0 s` cavernous hall | `P06` Full (`90%`) |
| `21` | `Anthem Gallop Chop` | Driving gallop rhythm with S1000 12-bit grit and `1/8D` echo | `P08` Full (`92%`) |
| `22` | `3-3-2 Club Chop` | Syncopated tresillo rave vocal chop with radio edge and tight `1/16` slap | `P11` Full (`88%`) |
| `23` | `Half-Time Chop` | Wide half-time breakdown chop swimming in a `7.0 s` pumped hall | `P10` Full (`90%`) |
| `24` | `Pre-Drop 1/16 Roll` | Beat-repeat `1/16` roll + radio edge + rising high-feedback `1/8D` throw | `Stutter = 1/16` (Opt A) |
| `25` | `Glitch 1/32 Freeze` | Beat-repeat `1/32` robotic rave buzz with 12-bit crunch and wide pitch spread | `Stutter = 1/32` (Opt A) |
| `26` | `Triplet Build Roll` | Beat-repeat `1/16T` triplet roll feeding a **WetOnly** gated reverb riser | `Stutter = 1/16T` + WetGate |
| `27` | `Lo-Fi Telephone` | Full megaphone saturation + heavy 12-bit aliasing + gritty `1/4` echo | `MCRadio 1.0` + `12Bit 0.85` |
| `28` | `Cathedral Freeze` | `8.0 s` max hall, `95 ms` pre-delay, $\pm 18\text{ ct}$ spread — turns phrases into ambient pads | `HallDec 1.0` + `Width 0.72` |
| `29` | `Gated Shimmer Cloud` | **WetOnly** breath-gated `8.0 s` hall + max $\pm 20\text{ ct}$ detune + `1/4` ping-pong cloud | `P09` **WetOnly** + Max Hall |
| `30` | `Supersaw Euro Stack` | Repurposed for 90s supersaw leads/stabs: Aphex bite, wide detune, syncopated Euro gate | `P07` Full (`85%`) |
| `31` | `Hoover Rave Gate` | Repurposed for Hoover pads/chants: 12-bit edge, off-grid 16th gate, aggressive 4/4 pump | `P03` Full (`94%`) |

### 7.4 Drop-In C++17 Header (`src/FactoryPresets.h`)

Register into `mpc::Plugin::addProgram()` in `EuroVox::EuroVox()` by building a `25`-element `plainValues` vector:
- `plainValues[0] = 0.0f` (`Out Trim = 0.0 dB`)
- `plainValues[1..4] = 0.0f` (`M:PRES..M:SPACE = 0.0 %`, i.e., `norm = 0.50f`)
- `plainValues[5 + k] = param(5 + k).toPlain(pr.baseNorm[k])` for `k = 0..19`.

```cpp
#pragma once

namespace eurovox {

static constexpr int kNumFactoryPresets = 32;

struct FactoryPreset {
    const char* name;
    // Normalized baseline values for Params 5..24 (Param 0 = 0.0 dB; Macros 1..4 = 0.50f neutral)
    // B1 (5..8):   HPF,    AirExc, DeEss,  Slam
    // B2 (9..12):  MPitch, Width,  MCRad,  12Bit
    // B3 (13..16): GPat,   GDpt,   GSlw,   Stut
    // B4 (17..20): DlyMix, HDec,   HMix,   DckPmp
    // B5 (21..24): DlyDiv, DlyFb,  PreDly, GRte
    float baseNorm[20];
};

static constexpr FactoryPreset kFactoryPresets[kNumFactoryPresets] = {
    // ======================== CORE PRESETS (00..15) ========================
    { "93 Euro Diva Lead", {
        0.42f, 0.45f, 0.40f, 0.65f,   // B1: HPF, Air, DeEss, Slam
        0.45f, 0.32f, 0.00f, 0.00f,   // B2: MPitch, Width, MCRadio, 12Bit
        0.04f, 0.00f, 0.42f, 0.00f,   // B3: P01 (Offbeat 8th), Off, Slew, Stut Off
        0.24f, 0.45f, 0.28f, 0.36f,   // B4: DlyMix, HallDec, HallMix, Voice Duck
        0.38f, 0.42f, 0.40f, 0.00f    // B5: 1/8D, Fdbk, 40ms Pre, Full
    }},
    { "95 Anthem Chorus", {
        0.46f, 0.52f, 0.45f, 0.72f,
        0.58f, 0.42f, 0.00f, 0.00f,
        0.54f, 0.00f, 0.35f, 0.00f,   // Armed: P07 (Euro Syncopated)
        0.30f, 0.60f, 0.38f, 0.44f,
        0.38f, 0.48f, 0.50f, 0.00f
    }},
    { "99 Trance Float", {
        0.48f, 0.60f, 0.55f, 0.60f,
        0.55f, 0.40f, 0.00f, 0.00f,
        0.29f, 0.00f, 0.48f, 0.00f,   // Armed: P04 (Classic Trance 1)
        0.38f, 0.78f, 0.52f, 0.48f,
        0.38f, 0.55f, 0.65f, 0.00f
    }},
    { "01 Uplifting Diva", {
        0.50f, 0.58f, 0.52f, 0.66f,
        0.52f, 0.38f, 0.00f, 0.00f,
        0.38f, 0.00f, 0.45f, 0.00f,   // Armed: P05 (Classic Trance 2)
        0.42f, 0.86f, 0.58f, 0.82f,   // Full Voice Duck + 4/4 Wet Pump
        0.38f, 0.58f, 0.70f, 0.00f
    }},
    { "Ibiza Sunset Vox", {
        0.32f, 0.38f, 0.35f, 0.42f,
        0.40f, 0.30f, 0.00f, 0.00f,
        0.71f, 0.00f, 0.62f, 0.00f,   // Armed: P09 (Breakdown Breath)
        0.32f, 0.72f, 0.46f, 0.30f,
        0.62f, 0.50f, 0.60f, 0.00f    // 1/4 Ping-Pong
    }},
    { "MC Euro Rap Lead", {
        0.52f, 0.30f, 0.32f, 0.80f,
        0.20f, 0.14f, 0.25f, 0.00f,   // Subtle radio focus (ActiveProp live)
        0.88f, 0.00f, 0.25f, 0.00f,   // Armed: P11 (3-3-2 Club Chop)
        0.18f, 0.14f, 0.12f, 0.22f,
        0.88f, 0.28f, 0.12f, 0.00f    // 1/16 Slap
    }},
    { "MC Radio Megaphone", {
        0.62f, 0.15f, 0.30f, 0.78f,
        0.15f, 0.10f, 0.85f, 0.15f,   // Radio + light 12-bit (both ActiveProp live)
        0.12f, 0.00f, 0.22f, 0.00f,   // Armed: P02 (16th Machine)
        0.24f, 0.18f, 0.10f, 0.25f,
        0.12f, 0.35f, 0.15f, 0.00f    // 1/8 Echo
    }},
    { "Rave S1000 Hook", {
        0.45f, 0.34f, 0.28f, 0.72f,
        0.35f, 0.26f, 0.12f, 0.72f,   // S1000 12-bit crunch
        0.54f, 0.00f, 0.30f, 0.00f,   // Armed: P07 (Euro Syncopated)
        0.36f, 0.52f, 0.36f, 0.32f,
        0.12f, 0.48f, 0.35f, 0.00f    // 1/8 Ping-Pong
    }},
    { "Clean Pop Strip", {
        0.34f, 0.36f, 0.35f, 0.46f,
        0.28f, 0.18f, 0.00f, 0.00f,
        0.04f, 0.00f, 0.45f, 0.00f,
        0.00f, 0.28f, 0.14f, 0.22f,
        0.38f, 0.30f, 0.30f, 0.00f
    }},
    { "Intimate Verse", {
        0.30f, 0.32f, 0.42f, 0.38f,
        0.22f, 0.16f, 0.00f, 0.00f,
        0.71f, 0.00f, 0.58f, 0.00f,
        0.14f, 0.38f, 0.24f, 0.32f,
        0.38f, 0.34f, 0.45f, 0.00f
    }},
    { "Wide Ad-Lib Throw", {
        0.60f, 0.56f, 0.48f, 0.58f,
        0.72f, 0.58f, 0.00f, 0.00f,
        0.38f, 0.00f, 0.42f, 0.00f,
        0.52f, 0.80f, 0.56f, 0.46f,
        0.38f, 0.68f, 0.68f, 0.00f
    }},
    { "Club Backing Stack", {
        0.65f, 0.42f, 0.45f, 0.62f,
        0.70f, 0.62f, 0.00f, 0.00f,
        0.62f, 0.00f, 0.38f, 0.00f,   // Armed: P08 (Anthem Gallop)
        0.22f, 0.55f, 0.40f, 0.34f,
        0.12f, 0.40f, 0.35f, 0.00f
    }},
    { "Dutch Trance Air", {
        0.54f, 0.74f, 0.68f, 0.64f,
        0.58f, 0.44f, 0.00f, 0.00f,
        0.29f, 0.00f, 0.46f, 0.00f,
        0.44f, 0.90f, 0.62f, 0.78f,   // Strong Duck + 4/4 Wet Pump
        0.38f, 0.62f, 0.75f, 0.00f
    }},
    { "Hard House MC", {
        0.56f, 0.35f, 0.34f, 0.86f,
        0.24f, 0.16f, 0.45f, 0.20f,
        0.96f, 0.00f, 0.18f, 0.00f,   // Armed: P12 (Rapid Phrase)
        0.26f, 0.20f, 0.14f, 0.24f,
        0.88f, 0.38f, 0.10f, 0.00f    // 1/16 Slapback
    }},
    { "Euro Slapback Lead", {
        0.44f, 0.44f, 0.38f, 0.64f,
        0.36f, 0.26f, 0.00f, 0.00f,
        0.04f, 0.00f, 0.40f, 0.00f,
        0.42f, 0.34f, 0.24f, 0.28f,
        0.88f, 0.36f, 0.22f, 0.00f    // 1/16 Ping-Pong Slap
    }},
    { "Ducked Delay Vox", {
        0.46f, 0.50f, 0.46f, 0.62f,
        0.42f, 0.30f, 0.00f, 0.00f,
        0.46f, 0.00f, 0.40f, 0.00f,   // Armed: P06 (Dotted 16th Roll)
        0.56f, 0.30f, 0.16f, 0.50f,   // Max Pure Voice Duck (no 4/4 pump)
        0.38f, 0.66f, 0.35f, 0.00f    // 1/8D Ping-Pong Bloom
    }},

    // ====================== CREATIVE PRESETS (16..31) ======================
    { "Gated Trance Pad", {
        0.45f, 0.52f, 0.45f, 0.56f,
        0.65f, 0.52f, 0.00f, 0.00f,
        0.29f, 0.95f, 0.42f, 0.00f,   // P04 (Classic Trance 1), Full Gate
        0.36f, 0.76f, 0.50f, 0.72f,
        0.38f, 0.54f, 0.55f, 0.00f
    }},
    { "Wet Tail Gate", {
        0.45f, 0.56f, 0.50f, 0.60f,
        0.50f, 0.36f, 0.00f, 0.00f,
        0.38f, 0.94f, 0.40f, 0.00f,   // P05 (Classic Trance 2)
        0.48f, 0.84f, 0.66f, 0.40f,
        0.38f, 0.62f, 0.60f, 1.00f    // WetOnly Gate
    }},
    { "Euro Offbeat Pump", {
        0.44f, 0.48f, 0.38f, 0.68f,
        0.45f, 0.34f, 0.00f, 0.00f,
        0.04f, 0.92f, 0.24f, 0.00f,   // P01 (Offbeat 8th), snappy ~4ms slew
        0.34f, 0.52f, 0.34f, 0.55f,
        0.12f, 0.46f, 0.35f, 0.00f
    }},
    { "16th Machine Vox", {
        0.50f, 0.54f, 0.44f, 0.66f,
        0.60f, 0.46f, 0.00f, 0.00f,
        0.12f, 0.96f, 0.08f, 0.00f,   // P02 (16th Machine), tight ~2.5ms slew
        0.38f, 0.70f, 0.48f, 0.76f,
        0.38f, 0.52f, 0.50f, 0.00f
    }},
    { "Dotted 16th Roll", {
        0.46f, 0.56f, 0.46f, 0.58f,
        0.56f, 0.44f, 0.00f, 0.00f,
        0.46f, 0.90f, 0.32f, 0.00f,   // P06 (Dotted 16th Roll)
        0.44f, 0.86f, 0.56f, 0.68f,
        0.38f, 0.60f, 0.62f, 0.00f
    }},
    { "Anthem Gallop Chop", {
        0.48f, 0.46f, 0.38f, 0.70f,
        0.48f, 0.36f, 0.00f, 0.35f,   // Light 12-bit grit
        0.62f, 0.92f, 0.26f, 0.00f,   // P08 (Anthem Gallop)
        0.36f, 0.62f, 0.40f, 0.64f,
        0.38f, 0.50f, 0.45f, 0.00f
    }},
    { "3-3-2 Club Chop", {
        0.50f, 0.38f, 0.36f, 0.76f,
        0.38f, 0.28f, 0.30f, 0.25f,
        0.88f, 0.88f, 0.20f, 0.00f,   // P11 (3-3-2 Club Chop)
        0.32f, 0.44f, 0.28f, 0.42f,
        0.88f, 0.46f, 0.25f, 0.00f    // 1/16 Slap
    }},
    { "Half-Time Chop", {
        0.42f, 0.54f, 0.48f, 0.56f,
        0.64f, 0.50f, 0.00f, 0.00f,
        0.79f, 0.90f, 0.44f, 0.00f,   // P10 (Half-Time Chop)
        0.42f, 0.94f, 0.62f, 0.84f,   // Heavy 4/4 Wet Pump
        0.62f, 0.58f, 0.72f, 0.00f    // 1/4 Ping-Pong
    }},
    { "Pre-Drop 1/16 Roll", {
        0.56f, 0.50f, 0.40f, 0.72f,
        0.46f, 0.32f, 0.28f, 0.00f,
        0.04f, 0.00f, 0.30f, 0.50f,   // Beat-Repeat ARMED: 1/16 (Option A)
        0.44f, 0.74f, 0.50f, 0.46f,
        0.38f, 0.66f, 0.45f, 0.00f
    }},
    { "Glitch 1/32 Freeze", {
        0.58f, 0.42f, 0.35f, 0.76f,
        0.68f, 0.52f, 0.20f, 0.60f,   // Crunchy 12-bit + wide detune
        0.12f, 0.00f, 0.16f, 0.70f,   // Beat-Repeat ARMED: 1/32 (Option A)
        0.40f, 0.64f, 0.44f, 0.52f,
        0.12f, 0.60f, 0.30f, 0.00f
    }},
    { "Triplet Build Roll", {
        0.54f, 0.58f, 0.46f, 0.68f,
        0.54f, 0.40f, 0.00f, 0.00f,
        0.96f, 0.86f, 0.32f, 0.90f,   // P12 + Beat-Repeat ARMED: 1/16T (Option A)
        0.46f, 0.82f, 0.60f, 0.62f,
        0.38f, 0.64f, 0.55f, 1.00f    // WetOnly Gate
    }},
    { "Lo-Fi Telephone", {
        0.72f, 0.10f, 0.25f, 0.84f,
        0.10f, 0.08f, 1.00f, 0.85f,   // Full radio + heavy S1000 aliasing
        0.21f, 0.00f, 0.20f, 0.00f,
        0.38f, 0.26f, 0.18f, 0.30f,
        0.62f, 0.56f, 0.20f, 0.00f    // 1/4 Lo-Fi Echo
    }},
    { "Cathedral Freeze", {
        0.38f, 0.66f, 0.52f, 0.48f,
        0.90f, 0.72f, 0.00f, 0.00f,   // +/-18ct Ultra-Wide Detune
        0.71f, 0.00f, 0.68f, 0.00f,
        0.36f, 1.00f, 0.84f, 0.38f,   // Max 8.0s Dattorro Hall
        0.62f, 0.64f, 0.95f, 0.00f    // 95ms Pre-Delay
    }},
    { "Gated Shimmer Cloud", {
        0.46f, 0.72f, 0.56f, 0.52f,
        1.00f, 0.78f, 0.00f, 0.00f,   // Max +/-20ct Shimmer Spread
        0.71f, 0.95f, 0.52f, 0.00f,   // P09 (Breakdown Breath)
        0.50f, 1.00f, 0.82f, 0.58f,   // Max 8.0s Hall + Light 4/4 Pump
        0.62f, 0.68f, 0.80f, 1.00f    // WetOnly Gate
    }},
    { "Supersaw Euro Stack", {
        0.52f, 0.62f, 0.25f, 0.66f,   // Synth-tuned: light DeEss, high Aphex bite
        0.76f, 0.60f, 0.00f, 0.00f,
        0.54f, 0.85f, 0.24f, 0.00f,   // P07 (Euro Syncopated Stab)
        0.40f, 0.68f, 0.48f, 0.80f,   // Strong 4/4 Wet Pump
        0.38f, 0.52f, 0.45f, 0.00f
    }},
    { "Hoover Rave Gate", {
        0.42f, 0.44f, 0.20f, 0.78f,
        0.52f, 0.42f, 0.18f, 0.45f,   // Rave grit + heavy slam
        0.21f, 0.94f, 0.14f, 0.00f,   // P03 (16th Off-Grid), snappy ~3ms slew
        0.36f, 0.62f, 0.42f, 0.88f,   // Aggressive 4/4 Wet Pump
        0.12f, 0.54f, 0.30f, 0.00f
    }},
};

} // namespace eurovox
```

---

## 8. Verification & Acceptance Test Matrix

No build is complete until **all 11 automated C++ tests** (`tests/test_eurovox_dsp.cpp`) AND **all 5 SDK/HostSim gates** pass with `0` failures.

### 8.1 Mandatory Automated Headless C++ Tests (`tests/test_eurovox_dsp.cpp`)

| Test # | Name | Deterministic Procedure & Pass Criterion |
|---:|---|---|
| **T1** | **Zero NaN / Inf / Denormal Fuzz & DC Check (All 32 Presets)** | Feed `10 s` of impulse, white noise, `-120 dBFS` near-silence, and `+6 dBFS` hot sine through **all `32` presets (`0..31`)** at `44100`, `48000`, and `96000 Hz` (including `40 BPM` tempo for buffer-bounds coverage). Assert `0` NaN, `0` Inf, `0` subnormals (`fpclassify(x) != FP_SUBNORMAL`), peak output $\le 0.97\text{f}$ (`-0.26 dBFS`), and MC Radio (`Preset 06`, `27`) output DC mean $| \bar{y} | < 0.005\text{f}$ (verifies Audit 1.3 DC blocker). |
| **T2** | **De-Esser Band Selectivity & Vowel Immunity** | At `DeEss = 1.0`, compare RMS attenuation on a `-3 dBFS` `7500 Hz` sine burst vs. a `-3 dBFS` `400 Hz` sine burst (Audit 1.4). Assert `7500 Hz` drops by $\ge 6.0\text{ dB}$ while `400 Hz` changes by $< 0.5\text{ dB}$. |
| **T3** | **MicroPitch Decorrelation & Zero-Comb Ping-Pong** | Feed dual-mono `440 Hz` sine with `MPitch = 10 ct` (`0.5`), `Width = 100%` (`1.0`). Assert `(L - R)` RMS $> -12\text{ dBFS}$ with zero click spikes (`max |x[n] - x[n-1]| < 0.25f`). Verify `DuckedSpaceStage` ping-pong echo fed from MicroPitch has no `100 Hz` comb-filter notch (Audit 2.2). |
| **T4** | **Trance Gate PPQ Lock** | Drive synthetic PPQ ramp at `140 BPM`, `GatePat = 0` (`P01 / 0x3333`), `GateDpt = 100%`, `GateSlw = 2 ms`, `GateRte = Full`. Assert output RMS during closed step `0` is $\ge 25\text{ dB}$ lower than open step `2`. |
| **T5** | **Dual Wet Ducking & Dattorro $T_{60}$ Accuracy (Audit 1.1 + 3.1 Fixed)** | **(a) Isolated Unit Check:** Drive `DuckedSpaceStage` directly (`HallDec = 8.0 s`, `HallMix = 0.8`, `DuckPmp = 0.5`) with `1.0 s` `1 kHz` burst + `1.5 s` silence; assert wet-only RMS in `[1.1 s, 1.5 s]` rises $\ge 6.0\text{ dB}$ over ducked wet RMS in `[0.3 s, 0.8 s]`. **(b) Integrated Engine Check:** Load Preset `2` (`99 Trance Float`, `HallDec = 1.0`, `HallMix = 0.8`, `DuckPmp = 0.5`); assert `kMeterDuckGr >= 10.0 dB` during `[0.3 s, 0.8 s]`, drops to `<= 2.0 dB` by `1.45 s`, and output RMS at `t = 1.25 s` exceeds `t = 1.02 s`. **(c) $T_{60}$ Verification:** Feed impulse into Dattorro hall at `HallDec = 4.0 s` (`DuckPmp = 0`); assert measured $-60\text{ dB}$ decay time falls within `4.0 s ± 25%` (verifies Audit 1.1 fix). |
| **T6** | **Stutter Seam Continuity & Option A Auto-Recapture / Silence-Arm** | **(a)** Trigger `Stutter = 1/16` mid-sine wave and run `8` loop repetitions: assert no sample-to-sample jump $> 0.35\text{f}$ at loop wrap or 1-bar recapture seams. **(b)** Load Presets `24`, `25`, and `26` in silence (`0.0f` for `1.0 s`), then inject a `-12 dBFS` `440 Hz` tone: assert plugin passes dry audio cleanly on entry (never permanently muted) and latches into active `Stutter` beat-repeat once input crosses `-48 dBFS`. |
| **T7** | **In-Place / Mono-Alias Safety & `MPCP`+`EVXB` Round-Trip** | Verify in-place (`inputs == outputs`) and mono-aliased (`inputs[0] == inputs[1]`) processing matches out-of-place output bit-identically. Randomize all `25` interactive parameters (`0..24`), call `internalSaveState()`, restore into a fresh `EuroVox` via `internalLoadState()`, and assert all `25` parameters match within `1e-6f`. |
| **T8** | **Offline Real-Time ARM-Safe Fast-Math Benchmark** | Process `60 s` of stereo audio at `48 kHz` (`128`-sample blocks) on Preset `3` (`01 Uplifting Diva`) + `12Bit = 50%` + `GateDpt = 100%` (every DSP stage active simultaneously). Print real-time speedup factor and assert **`>= 25.0x` realtime on x86 host** (correlating to `< 4.0%` single-core load on ARM Cortex-A17/A53). |
| **T9** | **Macro Neutral Invariance & Param 0 Host-Nudge Immunity** | For all `32` presets, assert `getNormalised(1..4) == 0.5f`, `baseNorm_[5..24] == getNormalised(5..24)`, and toggling `Param 0` (`0 -> 1 -> 0 -> 0.6`) causes zero mutation to `params[1..28]` or `baseNorm_[1..24]`. |
| **T10** | **Bidirectional Macro Reflection, Continuous `ActiveProp` & Anti-Recursion** | **(a)** Load Preset `2` (`99 Trance Float`): sweep `M:SPACE` (`0.5 -> 1.0 -> 0.0 -> 0.5`) and assert all `5` targets (`17, 18, 19, 20, 22`) stay in `[0, 1]` and return within `1e-6f`. **(b)** Set `M:PRES = 0.85f` (`m = +0.70`), directly set `AirExc` (`6`) to `0.72f`: assert zero jump (`getNormalised(6) == 0.72f`), exact `baseNorm_[6] = clamp01(0.72f - 0.38f * 0.70f)`, and returning `M:PRES -> 0.50f` lands on `baseNorm_[6]` within `1e-6f`. **(c)** Assert `M:WIDE = 1.0f` leaves `MCRadio == 0` & `12Bit == 0` on Preset `2`, scales `12Bit` (`0.72 -> 1.0 -> 0.72`) on Preset `7` (`Rave S1000 Hook`), and has **zero discontinuity** at `MCRadio = 0.006` (Audit 2.1). **(d)** Verify mock host callback echoing `setParameter` back from `audioMasterAutomate` produces zero recursion or baseline drift. |
| **T11** | **`EVXB` Chunk Round-Trip With Offset Macros** | Offset all `4` macros (`1..4`) away from `0.5f`, tweak `3` detail knobs while offset, serialize via `internalSaveState()` (verify `"EVXB"` magic and exact `112`-byte extra payload), restore into fresh `EuroVox`: assert `params[0..24]` match within `1e-6f`; then return all `4` macros to `0.5f` and assert every `params[5..24]` matches original `baseNorm_[5..24]` within `1e-6f`. |

### 8.2 Mandatory SDK & Hardware Acceptance Gates

| Gate | Command / Verification | Pass Criterion |
|---|---|---|
| **G1. Multi-Arch Build** | `python tools/build.py plugins/EuroVox` | Clean compile (`0` errors, `0` warnings) for `native`, `arm32` (`eurovox-arm32.so`), and `arm64` (`eurovox-arm64.so`). |
| **G2. Package & Skin Validation** | `tools/validate.py` (run automatically by `build.py`) | `0` errors, `0` generic-slider warnings, all `6` MPC Sample Knob FX entries resolve cleanly, all PNG strips `height <= 4096 px`, `TUI.json` passes `gen_ui` duplicate-key integrity. |
| **G3. Host Simulator Suite** | `.sdk-tools/host_sim plugins/EuroVox/build/native/eurovox.<ext> test --wav plugins/EuroVox/build/test.wav` | `0` `FAIL` across load sequence, Param-0 nudge, variable block sizes (`32..512`), Check 3 chunk round-trip (confirms `blocksSinceReset_ > 4` telemetry gate), parameter sweeps, and CPU report. |
| **G4. 32-Preset Gain-Staging Audit** | Render all `32` presets against `-18.0 dBFS` vocal/broadband test audio | Consistent browsing RMS with `0` hard clippers (`> -0.26 dBFS`), confirming calibrated VCA `Slam` auto-makeup (`+11.5 dB` max) and `-0.3 dBFS` soft safety ceiling. |
| **G5. Hardware Smoke Test** | Standalone MPC (OS $\ge$ `3.10.1`) & MPC Sample (FW $\ge$ `1.4.0`) | All 3 tabs render crisply with live `COMP GR`, `DUCK GR`, `GateStep`, and `Stut LED` meters at `~30 Hz`; Q-Link OLEDs show clean `<= 8` char units; CPU sits comfortably `< 4%` per instance; MPC Sample 3+3 Knob FX map cleanly. |

---

## 9. Explicit Non-Goals & Scope Boundaries

1. **No Real-Time Pitch Correction / Auto-Tune:** Autocorrelation/PSOLA/phase-vocoder correction violates the zero-latency and `< 4%` ARM CPU invariants. Pair `AIR Vocal Tuner` upstream in Insert 1 when Cher/Eiffel 65 hard-snap retuning is desired.
2. **No Multi-Algorithm Reverb Suite:** Single tuned Dattorro 1997 plate/hall nails the 90s Lexicon/MidiVerb vocal shimmer at `~1%` ARM CPU.
3. **No Editable Step-Sequencer UI:** 12 curated Euro/Trance 16-bit step masks via `GatePat` (`Param 13`) keep the touchscreen uncluttered and 100% playable from Q-Links and MPC Sample.
4. **No MIDI Input, MIDI Output, or External Sidechain Bus:** Unsupported on standalone MPC effect slots (`AX-09`); vocal ducking uses the internal post-compressor dry tap and 4/4 pump locks to host PPQ.
5. **No JUCE or C++ Native Windowing (`effEditOpen`):** All UI renders natively through MPC OS's `Plugin Skins/` declarative engine (`AX-01`).
