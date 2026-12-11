# EuroVox — 1990s Eurodance & Vocal Trance Processor

**EuroVox** (`PhilippeBack - VST - EuroVox`, VST2 ID `PAq0`) is a zero-latency stereo insert effect plugin for **Akai MPC standalone** hardware and **MPC Sample** (Knob FX). It collapses the classic 1992–2002 Eurodance and Vocal Trance hardware vocal chain into a single deterministic C++17 processor styled in an Armada Music / ASOT-era midnight sapphire, gold, and electric azure rack skin.

---

## Signal Flow

1. **Stage 1 — PreStage:**
   - **Butterworth HPF** (`80..300 Hz`)
   - **MC Radio** (`500 Hz` HPF → `3200 Hz` LPF → asymmetric diode waveshaper → `250 Hz` DC blocker)
   - **Split-Band De-Esser** (`4000 Hz` complementary 2-pole crossover with `5500 Hz` HPF → `7500 Hz` BPF sidechain)
   - **Aphex-Style Air Exciter** (`4800 Hz` HPF → asymmetric harmonic generator → `5200 Hz` HPF parallel sheen)
   - **Euro Slam VCA Compressor** (`-6..-24 dB`, `1.5..10:1` soft-knee, `+11.5 * slam` dB auto-makeup; taps dry vocal envelope for Stage 4 ducking)
2. **Stage 2 — PitchGritStage:**
   - **H3000 / SPX90 MicroPitch** (`±0..20 ct`, `8/18 ms` Haas spread, 4-point Hermite cubic interpolation, smoothstep window)
   - **Akai S1000 12-Bit Grit** (fractional zero-order-hold sample-rate reducer + mid-tread bit quantizer)
3. **Stage 3 — GateStutterStage:**
   - **Option A Beat-Repeat Stutter Freeze** (`Off`, `1/8`, `1/16`, `1/32`, `1/16T` with `-48 dBFS` silence-arm guard and 1-bar PPQ auto-recapture)
   - **16-Step PPQ Trance Gate** (12 musical masks `P01..P12`, `2..35 ms` slew, `Full` or `WetOnly` routing)
4. **Stage 4 — DuckedSpaceStage:**
   - **Tempo-Synced Filtered Ping-Pong Delay** (`1/8`, `1/8D`, `1/4`, `1/16`, `0..85%` feedback, fed from `x_L` only to prevent MicroPitch comb-filtering)
   - **Dattorro (1997) Digital Plate/Hall** (`0.8..8.0 s` decay, `0..100 ms` pre-delay, symplectic quadrature tank modulation, `20 Hz` tank DC blockers, `350 Hz` wet HPF)
   - **Dual Wet Ducker** (`0..50%` Dry-Voice Envelope Ducking `0..16 dB`; `50..100%` adds `0..18 dB` 4/4 PPQ Wet Pump)
5. **Stage 5 — Output:**
   - Dry + Wet Sum → **Out Trim** (`-18..+12 dB`, Param 0 host-nudge safe) → **`-0.3 dBFS` Soft Safety Ceiling**

---

## Parameters (`0..28`) & Bank 0 Macros

| Index | Name | Range / Choices | Default | Role |
|---:|---|---|---|---|
| `0` | `Out Trim` | `-18.0 .. +12.0 dB` | `0.0 dB` | Master output trim (host-nudge safe) |
| `1` | `M:PRES` | `-100 .. +100 %` | `0 %` | Macro: pushes `HPF`, `AirExc`, `DeEss`, `Slam` |
| `2` | `M:WIDE` | `-100 .. +100 %` | `0 %` | Macro: pushes `MPitch`, `Width`, scales active `MCRadio` / `12Bit` |
| `3` | `M:GATE` | `-100 .. +100 %` | `0 %` | Macro: sweeps `GateDpt` & tightens `GateSlw` |
| `4` | `M:SPACE` | `-100 .. +100 %` | `0 %` | Macro: pushes `DlyMix`, `HallDec`, `HallMix`, `DuckPmp`, `DlyFdbk` |
| `5..8` | `HPF`, `AirExc`, `DeEss`, `Slam` | `80..300 Hz`, `0..100%` | `130 Hz`, `35%`, `35%`, `50%` | Bank 1 (`PRE`) |
| `9..12` | `MPitch`, `Width`, `MCRadio`, `12Bit` | `0..20 ct`, `0..100%` | `9.0 ct`, `30%`, `0%`, `0%` | Bank 2 (`CHAR`) |
| `13..16` | `GatePat`, `GateDpt`, `GateSlw`, `Stutter` | `P01..P12`, `0..100%`, `2..35 ms`, `Off/1/8/1/16/1/32/1/16T` | `P01`, `0%`, `7.9 ms`, `Off` | Bank 3 (`GATE`) |
| `17..20` | `DlyMix`, `HallDec`, `HallMix`, `DuckPmp` | `0..100%`, `0.8..8.0 s`, `0..100%`, `0..100%` | `25%`, `2.84 s`, `30%`, `35%` | Bank 4 (`SPACE`) |
| `21..24` | `DlyDiv`, `DlyFdbk`, `PreDly`, `GateRte` | `1/8..1/16`, `0..85%`, `0..100 ms`, `Full/WetOnly` | `1/8D`, `41%`, `55 ms`, `Full` | Bank 5 (`SETUP`) |
| `25..28` | `Comp GR`, `Duck GR`, `GateStep`, `Stut LED` | Read-only telemetry (`automatable=false`) | — | Live meters & step chaser (`~30 Hz`) |

