---
marp: true
theme: default
paginate: true
size: 16:9
backgroundColor: "#0a0f1d"
color: "#f2f6ff"
footer: "PhilippeBack — EuroVox v1.0.0 Masterclass · Armada-Era 90s Eurodance & Vocal Trance Engine for Akai MPC"
style: |
  section {
    font-family: 'Segoe UI', 'Titillium Web', 'Roboto', system-ui, sans-serif;
    background-color: #0a0f1d;
    color: #f2f6ff;
    padding: 42px 54px;
    font-size: 22px;
    line-height: 1.38;
  }
  h1 {
    color: #ffffff;
    font-size: 42px;
    letter-spacing: 0.03em;
    border-bottom: 3px solid #00c8ff;
    padding-bottom: 10px;
    margin-top: 0;
    margin-bottom: 16px;
  }
  h2 {
    color: #ffa620;
    font-size: 28px;
    letter-spacing: 0.02em;
    margin-top: 0;
    margin-bottom: 14px;
  }
  h3 {
    color: #00c8ff;
    font-size: 22px;
    margin: 8px 0 6px 0;
  }
  strong {
    color: #ffffff;
  }
  em {
    color: #ffa620;
    font-style: normal;
  }
  code {
    background: #121c33 !important;
    color: #60e8ff !important;
    padding: 2px 7px;
    border-radius: 4px;
    font-size: 0.87em;
    border: 1px solid #243a60 !important;
  }
  pre {
    background: #070b16 !important;
    border: 1px solid #243a60 !important;
    border-left: 4px solid #00c8ff !important;
    border-radius: 6px;
    padding: 14px 18px;
    font-size: 15.5px;
    line-height: 1.32;
    color: #e4ecff !important;
  }
  pre code {
    background: transparent !important;
    border: none !important;
    color: #e4ecff !important;
    padding: 0;
  }
  /* Bulletproof Armada Sapphire dark tables — overrides Marp default GitHub white rows */
  table {
    display: table !important;
    width: 100% !important;
    border-collapse: collapse;
    font-size: 17.5px;
    margin-top: 8px;
    background-color: #0e162a !important;
    border: 1px solid #243a60 !important;
  }
  table thead,
  table tbody {
    background-color: #0e162a !important;
  }
  table tr {
    background-color: #0e162a !important;
    border-top: 1px solid #1e3052 !important;
  }
  table tr:nth-child(2n) {
    background-color: #131e38 !important;
  }
  table th {
    background-color: #182646 !important;
    color: #ffa620 !important;
    text-align: left;
    padding: 8px 10px;
    border: 1px solid #28406b !important;
    border-bottom: 2px solid #00c8ff !important;
  }
  table td {
    background-color: #0e162a !important;
    padding: 7px 10px;
    border: 1px solid #1e3052 !important;
    color: #f2f6ff !important;
  }
  table tbody tr:nth-child(even) td {
    background-color: #131e38 !important;
  }
  table td strong {
    color: #ffffff !important;
  }
  table td code {
    background: #070b16 !important;
    color: #60e8ff !important;
    border: 1px solid #28406b !important;
  }
  blockquote {
    background: rgba(0, 200, 255, 0.10);
    border-left: 4px solid #00c8ff;
    border-radius: 4px;
    padding: 12px 18px;
    margin: 12px 0;
    color: #f2f6ff;
  }
  .warn-box {
    background: rgba(255, 46, 122, 0.13);
    border-left: 4px solid #ff2e7a;
    border-radius: 4px;
    padding: 12px 18px;
    margin: 12px 0;
    color: #ffeaf2;
  }
  .cols {
    display: grid;
    grid-template-columns: 1fr 1fr;
    gap: 26px;
    align-items: start;
  }
  .cols-3 {
    display: grid;
    grid-template-columns: 1fr 1fr 1fr;
    gap: 20px;
    align-items: start;
  }
  .card {
    background: #0e162a;
    border: 1px solid #243a60;
    border-top: 3px solid #ffa620;
    border-radius: 8px;
    padding: 15px 19px;
  }
  .card-cyan {
    background: #0e162a;
    border: 1px solid #243a60;
    border-top: 3px solid #00c8ff;
    border-radius: 8px;
    padding: 15px 19px;
  }
  .card-rose {
    background: #0e162a;
    border: 1px solid #243a60;
    border-top: 3px solid #ff2e7a;
    border-radius: 8px;
    padding: 15px 19px;
  }
  .tag {
    display: inline-block;
    align-self: flex-start;
    background: #ffa620;
    color: #0a0f1d;
    font-weight: 800;
    font-size: 14px;
    letter-spacing: 0.12em;
    padding: 4px 12px;
    border-radius: 4px;
    margin-bottom: 10px;
  }
  .tag-cyan {
    display: inline-block;
    align-self: flex-start;
    background: #00c8ff;
    color: #0a0f1d;
    font-weight: 800;
    font-size: 14px;
    letter-spacing: 0.12em;
    padding: 4px 12px;
    border-radius: 4px;
    margin-bottom: 10px;
  }
  .tag-rose {
    display: inline-block;
    align-self: flex-start;
    background: #ff2e7a;
    color: #ffffff;
    font-weight: 800;
    font-size: 14px;
    letter-spacing: 0.12em;
    padding: 4px 12px;
    border-radius: 4px;
    margin-bottom: 10px;
  }
  section.lead {
    display: flex;
    flex-direction: column;
    justify-content: center;
    text-align: left;
  }
  section.lead h1 {
    font-size: 58px;
    border-bottom: 4px solid #00c8ff;
    padding-bottom: 14px;
  }
  section.section-title {
    display: flex;
    flex-direction: column;
    justify-content: center;
  }
  section.section-title h1 {
    font-size: 50px;
    border-bottom: none;
  }
  img {
    border-radius: 8px;
    border: 2px solid #243a60;
  }
  section.compact table {
    font-size: 15.5px;
    margin-top: 6px;
  }
  section.compact table th,
  section.compact table td {
    padding: 5px 8px;
    line-height: 1.26;
  }
  section.compact p {
    margin: 4px 0 8px 0;
    font-size: 18.5px;
  }
  section.img-slide {
    font-size: 19px;
    line-height: 1.32;
  }
  section.img-slide p {
    margin: 2px 0 8px 0;
  }
  section.img-slide ul {
    margin: 6px 0 0 0;
  }
  section.img-slide li {
    margin-bottom: 4px;
  }
  section.tight {
    font-size: 19.5px;
    line-height: 1.30;
  }
  section.tight .card,
  section.tight .card-cyan,
  section.tight .card-rose {
    padding: 12px 16px;
  }
  section.tight ol,
  section.tight ul {
    margin: 4px 0;
    padding-left: 22px;
  }
  section.tight li {
    margin-bottom: 4px;
  }
  section.tight blockquote {
    padding: 8px 14px;
    margin: 10px 0 0 0;
    font-size: 17.5px;
  }
  footer {
    color: #a8bcd8;
    font-size: 13px;
  }
  section::after {
    color: #00c8ff;
    font-weight: 700;
  }
