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