Bank 0 macros (`1..4`) are non-destructive and bidirectional: returning all four macros to `0%` restores the exact baseline stored in the `"EVXB"` extra-state chunk.

---

## Touchscreen UI & MPC Sample Knob FX

- **Touchscreen Tabs (`Plugin Skins/`):**
  - `MAIN`: Live 16-LED Trance Gate playhead, `STUT` active lamp, `COMP GR` & `DUCK GR` meters, Bank 0 quick macros (`Row 0`), and live performance controls `Stutter`, `DuckPmp`, `GatePat`, `Out Trim` (`Row 1`).
  - `SCULPT`: Full 16-knob rack (`PRE`, `CHAR`, `GATE`, `SPACE` in 4 Q-Link rows).
  - `SETUP`: `DlyDiv`, `DlyFdbk`, `PreDly`, `GateRte` (`Full` / `WetOnly`).
- **MPC Sample Knob FX (`Firmware >= 1.4.0`):**
  - **Normal Knobs:** `[1] M:PRES`, `[2] M:WIDE`, `[4] M:SPACE`
  - **SHIFT Knobs:** `[3] M:GATE`, `[16] Stutter`, `[13] GatePat`

---

## Factory Presets (`00..31`)

- **Bank A (Core `00..15`):** `93 Euro Diva Lead`, `95 Anthem Chorus`, `99 Trance Float`, `01 Uplifting Diva`, `Ibiza Sunset Vox`, `MC Euro Rap Lead`, `MC Radio Megaphone`, `Rave S1000 Hook`, `Clean Pop Strip`, `Intimate Verse`, `Wide Ad-Lib Throw`, `Club Backing Stack`, `Dutch Trance Air`, `Hard House MC`, `Euro Slapback Lead`, `Ducked Delay Vox`.
- **Bank B (Creative `16..31`):** `Gated Trance Pad`, `Wet Tail Gate`, `Euro Offbeat Pump`, `16th Machine Vox`, `Dotted 16th Roll`, `Anthem Gallop Chop`, `3-3-2 Club Chop`, `Half-Time Chop`, `Pre-Drop 1/16 Roll`, `Glitch 1/32 Freeze`, `Triplet Build Roll`, `Lo-Fi Telephone`, `Cathedral Freeze`, `Gated Shimmer Cloud`, `Supersaw Euro Stack`, `Hoover Rave Gate`.

---

## Installation & Hardware Notes

- **Standalone Akai MPC (MPC OS `3.10.1` or later):**
  1. Enable **Preferences → Enhancements (Beta) → Enable Enhancements** and **External Plugin Support**.
  2. Copy `PhilippeBack - VST - EuroVox/` into the `VST2 Plugins` folder on an MPC drive (or deploy over network using `tools/mpc_remote.py`).
- **MPC Sample Knob FX (Firmware `1.4.0` or later):**
  1. Enable **MIDI Config → Dev Enhancements (Beta) → Custom Plug-In Support**.
  2. Install `PhilippeBack - VST - EuroVox/` onto the microSD card in SD Card Access mode.
- **Same-Track Multi-Instance `.xpl` Quirk (`MPC OS 3.10.1.x`):** Built-in programs (`effSetProgram`) are completely isolated per instance on the same track, whereas loading an external `.xpl` preset file from disk applies across all same-`uid` instances on that track. Use built-in programs on stacked inserts or place a second instance on a separate Submix/track when loading `.xpl` files from disk.
- **What is NOT implemented:** No real-time pitch correction / Auto-Tune (use an upstream tuner insert to keep latency `0` and ARM CPU low), no MIDI I/O or external sidechain bus, and no editable per-step pattern editor (12 curated patterns via `GatePat`).
- **CPU Expectations:** Zero heap allocations and zero per-sample transcendentals in `process()`, using Padé `fastTanh`, symplectic Dattorro LFOs, and 8-sample sub-block dynamics evaluation to stay well within a few percent of one ARM core per instance.

---

## Build, Test & Package

```bash
python plugins/EuroVox/tools/gen_eurovox_skin.py
python tools/build.py plugins/EuroVox
.sdk-tools/host_sim plugins/EuroVox/build/native/eurovox.dll test --playing --seconds 3 --wav plugins/EuroVox/build/test.wav
python tools/package.py plugins/EuroVox
```

## License

MIT License. Clean-room C++17 implementation against the MPC Plugin SDK (`framework/mpc_plugin.h`).