---

<!-- _class: lead -->
![bg opacity:0.30](../skins/bg_main.png)

<div class="tag-cyan">ARMADA VOCAL TRANCE ACADEMY · v1.0.0</div>

# EUROVOX MASTERCLASS
## 1990s Eurodance & Vocal Trance Processor for Akai MPC & MPC Sample

**MC Radio · Vowel-Immune De-Esser · Aphex Air · Euro Slam · H3000 MicroPitch · S1000 12-Bit · Option A Stutter · 16-Step Trance Gate · Zero-Comb Ping-Pong · Dattorro Hall · Dual Wet Ducker**

*By PhilippeBack · UID `PAq0` · 32 Curated Presets · 29 Parameters · 0-Sample Latency · 0.56% Desktop CPU (`148×` Realtime)*

---

# Course Roadmap — 7 Hands-On Modules

1. **Mission Briefing & Installation** — Collapsing a 6-unit 1992–2002 vocal rack into **1 MPC insert slot**
2. **Signal Flow & Stage 1 (`PRE`)** — `HPF`, DC-blocked `MCRadio`, vowel-immune `DeEss`, Aphex `AirExc`, and `Euro Slam` VCA
3. **Stage 2 (`CHAR`)** — Eventide H3000/SPX90 `MicroPitch` Haas doubling & Akai `S1000` 12-bit sampler grit
4. **Stage 3 (`GATE & STUTTER`)** — Option A silence-arm `Stutter`, 12 PPQ Trance Gate masks (`P01–P12`), and `WetOnly` routing
5. **Stage 4 (`DUCKED SPACE`)** — Zero-comb `x_L` Ping-Pong Delay, Dattorro (1997) Hall & dual-zone `DuckPmp`
6. **The Armada `MAIN` Console & Bidirectional Macros** — 16-LED chaser, `COMP/DUCK GR` meters, and `"EVXB"` shadow state
7. **The 32-Preset Bank, Era Recipes, MPC Sample Knob FX & Troubleshooting**

> **Goal:** Turn any dry vocal, rap verse, ad-lib, or supersaw lead on your MPC into an authentic 1993 Snap!/La Bouche hook or 2001 Armada/OceanLab vocal trance anthem—live on Q-Links with **zero latency**.

---

<!-- _class: section-title -->
![bg opacity:0.28](../skins/bg_main.png)

<div class="tag">MODULE 1</div>

# Mission Briefing & Setup

---

# Why EuroVox? 6 Studio Units in 1 MPC Insert Slot

Standalone MPC tracks give you only **4 insert slots**. Building a real 1992–2002 Eurodance or Vocal Trance vocal chain from stock effects burns every slot and still misses vocal ducking, Haas micro-pitch, and live PPQ stutters:

| Classic 90s/00s Hardware | Sonic Role in the Chain | How EuroVox Delivers It in 1 Slot |
|---|---|---|
| **Console HPF + Megaphone Box** | Clean sub cut + gritty MC hype | Butterworth `HPF` + diode `MCRadio` with **`250 Hz` DC blocker** |
| **DBX 902 + Aphex Exciter + VCA** | Smooth `7.5 kHz`, add top air, pin level | Split-band `DeEss` + parallel `AirExc` + `Euro Slam` VCA (`+11.5 dB` makeup) |
| **Eventide H3000 / Akai S1000** | Widescreen vocal width & 12-bit crunch | `±cents` `8/18 ms` Haas `MicroPitch` + ZOH `12Bit` quantizer |
| **Drawmer MIDI Gate + Beat-Repeat** | 16-step trance chop & pre-drop rolls | 12 PPQ masks (`P01–P12`) + Option A **1-bar auto-recapture `Stutter`** |
| **Ping-Pong + Lexicon Hall + Ducker** | Cavernous trails that clear for lyrics | Mono-left `x_L` zero-comb delay + Dattorro Hall + **Voice + 4/4 `DuckPmp`** |

> **ARM Efficiency:** Zero heap allocations, zero per-sample trig/exp calls, Padé `fastTanh`, symplectic LFOs, and `8`-sample sub-block dynamics keep EuroVox at **`242 KB` arm32 / `293 KB` arm64** and **`148.3×` realtime** (`0.67%` x86 CPU).

