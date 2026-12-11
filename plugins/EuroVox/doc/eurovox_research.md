# MPC Eurodance Vocal VST

> Source: https://share.gemini.google/E1pUKZH1Atvb
> Canonical URL: https://gemini.google.com/share/e6cac8071c32798121c72f1ce8b457db
> Created: December 10, 2026 | Published: December 11, 2026

---

## Prompt 1

Mpc standalone vst for rendering vocals the eurodance 1990 way, vocal trance style and the like

## Response 1

There is no single official Akai/AIR standalone plugin dedicated specifically to 1990s Eurodance and Vocal Trance vocal processing. Getting that sound on MPC Standalone currently requires either chaining multiple stock/AIR inserts and returns—which hits the 4-insert track ceiling fast—or collapsing the entire 1990s vocal rack into a single custom standalone C++ ARM VST2.

### 1. Native MPC Standalone Chain (What Works Out of the Box)

To approximate 1992–2002 Eurodance (Snap!, La Bouche, Corona, Culture Beat) and Vocal Trance (ATB, Chicane, OceanLab, Lasgo) with existing AIR plugins, split the processing across the track's 4 insert slots and 2 Send/Return buses:

- **Track Insert 1 — Pitch / Character:** `AIR Vocal Tuner` (hard retune for late-90s Cher/Eiffel 65 crossover snap, or light lock for diva hooks). Swap for `AIR Vocal Distortion` or `AIR Flavor Pro` on male MC/rap verses for telephone bandpass grit and 22 kHz sampler crunch.
- **Track Insert 2 — Tone & Slam:** `AIR Channel Strip`. Aggressive HPF around 140–180 Hz (clears room for 138–145 BPM 909 kicks and octave rolling basses), +3 to +5 dB presence around 3.5–5 kHz, high-shelf air boost above 10 kHz, and hard 6:1–8:1 compression to pin the vocal on top of dense synth stabs.
- **Track Insert 3 — 90s Stereo Width:** `AIR Vocal Doubler` or `AIR Jura Chorus` (Mode I or I+II blended low) to emulate the Eventide H3000 MicroPitch / Yamaha SPX90 Symphonic spread.
- **Track Insert 4 — Rhythmic Chop / Pump:** `Flex Beat` or `AIR Stutter` for 1/16th trance gating and pre-drop vocal roll-ins, or `AIR Pumper` for 4/4 sidechain lift.
- **Return 1 (Ping-Pong Echo):** `AIR Delay Pro` or `AIR Diffuser Delay` set to dotted 1/8th (`1/8D`) ping-pong, band-passed roughly 450 Hz–3.5 kHz.
- **Return 2 (Cavernous Trance Tail):** `AIR Ether` or `AIR Reverb` set to Bright Hall (3.5–5 s decay, 50–70 ms pre-delay, wet HPF at 350–450 Hz), followed by `AIR Pumper` on the return so the reverb tail breathes on the quarter-note grid.

**Bottlenecks of the stock chain:**

1. Eats all 4 track slots plus both returns for a single vocal track.
2. No integrated **vocal-triggered wet ducker** (where the dry voice automatically ducks its own delay and reverb tails, blooming into the gaps between phrases—the defining Vocal Trance trick).
3. No Aphex Aural Exciter–style harmonic top-end generator or dedicated dual-detune H3000 micro-pitch in a single low-CPU unit.

### 2. Custom Standalone MPC VST2 Blueprint (`EuroVox` / `TranceVox`)

Collapsing the entire 90s Eurodance / Vocal Trance hardware rack (Aphex Exciter + VCA comp + Eventide H3000 / SPX90 + 16-step Trance Gate + Lexicon/MidiVerb + Ducked Ping-Pong) into a single pure-C++ ARM Linux VST2 solves the 4-slot limit and stays well under ~3–4% CPU per instance with zero heap allocations in `processReplacing`.

#### DSP Signal Flow

1. **Pre-Conditioning & 90s Sheen (`PRE`)**
   - **HPF:** 2nd-order Butterworth (80–300 Hz).
   - **MC / Radio Mode (Switch/Blend):** Bandpass (500 Hz–3.2 kHz) + asymmetric `tanh` diode saturation for Eurodance rap verses and breakdown intros.
   - **Split-Band De-Esser:** 6–9 kHz bandpass sidechain detector feeding a fast gain stage *before* the exciter and reverb so sibilants never splash into a 4-second hall.
   - **Aphex-Style High-Frequency Exciter:** 1st-order HPF (~5 kHz) $\rightarrow$ asymmetric soft rectifier (`x > 0 ? tanh(g*x) : 0.25*tanh(g*x)`) $\rightarrow$ DC/sub-band HPF $\rightarrow$ parallel blend. Delivers glassy 1990s CD air without harsh resonant EQ peaks.
   - **Euro Slam Compressor:** Feed-forward peak/RMS VCA topology (4:1–12:1, 4–10 ms attack, 60–120 ms release) for flat, forward diva intelligibility.
2. **90s Pitch, Width & Sampler Grit (`WIDTH / GRIT`)**
   - **H3000 / SPX90 Micro-Pitch Detuner:** Time-domain dual-tap crossfading circular delay lines (~25 ms window, raised-cosine crossfade, zero FFT latency). Shifts Left up (`+6` to `+14` cents) and Right down (`-6` to `-14` cents) with a 10–18 ms stereo Haas offset. Blended at 20–45%, it creates massive chorus width while preserving mono center punch.
   - **S1000 / Rave Chop Grit:** Optional zero-order-hold sample-rate reducer (`22.05` / `26` / `32` kHz) + 12-bit quantizer for classic early-90s sampled diva hook texture.
3. **Host-Synced Trance Gate & Stutter (`GATE`)**
   - Locked directly to VST2 `getTimeInfo(kVstTempoValid | kVstPpqPosValid)` so step phase stays glued to the MPC transport across loops and tempo changes.
   - **16-Step Gate Engine:** Hardcoded musical Euro/Trance bitmasks (classic 16th pulse, syncopated Euro offbeat, dotted-16th roll, uplifting trance break) with adjustable attack/release envelope slew (2–20 ms) to prevent clicks, plus `Gate Depth` (0–100%) and routing (`Full` vs. `Wet Tail Only`).
   - **Stutter Freeze:** 1-bar circular buffer triggered via a Q-Link automatable parameter (`Off`, `1/8`, `1/16`, `1/32`) for classic pre-drop vocal roll-ins.
4. **Vocal-Ducked Parallel Spatial Engine (`SPACE`)**
   - **Tempo-Synced Ping-Pong Delay:** `1/8`, `1/8D` (dotted 8th—the vocal trance staple), `1/4`, `3/16`, with internal feedback-loop filtering (HPF 450 Hz, LPF 3.5 kHz) so repeats melt into the background.
   - **90s Digital Hall / Plate:** Dattorro plate or 8-channel Hadamard FDN topology (lightweight on ARM, naturally nails the dense metallic shimmer of Lexicon 224/480L and Alesis MidiVerb units). Fixed 350 Hz wet HPF, adjustable 30–90 ms pre-delay, and subtle LFO delay-line modulation (0.4–0.8 Hz).
   - **Dual Ducking Matrix:**
     - *Dry-Voice Ducking:* Envelope follower tapped from the post-compressor dry vocal attenuates the combined Delay + Hall wet bus by 0–15 dB while singing, releasing smoothly (150–400 ms) into phrase gaps.
     - *4/4 Beat Pump:* Optional PPQ-synced quarter-note ducking curve applied solely to the wet bus for peak-time uplifting trance energy.

#### MPC Q-Link Layout (16 Parameters = 1 Bank on MPC X / 4 Pages on MPC Live II)

| Page | Knob 1 | Knob 2 | Knob 3 | Knob 4 |
| --- | --- | --- | --- | --- |
| **1. Core Tone** | `HPF Freq` | `Air Exciter` | `De-Ess` | `Comp Slam` |
| **2. 90s Width** | `MicroPitch (¢)` | `Width Mix` | `MC Radio` | `12-Bit Grit` |
| **3. Trance Gate** | `Gate Pattern` | `Gate Depth` | `Gate Slew` | `Stutter Div` |
| **4. Ducked Space** | `Delay Sync/Mix` | `Hall Decay` | `Hall Mix` | `Vocal Duck / 4x4` |

#### UI & Preset Architecture

- **Graphics:** Pre-rendered static filmstrips—16-LED horizontal step-gate strip (lit by current PPQ 16th index), rotary arc strips for the 16 knobs, and a dual-bar meter showing **Comp GR** alongside **Wet Ducking GR** so you can visually dial the vocal bloom between phrases.
- **Starter Factory Presets (8–12):**
  - *93 Euro Diva Lead* (tight HPF, heavy slam, +9/-9¢ micro-pitch, Aphex sheen, light plate)
  - *MC Radio Verse* (bandpass + diode drive, dry, tight 1/8 slap)
  - *Rave S1000 Hook* (26 kHz / 12-bit grit, bright plate, 1/8 ping-pong)
  - *99 Vocal Trance Float* (heavy de-ess, high air, 4.5 s pre-delayed hall, dotted 1/8th ping-pong, -10 dB vocal ducking)
  - *Gated Trance Pad Vox* (100% 16th syncopated gate, long modulated hall, 4/4 wet pump)
  - *Pre-Drop Roll* (dry lead armed with Q-Link `1/16` stutter + rising hall wet throw)

---

## Prompt 2

Would make sense to do one...

## Response 2

It fills a clean, non-overlapping gap in the standalone lineup. `Vocoder` turns voice into synth texture and `Azathoth` owns the master bus; there is nothing dedicated to turning a dry vocal, live SM58 take, or chopped acapella into a mix-ready 1990s lead in a single insert slot.

### Why It Earns the Build

- **Solves an actual MPC architectural limit:** Building this sound natively burns all 4 track inserts plus both returns—and still lacks an internal **dry-voice-triggered wet ducker**, which is the single biggest differentiator between a muddy hall reverb and a crisp 1999 Vocal Trance float.
- **High sonic payoff per line of C++:** Every required block is deterministic, zero-latency time-domain DSP with no FFT overhead or unstable math:
  - Biquad HPF + split-band sibilance detector (de-esser)
  - Asymmetric `tanh` high-band waveshaper (Aphex Exciter sheen) + feed-forward VCA slam
  - Dual-tap raised-cosine circular delay lines (~25 ms window) for H3000/SPX90 micro-pitch detune
  - PPQ-synced 16-step trance gate + ring-buffer stutter freeze
  - Dattorro plate/hall + filtered ping-pong delay behind an envelope-follower ducker
- **Zero-paging MPC X ergonomics:** Capping the engine at **16 parameters** maps the entire vocal strip to a single Q-Link bank (4 rows of 4: Tone, Width/Grit, Gate/Stutter, Ducked Space) and cleanly across 4 pages on the MPC Live II when running it as an external FX box.
- **Dual-purpose utility:** Strip away the label "vocal" and an *Aphex Exciter + MicroPitch + 16-step Trance Gate + Ducked Dotted-8th Ping-Pong/Hall* is equally effective on 90s supersaws, piano stabs, and Hoover pads.

### Scope Guardrails for v1.0.0

- **Skip pitch correction completely:** Real-time pitch detection and PSOLA/phase-vocoder shifting introduce latency, CPU spikes, and endless edge-case artifacts. If Cher/Eiffel 65 hard-snap pitch lock is ever wanted, `AIR Vocal Tuner` sits upstream in Insert 1 while this plugin handles everything else in Insert 2.
- **Use a single tuned Dattorro plate/hall topology:** Don't build a multi-algorithm reverb suite. One Dattorro tank with modulated allpasses, a fixed 350 Hz wet HPF, adjustable pre-delay (20–90 ms), and decay (0.8–8.0 s) nails the dense 90s Lexicon/MidiVerb metallic shimmer at ~1% ARM CPU.
- **Hardcode the trance gate patterns:** Store 8–12 classic 16-bit Euro/Trance step masks (offbeat pump, 16th pulse, syncopated uplifting break, triplet-feel roll) selectable via one knob instead of building an editable step-sequencer UI. Keep the filmstrip UI lean: rotary knob arcs, a 16-LED PPQ playhead bar showing active gate steps, and a dual-bar meter for **Comp GR** and **Wet Duck GR**.
- **Keep all buffers statically allocated:** Pre-allocate fixed circular buffers at 48 kHz max for the micro-pitch taps, 1-bar stutter capture (down to 100 BPM), dotted-8th ping-pong lines, and Dattorro delay lines so `processReplacing` stays 100% allocation-free and deterministic.

### Cleanest Module Split

1. `PreStage` — HPF, MC Radio bandpass/drive switch, split-band de-esser, Aphex exciter, VCA compressor.
2. `PitchGritStage` — Dual-tap ±cents micro-pitch + Haas spread, S1000 zero-order-hold SRR/12-bit quantizer.
3. `GateStutterStage` — `getTimeInfo` PPQ-locked 16-step slewed gate + Q-Link triggered stutter loop (`Off`, `1/8`, `1/16`, `1/32`).
4. `DuckedSpaceStage` — Parallel tempo-synced filtered ping-pong delay + Dattorro 90s hall, fed through a combined Dry-Voice envelope ducker and optional 4/4 PPQ wet pump.

---

## Prompt 3

Write the spec for it so that I can feed it to a coding agent.

## Response 3

### Technical Specification: `EuroVox` — 1990s Eurodance & Vocal Trance Processor (MPC Standalone VST2)

#### 1. Purpose & Non-Negotiable Constraints

`EuroVox` is a self-contained, single-slot stereo vocal and lead-synth processing plugin engineered for **standalone Akai MPC Linux ARM** hardware (MPC X, MPC Live II, MPC One+). It consolidates the complete 1992–2002 Eurodance and Vocal Trance studio chain—split-band de-essing, Aphex-style harmonic air excitation, VCA slam compression, MC radio grit, Eventide H3000/SPX90 micro-pitch width, Akai S1000 sample-rate/12-bit grit, PPQ-synced 16-step trance gating, stutter-freeze rolls, and vocal-ducked ping-pong delay + Dattorro digital hall—into one deterministic C++17 VST 2.4 shared library.