---

# Installation & First Launch Checklist

<div class="cols">
<div class="card">

### Standalone Akai MPC
*(MPC X, X SE, Live, Live II, Live III, One, One+, Key 61, Key 37, Force, XL)*
1. Confirm **MPC OS 3.10.1+** (*Preferences → Info*).
2. Enable **Preferences → Enhancements (Beta) → Enable Enhancements** + **External Plugin Support**.
3. Copy `PhilippeBack - VST - EuroVox/` into `<drive>/VST2 Plugins/` (or deploy over network with `tools/mpc_remote.py`).
4. Restart MPC → insert **EuroVox** from **External Plugins** on any Vocal Audio Track, Program, or Submix.

</div>
<div class="card-cyan">

### Akai MPC Sample (Knob FX)
1. Confirm **Firmware v1.4.0+**.
2. Enable **MIDI Config → Dev Enhancements (Beta)** → **Custom Plug-In Support**.
3. Enter **Project → SD Card Access**, copy `PhilippeBack - VST - EuroVox/` into `<SD>/VST2 Plugins/`, **safely eject**, then exit SD Card Access.
4. Load at bottom of **FX Select** (Knob FX / Input FX) — boots directly into **`93 Euro Diva Lead`** (`#00`) with 6 hardware knobs mapped!

</div>
</div>

---

<!-- _class: section-title -->
![bg opacity:0.28](../skins/bg_sculpt.png)

<div class="tag-cyan">MODULE 2</div>

# Signal Flow & Stage 1 (`PRE`)

---

# Inside the 5-Stage Zero-Latency Signal Path

```text
Stereo In (L, R)  [copied to local scalars per sample — 100% in-place & mono-alias safe]
   │
   ▼
[1. PreStage]     HPF (80-300Hz) ─► MC Radio (500-3200Hz + diode + 250Hz DC blk)
                  ─► Split De-Esser (4kHz Xover; SC 5.5k HP2 -> 7.5k BP2)
                  ─► Aphex Air Exciter (4.8k HP2 -> asym fastTanh -> 5.2k HP2)
                  ─► Euro Slam VCA (-6..-24dB, +11.5*slam) ──────► (Tap: Dry Voice Env) ───┐
   │                                                                                         │
   ▼                                                                                         │
[2. PitchGrit]    H3000 MicroPitch (±ct, 8/18ms Haas, Hermite4) ─► S1000 ZOH & 12Bit         │
   │                                                                                         │
   ▼                                                                                         │
[3. GateStutter]  Option A Beat-Repeat Stutter (pre-space so tails ring!) ─► 16-Step Gate   │
   │                                                                         (Full/WetOnly)  │
   ├──► (Dry) ───────────────────────────────────────────────────────────────┐               │
   └──► (Wet) ──► [4. DuckedSpace]  Ping-Pong (x_L only) + Dattorro Hall     │               │
                                    ─► (WetOnly Gate) ─► Dual Wet Ducker ◄───┼───────────────┘
                                                                 │           │
                                                                 ▼           ▼
                                                                (+) ──► Out Trim ──► -0.3dBFS Ceil
```

> **Routing Insight:** Placing **Stutter** *before* **DuckedSpace** lets `1/16` and `1/16T` pre-drop rolls feed directly into the dotted-8th ping-pong delay and 8-second hall—while tapping the **Dry Voice Envelope** *before* Stutter/Pitch keeps vocal ducking tight!

---

<!-- _class: img-slide -->
# Page 2 (`SCULPT`) — The 16-Knob 1990s Vocal Rack

![h:340 center](sculpt_preview.png)

- **4×4 Row-Major Q-Link Grid:** Maps 1:1 to all **16 Q-Link knobs** on **MPC X** simultaneously (zero paging!) and 4 clean row-banks on **MPC Live II / One+ / Key 37**:
  - **Row 0 (`PRE`):** `HPF` · `AirExc` · `DeEss` · `Slam`
  - **Row 1 (`CHAR`):** `MPitch` · `Width` · `MCRadio` · `12Bit`
  - **Row 2 (`GATE`):** `GatePat` *(menu)* · `GateDpt` · `GateSlw` · `Stutter` *(menu)*
  - **Row 3 (`SPACE`):** `DlyMix` · `HallDec` · `HallMix` · `DuckPmp`

---

# Stage 1A — `HPF`, Vowel-Immune `DeEss` & Aphex `AirExc`

<div class="cols">
<div class="card-cyan">

### `HPF` & Split-Band `DeEss`
- **Input `HPF` (`80..300 Hz`):** 2nd-order Butterworth clears plosives and sub-rumble before compression.
- **Complementary 2-Pole `4 kHz` Crossover:** `x_lo + x_hi == x` identically (`0.0000 dB` ripple when idle).
- **Cascaded Sidechain (`5.5 kHz HP2 → 7.5 kHz BP2`):**
  - **`7500 Hz` sibilance drop:** **`10.02 dB`** measured (`DeEss = 100%`).
  - **`400 Hz` vocal body delta:** **`0.0000 dB`** — warm vowels are never thinned out!

</div>
<div class="card">

### Aphex-Style `AirExc` (`0..100%`)
- **Pre-Emphasis:** 2nd-order Butterworth HPF at **`4800 Hz`** isolates upper breath and shimmer.
- **Asymmetric Harmonic Shaper:** Drives `fastTanh((1 + 5·air) · h)` with `0.35×` negative-half scaling to synthesize **warm 2nd + crisp 3rd** harmonics.
- **Post-Shaper `5200 Hz` HPF:** Strips sub-5 kHz intermodulation mud before blending `+0.65 · air` back in parallel!

</div>
</div>

---

# Stage 1B — `Euro Slam` VCA & DC-Blocked `MC Radio`

<div class="cols">
<div class="card">

### `Euro Slam` VCA Compressor (`0..100%`)
- **One-Knob Vocal Pin:** Simultaneously scales Threshold (`-6 → -24 dB`), Ratio (`1.5:1 → 10:1`), and **calibrated Auto-Makeup (`0 → +11.5 dB`)** with a `4 dB` soft knee (`6 ms` atk / `85 ms` rel).
- **Browsing Consistency:** Lifts quiet `-18 dBFS` phrases forward without brickwalling peaks, driving the live **`COMP GR`** meter (`0..24 dB`).
- **Voice Tap:** Feeds Stage 4's Dry-Voice Ducker right after compression so ducking reacts evenly to every syllable.

</div>
<div class="card-rose">

### `MC Radio` Megaphone (`0..100%`)
- **90s Hype MC Focus:** `500 Hz` HPF → `3200 Hz` resonant LPF (`Q = 0.90`) → asymmetric diode `fastTanh(3.2·b + 0.18) - fastTanh(0.18)`.
- **Post-Shaper `250 Hz` DC Blocker:** Asymmetric diode clipping naturally creates negative DC bias—EuroVox removes it immediately so neither `DeEss` nor `Slam` detectors misfire (`< 0.005` DC verified!).
- **Clean Bypass:** Below `0.1%`, `MCRadio` costs zero CPU and leaves pure diva vocals untouched.

</div>
</div>

---

<!-- _class: section-title -->
![bg opacity:0.28](../skins/bg_sculpt.png)

<div class="tag">MODULE 3</div>

# Stage 2 (`CHAR`): H3000 MicroPitch & Akai S1000 Grit

---

# Widescreen Diva Doubling & Early-90s Sampler Crunch

<div class="cols">
<div class="card-cyan">

### Eventide H3000 / SPX90 `MicroPitch`
- **Dual-Tap Detune (`MPitch` `0..20 ct` + `Width` `0..100%`):** Left channel shifts **`+cents`** (`8 ms` Haas base); Right shifts **`-cents`** (`18 ms` Haas base).
- **Zero-Trig Smoothstep Window:** `25 ms` overlapping dual taps use `t²(3 - 2t)` (`w1 + w2 ≡ 1.0`) + **4-point Hermite cubic interpolation** to keep airy vocal consonants silky.
- **Always-Hot Ring Buffer:** Audio streams into `bufL/R[8192]` continuously so sweeping `Width` up mid-phrase never reads stale silence.

</div>
<div class="card">

### Akai S1000 `12Bit` Sampler Grit (`0..100%`)
- **Fractional ZOH Sample-Rate Reducer:** Sweeps virtual sample rate smoothly down (`fs → 0.46·fs`, `~22.1 kHz` at `100%`).
- **Mid-Tread Bit Quantizer:** Sweeps `16-bit` down through **`12-bit` (`67%`)** to crunchy `10-bit` (`100%`) rave stabs.
- **Click-Free Intro Blend:** Bottom `10%` of the knob fades smoothly (`min(1, grit·10)`) from dry to quantized—zero zipper step when nudged from `0%` (`#07 Rave S1000 Hook`).

</div>
</div>

---

<!-- _class: section-title -->
![bg opacity:0.28](../skins/bg_main.png)

<div class="tag-rose">MODULE 4</div>

# Stage 3 (`GATE`): Option A Stutter & 16-Step Trance Gate

---

# Locked Option A Beat-Repeat `Stutter` (`Off, 1/8, 1/16, 1/32, 1/16T`)

<div class="cols">
<div class="card-rose">

### Why Option A Works Everywhere
1. **Live Instant Grab:** Twisting `Stutter` from `Off` to `1/16` while singing (`> -48 dBFS`) **latches immediately** from the trailing `131,072`-sample history ring (covers down to `40 BPM @ 96 kHz`).
2. **`-48 dBFS` Silence-Arm Guard:** Loading Presets `#24–26` on an empty track passes dry audio cleanly in `WaitingForSignal`—the instant audio enters, it captures one clean beat and latches into `Looping`!
3. **1-Bar PPQ Auto-Recapture:** Every bar boundary (`floor(ppq / 4)`), the slice refreshes smoothly (or disarms if the bar goes silent).

</div>
<div class="card-cyan">

### Click-Free Seams & `STUT` Lamp
- **Pre-Roll Wrap Crossfade (`2 ms`):** Each repetition's tail crossfades cleanly into the pre-roll samples immediately preceding `slice[0]`.
- **Measured Continuity (`T6`):** Max sample-to-sample jump across `8+` loops and bar recaptures on a `440 Hz` sine is **`0.0168`** (well below `0.35`).
- **`STUT` Telemetry (`Param 28`):** Displays **`IDLE`** while armed/waiting and flashes magenta **`HOLD`** when actively repeating!

</div>
</div>

---

<!-- _class: compact -->
# The 12 Curated 16-Step PPQ Trance Gate Patterns (`P01–P12`)

Synchronized to host PPQ (`step = floor(ppq * 4) & 15`, falling back to continuous `138 BPM` when transport is stopped so presets audition live!), shaped by **`GateSlw` (`2.0..35 ms`)**:

| Pat | Mask | 16-Step Grid (`■` Open · `·` Closed) | Musical Role |
|---:|---|---|---|
| **`P01`** | `0x3333` | `· · ■ ■ · · ■ ■ · · ■ ■ · · ■ ■` | **Offbeat 8th** — Classic Eurodance pumping offbeat |
| **`P02`** | `0xAAAA` | `■ · ■ · ■ · ■ · ■ · ■ · ■ · ■ ·` | **16th Machine** — Relentless 16th-note trance pulse |
| **`P03`** | `0x5555` | `· ■ · ■ · ■ · ■ · ■ · ■ · ■ · ■` | **16th Off-Grid** — Syncopated rave bounce (`#31 Hoover`) |
| **`P04`** | `0xB6B6` | `■ · ■ ■ · ■ ■ · ■ · ■ ■ · ■ ■ ·` | **Classic Trance 1** — Anthem gated pad (`#16`) |
| **`P05`** | `0xADAD` | `■ · ■ · ■ ■ · ■ ■ · ■ · ■ ■ · ■` | **Classic Trance 2** — Asymmetric Armada vocal chop |
| **`P06`** | `0x9249` | `■ · · ■ · · ■ · · ■ · · ■ · · ■` | **Dotted 16th Roll** — Rolling 3-over-4 polyrhythm |
| **`P07`** | `0x9496` | `■ · · ■ · ■ · · ■ · · ■ · ■ ■ ·` | **Euro Syncopated Stab** — Supersaw / chord stab groove |
| **`P08`** | `0xBBBB` | `■ · ■ ■ ■ · ■ ■ ■ · ■ ■ ■ · ■ ■` | **Anthem Gallop** — Driving club gallop (`#21`) |
| **`P09`** | `0xE3E2` | `■ ■ ■ · · · ■ ■ ■ ■ ■ · · · ■ ·` | **Breakdown Breath** — Open ambient shimmer swells |
| **`P10`** | `0xCA3A` | `■ ■ · · ■ · ■ · · · ■ ■ ■ · ■ ·` | **Half-Time Chop** — Wide breakdown stutter groove |
| **`P11`** | `0x9292` | `■ · · ■ · · ■ · ■ · · ■ · · ■ ·` | **3-3-2 Club Chop** — Tresillo club rhythm (`#22`) |
| **`P12`** | `0xF0AE` | `■ ■ ■ ■ · · · · ■ · ■ · ■ ■ ■ ·` | **Rapid Phrase Burst** — Pre-drop build phrasing |

---

<!-- _class: img-slide -->
# Page 3 (`SETUP`) & Secret Weapon `GateRte`: `Full` vs `WetOnly`

![h:325 center](setup_preview.png)

- **Row 0 (`SPACE & GATE CFG`):** `DlyDiv` (`1/8`, `1/8D`, `1/4`, `1/16`) · `DlyFdbk` (`0..85%`) · `PreDly` (`0..100 ms`) · **`GateRte`** (`Full` / `WetOnly` 2-way direct-tap switch).
- **`Full` Mode:** Chops both dry vocal and wet sends together for classic gated stutters and synth stabs.
- **`WetOnly` Mode *(Armada Signature)*:** Keeps the lead vocal **100% smooth and intelligible** in the center while chopping the **`6–8 s` Dattorro Hall + `1/8D` Ping-Pong tails** into a rhythmic trance pad behind it (`#17 Wet Tail Gate`, `#29 Gated Shimmer Cloud`)!

---

<!-- _class: section-title -->
![bg opacity:0.16](../skins/bg_sculpt.png)

<div class="tag-cyan">MODULE 5</div>

# Stage 4: Zero-Comb Ping-Pong, Dattorro Hall & Dual Ducker

---

# Zero-Comb Ping-Pong & Dattorro (1997) Trance Hall

<div class="cols">
<div class="card-cyan">

### Filtered Ping-Pong (`DlyMix`, `DlyDiv`, `DlyFdbk`)
- **Why `x_L` Only? (Zero-Comb Topology):** Summing `(x_L + x_R)/2` after MicroPitch's `8 ms / 18 ms` Haas spread creates a deep **`100 Hz` comb-filter notch**! Feeding `x_L` alone into the ping-pong loop eliminates comb filtering completely (**`0.01 dB` delta** across `500 vs 550 Hz`!).
- **Band-Limited Feedback:** `450 Hz` HPF + `3500 Hz` LPF inside the cross-feedback loop keeps `1/8D` repeats dark and warm beneath the lead vocal (`0..85%` `DlyFdbk`).

</div>
<div class="card">

### Dattorro (1997) Hall (`HallDec`, `HallMix`, `PreDly`)
- **Pre-Delay (`0..100 ms`):** Separates dry vocal consonant transients (`40–95 ms`) before the lush Figure-8 tank blooms.
- **ARM-Safe Modulation:** Symplectic ("magic circle") quadrature LFOs (`0.95 Hz` / `0.71 Hz`) modulate tank allpasses with linear interpolation—zero `sinf`/`cosf` in the audio loop!
- **Mix-Ready Low Cut:** `20 Hz` tank DC blockers + `350 Hz` post-tank Butterworth HPF keep `8.0 s` halls airy over 909 kicks and rolling basslines (`3.74 s` measured `T60` at `4.0 s` target).

</div>
</div>

---

# The Dual-Zone `DuckPmp` Knob (`D:0–100%` → `P:0–100%`)

One knob delivers **two** essential vocal trance ducking behaviors with **zero external sidechain routing**:

<div class="cols">
<div class="card">