##### Hard Architectural Invariants

- **Language & Dependencies:** Strict C++17 (`-std=c++17`). **No JUCE**, no external DSP libraries, no dynamic runtime dependencies beyond `libc`/`libm`/`libstdc++` (and minimal X11/framebuffer or host-provided bitmap blit layer matching the existing standalone MPC filmstrip UI scaffold).
- **Zero Real-Time Allocations:** Zero calls to `new`, `delete`, `malloc`, `free`, `std::vector::push_back`, locks/mutexes, or file I/O inside `processReplacing()`. All delay lines and circular buffers are fixed-size power-of-2 static/member arrays pre-allocated in the constructor.
- **Denormal Protection:** Flush denormals on every feedback node (filters, envelope followers, reverb tank) using a tiny alternating DC offset (`±1e-20f`) or explicit `flushDenormal(float x)` (`(fabsf(x) < 1e-18f) ? 0.0f : x`).
- **Sample Rate Support:** Native 44.1 kHz and 48 kHz (safe up to 96 kHz). All filter coefficients, envelope times, and Dattorro delay tap indices MUST recompute deterministically inside `setSampleRate(float sr)` and reset state inside `resume()`.
- **Latency:** **0 samples** (`initialDelay = 0`). Strictly time-domain DSP; no FFT/overlap-add blocks.
- **CPU Target:** `< 4.0%` single-core load on ARM Cortex-A17 / Cortex-A53 at 48 kHz, 128-sample buffer.

#### 2. Repository & Module Layout

Enforce strict separation between VST2 ABI glue, pure DSP stages, presets, UI filmstrip rendering, and the offline verification harness:

```text
eurovox/
├── CMakeLists.txt
├── src/
│   ├── vst2/
│   │   ├── aeffect_min.h          # Minimal VST 2.4 C ABI definitions (if not vendor-supplied)
│   │   ├── EuroVoxPlugin.h        # VST2 plugin class, parameter marshalling, chunk/program I/O
│   │   └── EuroVoxPlugin.cpp      # VSTPluginMain / main entry points & dispatcher
│   ├── dsp/
│   │   ├── DspUtils.h             # Denormal flush, fast tanh, dB/lin, 1-pole smoother, RBJ biquads, Hermite4
│   │   ├── Parameters.h           # ParamId enum (0..19), metadata table, normalized->physical mappers
│   │   ├── PreStage.h             # HPF, MC Radio, Split-Band De-Esser, Aphex Exciter, VCA Comp
│   │   ├── PitchGritStage.h       # Dual-tap H3000 MicroPitch + Haas, S1000 ZOH SRR & 12-bit quantizer
│   │   ├── GateStutterStage.h     # 12x 16-step PPQ Trance Gate + Stutter Freeze ring buffer
│   │   ├── DuckedSpaceStage.h     # Filtered Ping-Pong Delay + Dattorro 1997 Hall + Dual Wet Ducker
│   │   └── EuroVoxEngine.h        # Top-level stereo processor chaining all 4 stages + atomic telemetry
│   ├── presets/
│   │   └── FactoryPresets.h       # 12 hardcoded factory presets (all 20 parameters)
│   └── ui/
│       ├── EuroVoxEditor.h        # Filmstrip-driven UI (no JUCE), lock-free telemetry polling
│       └── EuroVoxEditor.cpp
├── tools/
│   └── generate_filmstrips.py     # Deterministic Python/Pillow script generating PNG filmstrips
└── tests/
    └── test_eurovox_dsp.cpp       # Standalone headless C++ verification & benchmark suite
```

#### 3. Parameter Specification (20 Parameters)

Parameters `0..15` form **Bank A (Pages 1–4)**—the complete 16-knob live performance surface for MPC X / MPC Live II. Parameters `16..19` form **Bank B (Page 5)** for per-preset spatial and routing configuration.

All VST2 parameter values arrive normalized $p \in [0.0, 1.0]$. Continuous audio-affecting parameters MUST pass through a 1-pole exponential smoother ($\tau = 15\text{ ms}$) inside `EuroVoxEngine`, updated per-sample (or per-8-sample sub-block for biquad coefficient recalculation). Discrete parameters snap cleanly with 2 ms crossfade ramps on state transitions.

| ID | Page / Q-Link | Name (max 8c) | Range & Unit | Mapping Formula ($p \in [0, 1]$) | Default $p$ |
| --- | --- | --- | --- | --- | --- |
| `0` | P1 / K1 | `HPF` | `80 – 300 Hz` | $80 \cdot (300/80)^p$ | `0.37` (~130 Hz) |
| `1` | P1 / K2 | `AirExc` | `0 – 100 %` | $p$ | `0.35` |
| `2` | P1 / K3 | `DeEss` | `0 – 100 %` | $p$ | `0.35` |
| `3` | P1 / K4 | `Slam` | `0 – 100 %` | $p$ | `0.50` |
| `4` | P2 / K1 | `MPitch` | `0 – 20 ¢` | $20.0 \cdot p$ | `0.45` (9 ¢) |
| `5` | P2 / K2 | `Width` | `0 – 100 %` | $p$ | `0.30` |
| `6` | P2 / K3 | `MCRadio` | `0 – 100 %` | $p$ | `0.00` |
| `7` | P2 / K4 | `12Bit` | `0 – 100 %` | $p$ | `0.00` |
| `8` | P3 / K1 | `GatePat` | `1 – 12` (idx `0..11`) | $\lfloor \min(p \cdot 12.0, 11.0) \rfloor$ | `0.25` (Pat 4) |
| `9` | P3 / K2 | `GateDpt` | `0 – 100 %` | $p$ (`< 0.005` = bypass) | `0.00` |
| `10` | P3 / K3 | `GateSlw` | `2 – 35 ms` | $2.0 \cdot (35.0/2.0)^p$ | `0.48` (~8 ms) |
| `11` | P3 / K4 | `Stutter` | `Off, 1/8, 1/16, 1/32, 1/16T` | $\lfloor \min(p \cdot 5.0, 4.0) \rfloor$ | `0.00` (`Off`) |
| `12` | P4 / K1 | `DlyMix` | `0 – 100 %` | $p$ (wet send level) | `0.25` |
| `13` | P4 / K2 | `HallDec` | `0.8 – 8.0 s` | $0.8 \cdot (8.0/0.8)^p$ | `0.55` (~2.8 s) |
| `14` | P4 / K3 | `HallMix` | `0 – 100 %` | $p$ (wet send level) | `0.30` |
| `15` | P4 / K4 | `DuckPmp` | `0 – 100 %` (Split) | `0..0.5`: Voice Duck; `0.5..1.0`: Duck + 4x4 Pump | `0.35` |
| `16` | P5 / K1 | `DlyDiv` | `1/8, 1/8D, 1/4, 3/16` | $\lfloor \min(p \cdot 4.0, 3.0) \rfloor$ | `0.30` (`1/8D`) |
| `17` | P5 / K2 | `DlyFdbk` | `0 – 85 %` | $0.85 \cdot p$ | `0.48` (~41%) |
| `18` | P5 / K3 | `PreDly` | `0 – 100 ms` | $100.0 \cdot p$ | `0.55` (55 ms) |
| `19` | P5 / K4 | `GateRte` | `Full, WetOnly` | `(p >= 0.5f) ? 1 : 0` | `0.00` (`Full`) |

#### 4. DSP Signal Flow & Exact Mathematical Specification

##### Overall Signal Routing

```text
Stereo In (L, R)
   │
   ▼
[Stage 1: PreStage] ──► HPF ──► MC Radio Blend ──► Split-Band De-Esser ──► Aphex Air Exciter ──► VCA Slam Comp
   │                                                                                                   │
   │                                                                      (Tap: Dry Voice Envelope) ───┼──────┐
   ▼                                                                                                   │      │
[Stage 2: PitchGritStage] ──► H3000 MicroPitch (±cents + Haas) ──► S1000 SRR / 12-Bit Grit            │      │
   │                                                                                                   │      │
   ▼                                                                                                   │      │
[Stage 3a: Stutter Freeze] (always applied before space split so stutters feed reverb/delay tails)     │      │
   │                                                                                                   │      │
   ├──► (if GateRte == Full): [Stage 3b: 16-Step Trance Gate] ──┐                                      │      │
   └──► (if GateRte == WetOnly): Dry bypasses gate ─────────────┤                                      │      │
                                                                ▼                                      │      │
                                              ┌─────────────────┴─────────────────┐                    │      │
                                              ▼ (Dry Path)                        ▼ (Wet Send)         │      │
                                              │                       [Stage 4: DuckedSpaceStage]      │      │
                                              │                       ├─ Filtered Ping-Pong Delay      │      │
                                              │                       └─ Dattorro 1997 Digital Hall    │      │
                                              │                                   │                    │      │
                                              │                       (if GateRte == WetOnly: Gate)    │      │
                                              │                                   ▼                    │      │
                                              │                       [Dual Wet Ducker] ◄──────────────┘      │
                                              │                       (Dry Voice Env + 4/4 PPQ Pump)          │
                                              │                                   │                           │
                                              └────────────────► (+) ◄────────────┘                           │
                                                                  │                                           │
                                                                  ▼                                           │
                                                    [Soft Safety Ceiling -0.3 dBFS]                           │
                                                                  │                                           │
                                                                  ▼                                           │
                                                            Stereo Out (L, R)
```

##### Stage 1: `PreStage`

1. **Input HPF (`HPF`, Param 0):**
   - 2nd-order RBJ Butterworth HPF ($Q = 0.70710678\text{f}$), transposed Direct Form II, stereo independent state.
2. **MC Radio Bandpass + Saturation (`MCRadio`, Param 6):**
   - Bypass computation entirely when smoothed `mcRadio < 0.001f`.
   - Parallel wet branch: 2nd-order HPF at `500 Hz` ($Q = 0.707$) $\rightarrow$ 2nd-order LPF at `3200 Hz` ($Q = 0.90$, slight vocal mid-honk) $\rightarrow$ asymmetric diode waveshaper:

     $$
     r[n] = \tanh(3.2 \cdot b[n] + 0.18) - \tanh(0.18)
     $$
   - Normalize level by `0.75f` and crossfade with dry: $y = (1 - m)x + m \cdot r$.
3. **Split-Band De-Esser (`DeEss`, Param 2):**
   - Bypass gain reduction when smoothed `deEss < 0.005f`.
   - **Complementary 1-pole crossover at `5500 Hz`** (guarantees exact flat reconstruction $x_{\text{lo}} + x_{\text{hi}} = x$ when unattenuated):

     $$
     a = e^{-2\pi \cdot 5500.0 / f_s}, \quad x_{\text{lo}}[n] = (1 - a)x[n] + a \cdot x_{\text{lo}}[n - 1], \quad x_{\text{hi}}[n] = x[n] - x_{\text{lo}}[n]
     $$
   - **Sidechain Detector:** 2nd-order RBJ Bandpass filter at $f_0 = 7500\text{ Hz}$, $Q = 1.4$ on both channels.
   - Stereo-linked rectified peak: $e_{\text{in}} = \max(\vert{}s_L\vert{}, \vert{}s_R\vert{})$.
   - Envelope follower: attack $\tau_a = 0.8\text{ ms}$, release $\tau_r = 35.0\text{ ms}$, where $\alpha = e^{-1 / (\tau \cdot f_s)}$.
   - Threshold: $T_{\text{dB}} = -10.0 - 26.0 \cdot \text{deEss}$ (`-10 dB` down to `-36 dB`).
   - Gain reduction (capped at `14.0 dB`):

     $$
     \text{over}_{\text{dB}} = \max(0.0, \, 20\log_{10}(\max(e, 10^{-6})) - T_{\text{dB}})
     $$

     $$
     \text{gr}_{\text{dB}} = \min(14.0, \, \text{over}_{\text{dB}} \cdot 0.75)
     $$

     $$
     g_{\text{deess}} = 10^{-\text{gr}_{\text{dB}} / 20}
     $$
   - Apply to high band only: $y_c[n] = x_{\text{lo},c}[n] + g_{\text{deess}} \cdot x_{\text{hi},c}[n]$.
4. **Aphex-Style High-Frequency Air Exciter (`AirExc`, Param 1):**
   - Bypass when smoothed `airExc < 0.005f`.
   - Extract sideband via 2nd-order Butterworth HPF at `4800 Hz`: $h[n]$.
   - Asymmetric soft harmonic generator (creates warm 2nd + crisp 3rd harmonics):

     $$
     g_{\text{drv}} = 1.0 + 5.0 \cdot \text{airExc}
     $$

     $$
     s[n] = \begin{cases} \tanh(g_{\text{drv}} \cdot h[n]) & h[n] \ge 0 \\ 0.35 \cdot \tanh(g_{\text{drv}} \cdot h[n]) & h[n] < 0 \end{cases}
     $$
   - Post-shaper 2nd-order Butterworth HPF at `5200 Hz` removes DC and sub-5 kHz intermodulation: $h_{\text{clean}}[n]$.
   - Parallel blend: $y[n] = x[n] + (0.65 \cdot \text{airExc}) \cdot h_{\text{clean}}[n]$.
5. **Euro Slam Feed-Forward VCA Compressor (`Slam`, Param 3):**
   - Stereo-linked peak/RMS hybrid detector: $x_{\text{det}} = \max(\vert{}x_L\vert{}, \vert{}x_R\vert{})$.
   - Attack $\tau_a = 6.0\text{ ms}$, release $\tau_r = 85.0\text{ ms}$.
   - Macro parameter scaling from `slam` $\in [0, 1]$:
     - Threshold: $T_{\text{dB}} = -4.0 - 24.0 \cdot \text{slam}$ (`-4 dB` to `-28 dB`)
     - Ratio: $R = 1.5 + 8.5 \cdot \text{slam}$ (`1.5:1` to `10:1`)
     - Soft knee width: $W = 4.0\text{ dB}$
     - Auto-makeup gain: $M_{\text{dB}} = \text{slam} \cdot 7.5\text{ dB}$ (empirical compensation so vocals stay level-matched while pushing forward).
   - Standard quadratic soft-knee gain computer:
     - Let $d = L_{\text{dB}} - T_{\text{dB}}$.
     - If $2d < -W$: $\text{gr}_{\text{dB}} = 0$.
     - Else if $2\vert{}d\vert{} \le W$: $\text{gr}_{\text{dB}} = \frac{(1 - 1/R)(d + W/2)^2}{2W}$.
     - Else: $\text{gr}_{\text{dB}} = (1 - 1/R) \cdot d$.
   - Output: $y_c[n] = x_c[n] \cdot 10^{(M_{\text{dB}} - \text{gr}_{\text{dB}})/20}$.
   - Publish peak $\text{gr}_{\text{dB}}$ (clamped `[0, 24]`) to atomic UI telemetry (`meterCompGrDb`).
   - **Tap Dry Voice Envelope** immediately after compressor for Stage 4 wet ducking.

##### Stage 2: `PitchGritStage`

1. **H3000 / SPX90 Micro-Pitch Detuner (`MPitch`, Param 4; `Width`, Param 5):**
   - Bypass when smoothed `width < 0.005f`.
   - Circular buffers: `float bufL[8192]`, `float bufR[8192]` (mask `8191`).
   - Window length $W = 0.025 \cdot f_s$ samples (25 ms).
   - Stereo Haas base offsets: $d_{\text{base}, L} = 0.008 \cdot f_s$ (8 ms), $d_{\text{base}, R} = 0.018 \cdot f_s$ (18 ms).
   - Left channel shifts UP by $+\Delta c$ cents: $r_L = 2^{+\Delta c / 1200}$.
   - Right channel shifts DOWN by $-\Delta c$ cents: $r_R = 2^{-\Delta c / 1200}$.
   - For each channel, maintain phase $\phi \in [0, 1)$ updated per sample:

     $$
     \phi \leftarrow \phi + \frac{1.0 - r}{W}, \quad \phi \leftarrow \phi - \lfloor \phi \rfloor
     $$
   - Two crossfading read taps offset by $0.5$:

     $$
     \phi_1 = \phi, \quad \phi_2 = (\phi + 0.5) - \lfloor \phi + 0.5 \rfloor
     $$

     $$
     d_1 = d_{\text{base}} + \phi_1 \cdot W, \quad d_2 = d_{\text{base}} + \phi_2 \cdot W
     $$

     $$
     w_1 = \sin^2(\pi \phi_1), \quad w_2 = \sin^2(\pi \phi_2) \quad (w_1 + w_2 \equiv 1.0)
     $$
   - Read $buf[wIdx - d_1]$ and $buf[wIdx - d_2]$ using **4-point Catmull-Rom / Hermite cubic interpolation** to preserve vocal high frequencies.
   - Output blend: $y_c = (1 - \text{width}) x_c + \text{width} \cdot (w_1 v_1 + w_2 v_2)$.
2. **Akai S1000 / Rave Sample-Rate & 12-Bit Grit (`12Bit`, Param 7):**
   - Bypass when smoothed `grit < 0.005f`.
   - Zero-order-hold (ZOH) fractional sample-rate reducer:
     - Target virtual sample rate maps from `grit`: $f_{\text{virt}} = f_s \cdot (1.0 - 0.54 \cdot \text{grit})$ (at 48 kHz and `grit = 1.0`, $f_{\text{virt}} \approx 22.08\text{ kHz}$).
     - Phase accumulator `srrPhase += f_virt / sr`; when `>= 1.0f`, wrap `srrPhase -= 1.0f` and latch new `holdL, holdR`.
   - Bit-depth quantizer:
     - Effective levels $Q = 2^{16.0 - 6.0 \cdot \text{grit}}$ (morphs from 16-bit down to 10-bit crunchy grit, hitting 12-bit at `grit = 0.67`).
     - Mid-tread quantize: $q = \text{roundf}(\text{hold} \cdot Q) / Q$.
   - Crossfade gently in first 10% of knob (`mix = min(1.0f, grit * 10.0f)`) so turning off `0%` never clicks.

##### Stage 3: `GateStutterStage`

1. **Host Tempo & PPQ Synchronization:**
   - At the start of each `processReplacing(inputs, outputs, sampleFrames)` block, query VST2 `getTimeInfo(kVstTempoValid | kVstPpqPosValid | kVstTransportPlaying)`.
   - If `kVstTempoValid` is set and `tempo >= 40.0 && tempo <= 300.0`, use host `tempo`; else default `tempo = 138.0`.
   - Advance `ppqPerSample = tempo / (60.0 * sr)`.
   - If `kVstPpqPosValid` and `kVstTransportPlaying` are set, anchor block start `ppq = timeInfo->ppqPos`; otherwise increment an internal free-running `freeRunPpq` continuously so the gate and 4/4 pump still audition live when MPC transport is stopped.
2. **Stutter Freeze Engine (`Stutter`, Param 11):**
   - Pre-allocated ring buffer: `float stutL[65536]`, `float stutR[65536]` (mask `65535`; holds `1.36 s` at 48 kHz, sufficient for `1/8` down to 45 BPM).
   - Continuous write when `stutterMode == 0` (`Off`).
   - Loop division lengths in beats:
     - `1` (`1/8`): `0.50` beats
     - `2` (`1/16`): `0.25` beats
     - `3` (`1/32`): `0.125` beats
     - `4` (`1/16T`): `1.0 / 6.0` beats (`0.166667`)
   - Transition `Off -> Active`: latch `loopLenSamples = clamp(round(divBeats * 60.0 / tempo * sr), 64, 65000)`, freeze write head at `captureEnd = writeIdx`, set `loopStart = (captureEnd - loopLenSamples) & 65535`, and loop `readOffset` in `[0, loopLenSamples)`.
   - **Click-Free Loop Seam:** Apply a `2 ms` (`fadeN = round(0.002 * sr)`) linear/cosine crossfade across the loop wrap boundary using the `fadeN` samples immediately preceding `loopStart`, plus a `2 ms` dry/stutter crossfade when toggling `Off <-> Active`.
3. **16-Step PPQ Trance Gate (`GatePat` Param 8, `GateDpt` Param 9, `GateSlw` Param 10, `GateRte` Param 19):**
   - Current 16th-note step index in a 4/4 bar:

     $$
     \text{step} = \left\lfloor \text{fmod}(\text{ppq} \cdot 4.0, \, 16.0) \right\rfloor \in [0, 15]
     $$

     (Guard negative PPQ during pre-roll: `if (step < 0) step += 16`).
   - Publish `step` and active pattern mask to atomic UI telemetry (`currentStep`, `activeMask`).
   - **12 Hardcoded 16-Bit Pattern Masks** (MSB = step 0, LSB = step 15; `bool open = (kGateMasks[pat] >> (15 - step)) & 1`):

     ```cpp
     static constexpr uint16_t kGateMasks[12] = {
         0x3333, // 0: Offbeat 8th (Euro Pump)
         0xAAAA, // 1: 16th Machine
         0x5555, // 2: 16th Off-Grid
         0xB6B6, // 3: Classic Trance 1
         0xADAD, // 4: Classic Trance 2
         0x9249, // 5: Dotted 16th Roll
         0x9496, // 6: Euro Syncopated Stab
         0xBBBB, // 7: Anthem Gallop
         0xE3E2, // 8: Breakdown Breath
         0xCA3A, // 9: Half-Time Chop
         0x9292, // 10: 3-3-2 Club Chop
         0xF0AE  // 11: Rapid Phrase Burst
     };
     ```
   - Target gate gain: `target = open ? 1.0f : (1.0f - gateDepth)`.
   - Slewed envelope: 1-pole filter with $\tau = \text{gateSlewMs} \times 10^{-3}$ (2 ms–35 ms), applied to full signal if `GateRte == 0` (`Full`) or solely to the Stage 4 wet bus if `GateRte == 1` (`WetOnly`).

##### Stage 4: `DuckedSpaceStage`

Both the Ping-Pong Delay and Dattorro Hall run **in parallel** fed from the post-Stutter (and optionally post-Gate) stereo signal, then sum into a unified **Wet Bus** processed by the Dual Wet Ducker before adding back to Dry.

1. **Tempo-Synced Filtered Ping-Pong Delay (`DlyMix` Param 12, `DlyDiv` Param 16, `DlyFdbk` Param 17):**
   - Pre-allocated circular buffers: `float dlyL[131072]`, `float dlyR[131072]` (mask `131071`).
   - Division beats: `{ 0.50f (1/8), 0.75f (1/8D), 1.00f (1/4), 0.75f * 0.5f /* wait: 3/16 = 0.75 beats! */ }`.
     - **Exact Beat Map:** `0: 1/8 = 0.50 beats`, `1: 1/8D = 0.75 beats`, `2: 1/4 = 1.00 beats`, `3: 1/16 = 0.25 beats` (use `1/16` slap for index 3 instead of duplicating `3/16` = `1/8D`!).
   - Delay time in samples: `dSamples = clamp(divBeats * 60.0 / tempo * sr, 64.0f, 130000.0f)`, smoothed with a 30 ms 1-pole filter to prevent zipper clicks on tempo changes.
   - **True Ping-Pong Topology:**
     - Mono sum input: $m = 0.5 (x_L + x_R)$.
     - Read delayed taps $t_L, t_R$ via linear interpolation.
     - Feedback loop filters (1-pole HPF at `450 Hz` + 1-pole LPF at `3500 Hz`) applied to $t_L, t_R \rightarrow f_L, f_R$.
     - Cross-feed writes:

       $$
       \text{dlyL}[w] = m + \text{fdbk} \cdot f_R, \quad \text{dlyR}[w] = \text{fdbk} \cdot f_L
       $$
     - First repeat hits Left at $1 \times T$, second hits Right at $2 \times T$, third hits Left at $3 \times T$.
   - Output scaled by `dlyMix`.
2. **Dattorro (1997) 90s Digital Plate / Hall (`HallDec` Param 13, `HallMix` Param 14, `PreDly` Param 18):**
   - Reference sample rate in paper: $f_{\text{ref}} = 29761.0\text{ Hz}$. All integer delay lengths MUST scale as `len = max(1, (int)lround(baseLen * (sr / 29761.0)))`.
   - Pre-allocated power-of-2 delay lines sized for up to 96 kHz:
     - Pre-delay line (`16384` samples; `0..100 ms`).
     - Input diffusers (4 series allpasses):
       - `AP_in1`: base `142`, $g = 0.75$ (`buf[1024]`)
       - `AP_in2`: base `107`, $g = 0.75$ (`buf[1024]`)
       - `AP_in3`: base `379`, $g = 0.625$ (`buf[2048]`)
       - `AP_in4`: base `277`, $g = 0.625$ (`buf[2048]`)
     - Figure-8 Cross-Coupled Tank (2 halves, A and B):
       - Input to Tank A = `diffused + decay * outTankB`; Input to Tank B = `diffused + decay * outTankA`.
       - **Tank A:** Modulated AP (`base 672`, excursion `±8 * (sr/29761)` via `0.95 Hz` sine LFO, $g = -0.70$, `buf[4096]`) $\rightarrow$ `D_A1` (`base 4453`, `buf[16384]`) $\rightarrow$ 1-pole damping LPF ($\text{LPF cutoff} \approx 6500\text{ Hz}$) $\rightarrow$ $\times\text{decay}$ $\rightarrow$ `AP_A2` (`base 1800`, $g = 0.50$, `buf[8192]`) $\rightarrow$ `D_A2` (`base 3720`, `buf[16384]`).
       - **Tank B:** Modulated AP (`base 908`, excursion `±8 * (sr/29761)` via `0.71 Hz` cosine LFO, $g = -0.70$, `buf[4096]`) $\rightarrow$ `D_B1` (`base 4217`, `buf[16384]`) $\rightarrow$ 1-pole damping LPF ($\approx 6500\text{ Hz}$) $\rightarrow$ $\times\text{decay}$ $\rightarrow$ `AP_B2` (`base 2656`, $g = 0.50$, `buf[16384]`) $\rightarrow$ `D_B2` (`base 3163`, `buf[16384]`).
   - **Allpass Recurrence Formula (strictly stable for $\vert{}g\vert{} < 1$):**

     $$
     v[n] = x[n] - g \cdot d[n], \quad y[n] = g \cdot v[n] + d[n]
     $$

     (write $v[n]$ into delay line, where $d[n]$ is the delayed sample read from delay line).
   - **Decay Mapping (`HallDec` $T_{60} \in [0.8, 8.0]\text{ s}$):**
     - Loop length is $L_{\text{loop}} \approx (672 + 4453 + 1800 + 3720) / 29761.0 \approx 0.3577\text{ s}$.
     - Feedback factor per half-loop:

       $$
       \text{decay} = \text{clamp}\!\left(10^{-3.0 \cdot (0.3577 / T_{60})}, \, 0.20, \, 0.945\right)
       $$
   - **Input Bandwidth & Wet HPF:**
     - Pre-tank 1-pole LPF at `11000 Hz` (`bandwidth` smoothing) + post-tank 2nd-order Butterworth HPF at `350 Hz` (keeps vocal trance tails crystal clear over kicks/bass).
   - **Stereo Multi-Tap Output Matrix** (all tap offsets scaled by `sr / 29761.0`):

     $$
     Y_L = 0.6 \cdot \big( D_{B1}[266] + D_{B1}[2974] - AP_{B2}[1913] + D_{B2}[1996] - D_{A1}[1990] - AP_{A2}[187] - D_{A2}[1066] \big)
     $$

     $$
     Y_R = 0.6 \cdot \big( D_{A1}[353] + D_{A1}[3627] - AP_{A2}[1228] + D_{A2}[2673] - D_{B1}[2111] - AP_{B2}[335] - D_{B2}[121] \big)
     $$
   - Scale output by `hallMix`.