### Bottom Half (`0..50%` → `D:0%..D:100%`)
- **Pure Dry-Voice Envelope Ducking:** Tracks the post-VCA dry vocal (`8 ms` attack / `240 ms` full release) and pushes Delay + Hall down up to **`16 dB`** while the singer sings.
- **Phrase-Gap Bloom:** The instant a vocal line ends, echoes and reverb swell back (`+12.74 dB` measured wet bloom in `T5`!).
- *Sweet spot:* **`D:60–90%`** on core diva leads (`#00`, `#02`, `#15`).

</div>
<div class="card-rose">

### Top Half (`50..100%` → `P:0%..P:100%`)
- **Voice Duck (`16 dB`) + 4/4 PPQ Wet Pump (`0..18 dB`):** Adds a click-free quarter-note beat-locked sidechain pump (`r^2.5` release curve, `7 ms` fall ramp) on top of vocal ducking!
- **Capped at `24 dB` Total GR:** Drives the **`DUCK GR`** telemetry meter (`Param 26`).
- *Sweet spot:* **`P:50–80%`** on peak-time anthems (`#03 01 Uplifting Diva`, `#12 Dutch Trance Air`).

</div>
</div>

---

<!-- _class: section-title -->
![bg opacity:0.28](../skins/bg_main.png)

<div class="tag">MODULE 6</div>

# The Armada `MAIN` Console & Bidirectional Macros

---

<!-- _class: img-slide -->
# Command Center Anatomy (`MAIN` Tab — Page 1)

![h:385 center](main_preview.png)

- **Top Telemetry Bay (`~30 Hz`, Reset-Safe):** **16-LED Trance Gate Playhead** (`S01..S16`), **`STUT` Lamp** (`IDLE`/`HOLD`), and dual 33-frame **`COMP GR`** & **`DUCK GR`** segmented LED meters.
- **Row 0 — Q-Link Bank 0 (Quick Macros):** `M:PRES` · `M:WIDE` · `M:GATE` · `M:SPACE` (all center-neutral at `0%`).
- **Row 1 — Q-Link Bank 1 (Live Performance):** `Stutter` *(menu)* · `DuckPmp` · `GatePat` *(menu)* · `Out Trim` (Param `0`, host-nudge safe).

---

# Mastering the 4 Bidirectional Bank 0 Macros (`1..4`)

Every macro defaults to **`0%`** (`norm = 0.50`) and moves `SCULPT` knobs **live** while preserving your un-modulated baseline in the **`112`-byte `"EVXB"` chunk**:

| Q-Link | Macro | Turn Right (`0 → +100%`) | Turn Left (`0 → -100%`) | `SCULPT` Knobs Moved Live |
|---|---|---|---|---|
| **Row 0 · 1** | **`M:PRES`** | Tightens `HPF`, boosts `AirExc` + `DeEss`, drives `Slam` | Softens presence, darkens air, relaxes VCA | `HPF`, `AirExc`, `DeEss`, `Slam` |
| **Row 0 · 2** | **`M:WIDE`** | Expands `MPitch` & `Width`; scales active `MCRadio`/`12Bit` (`1.5×`) | Tightens vocal toward dry mono center; halves active grit | `MPitch`, `Width`, `MCRadio`*, `12Bit`* |
| **Row 0 · 3** | **`M:GATE`** | **Sweeps armed `GatePat` into full chop** (`+95%` depth, faster slew) | Opens gated patches smoothly (`GateDpt → 0%`) | `GateDpt`, `GateSlw` |
| **Row 0 · 4** | **`M:SPACE`** | Throws into `DlyMix`, lengthens `HallDec`, opens `HallMix` & `DuckPmp` | Pulls vocal dry & intimate | `DlyMix`, `HallDec`, `HallMix`, `DuckPmp`, `DlyFdbk` |

> **\*Continuous `ActiveProp` Protection:** Clean diva patches set `MCRadio = 0%` & `12Bit = 0%`—sweeping `M:WIDE` to `+100%` **never** injects unwanted radio distortion or aliasing, while MC/Rave patches (`> 0%`) scale smoothly! Returning macros to `0%` restores `baseNorm_` with **`0.000000` error**.

---

<!-- _class: section-title -->
![bg opacity:0.28](../skins/bg_main.png)

<div class="tag-cyan">MODULE 7</div>

# The 32-Preset Bank, Era Recipes & MPC Sample

---

<!-- _class: compact -->
# Bank A: 16 Core Presets (`#00–07`) — Pre-Armed for `M:GATE`!

Even when `GateDpt = 0%`, every Core preset has a genre-matched **`GatePat` armed**—sweep **`M:GATE`** clockwise to drop into a rhythmic trance chop anytime:

| # | Preset | Era / Sonic Role | Armed `M:GATE` |
|---:|---|---|---|
| **00** | **`93 Euro Diva Lead`** *(MPC Sample Init)* | Snap! / La Bouche forward lead: crisp Aphex air, firm slam, `±9 ct` width, tight plate + `1/8D` | `P01` Offbeat 8th |
| **01** | **`95 Anthem Chorus`** | Corona / Culture Beat chorus hook: wider detune, heavier slam, lush `3.2 s` hall | `P07` Euro Syncopated |
| **02** | **`99 Trance Float`** | ATB / Chicane / Lasgo signature float: high air + de-ess, `4.8 s` pre-delayed hall, deep duck | `P04` Classic Trance 1 |
| **03** | **`01 Uplifting Diva`** | Peak-time OceanLab / Dutch trance: `5.8 s` hall, `1/8D` ping-pong, full voice duck + 4/4 pump | `P05` Classic Trance 2 |
| **04** | **`Ibiza Sunset Vox`** | Warm Balearic breakdown vocal: lower HPF, gentle slam, `1/4` ping-pong, soft hall bloom | `P09` Breakdown Breath |
| **05** | **`MC Euro Rap Lead`** | Forward 90s Eurodance MC verse: tight HPF, heavy slam, subtle radio focus, `1/16` slap | `P11` 3-3-2 Club Chop |
| **06** | **`MC Radio Megaphone`** | Breakdown / intro MC hype voice: heavy diode radio grit, subtle 12-bit bite, `1/8` echo | `P02` 16th Machine |
| **07** | **`Rave S1000 Hook`** | Early-90s Akai S1000 sampled diva stab: `12-bit / ~28 kHz` crunch, bright plate, `1/8` ping-pong | `P07` Euro Syncopated |