3. **Dual Wet Ducker (`DuckPmp`, Param 15):**
   - Split control behavior (continuous across `0.50`, zero discontinuity):
     - If $p \le 0.50$: `voiceDuckMaxDb = 16.0f * (p * 2.0f)`, `pumpDepthDb = 0.0f`.
     - If $p > 0.50$: `voiceDuckMaxDb = 16.0f`, `pumpDepthDb = 18.0f * ((p - 0.50f) * 2.0f)`.
   - **Dry-Voice Ducker:**
     - Envelope follower on post-compressor dry vocal tap (`max(|dL|, |dR|)`), attack `8 ms`, release `240 ms`.
     - Convert envelope to dB: $E_{\text{dB}} = 20\log_{10}(\max(e, 10^{-5}))$.
     - Normalized drive above `-34 dBFS` over a 22 dB window: `u = clamp((E_dB + 34.0f) / 22.0f, 0.0f, 1.0f)`.
     - Attenuation: `voiceGrDb = u * voiceDuckMaxDb`.
   - **4/4 PPQ Wet Pump:**
     - Quarter-note phase $\beta = \text{ppq} - \lfloor \text{ppq} \rfloor \in [0, 1)$.
     - Let $g_{\min} = 10^{-\text{pumpDepthDb}/20}$.
     - Click-free ramp curve:
       - For $\beta < 0.985$: $g_{\text{pump}} = 1.0 - (1.0 - g_{\min}) \cdot (1.0 - \beta / 0.985)^{2.5}$.
       - For $\beta \ge 0.985$: linear ramp down from $1.0$ to $g_{\min}$ across $[0.985, 1.0)$ (~7 ms at 138 BPM).
     - Convert to dB: `pumpGrDb = -20.0f * log10f(max(g_pump, 1e-4f))`.
   - **Combined Wet Gain:**
     - `totalWetGrDb = min(24.0f, voiceGrDb + pumpGrDb)`
     - Multiply wet bus `(wetL, wetR)` by $10^{-\text{totalWetGrDb}/20}$.
     - Publish `totalWetGrDb` to atomic UI telemetry (`meterWetDuckDb`).
4. **Output Summing & Soft Safety Ceiling:**
   - $y_c = \text{dry}_c + \text{wet}_c$.
   - Transparent soft safety ceiling above `-1.0 dBFS` (`0.89125f`) asymptotically approaching `-0.3 dBFS` (`0.966f`) so stacked vocal harmonics + hall tails never hard-clip the MPC mix bus:

     ```cpp
     inline float softCeiling(float x) {
         constexpr float kThresh = 0.89125f;
         constexpr float kHeadroom = 0.0748f; // 0.966 - 0.89125
         float ax = fabsf(x);
         if (ax <= kThresh) return x;
         float over = (ax - kThresh) / kHeadroom;
         float limited = kThresh + kHeadroom * tanhf(over);
         return (x >= 0.0f) ? limited : -limited;
     }
     ```

#### 5. VST 2.4 Host Interface & Telemetry

- **Plugin Unique ID:** `'EVX1'` (`0x45565831`)
- **Vendor:** `"PBK Audio"` | **Product:** `"EuroVox"` | **Version:** `1000` (`v1.0.0`)
- **Flags:** `effFlagsCanReplacing | effFlagsProgramChunks` (plus `effFlagsHasEditor` when compiled with UI enabled).
- **Required Opcodes:**
  - `effOpen`, `effClose`, `effSetProgram`, `effGetProgram`, `effGetProgramName`, `effGetProgramNameIndexed`, `effSetSampleRate`, `effSetBlockSize`, `effMainsChanged`, `effGetParamLabel`, `effGetParamDisplay`, `effGetParamName`, `effGetEffectName`, `effGetVendorString`, `effGetProductString`, `effGetPlugCategory` (`kPlugCategEffect`), `effCanDo` (return `1` for `"receiveVstTimeInfo"`), `effGetChunk`, `effSetChunk`.
- **State Serialization (`effGetChunk` / `effSetChunk`):**
  - Fixed POD struct: `{ uint32_t magic = 0x45565831; uint32_t version = 1; float params[20]; }` (88 bytes total). Validate magic and clamp all loaded floats to `[0.0f, 1.0f]`.
- **Lock-Free Audio-to-UI Telemetry Struct:**

  ```cpp
  struct alignas(64) EuroVoxTelemetry {
      std::atomic<float> compGrDb{0.0f};      // 0..24 dB
      std::atomic<float> wetDuckGrDb{0.0f};   // 0..24 dB
      std::atomic<float> outPeakL{0.0f};      // 0..1 linear
      std::atomic<float> outPeakR{0.0f};      // 0..1 linear
      std::atomic<int32_t> gateStep{0};       // 0..15 current PPQ 16th index
      std::atomic<uint16_t> gateMask{0};      // active 16-bit step mask
      std::atomic<bool> stutterActive{false};
  };
  ```

  All writes use `std::memory_order_relaxed`; UI polls at 30 Hz.

#### 6. UI & Filmstrip Asset Specification (No JUCE)

- **Canvas Resolution:** `800 × 480` px (native MPC touchscreen aspect ratio, crisp 1:1 scaling).
- **Visual Theme:** Late-90s dark rack hardware (`#11141C` brushed slate chassis, `#00E5FF` electric cyan active arcs/LEDs, `#FF2A85` magenta ducking/stutter accents, `#E8EDF5` crisp monospace labels).
- **Layout:**
  - **Top Bar (`y: 0..64`):** Plugin title `EUROVOX`, active preset name, **16-LED Horizontal Trance Gate Visualizer** (lit cyan for active mask steps, bright white/magenta highlight on current `gateStep`), and `STUTTER` indicator lamp.
  - **Center Control Matrix (`y: 72..392`):** 4 columns × 4 rows matching **Bank A (Params 0..15)** verbatim:
    - Col 1 (`PRE`): `HPF`, `AirExc`, `DeEss`, `Slam`
    - Col 2 (`CHAR`): `MPitch`, `Width`, `MCRadio`, `12Bit`
    - Col 3 (`GATE`): `GatePat`, `GateDpt`, `GateSlw`, `Stutter`
    - Col 4 (`SPACE`): `DlyMix`, `HallDec`, `HallMix`, `DuckPmp`
  - **Right Telemetry Strip (`x: 690..784, y: 72..392`):** Two vertical segmented LED filmstrip meters side-by-side:
    - `COMP GR` (amber/cyan top-down gain reduction, 0–24 dB)
    - `DUCK GR` (magenta top-down wet attenuation, 0–24 dB)
  - **Bottom Setup Strip (`y: 400..472`):** Compact horizontal strip for **Bank B (Params 16..19)**: `DlyDiv`, `DlyFdbk`, `PreDly`, `GateRte`.
- **Filmstrip Generator (`tools/generate_filmstrips.py`):**
  - Uses Python `Pillow` (`PIL`) to emit deterministic RGBA PNGs (plus optional C header byte arrays via `xxd`/Python struct packing for zero-filesystem-path deployment on MPC):
    - `bg_800x480.png` — Static faceplate with section dividers and labels.
    - `knob_cyan_64x64_65f.png` — 65-frame vertical strip (`64 × 4160` px), 270° rotary arc.
    - `knob_magenta_64x64_65f.png` — 65-frame vertical strip for `Stutter` & `DuckPmp`.
    - `meter_gr_24x240_33f.png` — 33-frame vertical top-down GR meter strip.
    - `led_step_20x20_3f.png` — 3-frame strip (`0: off`, `1: mask-on`, `2: playhead-active`).

#### 7. Factory Presets (12 Presets — Normalized Values `[0..1]`)

Indices map strictly to Parameters `0..19`:

| # | Preset Name | `0:HPF` | `1:Air` | `2:DeE` | `3:Slm` | `4:MPt` | `5:Wdt` | `6:Rad` | `7:12B` | `8:GPat` | `9:GDpt` | `10:GSlw` | `11:Stt` | `12:DMx` | `13:HDec` | `14:HMx` | `15:Dck` | `16:DDv` | `17:DFb` | `18:Pre` | `19:GRt` |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 0 | `93 Euro Diva` | .42 | .45 | .40 | .65 | .45 | .32 | .00 | .00 | .00 | .00 | .45 | .00 | .22 | .45 | .28 | .35 | .30 | .40 | .40 | .00 |
| 1 | `99 Trance Float` | .48 | .60 | .55 | .60 | .55 | .40 | .00 | .00 | .25 | .00 | .50 | .00 | .38 | .78 | .52 | .48 | .30 | .55 | .65 | .00 |
| 2 | `Uplifting Pump` | .50 | .55 | .50 | .65 | .50 | .35 | .00 | .00 | .25 | .00 | .50 | .00 | .42 | .82 | .58 | .82 | .30 | .58 | .70 | .00 |
| 3 | `MC Radio Verse` | .58 | .15 | .30 | .75 | .15 | .10 | .85 | .15 | .00 | .00 | .30 | .00 | .20 | .15 | .10 | .20 | .05 | .30 | .15 | .00 |
| 4 | `Rave S1000 Hook` | .45 | .30 | .25 | .70 | .35 | .25 | .15 | .70 | .00 | .00 | .35 | .00 | .35 | .50 | .35 | .30 | .05 | .48 | .35 | .00 |
| 5 | `Gated Pad Vox` | .45 | .50 | .45 | .55 | .65 | .50 | .00 | .00 | .28 | .95 | .42 | .00 | .35 | .75 | .48 | .70 | .30 | .52 | .55 | .00 |
| 6 | `Wet Tail Gate` | .45 | .55 | .50 | .60 | .50 | .35 | .00 | .00 | .36 | .92 | .45 | .00 | .45 | .80 | .60 | .40 | .30 | .60 | .60 | 1.0 |
| 7 | `Euro Stab Chop` | .40 | .40 | .35 | .65 | .40 | .30 | .00 | .20 | .52 | .90 | .25 | .00 | .28 | .55 | .32 | .65 | .30 | .45 | .40 | .00 |
| 8 | `Pre-Drop 1/16` | .55 | .50 | .40 | .70 | .45 | .30 | .25 | .00 | .00 | .00 | .30 | .45 | .40 | .70 | .45 | .45 | .30 | .60 | .45 | .00 |
| 9 | `Mega-Wide Choir` | .38 | .65 | .45 | .50 | .80 | .65 | .00 | .00 | .00 | .00 | .50 | .00 | .25 | .85 | .55 | .30 | .60 | .45 | .75 | .00 |
| 10 | `Breakbeat MC` | .50 | .25 | .35 | .80 | .20 | .15 | .55 | .45 | .85 | .65 | .20 | .00 | .30 | .35 | .22 | .25 | .85 | .42 | .20 | .00 |
| 11 | `Clean Air Strip` | .35 | .40 | .35 | .45 | .30 | .20 | .00 | .00 | .00 | .00 | .40 | .00 | .00 | .30 | .15 | .25 | .30 | .30 | .35 | .00 |

#### 8. Build System & Deterministic Verification Suite

##### CMake Targets (`CMakeLists.txt`)

1. `eurovox_vst2` (`MODULE` shared library, output `EuroVox.so` on Linux/ARM with `-fvisibility=hidden` exporting only `VSTPluginMain` and `main`; `-O3 -fno-exceptions -fno-rtti` on DSP translation units).
2. `eurovox_tests` (native host executable running headless DSP verification, no audio hardware or display required).

##### Mandatory Automated Tests (`tests/test_eurovox_dsp.cpp`)

The coding agent MUST implement and pass every assertion below before considering the build complete:

1. **Zero NaN / Inf / Denormal Fuzz Test:** Feed 10 seconds of impulse, white noise, `-120 dBFS` near-silence, and `+6 dBFS` hot sine through all 12 presets at `44100`, `48000`, and `96000 Hz`. Assert zero NaN, zero Inf, zero denormals (`std::fpclassify(x) != FP_SUBNORMAL`), and peak output $\le 0.97\text{f}$ (`-0.26 dBFS`).
2. **De-Esser Band Selectivity:** Compare RMS attenuation on a `7500 Hz` sine burst vs. a `400 Hz` sine burst at `DeEss = 1.0`. Assert `7500 Hz` drops by $\ge 6\text{ dB}$ while `400 Hz` changes by $< 0.5\text{ dB}$.
3. **MicroPitch Stereo Decorrelation:** Feed dual-mono `440 Hz` sine with `MPitch = 0.5` (`10 ¢`) and `Width = 1.0`. Assert L/R difference signal RMS (`L - R`) exceeds `-12 dBFS` with zero click spikes (`max(|x[n] - x[n-1]|) < 0.25`).
4. **Trance Gate PPQ Lock:** Drive `EuroVoxEngine` with synthetic PPQ ramp at `140 BPM`, `GatePat = 0` (`0x3333`), `GateDpt = 1.0`, `GateSlw = 0.0` (`2 ms`), `GateRte = Full`. Assert output RMS during closed step 0 is at least `25 dB` lower than open step 2.
5. **Vocal-Triggered Wet Ducking Verification:** Feed a `1.0 s` `1 kHz` burst followed by `1.5 s` silence into Preset `1` (`99 Trance Float`, `HallMix = 0.8`, `DuckPmp = 0.5`). Measure wet-only output RMS during `[0.3 s, 0.8 s]` (dry active) vs. `[1.1 s, 1.5 s]` (phrase gap). Assert wet tail blooms upward in the gap by $\ge 6\text{ dB}$ relative to its ducked level during singing.
6. **Stutter Seam Continuity:** Trigger `Stutter = 1/16` mid-sine wave and run for 8 loop repetitions. Assert no sample-to-sample jump exceeds `0.35f` at loop wrap boundaries.
7. **State Serialization Round-Trip:** Randomize all 20 parameters, call `getChunk()`, instantiate a fresh plugin instance, call `setChunk()`, and assert every parameter matches within `1e-6f`.
8. **Offline Real-Time Budget Benchmark:** Process `60 seconds` of stereo audio at `48 kHz` (`128`-sample blocks) on Preset `2` (`Uplifting Pump`) + `12Bit = 0.5` + `GateDpt = 1.0` (all stages active simultaneously) and print real-time speedup factor (`target >= 25x` realtime on x86 host).

---

## Prompt 4

Need macros as done our way (see mushin, didje, octaver, azathoth).

## Response 4

### `EuroVox` Specification Amendment (v1.1) — Bank 0 Bidirectional Macro Architecture

This amendment replaces **Sections 3, 5, 6, 7, and 8** of the v1.0 spec to conform to the **Bank 0 Bidirectional Macro Pattern** used across `Mushin`, `Didje`, `Octaver`, and `Azathoth`:

- **Bank 0 (`Params 0..3`)** is a fixed 4-knob **Quick Macro** page at the front of the VST2 parameter table (immediate Page 1 landing on MPC Live II; Row 1 on MPC X).
- **Bipolar Center-Neutral (`0.5f` normalized $\rightarrow m = 0.0$):** Macros are invisible until touched. Returning any macro to `0.5f` restores the exact underlying baseline with zero floating-point drift.
- **Bidirectional Reflection + Shadow Baselines (`baseParams[]`):** Turning a Bank 0 macro projects live changes onto its target parameters and notifies the host (`audioMasterAutomate`). Editing a detail parameter directly updates `baseParams[idx]` via the exact inverse mapping so there are **zero parameter jumps** when mixing macro moves with detail tweaks.
- **Control-Rate Execution Only:** Macro projection executes strictly on `setParameter()` / once per audio block before coefficient updates—zero per-sample macro overhead on the audio thread.
- **Persistent Shadow State (`EVXB` Chunk):** Both active values (`params[24]`) and shadow baselines (`baseParams[24]`) serialize as IEEE-754 floats inside an `EVXB` binary chunk (mirroring `MSHB` / `AZTB`).

#### 3. Updated Parameter Specification (24 Parameters — Strict 6 × 4 Q-Link Grid)

All indices shift by `+4` to place **Bank 0 (Quick Macros)** at `0..3`. Every DSP stage reference in Section 4 maps to the updated IDs below.

| ID | Bank / Q-Link | Name (max 8c) | Range & Unit | Mapping Formula ($p \in [0, 1]$) | Default $p$ |
| --- | --- | --- | --- | --- | --- |
| **`0`** | **B0 / K1** | **`M:PRES`** | **`-100 .. +100 %`** | $m_0 = (p - 0.5) \cdot 2.0$ (Neutral `0.5`) | **`0.50`** |
| **`1`** | **B0 / K2** | **`M:WIDE`** | **`-100 .. +100 %`** | $m_1 = (p - 0.5) \cdot 2.0$ (Neutral `0.5`) | **`0.50`** |
| **`2`** | **B0 / K3** | **`M:GATE`** | **`-100 .. +100 %`** | $m_2 = (p - 0.5) \cdot 2.0$ (Neutral `0.5`) | **`0.50`** |
| **`3`** | **B0 / K4** | **`M:SPACE`** | **`-100 .. +100 %`** | $m_3 = (p - 0.5) \cdot 2.0$ (Neutral `0.5`) | **`0.50`** |
| `4` | B1 / K1 | `HPF` | `80 – 300 Hz` | $80 \cdot (300/80)^p$ | `0.37` |
| `5` | B1 / K2 | `AirExc` | `0 – 100 %` | $p$ | `0.35` |
| `6` | B1 / K3 | `DeEss` | `0 – 100 %` | $p$ | `0.35` |
| `7` | B1 / K4 | `Slam` | `0 – 100 %` | $p$ | `0.50` |
| `8` | B2 / K1 | `MPitch` | `0 – 20 ¢` | $20.0 \cdot p$ | `0.45` |
| `9` | B2 / K2 | `Width` | `0 – 100 %` | $p$ | `0.30` |
| `10` | B2 / K3 | `MCRadio` | `0 – 100 %` | $p$ | `0.00` |
| `11` | B2 / K4 | `12Bit` | `0 – 100 %` | $p$ | `0.00` |
| `12` | B3 / K1 | `GatePat` | `1 – 12` (idx `0..11`) | $\lfloor \min(p \cdot 12.0, 11.0) \rfloor$ *(discrete)* | `0.25` |
| `13` | B3 / K2 | `GateDpt` | `0 – 100 %` | $p$ (`< 0.005` = bypass) | `0.00` |
| `14` | B3 / K3 | `GateSlw` | `2 – 35 ms` | $2.0 \cdot (35.0/2.0)^p$ | `0.48` |
| `15` | B3 / K4 | `Stutter` | `Off, 1/8, 1/16, 1/32, 1/16T` | $\lfloor \min(p \cdot 5.0, 4.0) \rfloor$ *(discrete)* | `0.00` |
| `16` | B4 / K1 | `DlyMix` | `0 – 100 %` | $p$ | `0.25` |
| `17` | B4 / K2 | `HallDec` | `0.8 – 8.0 s` | $0.8 \cdot (8.0/0.8)^p$ | `0.55` |
| `18` | B4 / K3 | `HallMix` | `0 – 100 %` | $p$ | `0.30` |
| `19` | B4 / K4 | `DuckPmp` | `0 – 100 %` (Split) | `0..0.5`: Voice Duck; `0.5..1.0`: +4x4 Pump | `0.35` |
| `20` | B5 / K1 | `DlyDiv` | `1/8, 1/8D, 1/4, 1/16` | $\lfloor \min(p \cdot 4.0, 3.0) \rfloor$ *(discrete)* | `0.30` |
| `21` | B5 / K2 | `DlyFdbk` | `0 – 85 %` | $0.85 \cdot p$ | `0.48` |
| `22` | B5 / K3 | `PreDly` | `0 – 100 ms` | $100.0 \cdot p$ | `0.55` |
| `23` | B5 / K4 | `GateRte` | `Full, WetOnly` | `(p >= 0.5f) ? 1 : 0` *(discrete)* | `0.00` |

#### 3.1 Bank 0 Macro Routing Matrix & Bidirectional Math

Each target parameter belongs to **at most one** macro (strict disjoint ownership), guaranteeing an exact, conflict-free inverse. Discrete selectors (`12:GatePat`, `15:Stutter`, `20:DlyDiv`, `23:GateRte`) and `22:PreDly` are never modulated by macros.

Let $m_k = (p_k - 0.5\text{f}) \cdot 2.0\text{f} \in [-1.0, +1.0]$ for macro $k \in \{0, 1, 2, 3\}$.

| Macro | Target Param | Mode | Weight $w$ | Musical Role |
| --- | --- | --- | --- | --- |
| **`0: M:PRES`** | `4: HPF` | `Additive` | `+0.12f` | Tightens low-end cut as vocal pushes forward |
|  | `5: AirExc` | `Additive` | `+0.38f` | Pushes 90s Aphex high-band sheen / darkens below neutral |
|  | `6: DeEss` | `Additive` | `+0.18f` | Auto-tracks AirExc so sibilance stays controlled |
|  | `7: Slam` | `Additive` | `+0.32f` | Drives VCA slam forward / relaxes dynamics down |
| **`1: M:WIDE`** | `8: MPitch` | `Additive` | `+0.35f` | Expands H3000 ±cents detune spread |
|  | `9: Width` | `Additive` | `+0.45f` | Blends stereo micro-pitch Haas width |
|  | `10: MCRadio` | `ActiveProp` | `+0.50f` | Scales radio grit `0.5x..1.5x` **only** if `base > 0.005f` |
|  | `11: 12Bit` | `ActiveProp` | `+0.50f` | Scales S1000 grit `0.5x..1.5x` **only** if `base > 0.005f` |
| **`2: M:GATE`** | `13: GateDpt` | `Additive` | `+0.95f` | Sweeps non-gated patch to full chop (`+`) or opens gated patch (`-`) |
|  | `14: GateSlw` | `Additive` | `-0.25f` | Tightens chop snap as depth rises; softens slew as pulled back |
| **`3: M:SPACE`** | `16: DlyMix` | `Additive` | `+0.35f` | Throws vocal into ping-pong repeats |
|  | `17: HallDec` | `Additive` | `+0.30f` | Lengthens Dattorro hall tail |
|  | `18: HallMix` | `Additive` | `+0.40f` | Opens wet cavernous trance wash |
|  | `21: DlyFdbk` | `Additive` | `+0.25f` | Sustains ping-pong trails |
|  | `19: DuckPmp` | `Additive` | `+0.30f` | Deepens wet ducking/pump as space grows so lyrics stay dry-clear |

*Rationale for `ActiveProp` on `MCRadio` and `12Bit`:* Pushing `M:WIDE` clockwise on a clean Vocal Trance preset (`base = 0.0`) widens the diva without leaking megaphone distortion or 12-bit aliasing; on an MC/Rave preset (`base > 0.005f`), the same knob scales character intensity cleanly.

##### Reference C++ Implementation (`src/dsp/MacroRouter.h`)

The coding agent MUST implement this exact projection/inverse contract:

```cpp
enum class MacroMode : uint8_t { None, Additive, ActiveProp };

struct MacroBinding {
    int8_t    macroIdx; // 0..3, or -1 if unbound
    MacroMode mode;
    float     weight;
};

static constexpr MacroBinding kMacroBindings[24] = {
    {-1, MacroMode::None,        0.00f}, // 0: M:PRES
    {-1, MacroMode::None,        0.00f}, // 1: M:WIDE
    {-1, MacroMode::None,        0.00f}, // 2: M:GATE
    {-1, MacroMode::None,        0.00f}, // 3: M:SPACE
    { 0, MacroMode::Additive,   +0.12f}, // 4: HPF
    { 0, MacroMode::Additive,   +0.38f}, // 5: AirExc
    { 0, MacroMode::Additive,   +0.18f}, // 6: DeEss
    { 0, MacroMode::Additive,   +0.32f}, // 7: Slam
    { 1, MacroMode::Additive,   +0.35f}, // 8: MPitch
    { 1, MacroMode::Additive,   +0.45f}, // 9: Width
    { 1, MacroMode::ActiveProp, +0.50f}, // 10: MCRadio
    { 1, MacroMode::ActiveProp, +0.50f}, // 11: 12Bit
    {-1, MacroMode::None,        0.00f}, // 12: GatePat (discrete)
    { 2, MacroMode::Additive,   +0.95f}, // 13: GateDpt
    { 2, MacroMode::Additive,   -0.25f}, // 14: GateSlw
    {-1, MacroMode::None,        0.00f}, // 15: Stutter (discrete)
    { 3, MacroMode::Additive,   +0.35f}, // 16: DlyMix
    { 3, MacroMode::Additive,   +0.30f}, // 17: HallDec
    { 3, MacroMode::Additive,   +0.40f}, // 18: HallMix
    { 3, MacroMode::Additive,   +0.30f}, // 19: DuckPmp
    {-1, MacroMode::None,        0.00f}, // 20: DlyDiv (discrete)
    { 3, MacroMode::Additive,   +0.25f}, // 21: DlyFdbk
    {-1, MacroMode::None,        0.00f}, // 22: PreDly
    {-1, MacroMode::None,        0.00f}, // 23: GateRte (discrete)
};

inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

inline float macroBipolar(const float params[24], int macroIdx) {
    return (params[macroIdx] - 0.5f) * 2.0f; // [-1.0, +1.0], 0.0 at neutral 0.5
}

inline float projectParam(int idx, const float baseParams[24], const float params[24]) {
    const auto& b = kMacroBindings[idx];
    const float base = baseParams[idx];
    if (b.macroIdx < 0 || b.mode == MacroMode::None) return base;
    const float m = macroBipolar(params, b.macroIdx);
    if (b.mode == MacroMode::Additive) {
        return clamp01(base + b.weight * m);
    }
    // ActiveProp: invisible when base is off; scales 0.5x..1.5x when active
    if (base <= 0.005f) return base;
    return clamp01(base * (1.0f + b.weight * m));
}

inline float inverseBaseParam(int idx, float targetEff, const float params[24]) {
    const auto& b = kMacroBindings[idx];
    if (b.macroIdx < 0 || b.mode == MacroMode::None) return clamp01(targetEff);
    const float m = macroBipolar(params, b.macroIdx);
    if (b.mode == MacroMode::Additive) {
        return clamp01(targetEff - b.weight * m);
    }
    const float scale = 1.0f + b.weight * m; // guaranteed in [0.5, 1.5]
    return clamp01(targetEff / scale);
}
```

##### Bidirectional `setParameter()` Control Flow (`EuroVoxPlugin.cpp`)

Maintain `bool isProjectingMacro_ = false;` to prevent host echo loops during reflection:

1. **Macro edited (`0 <= idx < 4`):**

   ```cpp
   params_[idx] = clamp01(value);
   isProjectingMacro_ = true;
   for (int t = 4; t < 24; ++t) {
       if (kMacroBindings[t].macroIdx != idx) continue;
       float eff = projectParam(t, baseParams_, params_);
       if (fabsf(eff - params_[t]) > 1e-6f) {
           params_[t] = eff;
           notifyHostParameterChanged(t, eff); // audioMasterAutomate
       }
   }
   isProjectingMacro_ = false;
   pushControlSnapshotToEngine(); // atomic/lock-free copy consumed once per block
   ```
2. **Detail parameter edited (`4 <= idx < 24`):**

   ```cpp
   float v = clamp01(value);
   params_[idx] = v;
   if (!isProjectingMacro_) {
       baseParams_[idx] = inverseBaseParam(idx, v, params_);
   }
   pushControlSnapshotToEngine();
   ```
3. **Program / Preset selected (`setProgram(int prog)`):**
   - Copy `kFactoryPresets[prog]` into `baseParams_[4..23]`.
   - Reset all 4 macros to neutral: `params_[0..3] = 0.5f`, `baseParams_[0..3] = 0.5f`.
   - Copy `params_[4..23] = baseParams_[4..23]`.
   - Call `pushControlSnapshotToEngine()`.
4. **Control-Rate Engine Update (`EuroVoxEngine::processBlock`):**
   - At block start, load the latest `params[4..23]` snapshot once, update any changed target filter/envelope/delay coefficients at control rate, and run the inner sample loop strictly over smoothed effective targets (zero macro math inside the sample loop).

#### 5. Updated State Serialization (`EVXB` Chunk — 204 Bytes)

Follow the `MSHB` / `AZTB` binary chunk convention so macro positions **and** shadow baselines survive MPC project save/reload identically:

```cpp
#pragma pack(push, 1)
struct EuroVoxChunkV1 {
    char     magic[4];       // {'E', 'V', 'X', 'B'}
    uint32_t version;        // 1
    uint32_t numParams;      // 24
    float    params[24];     // Active IEEE-754 values (includes Bank 0 macro positions 0..3)
    float    baseParams[24]; // Shadow baseline IEEE-754 values (4..23 authoritative)
};
#pragma pack(pop)
static_assert(sizeof(EuroVoxChunkV1) == 204, "EVXB chunk size mismatch");
```

- **`effGetChunk`:** Populate `EuroVoxChunkV1` from `params_` and `baseParams_` and return pointer + `204`.
- **`effSetChunk`:** Verify `byteSize >= sizeof(EuroVoxChunkV1)`, `memcmp(magic, "EVXB", 4) == 0`, `version == 1`, `numParams == 24`. Clamp all 48 floats to `[0.0f, 1.0f]`, restore `baseParams_[0..23]` and `params_[0..3]`, then recompute `params_[4..23] = projectParam(t, baseParams_, params_)` without firing `audioMasterAutomate`. Call `pushControlSnapshotToEngine()`.

#### 6. Updated UI & Filmstrip Grid Layout (`800 × 480` — Zero Skeuomorphic Bloat)

Strict 4-column grid matching MPC Q-Link pages, keeping all 24 controls + telemetry visible simultaneously with zero paging:

- **Header Bar (`y: 0..42`):** `EUROVOX` title, preset name, **16-LED Trance Gate Visualizer**, and `STUT` indicator lamp.
- **Bank 0 Quick Macro Strip (`y: 46..132`, highlighted frame):** 4 bipolar center-detent knobs (`56 × 56` px) for `M:PRES`, `M:WIDE`, `M:GATE`, `M:SPACE` with live signed readout (`-100% .. 0% .. +100%`).
  - Add filmstrip `knob_bipolar_56x56_65f.png` (65 frames: frame `32` = 12 o'clock neutral dark ring; frames `33..64` sweep electric cyan clockwise; frames `31..0` sweep amber/steel-blue counter-clockwise).
- **Detail Control Matrix (`y: 138..410`, `x: 12..678`):** 4 columns (`PRE`, `CHAR`, `GATE`, `SPACE`) × 4 rows (`48 × 48` px knobs) for `Params 4..19`. Detail knobs track `params_[t]` live so turning a Bank 0 macro visibly animates its target knobs in real time.
- **Right Telemetry Strip (`x: 690..788, y: 46..410`):** Dual vertical segmented LED meters (`COMP GR` and `DUCK GR`, 0–24 dB) + stereo peak clip lamps.
- **Bottom Setup Strip (`y: 416..474`):** 4-column horizontal bar for Bank 5 (`20:DlyDiv`, `21:DlyFdbk`, `22:PreDly`, `23:GateRte`).

#### 7. Factory Presets (Base Values `4..23`; Macros `0..3` Always Load at `0.50`)

All 12 preset rows from v1.0 remain unchanged sonically—simply shift every column index by `+4` into `baseParams[4..23]` and prepend `0.50, 0.50, 0.50, 0.50` for `0..3` (`M:PRES`, `M:WIDE`, `M:GATE`, `M:SPACE`).

#### 8. Additional Mandatory Verification Tests (`tests/test_eurovox_dsp.cpp`)

Keep all 8 v1.0 DSP/benchmark tests (using updated indices `4..23`), update Test 7 for `EVXB`, and add **Tests 9–11**:

9. **Macro Neutral Invariance:** For all 12 presets, assert `params[0..3] == 0.5f` and `params[4..23] == baseParams[4..23]` identically on load.
10. **Bidirectional Reflection & Zero-Drift Round-Trip:**
    - Load Preset `1` (`99 Trance Float`). Sweep `M:SPACE` (`0.5 -> 1.0 -> 0.0 -> 0.5`). Assert all 5 bound targets (`16, 17, 18, 19, 21`) reflect within `[0, 1]` and return to exact original `baseParams` within `1e-6f`.
    - Set `M:PRES = 0.85f` (`m = +0.70`), then directly call `setParameter(5 /* AirExc */, 0.72f)`. Assert `getParameter(5) == 0.72f` (zero jump), `baseParams[5]` equals `clamp01(0.72f - 0.38f * 0.70f)`, and returning `M:PRES -> 0.50f` lands `AirExc` smoothly on `baseParams[5]` within `1e-6f`.
    - Assert `M:WIDE = 1.0f` on Preset `1` (`MCRadio = 0`, `12Bit = 0`) leaves `params[10] == 0.0f` and `params[11] == 0.0f` (`ActiveProp` guard), while on Preset `4` (`Rave S1000 Hook`, `12Bit = 0.70`), `params[11]` clamps to `1.0f` at `M:WIDE = 1.0f` and returns to `0.70f` at `M:WIDE = 0.5f`.
    - Assert mock host callback receives `audioMasterAutomate` for target parameters during macro moves and causes **zero** infinite recursion or baseline corruption when the host echoes `setParameter()` back.
11. **`EVXB` Chunk Round-Trip With Offset Macros:**
    - Offset all 4 macros away from `0.5f`, tweak 3 detail knobs while offset, serialize via `effGetChunk()` (assert exact `204` bytes and `"EVXB"` magic), restore into a fresh `EuroVoxPlugin` via `effSetChunk()`. Assert `params[0..23]` match within `1e-6f`; then reset all 4 macros to `0.5f` and assert every restored `params[4..23]` matches the original `baseParams[4..23]` within `1e-6f`.

---

## Prompt 5

Now we need like 16 core presets and 16 creative ones.

## Response 5

### `EuroVox` Specification Amendment (v1.2) — 32 Factory Presets (16 Core + 16 Creative)

This replaces **Section 7** of the spec and sets `kNumFactoryPresets = 32` (`numPrograms = 32` in VST2).

#### Design Rules for the 32-Preset Bank

- **Strict Bank 0 Neutral Load:** Every preset stores `base[20]` (`Params 4..23`). On `setProgram(p)`, Bank 0 macros (`0..3`: `M:PRES`, `M:WIDE`, `M:GATE`, `M:SPACE`) always initialize to `0.50f`.
- **Macro-Armed Gate Patterns:** Even on non-gated Core presets (`GateDpt = 0.00f`), `GatePat` (`Param 12`) is pre-selected to a musically matching mask so turning **`M:GATE`** clockwise immediately drops the vocal into a genre-accurate chop without paging to Bank 3.
- **Clean `ActiveProp` Isolation:** Clean vocal/trance presets keep `MCRadio = 0.00f` and `12Bit = 0.00f` so sweeping **`M:WIDE`** never leaks distortion or aliasing; MC/Rave/Lo-Fi presets keep them `> 0.005f` so `M:WIDE` scales grit proportionally.
- **Centered Discrete Bins:** All discrete selectors sit dead-center in their quantization bins:
  - `GatePat` (`0..11`): `0.04, 0.12, 0.21, 0.29, 0.38, 0.46, 0.54, 0.62, 0.71, 0.79, 0.88, 0.96`
  - `Stutter` (`Off, 1/8, 1/16, 1/32, 1/16T`): `0.00, 0.30, 0.50, 0.70, 0.90`
  - `DlyDiv` (`1/8, 1/8D, 1/4, 1/16`): `0.12, 0.38, 0.62, 0.88`
  - `GateRte` (`Full, WetOnly`): `0.00, 1.00`
- **VST2 Name Ceiling:** All preset names are $\le 19$ ASCII characters (safe for VST2 `kVstMaxProgNameLen = 24` and MPC touchscreen truncation).

#### Bank A: 16 Core Presets (`00–15`)

| # | Preset Name | Sonic Role & Era Target | Armed `M:GATE` Mask |
| --- | --- | --- | --- |
| `00` | `93 Euro Diva Lead` | Snap! / La Bouche forward lead: crisp Aphex air, firm slam, ±9¢ H3000 width, tight plate + 1/8D echo | `0` Offbeat 8th |
| `01` | `95 Anthem Chorus` | Bigger Corona / Culture Beat hook: wider detune, heavier slam, lush 3.2 s hall | `6` Euro Syncopated |
| `02` | `99 Trance Float` | ATB / Chicane / Lasgo signature float: high air + de-ess, 4.8 s pre-delayed hall, deep voice duck | `3` Classic Trance 1 |
| `03` | `01 Uplifting Diva` | Peak-time OceanLab / Dutch trance: 6.0 s hall, 1/8D ping-pong, full voice duck + 4/4 wet pump | `4` Classic Trance 2 |
| `04` | `Ibiza Sunset Vox` | Warm Balearic breakdown vocal: lower HPF, gentle slam, 1/4 ping-pong, soft hall bloom | `8` Breakdown Breath |
| `05` | `MC Euro Rap Lead` | Forward 90s Eurodance male MC verse: tight HPF, heavy slam, light radio focus, tight 1/16 slap | `10` 3-3-2 Club Chop |
| `06` | `MC Radio Megaphone` | Bandpassed breakdown / intro MC voice: heavy diode radio grit, subtle 12-bit bite, 1/8 echo | `1` 16th Machine |
| `07` | `Rave S1000 Hook` | Early-90s Akai S1000 sampled diva stab: 12-bit / ~28 kHz crunch, bright plate, 1/8 ping-pong | `6` Euro Syncopated |
| `08` | `Clean Pop Strip` | Mix-ready vocal channel strip: HPF, de-ess, glossy air, controlled VCA, minimal space (`M:SPACE` ready) | `0` Offbeat 8th |
| `09` | `Intimate Verse` | Close, dry-leaning pre-drop verse: soft compression, subtle width, short pre-delayed plate | `8` Breakdown Breath |
| `10` | `Wide Ad-Lib Throw` | High-passed stereo ad-lib vocal pushed wide into high-feedback 1/8D echoes and ducked hall | `4` Classic Trance 2 |
| `11` | `Club Backing Stack` | Thick SPX90/H3000 chorused backing doubles sitting outside the mono center lead | `7` Anthem Gallop |
| `12` | `Dutch Trance Air` | Hyper-bright 2000s trance shimmer: aggressive de-ess + high air, 6.5 s hall, 75 ms pre-delay, strong pump | `3` Classic Trance 1 |
| `13` | `Hard House MC` | High-slam UK/Euro club MC cut: heavy compression, mid-honk radio punch, crisp 1/16 slapback | `11` Rapid Phrase |
| `14` | `Euro Slapback Lead` | 1991–92 Hi-NRG / early Euro lead with prominent filtered 1/16 ping-pong slap and tight bright plate | `0` Offbeat 8th |
| `15` | `Ducked Delay Vox` | Dry-front diva with minimal reverb and loud 1/8D ping-pong echoes blooming strictly in phrase gaps | `5` Dotted 16th Roll |

#### Bank B: 16 Creative Presets (`16–31`)

| # | Preset Name | Sonic Role & Sound-Design Hook | Active Engine Feature |
| --- | --- | --- | --- |
| `16` | `Gated Trance Pad` | Classic 16-step trance vocal pad over wide detune, 4.5 s hall, and 4/4 wet pump | `Pat 3` Full (`95%`) |
| `17` | `Wet Tail Gate` | Dry lyrics stay untouched while the massive 5.5 s hall + 1/8D echoes chop on the grid | `Pat 4` **WetOnly** |
| `18` | `Euro Offbeat Pump` | Hard 8th-note offbeat Euro chop with snappy 4 ms slew and 1/8 ping-pong | `Pat 0` Full (`92%`) |
| `19` | `16th Machine Vox` | Relentless 16th-note trance machine-gun gate with ultra-tight 2.5 ms slew | `Pat 1` Full (`96%`) |
| `20` | `Dotted 16th Roll` | Polyrhythmic 3-step trance chop feeding a 6.0 s cavernous hall | `Pat 5` Full (`90%`) |
| `21` | `Anthem Gallop Chop` | Driving gallop rhythm with S1000 12-bit grit and 1/8D echo | `Pat 7` Full (`92%`) |
| `22` | `3-3-2 Club Chop` | Syncopated tresillo rave vocal chop with radio edge and tight 1/16 slap | `Pat 10` Full (`88%`) |
| `23` | `Half-Time Chop` | Wide half-time breakdown chop swimming in a 7.0 s pumped hall | `Pat 9` Full (`90%`) |
| `24` | `Pre-Drop 1/16 Roll` | Armed `1/16` stutter freeze + radio edge + rising high-feedback 1/8D throw | `Stutter = 1/16` |
| `25` | `Glitch 1/32 Freeze` | Armed `1/32` robotic rave buzz freeze with 12-bit crunch and wide pitch spread | `Stutter = 1/32` |
| `26` | `Triplet Build Roll` | Armed `1/16T` triplet stutter feeding a **WetOnly** gated reverb riser | `Stutter = 1/16T` + WetGate |
| `27` | `Lo-Fi Telephone` | Full megaphone saturation + heavy 12-bit aliasing + gritty 1/4 echo | `MCRadio 1.0` + `12Bit 0.85` |
| `28` | `Cathedral Freeze` | 8.0 s maximum hall, 95 ms pre-delay, ±18¢ spread—turns any phrase into an ambient pad | `HallDec 1.0` + `Width 0.72` |
| `29` | `Gated Shimmer Cloud` | **WetOnly** breath-gated 8.0 s hall + max ±20¢ detune + 1/4 ping-pong cloud | `Pat 8` **WetOnly** + Max Hall |
| `30` | `Supersaw Euro Stack` | Repurposed for 90s supersaw leads/stabs: Aphex bite, wide detune, syncopated Euro gate | `Pat 6` Full (`85%`) |
| `31` | `Hoover Rave Gate` | Repurposed for Hoover pads/chants: 12-bit edge, off-grid 16th gate, aggressive 4/4 pump | `Pat 2` Full (`94%`) |

#### Drop-In C++17 Header (`src/presets/FactoryPresets.h`)

```cpp
#pragma once

namespace eurovox {

static constexpr int kNumFactoryPresets = 32;

struct FactoryPreset {
    const char* name;
    // Normalized baseline values for Params 4..23 (Bank 0 Macros 0..3 always load at 0.50f)
    // B1 (4..7):   HPF,    AirExc, DeEss,  Slam
    // B2 (8..11):  MPitch, Width,  MCRad,  12Bit
    // B3 (12..15): GPat,   GDpt,   GSlw,   Stut
    // B4 (16..19): DlyMix, HDec,   HMix,   DckPmp
    // B5 (20..23): DlyDiv, DlyFb,  PreDly, GRte
    float base[20];
};

static constexpr FactoryPreset kFactoryPresets[kNumFactoryPresets] = {
    // ======================== CORE PRESETS (00..15) ========================
    { "93 Euro Diva Lead", {
        0.42f, 0.45f, 0.40f, 0.65f,   // B1: HPF, Air, DeEss, Slam
        0.45f, 0.32f, 0.00f, 0.00f,   // B2: MPitch, Width, MCRadio, 12Bit
        0.04f, 0.00f, 0.42f, 0.00f,   // B3: Pat 0 (Offbeat 8th), Off, Slew, Stut Off
        0.24f, 0.45f, 0.28f, 0.36f,   // B4: DlyMix, HallDec, HallMix, Voice Duck
        0.38f, 0.42f, 0.40f, 0.00f    // B5: 1/8D, Fdbk, 40ms Pre, Full
    }},
    { "95 Anthem Chorus", {
        0.46f, 0.52f, 0.45f, 0.72f,
        0.58f, 0.42f, 0.00f, 0.00f,
        0.54f, 0.00f, 0.35f, 0.00f,   // Armed: Pat 6 (Euro Syncopated)
        0.30f, 0.60f, 0.38f, 0.44f,
        0.38f, 0.48f, 0.50f, 0.00f
    }},
    { "99 Trance Float", {
        0.48f, 0.60f, 0.55f, 0.60f,
        0.55f, 0.40f, 0.00f, 0.00f,
        0.29f, 0.00f, 0.48f, 0.00f,   // Armed: Pat 3 (Classic Trance 1)
        0.38f, 0.78f, 0.52f, 0.48f,
        0.38f, 0.55f, 0.65f, 0.00f
    }},
    { "01 Uplifting Diva", {
        0.50f, 0.58f, 0.52f, 0.66f,
        0.52f, 0.38f, 0.00f, 0.00f,
        0.38f, 0.00f, 0.45f, 0.00f,   // Armed: Pat 4 (Classic Trance 2)
        0.42f, 0.86f, 0.58f, 0.82f,   // Full Voice Duck + 4/4 Wet Pump
        0.38f, 0.58f, 0.70f, 0.00f
    }},
    { "Ibiza Sunset Vox", {
        0.32f, 0.38f, 0.35f, 0.42f,
        0.40f, 0.30f, 0.00f, 0.00f,
        0.71f, 0.00f, 0.62f, 0.00f,   // Armed: Pat 8 (Breakdown Breath)
        0.32f, 0.72f, 0.46f, 0.30f,
        0.62f, 0.50f, 0.60f, 0.00f    // 1/4 Ping-Pong
    }},
    { "MC Euro Rap Lead", {
        0.52f, 0.30f, 0.32f, 0.80f,
        0.20f, 0.14f, 0.25f, 0.00f,   // Subtle radio focus (ActiveProp live)
        0.88f, 0.00f, 0.25f, 0.00f,   // Armed: Pat 10 (3-3-2 Club Chop)
        0.18f, 0.14f, 0.12f, 0.22f,
        0.88f, 0.28f, 0.12f, 0.00f    // 1/16 Slap
    }},
    { "MC Radio Megaphone", {
        0.62f, 0.15f, 0.30f, 0.78f,
        0.15f, 0.10f, 0.85f, 0.15f,   // Radio + light 12-bit (both ActiveProp live)
        0.12f, 0.00f, 0.22f, 0.00f,   // Armed: Pat 1 (16th Machine)
        0.24f, 0.18f, 0.10f, 0.25f,
        0.12f, 0.35f, 0.15f, 0.00f    // 1/8 Echo
    }},
    { "Rave S1000 Hook", {
        0.45f, 0.34f, 0.28f, 0.72f,
        0.35f, 0.26f, 0.12f, 0.72f,   // S1000 12-bit crunch
        0.54f, 0.00f, 0.30f, 0.00f,   // Armed: Pat 6 (Euro Syncopated)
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
        0.62f, 0.00f, 0.38f, 0.00f,   // Armed: Pat 7 (Anthem Gallop)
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
        0.96f, 0.00f, 0.18f, 0.00f,   // Armed: Pat 11 (Rapid Phrase)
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
        0.46f, 0.00f, 0.40f, 0.00f,   // Armed: Pat 5 (Dotted 16th Roll)
        0.56f, 0.30f, 0.16f, 0.50f,   // Max Pure Voice Duck (no 4/4 pump)
        0.38f, 0.66f, 0.35f, 0.00f    // 1/8D Ping-Pong Bloom
    }},

    // ====================== CREATIVE PRESETS (16..31) ======================
    { "Gated Trance Pad", {
        0.45f, 0.52f, 0.45f, 0.56f,
        0.65f, 0.52f, 0.00f, 0.00f,
        0.29f, 0.95f, 0.42f, 0.00f,   // Pat 3 (Classic Trance 1), Full Gate
        0.36f, 0.76f, 0.50f, 0.72f,
        0.38f, 0.54f, 0.55f, 0.00f
    }},
    { "Wet Tail Gate", {
        0.45f, 0.56f, 0.50f, 0.60f,
        0.50f, 0.36f, 0.00f, 0.00f,
        0.38f, 0.94f, 0.40f, 0.00f,   // Pat 4 (Classic Trance 2)
        0.48f, 0.84f, 0.66f, 0.40f,
        0.38f, 0.62f, 0.60f, 1.00f    // WetOnly Gate
    }},
    { "Euro Offbeat Pump", {
        0.44f, 0.48f, 0.38f, 0.68f,
        0.45f, 0.34f, 0.00f, 0.00f,
        0.04f, 0.92f, 0.24f, 0.00f,   // Pat 0 (Offbeat 8th), snappy ~4ms slew
        0.34f, 0.52f, 0.34f, 0.55f,
        0.12f, 0.46f, 0.35f, 0.00f
    }},
    { "16th Machine Vox", {
        0.50f, 0.54f, 0.44f, 0.66f,
        0.60f, 0.46f, 0.00f, 0.00f,
        0.12f, 0.96f, 0.08f, 0.00f,   // Pat 1 (16th Machine), tight ~2.5ms slew
        0.38f, 0.70f, 0.48f, 0.76f,
        0.38f, 0.52f, 0.50f, 0.00f
    }},
    { "Dotted 16th Roll", {
        0.46f, 0.56f, 0.46f, 0.58f,
        0.56f, 0.44f, 0.00f, 0.00f,
        0.46f, 0.90f, 0.32f, 0.00f,   // Pat 5 (Dotted 16th Roll)
        0.44f, 0.86f, 0.56f, 0.68f,
        0.38f, 0.60f, 0.62f, 0.00f
    }},
    { "Anthem Gallop Chop", {
        0.48f, 0.46f, 0.38f, 0.70f,
        0.48f, 0.36f, 0.00f, 0.35f,   // Light 12-bit grit
        0.62f, 0.92f, 0.26f, 0.00f,   // Pat 7 (Anthem Gallop)
        0.36f, 0.62f, 0.40f, 0.64f,
        0.38f, 0.50f, 0.45f, 0.00f
    }},
    { "3-3-2 Club Chop", {
        0.50f, 0.38f, 0.36f, 0.76f,
        0.38f, 0.28f, 0.30f, 0.25f,
        0.88f, 0.88f, 0.20f, 0.00f,   // Pat 10 (3-3-2 Club Chop)
        0.32f, 0.44f, 0.28f, 0.42f,
        0.88f, 0.46f, 0.25f, 0.00f    // 1/16 Slap
    }},
    { "Half-Time Chop", {
        0.42f, 0.54f, 0.48f, 0.56f,
        0.64f, 0.50f, 0.00f, 0.00f,
        0.79f, 0.90f, 0.44f, 0.00f,   // Pat 9 (Half-Time Chop)
        0.42f, 0.94f, 0.62f, 0.84f,   // Heavy 4/4 Wet Pump
        0.62f, 0.58f, 0.72f, 0.00f    // 1/4 Ping-Pong
    }},
    { "Pre-Drop 1/16 Roll", {
        0.56f, 0.50f, 0.40f, 0.72f,
        0.46f, 0.32f, 0.28f, 0.00f,
        0.04f, 0.00f, 0.30f, 0.50f,   // Stutter ARMED: 1/16
        0.44f, 0.74f, 0.50f, 0.46f,
        0.38f, 0.66f, 0.45f, 0.00f
    }},
    { "Glitch 1/32 Freeze", {
        0.58f, 0.42f, 0.35f, 0.76f,
        0.68f, 0.52f, 0.20f, 0.60f,   // Crunchy 12-bit + wide detune
        0.12f, 0.00f, 0.16f, 0.70f,   // Stutter ARMED: 1/32
        0.40f, 0.64f, 0.44f, 0.52f,
        0.12f, 0.60f, 0.30f, 0.00f
    }},
    { "Triplet Build Roll", {
        0.54f, 0.58f, 0.46f, 0.68f,
        0.54f, 0.40f, 0.00f, 0.00f,
        0.96f, 0.86f, 0.32f, 0.90f,   // Pat 11 + Stutter ARMED: 1/16T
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
        0.90f, 0.72f, 0.00f, 0.00f,   // ±18c Ultra-Wide Detune
        0.71f, 0.00f, 0.68f, 0.00f,
        0.36f, 1.00f, 0.84f, 0.38f,   // Max 8.0s Dattorro Hall
        0.62f, 0.64f, 0.95f, 0.00f    // 95ms Pre-Delay
    }},
    { "Gated Shimmer Cloud", {
        0.46f, 0.72f, 0.56f, 0.52f,
        1.00f, 0.78f, 0.00f, 0.00f,   // Max ±20c Shimmer Spread
        0.71f, 0.95f, 0.52f, 0.00f,   // Pat 8 (Breakdown Breath)
        0.50f, 1.00f, 0.82f, 0.58f,   // Max 8.0s Hall + Light 4/4 Pump
        0.62f, 0.68f, 0.80f, 1.00f    // WetOnly Gate
    }},
    { "Supersaw Euro Stack", {
        0.52f, 0.62f, 0.25f, 0.66f,   // Synth-tuned: light DeEss, high Aphex bite
        0.76f, 0.60f, 0.00f, 0.00f,
        0.54f, 0.85f, 0.24f, 0.00f,   // Pat 6 (Euro Syncopated Stab)
        0.40f, 0.68f, 0.48f, 0.80f,   // Strong 4/4 Wet Pump
        0.38f, 0.52f, 0.45f, 0.00f
    }},
    { "Hoover Rave Gate", {
        0.42f, 0.44f, 0.20f, 0.78f,
        0.52f, 0.42f, 0.18f, 0.45f,   // Rave grit + heavy slam
        0.21f, 0.94f, 0.14f, 0.00f,   // Pat 2 (16th Off-Grid), snappy ~3ms slew
        0.36f, 0.62f, 0.42f, 0.88f,   // Aggressive 4/4 Wet Pump
        0.12f, 0.54f, 0.30f, 0.00f
    }},
};

} // namespace eurovox
```

#### Test Suite Delta (`tests/test_eurovox_dsp.cpp`)

- Iterate **Test 1 (NaN / Inf / Denormal Fuzz)** and **Test 9 (Macro Neutral Invariance)** across all `0..kNumFactoryPresets - 1` (`32` presets).
- Update **Test 10 (`ActiveProp` check)** to verify `M:WIDE = 1.0f` leaves `MCRadio == 0` and `12Bit == 0` on Preset `2` (`99 Trance Float`) and scales `12Bit` (`0.72 -> 1.0 -> 0.72`) on Preset `7` (`Rave S1000 Hook`).
- Verify Presets `24`, `25`, and `26` properly arm `Stutter` (`1/16`, `1/32`, `1/16T`) with zero seam discontinuities under Test 6.

---

## Prompt 6

Review all of the spec.

## Response 6

Across v1.0, v1.1, and v1.2, the architecture is sound, but there are **5 real DSP/logic bugs**, **5 subtle engineering flaws**, and **4 spec/test inconsistencies** that will break audio behavior or fail automated tests if handed to a coding agent as-is.

### 1. Critical Bugs (Must Fix Before Implementation)

#### 1.1 Dattorro Reverb $T_{60}$ Is Off by a Factor of 2

In Section 4 (Stage 4), `decay` is applied **twice** per tank half-loop (once after the damping LPF and once feeding into the opposite tank), matching Dattorro's Figure 1. That means per half-loop ($L_{\text{half}} \approx 0.3627\text{ s}$, averaging Tank A's `0.3577 s` and Tank B's `0.3677 s`), the signal attenuates by $\text{decay}^2$, not $\text{decay}$.

The v1.0 formula $\text{decay} = 10^{-3.0 \cdot (0.3577 / T_{60})}$ yields half the requested $T_{60}$ (an 8.0 s hall decays in ~4.0 s).

- **Fix:**

  $$
  \text{decay} = \text{clamp}\!\left(10^{-1.5 \cdot (0.3627 / T_{60})}, \, 0.20, \, 0.945\right)
  $$

  At $T_{60} = 0.8\text{ s}$, $\text{decay} = 0.209$; at $T_{60} = 8.0\text{ s}$, $\text{decay} = 0.855$.

#### 1.2 Presets `24`, `25`, and `26` Freeze Dead Silence on Load

In v1.2, `Pre-Drop 1/16 Roll`, `Glitch 1/32 Freeze`, and `Triplet Build Roll` initialize `Stutter` (`Param 15`) to `0.50`, `0.70`, and `0.90` (`1/16`, `1/32`, `1/16T`). Under the Stage 3 latch rule (`Off -> Active` freezes the ring buffer permanently), loading any of these presets during silence freezes an empty buffer and **mutes the track permanently**; scrolling past them on the MPC touchscreen locks random stale audio forever. It also corrupts Test 1 (Fuzz) across those presets.

- **Fix (pick one cleanly):**
  - **Option A (Recommended — Beat-Repeat Auto-Recapture):** Whenever `Stutter != Off`, re-capture a fresh slice at the start of every 1-bar boundary (`floor(ppq / 4.0)` changes) *and* defer initial capture on preset load until input exceeds `-48 dBFS` (passing dry audio through until armed). Presets 24–26 become playable beat-repeat effects while Q-Link tweaks mid-bar still catch instant pre-drop rolls.
  - **Option B (Strict Manual Latch):** Set `Stutter = 0.00f` (`Off`) in all 32 presets and make `Stutter` strictly a real-time Q-Link/automation performance latch.

#### 1.3 MC Radio Asymmetric Waveshaper Leaks DC into the Compressor

In Stage 1, the MC Radio branch applies:

$$
r[n] = \tanh(3.2 \cdot b[n] + 0.18) - \tanh(0.18)
$$

followed directly by wet/dry summing into the De-Esser and VCA compressor. On sustained vocal energy, the asymmetry rectifies a large negative DC bias (up to `-0.18`), skewing the VCA peak detector and eating headroom.

- **Fix:** Add a 1-pole DC blocker ($\approx 30\text{ Hz}$) or move the `500 Hz` HPF *after* the diode shaper (`HPF 500 -> LPF 3200 -> diode tanh -> 1-pole HPF 250 Hz`).

#### 1.4 De-Esser Sidechain False-Triggers on Loud Vowels at High `DeEss`

At `DeEss = 1.0`, the threshold drops to `-36 dBFS`. A single 2nd-order RBJ bandpass ($f_0 = 7500\text{ Hz}, Q = 1.4$) only attenuates a `400 Hz` vocal fundamental by `-28.36 dB`. A hot `-3 dBFS` vowel leaks through the sidechain at `-31.4 dBFS`, falsely triggering `3.5 dB` of high-band gain reduction on non-sibilant notes.

- **Fix:** Put a 2nd-order Butterworth HPF at `5500 Hz` in series before the `7500 Hz` sidechain BPF (raises `400 Hz` rejection from `-28 dB` to `-74 dB`).

#### 1.5 Buffer Size Under-Allocation at `96 kHz` + `40 BPM`

The spec promises `96 kHz` support and host tempo sync down to `40 BPM`:

- **Stutter (`1/8` = 0.5 beats):** `0.5 * (60 / 40) * 96000 = 72,000` samples, overflowing `stutL/R[65536]` and clamping off-grid.
- **Ping-Pong (`1/4` = 1.0 beat):** `1.0 * (60 / 40) * 96000 = 144,000` samples, overflowing `dlyL/R[131072]`.
- **Fix:** Bump `stutL/R` to `131072` (`1 MB` total stereo) and `dlyL/R` to `262144` (`2 MB` total stereo). Both remain trivial on MPC RAM and eliminate clamping across the full `40–300 BPM` / `44.1–96 kHz` matrix.

### 2. Subtle DSP & Macro Architecture Flaws

#### 2.1 `ActiveProp` `0.005f` Deadzone Creates a Reflection Discontinuity

In `MacroRouter.h` (v1.1):

```cpp
if (base <= 0.005f) return base;
return clamp01(base * (1.0f + b.weight * m));
```

If `M:WIDE = 1.0` (`scale = 1.5`) and the user sets `MCRadio` to `0.006`, `inverseBaseParam()` stores `base = 0.004 <= 0.005`. On the next macro nudge, `projectParam()` hits the `<= 0.005` guard and snaps `MCRadio` down to `0.004`.

- **Fix:** Delete `if (base <= 0.005f) return base;`. When `base == 0.0f`, `0.0f * scale` is already identically `0.0f` for all `m`, and the forward/inverse functions become exact continuous inverses across the entire `[0, 1]` domain.

#### 2.2 Ping-Pong Mono Sum Comb-Filters the MicroPitch Output

Stage 2 applies an `8 ms` Haas offset on L and `18 ms` on R (`10 ms` differential). Stage 4 then computes `m = 0.5 * (x_L + x_R)` to feed the ping-pong delay, injecting `100 Hz` comb-filter notches into every echo whenever `Width > 0`.

- **Fix:** Feed `x_L` (the shorter `8 ms` tap) alone into `dlyL[w] = x_L + fdbk * f_R` (with `dlyR[w] = fdbk * f_L`). Zero comb filtering, full Stutter/Gate capture, clean left-right bounce.

#### 2.3 VCA `Slam` Auto-Makeup Under-Compensates (Vocal Gets Quieter When Slammed)

With $T = -4 - 24s$, $R = 1.5 + 8.5s$, and $M = 7.5s$: at `Slam = 1.0`, a `-12 dBFS` vocal gets `14.4 dB` of gain reduction against `+7.5 dB` makeup, dropping to `-18.9 dBFS` (`-6.9 dB` quieter). Turning `M:PRES` or `Slam` clockwise should push a Eurodance vocal *forward*, not bury it.

- **Fix:** Use $T_{\text{dB}} = -6.0 - 18.0 \cdot \text{slam}$ (`-6` to `-24 dB`), $R = 1.5 + 8.5 \cdot \text{slam}$, and $M_{\text{dB}} = 11.5 \cdot \text{slam}$. At `Slam = 1.0`, a `-18 dBFS` quiet phrase lifts to `-11.9 dBFS`, a `-12 dBFS` phrase sits at `-11.3 dBFS`, and a `-6 dBFS` peak pins at `-10.7 dBFS`.

#### 2.4 Underspecified Dattorro Modulated AP Interpolation & Tank DC Blocker

- The two modulated tank allpasses (`±8 * sr/29761` LFO excursion) do not specify interpolation. Integer truncation will produce audible zipper clicks on sustained vocals; specify **linear interpolation** on the read tap.
- The 350 Hz wet HPF sits *outside* the tank, leaving the internal figure-8 feedback loop vulnerable to sub-sonic / DC accumulation at `HallDec = 8.0 s`. Add a 1-pole `20 Hz` DC blocker in each tank half (right after the damping LPF).

#### 2.5 Unspecified Lock-Free Snapshot & Re-Entrancy Details

- `pushControlSnapshotToEngine()` says "atomic/lock-free copy" without naming the primitive. Specify `std::atomic<float> engineTargets_[24]` (`memory_order_relaxed` stores on control thread, single block-start load loop on audio thread) so the agent cannot sneak in a `std::mutex` or a non-atomic struct copy.
- Add explicit note in `PitchGritStage` to use `phi - floorf(phi)` (never `fmodf`, which breaks negative phase wrap when $r_L > 1.0$).

### 3. Spec Fragmentation, Test Bugs & VST2/MPC Hygiene

#### 3.1 Broken Test 5 Assertion (`Wet Ducking Verification`)

Test 5 (v1.0) feeds a `1.0 s` burst + `1.5 s` silence into `99 Trance Float` and compares output RMS during `[0.3 s, 0.8 s]` vs. `[1.1 s, 1.5 s]`. Because `EuroVoxEngine` outputs `dry + wet` summed, `[0.3 s, 0.8 s]` contains the loud dry `1 kHz` burst and will always measure **louder** than the reverb tail, causing a guaranteed false failure.

- **Fix:** Test wet ducking via two deterministic checks:
  1. Unit-test `DuckedSpaceStage` directly (where wet output is isolated) and assert wet RMS rises $\ge 6\text{ dB}$ in the gap.
  2. On full `EuroVoxEngine`, assert `telemetry.wetDuckGrDb >= 10.0f` during `[0.3 s, 0.8 s]`, drops to `<= 2.0f` by `1.45 s`, and output RMS at `t = 1.25 s` is higher than at `t = 1.02 s` on an `8.0 s` hall (`HallDec = 1.0`, `HallMix = 0.8`, `DuckPmp = 0.5`).

#### 3.2 Fragmented Indices & Stale Preset IDs Across v1.0 / v1.1 / v1.2

Feeding three delta amendments to a coding agent risks cross-wired indices:

- v1.0 still contains `0..19` parameter IDs, the inline `/* wait: 3/16 = 0.75 beats! */` comment, and `12` presets.
- Test 5 references Preset `1` for `99 Trance Float` (moved to Preset `2` in v1.2).
- Test 8 references Preset `2` for `Uplifting Pump` (renamed `01 Uplifting Diva`, moved to Preset `3` in v1.2).
- **Fix:** Collapse v1.0 + v1.1 + v1.2 + this audit into one single canonical **v1.3 Master Spec** before feeding the agent.

#### 3.3 Missing VST2 `effGetParamDisplay` / `effGetParamLabel` Contract

MPC Q-Link OLEDs and touchscreen readouts rely on VST2's 8-character `effGetParamDisplay` and `effGetParamLabel` buffers. Without an explicit table, agents emit raw `0.370000` floats or overflow 8-byte host buffers.

- Specify `snprintf(text, 9, ...)` formatting for all 24 parameters (especially bipolar signed `"+45"` / `"-100"` for Bank 0, `"D:70%"` vs `"P:64%"` for `DuckPmp`, `"P01"`..`"P12"` for `GatePat`, and `"Off"`/`"1/8"`/`"1/16"`/`"1/32"`/`"1/16T"` for `Stutter`).

#### 3.4 Missing VST2 Host / ARM Build Guardrails

- **In-place & mono-aliased buffers:** Require copying `inL = inputs[0][i]; inR = inputs[1][i];` into locals before writing `outputs[0][i]`, `outputs[1][i]` so in-place processing (`inputs == outputs`) and aliased mono inputs (`inputs[0] == inputs[1]`) never corrupt audio.
- **Host display refresh:** Call `audioMasterUpdateDisplay` at the end of `setProgram()` and `effSetChunk()` so MPC refreshes Q-Link readouts immediately on preset load.
- **Cross-compilation safety:** Explicitly forbid x86-only compiler flags (`-march=native`, `-msse2`, `-mavx`) in `CMakeLists.txt` so the same CMake file builds cleanly for native x86 testing and ARMv7-A (`arm-linux-gnueabihf` + NEON) / AArch64 MPC targets, with `-DEUROVOX_BUILD_UI=ON/OFF` gating the editor cleanly from the headless test binary.

---

## Prompt 7

Will it be fine now with those items?

## Response 7

Almost. Folding those 14 audit items into a single canonical **v1.3** document makes the DSP design mathematically clean, but **three hardware/agent traps** remain before you hand it to a coding agent.

### 1. Per-Sample Transcendentals Will Blow the `< 4%` ARM CPU Budget

Written literally from the current equations, a single stereo sample executes **12–16 glibc transcendental calls** (`log10f` + `powf` in De-Esser, VCA Comp, and Dual Ducker; `tanhf` in MC Radio, Aphex Exciter, and Safety Ceiling; `sinf`/`cosf` in MicroPitch and Dattorro LFOs). On MPC Cortex-A17/A53 at 48 kHz, that is ~600k+ expensive libm calls/second and will push CPU into the 10–15% range.

Add a mandatory **Fast Math & Sub-Block Rule** to `DspUtils.h`:

- **`fastTanh(x)`:** Clamp $x \in [-3, 3]$, compute $x(27 + x^2) / (27 + 9x^2)$ (exact unity saturation and zero slope at $\pm 3$, 0 `expf` calls).
- **MicroPitch Window:** Replace `sinf(pi * phi)^2` with smoothstep on a triangle phase $t = 1 - \vert{}2\phi - 1\vert{}$: $w_1 = t^2(3 - 2t)$, $w_2 = 1 - w_1$. Identically sums to `1.0`, zero derivative at wrap boundaries, 4 flops, zero trig.
- **Dattorro LFOs:** Use a symplectic ("magic circle") quadrature oscillator (`s += w * c; c -= w * s;`, $\omega = 2\sin(\pi f_{\text{lfo}} / f_s)$) instead of `sinf`/`cosf`.
- **Gain Computers (De-Esser, VCA Comp, Dual Ducker):** Evaluate `log10f` / `powf` (or IEEE-754 `fastLog2` / `fastExp2`) once every **8 samples** (`0.167 ms` at 48 kHz) and linearly ramp the scalar gain across the 8-sample sub-block. Cuts dynamics/ducker CPU by ~8x with zero audible difference.

### 2. Anchor the VST2 & Filmstrip UI Glue to an Existing Working Plugin

The current spec describes `src/vst2/` and `src/ui/` generically ("minimal X11/framebuffer or host-provided bitmap blit layer"). If an agent implements that from scratch, it will guess wrong on MPC OS 3.x windowing, symbol visibility, or `effEditOpen` parent handles.

- Instruct the agent explicitly to **clone the proven `vst2/` boilerplate, `CMakeLists.txt` ARM toolchain setup, and filmstrip blit layer from `Azathoth` (or `Didje`)** verbatim, and only author `src/dsp/*`, `src/presets/FactoryPresets.h`, `tools/generate_filmstrips.py`, `tests/test_eurovox_dsp.cpp`, and the coordinate table in `EuroVoxEditor`.

### 3. Commit to One `Stutter` Rule (Remove "Pick One")

Never leave an unresolved design fork in an agent spec:

- **Recommended lock-in (Option A — Beat-Repeat Auto-Recapture):** Presets `24–26` stay armed out of the box; whenever `Stutter != Off`, recapture a fresh slice at each 1-bar boundary (`floor(ppq / 4.0)` change) and pass dry audio through until input exceeds `-48 dBFS` on initial arm/load.
- **Alternative lock-in (Option B — Strict Manual Q-Link Latch):** Set `Stutter = 0.00f` (`Off`) across all 32 presets and rename `24–26` to reflect their non-stuttered base voicing.

### Final Dispatch Checklist

1. Merge v1.0 + v1.1 + v1.2 + the 14 audit fixes + the 3 items above into **one standalone `SPEC_v1.3.md`** (never feed incremental delta patches to a coding agent—it will cross-wire the `0..19` and `0..23` parameter indices).
2. Include the explicit `snprintf(text, 9, ...)` formatting table for `effGetParamDisplay` / `effGetParamLabel` so MPC Q-Link OLEDs show clean units (`+45%`, `130Hz`, `P04`, `1/8D`, `D:70%`, `P:64%`).
3. Gate the agent's completion on compiling and passing all **11 headless tests** (including the ARM-safe fast-math benchmark) before cross-compiling `EuroVox.so` for the MPC.