---

<!-- _class: compact -->
# Bank A: 16 Core Presets (`#08–15`) — Strips, Throws & Stacks

| # | Preset | Era / Sonic Role | Armed `M:GATE` |
|---:|---|---|---|
| **08** | **`Clean Pop Strip`** | Mix-ready vocal channel strip: HPF, de-ess, glossy air, controlled VCA (`M:SPACE` ready) | `P01` Offbeat 8th |
| **09** | **`Intimate Verse`** | Close, dry-leaning pre-drop verse: soft compression, subtle width, short pre-delayed plate | `P09` Breakdown Breath |
| **10** | **`Wide Ad-Lib Throw`** | High-passed stereo ad-lib pushed wide into high-feedback `1/8D` echoes & ducked hall | `P05` Classic Trance 2 |
| **11** | **`Club Backing Stack`** | Thick H3000/SPX90 chorused backing doubles sitting wide outside the mono lead center | `P08` Anthem Gallop |
| **12** | **`Dutch Trance Air`** | Hyper-bright 2000s trance shimmer: strong de-ess + high air, `6.5 s` hall, `75 ms` pre-delay | `P04` Classic Trance 1 |
| **13** | **`Hard House MC`** | High-slam UK/Euro club MC cut: heavy compression, mid-honk radio punch, crisp `1/16` slap | `P12` Rapid Phrase |
| **14** | **`Euro Slapback Lead`** | 1991–92 Hi-NRG / early Euro lead with prominent filtered `1/16` ping-pong slap & tight plate | `P01` Offbeat 8th |
| **15** | **`Ducked Delay Vox`** | Dry-front diva with minimal reverb and loud `1/8D` ping-pong echoes blooming in phrase gaps | `P06` Dotted 16th Roll |

---

<!-- _class: compact -->
# Bank B: 16 Creative Presets (`#16–23`) — Gates & Wet Chops

| # | Preset | Sound-Design Hook | Active Gate Engine |
|---:|---|---|---|
| **16** | **`Gated Trance Pad`** | Classic 16-step trance vocal pad over wide detune, `4.5 s` hall, and 4/4 wet pump | `P04` **Full** (`95%`) |
| **17** | **`Wet Tail Gate`** | **Dry lyrics stay untouched** while massive `5.5 s` hall + `1/8D` echoes chop on the grid! | `P05` **WetOnly** (`94%`) |
| **18** | **`Euro Offbeat Pump`** | Hard 8th-note offbeat Euro chop with snappy `4 ms` slew and `1/8` ping-pong | `P01` **Full** (`92%`) |
| **19** | **`16th Machine Vox`** | Relentless 16th-note trance machine-gun gate with ultra-tight `2.5 ms` slew | `P02` **Full** (`96%`) |
| **20** | **`Dotted 16th Roll`** | Polyrhythmic 3-step trance chop feeding a `6.0 s` cavernous hall | `P06` **Full** (`90%`) |
| **21** | **`Anthem Gallop Chop`** | Driving club gallop rhythm with S1000 12-bit grit and `1/8D` echo | `P08` **Full** (`92%`) |
| **22** | **`3-3-2 Club Chop`** | Syncopated tresillo rave vocal chop with radio edge and tight `1/16` slap | `P11` **Full** (`88%`) |
| **23** | **`Half-Time Chop`** | Wide half-time breakdown chop swimming in a `7.0 s` pumped hall | `P10` **Full** (`90%`) |

---

<!-- _class: compact -->
# Bank B: 16 Creative Presets (`#24–31`) — Stutters, Clouds & Synths

| # | Preset | Sound-Design Hook | Active Feature |
|---:|---|---|---|
| **24** | **`Pre-Drop 1/16 Roll`** | Beat-repeat `1/16` roll + radio edge + rising high-feedback `1/8D` throw | `Stutter = 1/16` (Opt A) |
| **25** | **`Glitch 1/32 Freeze`** | Beat-repeat `1/32` robotic rave buzz with `12-bit` crunch and wide pitch spread | `Stutter = 1/32` (Opt A) |
| **26** | **`Triplet Build Roll`** | Beat-repeat `1/16T` triplet roll feeding a **WetOnly** gated reverb riser | `Stutter = 1/16T` + WetGate |
| **27** | **`Lo-Fi Telephone`** | Full megaphone saturation + heavy S1000 aliasing + gritty `1/4` echo | `MCRadio 100%` + `12Bit 85%` |
| **28** | **`Cathedral Freeze`** | `8.0 s` max hall, `95 ms` pre-delay, `±18 ct` spread — turns phrases into ambient pads | `HallDec 8.0s` + `Width 72%` |
| **29** | **`Gated Shimmer Cloud`** | **WetOnly** breath-gated `8.0 s` hall + `±20 ct` detune + `1/4` ping-pong cloud | `P09` **WetOnly** + Max Hall |
| **30** | **`Supersaw Euro Stack`** | Repurposed for 90s supersaw leads/stabs: Aphex bite, wide detune, syncopated Euro gate | `P07` **Full** (`85%`) |
| **31** | **`Hoover Rave Gate`** | Repurposed for Hoover pads/chants: 12-bit edge, off-grid 16th gate, aggressive 4/4 pump | `P03` **Full** (`94%`) |

---

# 5 Signature 90s Eurodance & Armada Vocal Trance Recipes

| Sound Goal | Start Preset | Live Q-Link / Performance Move |
|---|---|---|
| **1. Snap! / Corona Diva Hook** | `93 Euro Diva Lead` (`#00`) | Push **`M:PRES`** to `+30%` for extra Aphex air, then ride **`M:GATE`** up on the final 2 bars of the chorus! |
| **2. Armada Breakdown-to-Drop** | `01 Uplifting Diva` (`#03`) | Automate **`M:SPACE`** to `+85%` during the breakdown, then snap **`M:SPACE`** back to `0%` on beat 1 of the drop! |
| **3. Dry Lead + Gated Reverb Pad** | `Wet Tail Gate` (`#17`) | Keep **`GateRte = WetOnly`**, hold a sustained vocal note, and step **`GatePat`** across `P04 / P05 / P09` live! |
| **4. Live Beat-4 Stutter Build** | Any Core Preset (`#00–15`) | On beat 4 before the drop, turn **`Stutter`** (`MAIN` Row 1) to `1/16` → `1/32` → `1/16T`, then back to `Off` on bar 1! |
| **5. 90s Supersaw / Hoover Rave** | `Supersaw Euro Stack` (`#30`) | Drop onto a synth bus; dial **`M:WIDE`** to `+50%` and **`DuckPmp`** into **`P:80%`** to lock to your kick! |

---

# MPC Sample Knob FX Cheat Sheet (`3 + 3` Surface)

On **MPC Sample** (Firmware v1.4.0+), EuroVox boots straight into **`93 Euro Diva Lead`** with the 6 most musical live controls mapped permanently:

| Hardware Knob | Normal Layer | **SHIFT** Layer |
|---|---|---|
| **Knob 1** | **`M:PRES`** (`-100..+100%` Presence/Slam) | **`M:GATE`** (`-100..+100%` Chop Depth) |
| **Knob 2** | **`M:WIDE`** (`-100..+100%` Haas Width) | **`Stutter`** (`Off`, `1/8`, `1/16`, `1/32`, `1/16T`) |
| **Knob 3** | **`M:SPACE`** (`-100..+100%` Delay + Hall + Duck) | **`GatePat`** (`P01`..`P12`) |

> **30-Second MPC Sample Jam:** Twist **Knob 3 (`M:SPACE`)** up into a vocal breakdown, hold **SHIFT + Knob 1 (`M:GATE`)** past `+50%` to chop the phrase on the beat, then snap **SHIFT + Knob 2 (`Stutter`)** to `1/16` or `1/32` right before the drop!

---

<!-- _class: tight -->
# Troubleshooting & Hardware Field Notes

| Symptom | Root Cause & 10-Second Fix |
|---|---|
| **Vocal needs hard Cher / Eiffel 65 Auto-Tune** | EuroVox stays zero-latency (`0` samples) and `< 4%` ARM CPU by design. Put **`AIR Vocal Tuner`** in Insert Slot 1 and **EuroVox** right after it in Slot 2! |
| **Presets `#24–26` pass dry audio on load** | **Expected Option A behavior!** When input is `< -48 dBFS`, `Stutter` waits in `IDLE` rather than freezing dead silence. Send vocal/synth audio `> -48 dBFS` and watch **`STUT`** light **`HOLD`**. |
| **Gate / 4/4 Pump moves while MPC is stopped** | Intentional **138 BPM free-running PPQ fallback** so you can audition rhythmic gates and pumps live before hitting Play. |
| **Loading a `.xpl` file hits two instances on one track** | Known **MPC OS 3.10.1.x** `.xpl` browser quirk across same-`uid` inserts on the same track. **Fix:** Use EuroVox's **32 built-in programs** (100% isolated per slot) or place the second instance on a separate Submix. |
| **Plugin hidden on MPC after copy** | Verify **MPC OS 3.10.1+**, enable **Enhancements (Beta) → External Plugin Support**, restart MPC. If an SD card mounts `noexec`, install on internal drive (`az01-internal-sd`). |

---

<!-- _class: lead -->
![bg opacity:0.18](../skins/bg_main.png)

<div class="tag-cyan">ARMADA VOCAL ENGINE · MAIN STAGE READY</div>

# Push the Diva Forward. Duck the Hall. Drop the Stutter.

- **5-Stage Zero-Latency Chain:** `PreStage` (`HPF`, `MCRadio`, `DeEss`, `AirExc`, `Slam`) → `MicroPitch` + `12Bit` → Option A `Stutter` + 12-Pattern `Gate` → Zero-Comb Ping-Pong + Dattorro Hall + Dual `DuckPmp` → `-0.3 dBFS` Safety Ceiling
- **Measured Verification:** `10.02 dB` de-ess @ `7.5 kHz` / `0.0000 dB` @ `400 Hz` · `0.01 dB` ping-pong comb delta · `3.74 s` Dattorro `T60` · `0.0168` stutter seam max · `148.3×` realtime (`0.67%` x86 CPU)
- **32 Curated Presets + Non-Destructive Bank 0 Macros:** `0.000000` return error persisted in `"EVXB"`
- **Standalone Akai MPC (`arm32` + `arm64`) & MPC Sample Knob FX Ready**

*Reference: `plugins/EuroVox/doc/SPEC.md` · `plugins/EuroVox/README.md`*
