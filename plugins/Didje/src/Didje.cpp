// Didje.cpp - Physical-modeling + circular-breathing formant didgeridoo synthesizer for Akai MPC standalone.
//
// SPDX-License-Identifier: MIT
//
// Signal flow (v1.4.0 — Aether Edition + OPx4-Style Sample Layer):
//   MIDI (16-Note Mono Legato Stack + Velocity + Pitch Bend + Mod Wheel + Poly/Channel Aftertouch + CC64 Sustain Latch)
//     -> 48-Pattern Circular-Breathing Phrase Engine (PPQ-locked + 45 ms Division Debounce + Pocket Offset + Tongue Snap + Sniff Chuff)
//     -> OPx4-Style Sample Layer (up to 16 mono peak-normalized WAV slots from Content/Samples/, One-Shot / Loop / Step-Trig, Fixed / Track):
//          * Route = Exciter: blends into Lip-Reed before waveshaper to excite the tuned conical waveguide bore
//          * Route = Layer: 60 Hz HPF into stereo A-E-I-O-U formants, rhythm gate & AetherSpace (preserving mono sub)
//     -> Lip-Reed & Throat Exciter:
//          * Narrow Asymmetric PolyBLEP Pulse (PW 6-14%) + 15% Saw + Wood DriftLFO
//          * Vocal-Cord Throat Oscillator (Sub 0.5x Kargyraa / Unison / Fifth 1.5x / Dingo Bark swoop)
//          * Bandpass Pink Breath + Nasal Inhale Sniff Chuff + Asymmetric Lip-Reed Waveshaper + 20 Hz DC block
//          * Velocity/Accent Physical Tongue-Slap impulse injected directly into the waveguide
//     -> 1D Conical/Cylindrical Waveguide Bore (Eucalypt / Cylinder / Bell Horn / Deep Log):
//          * Half-period DelayLine (per-sample ramped; linear/allpass crossfaded on fast pitch sweeps) + OnePoleLP wood damping
//          * Odd-harmonic negative feedback + conical flare asymmetry + post-loop 20 Hz OnePoleHP DC block
//     -> Post-Bore Overblow Toot (10th / 11th / 12th / 2nd Hoot) with soft saturation & transient drone ducking
//     -> 160 Hz Sub / Formant Split:
//          * Strictly mono center SubDrone + zero-crossing PLL phase-locked -1 Oct Sub Weight reinforcement
//          * 100% wet Dual Stereo 3-Band SVF Formants (A-E-I-O-U) with +3..5% R-channel F2/F3 spread
//     -> Stereo Acoustic Body Space (Dry / Wood / Cave / Aether, >180 Hz high-passed)
//     -> Full ADSR Contour + Out Gain + Stereo-Linked 2 ms Lookahead-Aligned -0.5 dBFS Safety Limiter -> Out
//     -> ~30 Hz Throttled Live Telemetry (Viz Breath, Viz Vowel & 16-Step Viz Step Playhead)

#include "mpc_plugin.h"
#include "dsp/adsr.h"
#include "dsp/delay_line.h"
#include "dsp/lfo.h"
#include "dsp/math.h"
#include "dsp/midi_cc.h"
#include "dsp/noise.h"
#include "dsp/onepole.h"
#include "dsp/oscillator.h"
#include "dsp/smoother.h"
#include "dsp/svf.h"
#include "dsp/tempo.h"
#include "dsp/wav.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#if !defined(_WIN32)
  #include <dirent.h>
#endif

namespace {

using namespace mpc::dsp;

// ---------------------------------------------------------------------------
// Dual-spline irrational-ratio (1 : 1/pi) organic drift generator
// ---------------------------------------------------------------------------
class DriftLFO
{
public:
    void setSeed(uint32_t seed)
    {
        rng_ = Xorshift32(seed ? seed : 0xD1D3Eu);
        reseedKnots();
    }

    void setSampleRate(double sr)
    {
        sr_ = (float)std::max(sr, 1.0);
        inc_ = mpc::clamp(freq_ / sr_, 0.0f, 0.25f);
    }

    void setFrequency(float hz)
    {
        freq_ = hz;
        inc_ = mpc::clamp(freq_ / sr_, 0.0f, 0.25f);
    }

    void reset()
    {
        reseedKnots();
        fastPhase_ = 0.0f;
        slowPhase_ = 0.0f;
    }

    float process() noexcept
    {
        const float fastV = hermite(k_[0], k_[1], k_[2], k_[3], fastPhase_);
        const float slowV = hermite(sk_[0], sk_[1], sk_[2], sk_[3], slowPhase_);
        fastPhase_ += inc_;
        if (fastPhase_ >= 1.0f) {
            fastPhase_ -= 1.0f;
            advanceKnots(k_);
        }
        slowPhase_ += inc_ * 0.318309886f; // 1/pi prevents cyclic repeat
        if (slowPhase_ >= 1.0f) {
            slowPhase_ -= 1.0f;
            advanceKnots(sk_);
        }
        return mpc::clamp(0.72f * fastV + 0.28f * slowV, -1.0f, 1.0f);
    }

private:
    static inline float hermite(float y0, float y1, float y2, float y3, float t) noexcept
    {
        const float t2 = t * t;
        const float t3 = t2 * t;
        return 0.5f * ((2.0f * y1)
            + (-y0 + y2) * t
            + (2.0f * y0 - 5.0f * y1 + 4.0f * y2 - y3) * t2
            + (-y0 + 3.0f * y1 - 3.0f * y2 + y3) * t3);
    }

    void advanceKnots(float arr[4]) noexcept
    {
        arr[0] = arr[1];
        arr[1] = arr[2];
        arr[2] = arr[3];
        arr[3] = rng_.nextBipolar() * 0.85f;
    }

    void reseedKnots() noexcept
    {
        for (int i = 0; i < 4; ++i) {
            k_[i] = rng_.nextBipolar() * 0.85f;
            sk_[i] = rng_.nextBipolar() * 0.85f;
        }
    }

    Xorshift32 rng_{0xD1D3Eu};
    float sr_ = 44100.0f, freq_ = 0.85f, inc_ = 0.85f / 44100.0f;
    float fastPhase_ = 0.0f, slowPhase_ = 0.0f;
    float k_[4] = {}, sk_[4] = {};
};

// ---------------------------------------------------------------------------
// 48-Pattern Circular-Breathing & Tongue Phrasing Table (0..23 frozen, 24..47 v1.3)
// ---------------------------------------------------------------------------
enum class StepCurve : uint8_t {
    Perc = 0,     // crisp tongue attack, concave cheek decay
    Bounce = 1,   // rounded elastic cheek bounce
    Chop = 2,     // tight rhythmic vocal-tract gate
    Tide = 3,     // slow breathing inhale/exhale swell
    Reverse = 4   // backward suction ramp into step boundary
};

struct PhraseDef {
    uint8_t length;         // active steps in cycle (1..16)
    StepCurve curve;        // step envelope contour
    uint8_t accent[16];     // 0..10 step stroke intensity
    uint8_t vowel[16];      // 0..10 relative formant throw
    uint16_t sniffMask;     // bitmask of circular-breathing inhale-sniff steps
};

static constexpr int kNumPhrases = 48;

static constexpr PhraseDef kPhrases[kNumPhrases] = {
    // --- 0..23: Core v1.2 Patterns (frozen indices for 96-preset & project compatibility) ---
    // 0: Pulse — classic single cheek stroke per Wobble Rate
    {  1, StepCurve::Perc,    {10},                                                 {10},                                                 0x0000u },
    // 1: Aether Digiri — signature rolling syncopated Du-Ka-Ta-Sniff-Ba-Ta groove
    {  8, StepCurve::Perc,    {10, 4, 8, 9, 6, 3, 9, 7},                            { 8, 3, 9,10, 4, 2, 7, 9},                            0x0088u },
    // 2: Wakata Roll — traditional Wa-Ka-Ta-oom double-tongue bounce
    {  4, StepCurve::Perc,    {10, 7, 9, 3},                                        { 9, 5,10, 1},                                        0x0008u },
    // 3: Inhale Sniff — off-beat circular-breathing cheek squeeze & nasal air snatch
    {  4, StepCurve::Bounce,  { 9, 3, 6,10},                                        { 7, 2, 5,10},                                        0x0008u },
    // 4: Triplet Whip — 3-stroke rolling tongue whip
    {  3, StepCurve::Perc,    {10, 6, 8},                                           {10, 4, 7},                                           0x0004u },
    // 5: Psy Gallop — K-B-B-B rolling psytrance bassline articulation (step 0 ducks kick)
    {  4, StepCurve::Chop,    { 2, 9, 8,10},                                        { 1, 8, 7,10},                                        0x0008u },
    // 6: Trip-Hop Sway — Bristol laid-back swung breath & smoky vowel arc
    {  8, StepCurve::Bounce,  {10, 0, 5, 8, 3, 9, 0, 7},                            { 9, 2, 4, 8, 2,10, 3, 6},                            0x0080u },
    // 7: 3:4 Polyrhythm — 3-against-4 cross-accented 12-step cheek cycle
    { 12, StepCurve::Perc,    {10, 3, 6, 9, 4, 7,10, 3, 8, 9, 4, 6},                {10, 2, 5, 8, 3, 6, 9, 2, 7,10, 3, 5},                0x0840u },
    // 8: 5:8 Euclidean — 5-hit tribal cross-pulse (x . x x . x x .)
    {  8, StepCurve::Perc,    {10, 2, 9, 8, 2,10, 8, 3},                            {10, 1, 8, 6, 1, 9, 7, 2},                            0x0080u },
    // 9: 7:16 Shaman — 7-hit hypnotic ritual cycle
    { 16, StepCurve::Perc,    {10, 2, 8, 3, 9, 2, 8, 4,10, 2, 9, 3, 8, 2, 6, 5},    { 9, 2, 7, 3,10, 2, 6, 4, 9, 2, 8, 3, 7, 2,10, 5},    0x8080u },
    // 10: Double Tongue — rapid Ta-Ka-Ta-Ka percussive articulation
    {  4, StepCurve::Chop,    {10, 8, 9, 7},                                        {10, 6, 9, 5},                                        0x0008u },
    // 11: Cheek Bounce — elastic rubbery dual-peak U->O->A->I bounce
    {  4, StepCurve::Bounce,  {10, 8, 4, 9},                                        { 9,10, 3, 7},                                        0x0004u },
    // 12: Dingo Call — syncopated bark-accented phrase
    {  8, StepCurve::Perc,    {10, 9, 2, 0, 8,10, 3, 0},                            {10, 8, 2, 0, 7,10, 3, 1},                            0x0040u },
    // 13: Kookaburra — staccato laughing cluster accents
    {  8, StepCurve::Chop,    { 8, 9,10, 9, 7, 4, 2, 0},                            { 6, 8,10, 9, 7, 4, 2, 0},                            0x0080u },
    // 14: Sub Throb — deep slow diaphragm pressure swell
    {  2, StepCurve::Tide,    {10, 5},                                              { 8, 3},                                              0x0000u },
    // 15: Acid Squelch — sharp resonant vowel-spike stabs
    {  8, StepCurve::Perc,    {10, 0, 9,10, 0, 8, 4,10},                            {10, 1, 8,10, 1, 9, 3,10},                            0x0080u },
    // 16: Neuro Chop — tight gated vocal-tract chops
    {  8, StepCurve::Chop,    {10, 0, 8, 0,10, 9, 0, 8},                            {10, 0, 7, 0, 9,10, 0, 8},                            0x0020u },
    // 17: Dub Offbeat — skanking off-beat vowel & air throw
    {  4, StepCurve::Bounce,  { 2,10, 3, 9},                                        { 1,10, 2, 8},                                        0x0008u },
    // 18: Broken Beat — syncopated UK broken-beat didge pocket
    { 16, StepCurve::Perc,    {10, 0, 4, 9, 0, 3,10, 0, 6, 9, 0, 4,10, 0, 8, 5},    { 9, 1, 3,10, 1, 2, 9, 1, 5, 8, 1, 4,10, 1, 7, 5},    0x8400u },
    // 19: Didje Roll 16 — 16-step evolving circular phrase with bar turnaround
    { 16, StepCurve::Perc,    {10, 5, 8, 6, 9, 4,10, 8, 9, 5, 8, 7,10, 9, 7,10},    { 7, 3, 8, 4, 9, 2,10, 6, 8, 3, 7, 5,10, 9, 6,10},    0x8080u },
    // 20: Breath Tide — slow asymmetric ocean inhale/exhale arc
    {  4, StepCurve::Tide,    { 6, 9,10, 4},                                        { 4, 8,10, 3},                                        0x0008u },
    // 21: Reverse Suck — backward suction ramp into beat drop
    {  2, StepCurve::Reverse, { 9,10},                                              { 8,10},                                              0x0002u },
    // 22: Step Arp Vow — stepped A-E-I-O-U harmonic vowel sequencer
    {  8, StepCurve::Chop,    { 9, 9, 9, 9, 9, 9, 9,10},                            { 0, 5,10, 3, 8, 2, 9, 6},                            0x0080u },
    // 23: Chaos Drift — non-repeating organic spline-accented phrasing
    {  8, StepCurve::Bounce,  { 9, 6, 8, 5,10, 4, 9, 7},                            { 8, 4, 9, 3,10, 2, 7, 6},                            0x0044u },

    // --- 24..47: v1.3 Expanded Performance Sub-Banks (Trad / Club / Poly / Vowel+FX) ---
    // 24: Yidaki Dhirrl — rapid Arnhem tongue-tip retroflex flutter
    {  8, StepCurve::Perc,    {10, 8, 9, 7,10, 6, 9, 8},                            { 9, 6, 8, 5,10, 4, 8, 9},                            0x0088u },
    // 25: Double Sniff — paired circular-breathing nasal air snatches
    {  8, StepCurve::Bounce,  {10, 5, 4, 9, 8, 7, 5, 9},                            { 8, 3, 2, 9, 7, 6, 3,10},                            0x00C6u },
    // 26: Offbeat Pump — 4x4 kick-ducking house/trance sidechain swell
    {  4, StepCurve::Tide,    { 0, 5, 9,10},                                        { 0, 4, 8,10},                                        0x0008u },
    // 27: Rolling 16T — 6-step rolling triplet psytrance gallop
    {  6, StepCurve::Chop,    { 1, 9, 8,10, 7, 9},                                  { 1, 8, 6,10, 5, 9},                                  0x0020u },
    // 28: Goa 3-3-2 — classic 3+3+2 tresillo progressive Goa accent driver
    {  8, StepCurve::Perc,    {10, 3, 5,10, 3, 6,10, 7},                            {10, 2, 4, 9, 2, 5,10, 6},                            0x0080u },
    // 29: Techno Rumble — dark warehouse off-kick cavernous sub surge
    {  8, StepCurve::Tide,    { 2, 7, 9, 6, 2, 8,10, 7},                            { 1, 5, 7, 4, 1, 6, 9, 5},                            0x0080u },
    // 30: Hardgroove — 16-step percussive loop-techno syncopated tongue pocket
    { 16, StepCurve::Perc,    { 9, 3, 7,10, 2, 8, 6, 9, 9, 3, 8,10, 4, 9, 7,10},    { 8, 2, 6,10, 1, 7, 4, 8, 8, 2, 7,10, 3, 8, 6,10},    0x8080u },
    // 31: 303 Accent 16 — acid formant-spike bassline with sharp staccato rests
    { 16, StepCurve::Chop,    {10, 0, 7,10, 0, 9, 0, 8,10, 6, 0,10, 8, 0, 9,10},    {10, 0, 5, 9, 0,10, 0, 6, 9, 4, 0,10, 7, 0, 8,10},    0x8200u },
    // 32: Trip-16 Fill — 3-beat rolling groove exploding into rapid turnaround whip
    { 16, StepCurve::Chop,    { 2, 9, 8, 9, 2, 9, 8,10, 2, 9, 8, 9,10, 9,10,10},    { 1, 7, 6, 8, 1, 7, 6, 9, 1, 8, 7, 8,10, 8, 9,10},    0x9000u },
    // 33: 5:16 Afro — 5-hit timeline bell cycle across 16 steps
    { 16, StepCurve::Perc,    {10, 2, 3, 9, 2, 3,10, 2, 3, 4, 9, 2, 3,10, 4, 6},    { 9, 2, 3, 8, 2, 3,10, 2, 3, 4, 8, 2, 3, 9, 4, 6},    0x8400u },
    // 34: 7:8 Balkan — 7-step 2+2+3 Aksak odd-meter ritual dance
    {  7, StepCurve::Perc,    {10, 4, 9, 4,10, 6, 8},                               { 9, 3, 8, 3,10, 5, 7},                               0x0040u },
    // 35: 9:16 Ritual — 9-hit dense Euclidean shamanic trance pulse
    { 16, StepCurve::Bounce,  {10, 4, 9, 8, 3,10, 6, 9, 4,10, 8, 3, 9, 6,10, 5},    { 9, 3, 8, 7, 2,10, 6, 8, 3, 9, 7, 2, 8, 7,10, 4},    0x8220u },
    // 36: DnB 2-Step — Amen / 2-step drum-and-bass sub & ghost-snap pocket
    { 16, StepCurve::Perc,    {10, 6, 0, 3, 0, 0, 8, 4, 0, 5,10, 7, 0, 3, 8, 5},    { 9, 5, 0, 2, 0, 0, 8, 3, 0, 4,10, 6, 0, 2, 9, 4},    0x4080u },
    // 37: Halftime Stomp — heavy halftime chest stomp with beat-3 vocal roar
    {  8, StepCurve::Bounce,  {10, 5, 2, 0,10, 8, 4, 7},                            { 8, 4, 1, 0,10, 9, 3, 6},                            0x0080u },
    // 38: AEIOU Sweep — smooth triangular A->E->I->O->U->O->I->E vocal arc
    {  8, StepCurve::Tide,    { 8, 8, 9, 9,10, 9, 9, 8},                            { 0, 3, 5, 8,10, 8, 5, 3},                            0x0000u },
    // 39: Talking Wah — speech-like Ya-Yo-Yi-Yu vocal syllable contour
    {  8, StepCurve::Bounce,  {10, 6, 9, 4,10, 7, 8, 5},                            { 1, 8, 5,10, 0, 9, 4, 7},                            0x0088u },
    // 40: Formant Ladder — 8-step ascending harmonic overtone staircase
    {  8, StepCurve::Chop,    { 8, 8, 9, 9, 9, 9,10,10},                            { 0, 1, 3, 4, 6, 7, 9,10},                            0x0080u },
    // 41: Stutter Gate — 16-step hard rhythmic trance-gate chopper
    { 16, StepCurve::Chop,    {10, 9, 0,10, 9, 0,10, 0,10, 9, 0,10, 0,10, 0,10},    { 8, 7, 0, 9, 7, 0,10, 0, 8, 7, 0, 9, 0,10, 0,10},    0x8000u },
    // 42: Swell-Drop 8 — 8-step reverse inhale crescendo into beat-8 vowel drop
    {  8, StepCurve::Reverse, { 2, 3, 4, 6, 7, 8, 9,10},                            { 1, 2, 3, 5, 6, 8, 9,10},                            0x0080u },
    // 43: Sniff Stutter — hyper-percussive quad inhale-chuff showcase
    {  8, StepCurve::Perc,    {10, 6, 9, 6,10, 7, 9, 7},                            { 9, 3, 8, 3,10, 4, 8, 4},                            0x00AAu },
    // 44: Ping-Pong Vow — alternating extreme A <-> U mouth-cavity bounce
    {  8, StepCurve::Bounce,  { 9, 9, 8, 9, 9,10, 8, 9},                            { 0,10, 1, 9, 2,10, 0, 8},                            0x0080u },
    // 45: Sub-to-Scream — dark U sub-floor snapping open into bright acid scream
    {  4, StepCurve::Perc,    { 8, 7, 7,10},                                        { 0, 1, 2,10},                                        0x0008u },
    // 46: Throat Mantra — 12-step ceremonial breath & overtone chant
    { 12, StepCurve::Tide,    {10, 7, 5, 3, 9, 6, 4, 2,10, 8, 6, 4},                { 2, 4, 6, 8, 3, 5, 7, 9, 1, 5, 8,10},                0x0808u },
    // 47: Laser Cascade — 8-step descending tongue-slap ricochet
    {  8, StepCurve::Perc,    {10, 9, 8, 7, 6, 5, 4, 3},                            {10, 9, 7, 6, 5, 4, 2, 1},                            0x0080u },
};

// ---------------------------------------------------------------------------
// 3-Band Parallel SVF Vocal Tract Formant Bank (100% wet, stereo F2/F3 spread)
// ---------------------------------------------------------------------------
class VocalTractFormants
{
public:
    void prepare(double sampleRate)
    {
        for (int i = 0; i < 3; ++i) {
            bands_[i].setSampleRate(sampleRate);
        }
        reset();
    }

    void reset()
    {
        for (int i = 0; i < 3; ++i) {
            bands_[i].reset();
        }
        lastMorph_ = -1.0f;
        lastFocus_ = -1.0f;
        lastF23Scale_ = -1.0f;
    }

    void update(float morph01, float focus01, float f23Scale = 1.0f) noexcept
    {
        const float m = mpc::clamp(morph01, 0.0f, 1.0f);
        const float f = mpc::clamp(focus01, 0.0f, 1.0f);
        const float s = mpc::clamp(f23Scale, 0.90f, 1.18f);
        if (std::fabs(m - lastMorph_) < 1.0e-3f
            && std::fabs(f - lastFocus_) < 1.0e-3f
            && std::fabs(s - lastF23Scale_) < 1.0e-4f) {
            return;
        }
        lastMorph_ = m;
        lastFocus_ = f;
        lastF23Scale_ = s;

        // Formant frequencies A -> E -> I -> O -> U
        static constexpr float kFormants[5][3] = {
            { 730.0f, 1090.0f, 2440.0f }, // A
            { 530.0f, 1840.0f, 2480.0f }, // E
            { 270.0f, 2290.0f, 3010.0f }, // I
            { 570.0f,  840.0f, 2410.0f }, // O
            { 300.0f,  870.0f, 2240.0f }, // U
        };

        const float pos = m * 4.0f;
        const int idx = mpc::clamp((int)pos, 0, 3);
        const float frac = pos - (float)idx;
        const float qRes = mpc::clamp(0.76f + f * 0.205f, 0.75f, 0.965f);
        // Normalize bandpass gain slightly as Q climbs so high Vowel Peak whistles without clipping
        gainComp_ = 1.05f - 0.36f * f;

        for (int k = 0; k < 3; ++k) {
            float fk = kFormants[idx][k] + (kFormants[idx + 1][k] - kFormants[idx][k]) * frac;
            if (k >= 1) fk *= s;
            bands_[k].set(fk, qRes);
        }
    }

    float process(float x) noexcept
    {
        const float f0 = bands_[0].process(x, SVF::Mode::Bandpass);
        const float f1 = bands_[1].process(x, SVF::Mode::Bandpass);
        const float f2 = bands_[2].process(x, SVF::Mode::Bandpass);
        return gainComp_ * 0.50f * (1.20f * f0 + 0.85f * f1 + 0.45f * f2);
    }

private:
    SVF bands_[3];
    float lastMorph_ = -1.0f;
    float lastFocus_ = -1.0f;
    float lastF23Scale_ = -1.0f;
    float gainComp_ = 0.88f;
};

// ---------------------------------------------------------------------------
// Stereo Acoustic Body / Canyon / Aether Space (>180 Hz high-passed)
// ---------------------------------------------------------------------------
class AetherSpace
{
public:
    void prepare(double sampleRate)
    {
        sr_ = (float)std::max(sampleRate, 1.0);
        const int maxSamples = (int)(sr_ * 0.12f) + 32;
        ap1_.prepare((int)(sr_ * 0.015f) + 16);
        ap2_.prepare((int)(sr_ * 0.020f) + 16);
        dlyL_.prepare(maxSamples);
        dlyR_.prepare(maxSamples);
        hpIn_.setCutoff(180.0f, sampleRate);
        dampL_.setCutoff(3200.0f, sampleRate);
        dampR_.setCutoff(3200.0f, sampleRate);
        modLfo_.setSampleRate(sampleRate);
        modLfo_.setSeed(0xAE74E2u);
        modLfo_.setFrequency(0.42f);
        reset();
    }

    void reset()
    {
        ap1_.reset();
        ap2_.reset();
        dlyL_.reset();
        dlyR_.reset();
        hpIn_.reset();
        dampL_.reset();
        dampR_.reset();
        modLfo_.reset();
        lastMode_ = -1;
        lastSize_ = -1.0f;
    }

    void configure(int mode, float size01) noexcept
    {
        if (mode == lastMode_ && std::fabs(size01 - lastSize_) < 1.0e-3f) return;
        lastMode_ = mode;
        lastSize_ = size01;

        const float sz = mpc::clamp(size01, 0.0f, 1.0f);
        if (mode == 1) {
            // Wood: tight resonant hollow timber & studio floor early reflections
            baseL_ = msToSamples(8.7f + 9.5f * sz, sr_);
            baseR_ = msToSamples(13.1f + 13.8f * sz, sr_);
            fb_ = 0.18f + 0.30f * sz;
            modDepth_ = 0.0f;
            dampL_.setCutoff(3400.0f - 900.0f * sz, sr_);
            dampR_.setCutoff(3200.0f - 900.0f * sz, sr_);
        } else if (mode == 2) {
            // Cave: sandstone canyon / ritual cave diffusion
            baseL_ = msToSamples(27.3f + 26.0f * sz, sr_);
            baseR_ = msToSamples(39.7f + 36.0f * sz, sr_);
            fb_ = 0.40f + 0.38f * sz;
            modDepth_ = msToSamples(0.18f, sr_);
            dampL_.setCutoff(2300.0f - 700.0f * sz, sr_);
            dampR_.setCutoff(2150.0f - 650.0f * sz, sr_);
        } else if (mode == 3) {
            // Aether: wide bioluminescent modulated forest-canopy space
            baseL_ = msToSamples(41.9f + 34.0f * sz, sr_);
            baseR_ = msToSamples(61.3f + 44.0f * sz, sr_);
            fb_ = 0.48f + 0.36f * sz;
            modDepth_ = msToSamples(0.95f, sr_);
            dampL_.setCutoff(4900.0f - 1100.0f * sz, sr_);
            dampR_.setCutoff(4700.0f - 1100.0f * sz, sr_);
        } else {
            fb_ = 0.0f;
            modDepth_ = 0.0f;
        }
    }

    void processFrame(int mode, float mix01, float& left, float& right) noexcept
    {
        if (mode <= 0 || mix01 <= 0.001f) return;

        const float monoIn = hpIn_.process(0.5f * (left + right));
        // 2-stage Schroeder input diffusion
        const float ap1Tap = ap1_.readInt(ap1Len());
        const float ap1In = monoIn + 0.45f * ap1Tap;
        ap1_.write(flushDenormal(ap1In));
        const float diff1 = ap1Tap - 0.45f * ap1In;

        const float ap2Tap = ap2_.readInt(ap2Len());
        const float ap2In = diff1 + 0.45f * ap2Tap;
        ap2_.write(flushDenormal(ap2In));
        const float diff2 = ap2Tap - 0.45f * ap2In;

        const float mod = (modDepth_ > 0.0f) ? (modLfo_.process() * modDepth_) : 0.0f;
        const float tapL = dampL_.process(dlyL_.readLinear(baseL_ + mod));
        const float tapR = dampR_.process(dlyR_.readLinear(baseR_ - mod * 0.83f));

        // Cross-coupled figure-8 stereo feedback tank
        dlyL_.write(flushDenormal(fastTanh(diff2 + tapR * fb_)));
        dlyR_.write(flushDenormal(fastTanh(diff2 * 0.92f - tapL * fb_)));

        const float wetGain = mix01 * 0.68f;
        left  += tapL * wetGain;
        right += tapR * wetGain;
    }

private:
    int ap1Len() const noexcept { return std::max(4, (int)(0.0047f * sr_)); }
    int ap2Len() const noexcept { return std::max(4, (int)(0.0079f * sr_)); }

    float sr_ = 44100.0f;
    DelayLine ap1_, ap2_, dlyL_, dlyR_;
    OnePoleHP hpIn_;
    OnePoleLP dampL_, dampR_;
    DriftLFO modLfo_;
    int lastMode_ = -1;
    float lastSize_ = -1.0f;
    float baseL_ = 400.0f, baseR_ = 600.0f, fb_ = 0.0f, modDepth_ = 0.0f;
};

// ---------------------------------------------------------------------------
// Stereo-Linked 2 ms Lookahead Brickwall Safety Limiter (-0.5 dBFS ceiling)
// ---------------------------------------------------------------------------
class SafetyLimiter
{
public:
    void prepare(double sampleRate)
    {
        const double sr = std::max(sampleRate, 1.0);
        lookahead_ = mpc::clamp((int)(0.002 * sr), 1, 256);
        bufL_.assign((size_t)(lookahead_ + 1), 0.0f);
        bufR_.assign((size_t)(lookahead_ + 1), 0.0f);
        ceilGain_ = dbToGain(-0.5f);
        // Match attack slew (~4*tau = 2.0 ms) to the lookahead window so gain reduction
        // reaches full depth right as a sharp transient exits the delay line (no pre-ducking).
        atkCoef_ = 1.0f - std::exp(-1.0f / (float(sr) * 0.00048f));
        relSlewCoef_ = 1.0f - std::exp(-1.0f / (float(sr) * 0.0040f));
        relCoef_ = std::exp(-1.0f / (float(sr) * 0.080f));
        reset();
    }

    void reset()
    {
        std::fill(bufL_.begin(), bufL_.end(), 0.0f);
        std::fill(bufR_.begin(), bufR_.end(), 0.0f);
        writeIdx_ = 0;
        holdTimer_ = 0;
        env_ = 0.0f;
        nextPeak_ = 0.0f;
        smoothedGR_ = 1.0f;
    }

    void processFrame(float& left, float& right) noexcept
    {
        if (bufL_.empty()) return;
        const int len = (int)bufL_.size();
        bufL_[writeIdx_] = left;
        bufR_[writeIdx_] = right;
        const int rIdx = (writeIdx_ + 1) % len;
        const float dL = bufL_[rIdx];
        const float dR = bufR_[rIdx];
        writeIdx_ = rIdx;

        const float absPeak = std::max(std::fabs(left), std::fabs(right));
        if (absPeak >= env_) {
            env_ = absPeak;
            holdTimer_ = lookahead_;
            nextPeak_ = 0.0f;
        } else if (holdTimer_ > 0) {
            if (absPeak > nextPeak_) nextPeak_ = absPeak;
            if (--holdTimer_ == 0) {
                env_ = std::max(nextPeak_, absPeak + relCoef_ * (env_ - absPeak));
                nextPeak_ = 0.0f;
            }
        } else {
            env_ = absPeak + relCoef_ * (env_ - absPeak);
        }
        if (env_ < 1.0e-6f) env_ = 0.0f;

        const float targetGR = (env_ > ceilGain_ && env_ > 1.0e-5f) ? (ceilGain_ / env_) : 1.0f;
        const float slewCoef = (targetGR < smoothedGR_) ? atkCoef_ : relSlewCoef_;
        smoothedGR_ += slewCoef * (targetGR - smoothedGR_);
        if (std::isnan(smoothedGR_) || std::isinf(smoothedGR_)) smoothedGR_ = 1.0f;

        left = dL * smoothedGR_;
        right = dR * smoothedGR_;
        const float outPeak = std::max(std::fabs(left), std::fabs(right));
        if (outPeak > ceilGain_) {
            const float catchGain = ceilGain_ / outPeak;
            left *= catchGain;
            right *= catchGain;
            smoothedGR_ *= catchGain;
        }
    }

private:
    std::vector<float> bufL_, bufR_;
    int lookahead_ = 88;
    int writeIdx_ = 0;
    int holdTimer_ = 0;
    float env_ = 0.0f;
    float nextPeak_ = 0.0f;
    float smoothedGR_ = 1.0f;
    float ceilGain_ = 0.944f;
    float atkCoef_ = 0.034f;
    float relSlewCoef_ = 0.0056f;
    float relCoef_ = 0.9997f;
};

} // namespace

// ---------------------------------------------------------------------------
// Didje MPC Plugin Instrument
// ---------------------------------------------------------------------------
class Didje : public mpc::Plugin
{
public:
    enum Params {
        // Indices 0..11 are permanent v1.0 IDs & order (Param 0 host-nudge safe)
        kOutGain = 0,
        kVowelMorph,
        kBreathGrowl,
        kWobbleRate,
        kWobbleDepth,
        kDroneTune,
        kBoreDamp,
        kTootBlend,
        kGlide,
        kBodyWidth,
        kAttack,
        kRelease,
        // v1.2 Aether Expansion (appended cleanly at 12..31)
        kPhrasePat,
        kPocketOffs,
        kSniffChuff,
        kTongueSnap,
        kBoreModel,
        kSubWeight,
        kTootHarm,
        kThroatGrowl,
        kThroatTune,
        kVowelPeak,
        kLipDrive,
        kSpaceType,
        kSpaceMix,
        kSpaceSize,
        kWoodDrift,
        kVelExpr,
        kDecay,
        kSustain,
        kVizBreath,
        kVizVowel,
        // v1.3 Pattern Playhead Telemetry (appended at 32)
        kVizStep,
        // v1.4 OPx4-Style Sample Layer (appended at 33..38)
        kSampleSlot,
        kSampleMix,
        kSampleRoute,
        kSampleMode,
        kSamplePitch,
        kSampleTune,
        kNumParams
    };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Didje";
        i.vendor = "PhilippeBack";
        i.uniqueId = MPC_FOURCC('D', 'd', 'j', '1');
        i.version = 1400;
        i.isInstrument = true;
        i.numInputs = 0;
        i.numOutputs = 2;
        i.wantsMidi = true;
        return i;
    }

    Didje() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;

        // 0..11: v1.0 Core Parameters (permanent indices & IDs)
        addParam(floatParam("out_gain",     "Out Gain",     -24.0f,   6.0f,  -3.0f, "dB", 1));
        addParam(floatParam("vowel_morph",  "Vowel Morph",    0.0f, 100.0f,  30.0f, "%",  0));
        addParam(floatParam("breath_growl", "Breath Growl",   0.0f, 100.0f,  35.0f, "%",  0));
        addParam(choiceParam("wobble_rate", "Wobble Rate",
                             {"1/2", "1/4", "1/4D", "1/8", "1/8D", "1/8T", "1/16", "1/16T", "1/16D"}, 3));
        addParam(floatParam("wobble_depth", "Wobble Depth",   0.0f, 100.0f,  45.0f, "%",  0));
        addParam(floatParam("drone_tune",   "Drone Tune",   -24.0f,  24.0f,   0.0f, "st", 1));
        addParam(floatParam("bore_damp",    "Bore Damp",      0.0f, 100.0f,  40.0f, "%",  0));
        addParam(floatParam("toot_blend",   "Toot / Overb",   0.0f, 100.0f,  35.0f, "%",  0));
        addParam(floatParam("glide",        "Glide",          0.0f, 200.0f,  20.0f, "ms", 0));
        addParam(floatParam("body_width",   "Body Width",     0.0f, 100.0f,  45.0f, "%",  0));
        addParam(floatParam("amp_attack",   "Attack",         2.0f, 250.0f,  18.0f, "ms", 0));
        addParam(floatParam("amp_release",  "Release",       20.0f, 450.0f, 140.0f, "ms", 0));

        // 12..15: Circular-Breathing Phrasing Engine (indices 0..23 frozen; 24..47 appended)
        addParam(choiceParam("phrase_pat", "Phrase Pat", {
            "Pulse", "Aether Digiri", "Wakata Roll", "Inhale Sniff",
            "Triplet Whip", "Psy Gallop", "Trip-Hop Sway", "3:4 Polyrhythm",
            "5:8 Euclidean", "7:16 Shaman", "Double Tongue", "Cheek Bounce",
            "Dingo Call", "Kookaburra", "Sub Throb", "Acid Squelch",
            "Neuro Chop", "Dub Offbeat", "Broken Beat", "Didje Roll 16",
            "Breath Tide", "Reverse Suck", "Step Arp Vow", "Chaos Drift",
            "Yidaki Dhirrl", "Double Sniff", "Offbeat Pump", "Rolling 16T",
            "Goa 3-3-2", "Techno Rumble", "Hardgroove", "303 Accent 16",
            "Trip-16 Fill", "5:16 Afro", "7:8 Balkan", "9:16 Ritual",
            "DnB 2-Step", "Halftime Stomp", "AEIOU Sweep", "Talking Wah",
            "Formant Ladder", "Stutter Gate", "Swell-Drop 8", "Sniff Stutter",
            "Ping-Pong Vow", "Sub-to-Scream", "Throat Mantra", "Laser Cascade"
        }, 0));
        addParam(floatParam("phrase_pocket", "Pocket Offs", -50.0f,  50.0f,   0.0f, "%",  0));
        addParam(floatParam("sniff_accent",  "Sniff Chuff",   0.0f, 100.0f,  25.0f, "%",  0));
        addParam(floatParam("tongue_snap",   "Tongue Snap",   0.0f, 100.0f,  30.0f, "%",  0));

        // 16..22: Conical Bore, Sub-Harmonic Weight, Throat Singing & Lip Drive
        addParam(choiceParam("bore_shape",   "Bore Model",  {"Eucalypt", "Cylinder", "Bell Horn", "Deep Log"}, 0));
        addParam(floatParam("sub_weight",    "Sub Weight",    0.0f, 100.0f,  35.0f, "%",  0));
        addParam(choiceParam("toot_mode",    "Toot Harm",   {"10th", "11th", "12th", "2nd Hoot"}, 1));
        addParam(floatParam("throat_voice",  "Throat Growl",  0.0f, 100.0f,   0.0f, "%",  0));
        addParam(choiceParam("throat_mode",   "Throat Tune", {"Sub 0.5x", "Unison", "Fifth", "Bark"}, 0));
        addParam(floatParam("formant_res",   "Vowel Peak",    0.0f, 100.0f,  45.0f, "%",  0));
        addParam(floatParam("harm_grit",     "Lip Drive",     0.0f, 100.0f,  35.0f, "%",  0));

        // 23..29: Acoustic Space, Organic Drift, Velocity & Full ADSR
        addParam(choiceParam("space_mode",   "Space Type",  {"Dry", "Wood", "Cave", "Aether"}, 0));
        addParam(floatParam("space_mix",     "Space Mix",     0.0f, 100.0f,   0.0f, "%",  0));
        addParam(floatParam("space_decay",   "Space Size",    0.0f, 100.0f,  45.0f, "%",  0));
        addParam(floatParam("drift_amt",     "Wood Drift",    0.0f, 100.0f,  35.0f, "%",  0));
        addParam(floatParam("vel_sens",      "Vel Expr",      0.0f, 100.0f,  55.0f, "%",  0));
        addParam(floatParam("amp_decay",     "Decay",        20.0f,1500.0f, 180.0f, "ms", 0, 0.55f));
        addParam(floatParam("amp_sustain",   "Sustain",       0.0f, 100.0f, 100.0f, "%",  0));

        // 30..32: Read-only live UI telemetry (non-automatable)
        Param vb = floatParam("viz_breath", "Viz Breath", 0.0f, 1.0f, 0.0f, "", 2);
        vb.automatable = false;
        addParam(vb);

        Param vv = floatParam("viz_vowel", "Viz Vowel", 0.0f, 1.0f, 0.0f, "", 2);
        vv.automatable = false;
        addParam(vv);

        Param vs = floatParam("viz_step", "Viz Step", 0.0f, 16.0f, 0.0f, "", 0);
        vs.automatable = false;
        addParam(vs);

        // 33..38: OPx4-Style Sample Layer (v1.4.0)
        addParam(choiceParam("sample_slot", "Sample Slot", {
            "Off",
            "Slot 1", "Slot 2", "Slot 3", "Slot 4",
            "Slot 5", "Slot 6", "Slot 7", "Slot 8",
            "Slot 9", "Slot 10", "Slot 11", "Slot 12",
            "Slot 13", "Slot 14", "Slot 15", "Slot 16"
        }, 0));
        addParam(floatParam("sample_mix", "Sample Mix", 0.0f, 100.0f, 0.0f, "%", 0));
        addParam(choiceParam("sample_route", "Sample Route", {"Exciter", "Layer"}, 0));
        addParam(choiceParam("sample_mode", "Sample Mode", {"One-Shot", "Loop", "Step-Trig"}, 0));
        addParam(choiceParam("sample_pitch", "Sample Pitch", {"Fixed", "Track"}, 0));
        addParam(floatParam("sample_tune", "Sample Tune", -24.0f, 24.0f, 0.0f, "st", 1));

        if (numParams() != kNumParams) mpc::log("Didje: parameter count mismatch");

        addBuiltInPrograms();
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        sr_ = std::max(sampleRate, 1.0);

        pulseOsc_.setSampleRate(sr_);
        pulseOsc_.setWave(Wave::Square);
        sawOsc_.setSampleRate(sr_);
        sawOsc_.setWave(Wave::Saw);
        reedSine_.setSampleRate(sr_);
        subOsc_.setSampleRate(sr_);
        throatOsc_.setSampleRate(sr_);
        tootOsc_.setSampleRate(sr_);

        driftLfo_.setSampleRate(sr_);
        driftLfo_.setSeed(0xD1D3Eu);
        driftLfo_.setFrequency(0.85f);

        chaosLfo_.setSampleRate(sr_);
        chaosLfo_.setSeed(0xAE11F9u);
        chaosLfo_.setFrequency(1.65f);

        breathFilter_.setSampleRate(sr_);
        breathFilter_.set(1100.0f, 0.35f);
        sniffFilter_.setSampleRate(sr_);
        sniffFilter_.set(2350.0f, 0.58f);
        slapFilter_.setSampleRate(sr_);
        slapFilter_.set(1350.0f, 0.72f);

        boreDelay_.prepare((int)(sr_ / 18.0) + 16);
        boreDampLp_.setCutoff(2200.0f, sr_);
        subLp_.setCutoff(160.0f, sr_);
        subTrigLp_.setCutoff(120.0f, sr_);
        wobbleSlew_.setCutoff(40.0f, sr_);
        boreDcBlocker_.setCutoff(20.0f, sr_);
        excDcBlocker_.prepare(sr_, 20.0f);
        sampleHp_.setCutoff(60.0f, sr_);
        smpFadeInc_ = 1.0f / std::max(1.0f, (float)(0.0025 * sr_));
        smpExcReleaseInc_ = 1.0f / std::max(1.0f, (float)(0.025 * sr_));

        formantsL_.prepare(sr_);
        formantsR_.prepare(sr_);
        space_.prepare(sr_);
        limiter_.prepare(sr_);
        ampEnv_.setSampleRate(sr_);

        envAtkCoef_ = std::exp(-1.0f / (float(sr_) * 0.008f));
        envRelCoef_ = std::exp(-1.0f / (float(sr_) * 0.110f));
        tootDecayCoef_ = std::exp(-1.0f / (float(sr_) * 0.115f));
        slapPitchDecayCoef_ = std::exp(-1.0f / (float(sr_) * 0.024f)); // ~24 ms mouth-cavity pitch thump
        slapClickDecayCoef_ = std::exp(-1.0f / (float(sr_) * 0.012f)); // ~12 ms resonant hardwood palate knock
        barkDecayCoef_ = std::exp(-1.0f / (float(sr_) * 0.092f));
        boreLinAtkCoef_ = 1.0f - std::exp(-1.0f / (float(sr_) * 0.0006f));
        boreLinRelCoef_ = std::exp(-1.0f / (float(sr_) * 0.0060f));
        subPllSlewCoef_ = 1.0f - std::exp(-1.0f / (float(sr_) * 0.0200f));

        noteSmoother_.setTime(20.0f, sr_);
        outGainSmoother_.setTime(15.0f, sr_);
        vowelSmoother_.setTime(20.0f, sr_);
        breathSmoother_.setTime(20.0f, sr_);
        lipDriveSmoother_.setTime(15.0f, sr_);
        tootSmoother_.setTime(20.0f, sr_);
        throatSmoother_.setTime(20.0f, sr_);
        subSmoother_.setTime(20.0f, sr_);
        spaceMixSmoother_.setTime(25.0f, sr_);
        sampleMixSmoother_.setTime(15.0f, sr_);
        polyAtSmoother_.setTime(55.0f, sr_);
        controllers_.prepare(sr_, 15.0f);

        if (!samplesLoaded_) {
            loadSampleBank();
        }

        reset();
    }

    void reset() override
    {
        heldCount_ = 0;
        currentNote_ = -1;
        sustainDown_ = false;
        rawPolyAt_ = 0.0f;
        rawChanAt_ = 0.0f;
        atHoldoffSamples_ = 0;
        velNorm_ = 0.8f;
        pitchBendSt_ = 0.0f;
        tootTransient_ = 0.0f;
        slapPitchEnv_ = 0.0f;
        slapClickEnv_ = 0.0f;
        barkTransient_ = 0.0f;
        bodyEnv_ = 0.0f;
        phraseCursor_ = 0.0;
        lastStepIdx_ = -1;
        prevStepPhase_ = 1.0f;
        const int initWobble = mpc::clamp(getInt(kWobbleRate), 0, 8);
        activeWobbleIdx_ = initWobble;
        pendingWobbleIdx_ = initWobble;
        wobbleDebounceSamples_ = 0;
        suppressNextStepSlap_ = false;

        pulseOsc_.resetPhase();
        sawOsc_.resetPhase(0.17f);
        reedSine_.resetPhase();
        subOsc_.resetPhase();
        throatOsc_.resetPhase();
        tootOsc_.resetPhase();
        driftLfo_.reset();
        chaosLfo_.reset();
        breathFilter_.reset();
        sniffFilter_.reset();
        slapFilter_.reset();
        boreDelay_.reset();
        boreDampLp_.reset();
        subLp_.reset();
        subTrigLp_.reset();
        wobbleSlew_.reset();
        boreDcBlocker_.reset();
        excDcBlocker_.reset();
        sampleHp_.reset();
        formantsL_.reset();
        formantsR_.reset();
        space_.reset();
        limiter_.reset();
        ampEnv_.reset();
        controllers_.reset();

        const float initLipDrive01 = get(kLipDrive) * 0.01f;
        const float initEdge = mpc::clamp((initLipDrive01 - 0.20f) * 1.25f, 0.0f, 1.0f);
        const float initEdgeSq = initEdge * initEdge;
        postDrive_ = 1.0f + 2.4f * initEdgeSq;
        postComp_ = 1.0f / ((1.0f + 1.05f * initEdgeSq) * (0.88f + 0.36f * initLipDrive01));

        snapBoreDelay_ = true;
        forceCtrlUpdate_ = true;
        boreHalfPeriodSamples_ = 300.0f;
        boreDelayInc_ = 0.0f;
        boreLinMix_ = 0.0f;
        curBorePeriodSamples_ = 600.0f;
        prevSubTrig_ = 0.0f;
        subPosPeak_ = 0.0f;
        subNegPeak_ = 0.0f;
        subEdgeSamples_ = 0;
        subPhaseOffset_ = 0.0f;
        subPhaseRemaining_ = 0.0f;

        noteSmoother_.snap(38.0f);
        outGainSmoother_.snap(dbToGain(get(kOutGain)));
        vowelSmoother_.snap(get(kVowelMorph) * 0.01f);
        breathSmoother_.snap(get(kBreathGrowl) * 0.01f);
        lipDriveSmoother_.snap(get(kLipDrive) * 0.01f);
        tootSmoother_.snap(get(kTootBlend) * 0.01f);
        throatSmoother_.snap(get(kThroatGrowl) * 0.01f);
        subSmoother_.snap(get(kSubWeight) * 0.01f);
        spaceMixSmoother_.snap(get(kSpaceMix) * 0.01f);
        sampleMixSmoother_.snap(get(kSampleMix) * 0.01f);
        polyAtSmoother_.snap(0.0f);

        smpPlayPos_ = 0.0;
        smpRateInc_ = 1.0;
        smpPlaying_ = false;
        smpFadeEnv_ = 1.0f;
        smpExcEnv_ = 0.0f;
        lastSmpSlot_ = mpc::clamp(getInt(kSampleSlot), 0, kMaxSampleSlots);

        blocksSinceReset_ = 0;
        samplesSinceNotify_ = 0;
        lastSentBreathViz_ = -1.0f;
        lastSentVowelViz_ = -1.0f;
        lastSentStepViz_ = -1;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 1) return;

        float* outL = ctx.outputs[0];
        float* outR = (ctx.numOutputs > 1 && ctx.outputs[1]) ? ctx.outputs[1] : nullptr;

        outGainSmoother_.setTarget(dbToGain(get(kOutGain)));
        vowelSmoother_.setTarget(get(kVowelMorph) * 0.01f);
        breathSmoother_.setTarget(get(kBreathGrowl) * 0.01f);
        lipDriveSmoother_.setTarget(get(kLipDrive) * 0.01f);
        tootSmoother_.setTarget(get(kTootBlend) * 0.01f);
        throatSmoother_.setTarget(get(kThroatGrowl) * 0.01f);
        subSmoother_.setTarget(get(kSubWeight) * 0.01f);
        spaceMixSmoother_.setTarget(get(kSpaceMix) * 0.01f);
        sampleMixSmoother_.setTarget(get(kSampleMix) * 0.01f);

        const int smpSlot = mpc::clamp(getInt(kSampleSlot), 0, kMaxSampleSlots);
        const int smpRoute = mpc::clamp(getInt(kSampleRoute), 0, 1);
        const int smpMode = mpc::clamp(getInt(kSampleMode), 0, 2);
        const bool smpTrack = (getInt(kSamplePitch) != 0);
        const float smpTuneSt = mpc::clamp(get(kSampleTune), -24.0f, 24.0f);
        if (smpSlot != lastSmpSlot_) {
            lastSmpSlot_ = smpSlot;
            smpPlayPos_ = 0.0;
            smpFadeEnv_ = 0.0f;
            smpPlaying_ = (smpSlot > 0 && smpSlot <= (int)sampleBank_.size() && ampEnv_.isActive());
            forceCtrlUpdate_ = true;
        }

        const float tuneSt = get(kDroneTune);
        const float wobbleDepth01 = get(kWobbleDepth) * 0.01f;
        const float boreDamp01 = get(kBoreDamp) * 0.01f;
        const float width01 = get(kBodyWidth) * 0.01f;
        const float glideMs = get(kGlide);

        const int phraseIdx = mpc::clamp(getInt(kPhrasePat), 0, kNumPhrases - 1);
        const PhraseDef& phrase = kPhrases[phraseIdx];
        const float pocketOffs = get(kPocketOffs) * 0.01f; // -0.50 .. +0.50 step
        const float sniffAmt01 = get(kSniffChuff) * 0.01f;
        const float snapAmt01 = get(kTongueSnap) * 0.01f;

        const int boreModel = mpc::clamp(getInt(kBoreModel), 0, 3);
        const int tootMode = mpc::clamp(getInt(kTootHarm), 0, 3);
        const int throatMode = mpc::clamp(getInt(kThroatTune), 0, 3);
        const float vowelPeak01 = get(kVowelPeak) * 0.01f;
        // Tongue Snap controls phrase contour slew from 12 Hz liquid tide (0%) up to 420 Hz razor snap (100%)
        wobbleSlew_.setCutoff(12.0f + 410.0f * snapAmt01 * snapAmt01, sr_);

        const int spaceMode = mpc::clamp(getInt(kSpaceType), 0, 3);
        const float spaceSize01 = get(kSpaceSize) * 0.01f;
        const float driftAmt01 = get(kWoodDrift) * 0.01f;
        const float velExpr01 = get(kVelExpr) * 0.01f;

        noteSmoother_.setTime(std::max(1.0f, glideMs), sr_);
        ampEnv_.set(get(kAttack), get(kDecay), get(kSustain) * 0.01f, get(kRelease));
        space_.configure(spaceMode, spaceSize01);

        // Bore geometry tuning: Eucalypt (0), Cylinder (1), Bell Horn (2), Deep Log (3)
        float dampScale = 1.0f;
        float fbOffset = 0.0f;
        float flareAsym = 0.10f; // conical even-harmonic reflection warmth
        float subModelScale = 1.0f;
        if (boreModel == 1) {        // Cylinder: pure odd harmonics
            flareAsym = 0.0f;
            dampScale = 0.95f;
        } else if (boreModel == 2) { // Bell Horn: bright flared agave/horn projection
            flareAsym = 0.20f;
            dampScale = 1.42f;
            fbOffset = 0.05f;
            subModelScale = 0.88f;
        } else if (boreModel == 3) { // Deep Log: thick-walled ironbark chest resonance
            flareAsym = 0.08f;
            dampScale = 0.68f;
            fbOffset = 0.04f;
            subModelScale = 1.22f;
        }

        const float dampHz = mpc::clamp(6500.0f * std::pow(0.0846f, boreDamp01) * dampScale, 320.0f, 11000.0f);
        boreDampLp_.setCutoff(dampHz, sr_);
        const float boreFbGain = clamp((0.64f - 0.20f * boreDamp01) + fbOffset, 0.42f, 0.72f);

        // Overblow harmonic ratios: 10th (2.52x), 11th (2.670x), 12th (3.00x), 2nd Hoot (4.757x)
        static constexpr float kTootRatios[4] = { 2.520f, 2.670f, 3.000f, 4.757f };
        const float tootRatio = kTootRatios[tootMode];

        // Stereo decorrelation: shift F2/F3 on R channel by +3%..+5% (0% when width01 == 0)
        const float rShift = (width01 < 0.1f)
            ? (width01 * 10.0f * 0.03f)
            : (0.03f + (width01 - 0.1f) * (0.02f / 0.9f));
        const float f23ScaleR = 1.0f + rShift;

        // Tempo-synced phrase clock (1 step per wobbleBeats; PPQ-locked when playing)
        // 45 ms Q-Link debounce skips interim divisions during encoder sweeps while feeling instant on touch.
        static constexpr float kWobbleBeats[9] = {
            2.0f, 1.0f, 1.5f, 0.5f, 0.75f, 0.3333333f, 0.25f, 0.1666667f, 0.375f
        };
        const int rawWobbleIdx = mpc::clamp(getInt(kWobbleRate), 0, 8);
        if (blocksSinceReset_ <= 4 || !ampEnv_.isActive()) {
            activeWobbleIdx_ = rawWobbleIdx;
            pendingWobbleIdx_ = rawWobbleIdx;
            wobbleDebounceSamples_ = 0;
        } else {
            if (rawWobbleIdx != pendingWobbleIdx_) {
                pendingWobbleIdx_ = rawWobbleIdx;
                wobbleDebounceSamples_ = (int)(0.045 * sr_);
            }
            if (pendingWobbleIdx_ != activeWobbleIdx_) {
                wobbleDebounceSamples_ -= n;
                if (wobbleDebounceSamples_ <= 0) {
                    activeWobbleIdx_ = pendingWobbleIdx_;
                    suppressNextStepSlap_ = true;
                }
            }
        }
        const float stepBeats = kWobbleBeats[activeWobbleIdx_];
        const double bpm = (ctx.transport.bpm > 20.0) ? ctx.transport.bpm : 120.0;
        const double stepsPerSample = (bpm / (60.0 * sr_)) / (double)stepBeats;
        if (ctx.transport.playing && ctx.transport.ppqValid) {
            const double lenD = (double)phrase.length;
            double p = std::fmod((ctx.transport.ppqPos / (double)stepBeats) - (double)pocketOffs, lenD);
            if (p < 0.0) p += lenD;
            phraseCursor_ = p;
        }

        int midiIdx = 0;
        int ctrlRemaining = 0;
        float blockPeakBreath = 0.0f;
        float lastMorphViz = get(kVowelMorph) * 0.01f;
        int lastDisplayStep16 = 0;

        for (int s = 0; s < n; ++s) {
            while (midiIdx < ctx.numMidiEvents && ctx.midi[midiIdx].sampleOffset <= s) {
                handleMidi(ctx.midi[midiIdx++], glideMs, velExpr01, ctx.transport.playing, pocketOffs, phrase.length);
            }
            if (forceCtrlUpdate_) {
                ctrlRemaining = 0;
                forceCtrlUpdate_ = false;
            }

            controllers_.tick();
            float shapedAtTarget = 0.0f;
            if (atHoldoffSamples_ > 0) {
                --atHoldoffSamples_;
            } else if (heldCount_ > 0) {
                // MPC FSR pads produce ~30..65 pressure under normal resting finger weight regardless of velocity curve.
                // A 32% deadzone + cubic (u^3) taper + 80 ms post-strike guard keeps resting notes pure and progressive.
                const float rawAt = std::max(rawPolyAt_, rawChanAt_);
                const float uAt = mpc::clamp((rawAt - 0.32f) * (1.0f / 0.68f), 0.0f, 1.0f);
                shapedAtTarget = uAt * uAt * uAt;
            }
            polyAtSmoother_.setTarget(shapedAtTarget);
            const float at = polyAtSmoother_.process();
            const float outGain = outGainSmoother_.process();
            const float baseVowel = vowelSmoother_.process();
            const float baseBreath = breathSmoother_.process();
            const float lipDrive01 = lipDriveSmoother_.process();
            const float baseToot = tootSmoother_.process();
            const float throatAmt = mpc::clamp(throatSmoother_.process() + 0.12f * at, 0.0f, 1.0f);
            const float subWeight = subSmoother_.process();
            const float spaceMix = spaceMixSmoother_.process();
            const float smpMix = sampleMixSmoother_.process();
            const float effWobbleDepth = mpc::clamp(wobbleDepth01 + 0.16f * at * (1.0f - 0.50f * wobbleDepth01), 0.0f, 1.0f);
            const float effLipDrive = mpc::clamp(lipDrive01 + 0.14f * at * (1.0f - 0.70f * lipDrive01), 0.0f, 1.0f);

            const float amp = ampEnv_.process();
            if (!ampEnv_.isActive()) {
                tootTransient_ = 0.0f;
                slapPitchEnv_ = 0.0f;
                slapClickEnv_ = 0.0f;
                barkTransient_ = 0.0f;
                smpPlaying_ = false;
                smpPlayPos_ = 0.0;
                smpExcEnv_ = 0.0f;
                boreDelayInc_ = 0.0f;
                boreLinMix_ = 0.0f;
                snapBoreDelay_ = true;
                subPhaseRemaining_ = 0.0f;
                bodyEnv_ *= 0.99f;
                boreDelay_.write(0.0f);
                float L = 0.0f, R = 0.0f;
                space_.processFrame(spaceMode, spaceMix, L, R);
                if (std::fabs(L) < 1.0e-5f) L = 0.0f;
                if (std::fabs(R) < 1.0e-5f) R = 0.0f;
                limiter_.processFrame(L, R);
                outL[s] = L;
                if (outR) outR[s] = R;
                continue;
            }

            // Advance circular-breathing phrase cursor (beat-phase-preserving wrap on live pattern jumps)
            const int patLen = (int)phrase.length;
            if (phraseCursor_ >= (double)patLen || phraseCursor_ < 0.0) {
                phraseCursor_ = std::fmod(phraseCursor_, (double)patLen);
                if (phraseCursor_ < 0.0) phraseCursor_ += (double)patLen;
            }
            int stepIdx = (int)phraseCursor_;
            if (stepIdx >= patLen) stepIdx = 0;
            const float stepPhase = (float)(phraseCursor_ - std::floor(phraseCursor_));
            // Snap playhead LED to actual pattern steps (4-step -> 1/5/9/13, 8-step -> 1/3/5/7/9/11/13/15, 16-step -> 1..16)
            // so the MPC's ~30 Hz UI stays dead-on aligned with audio accents at 1/8, 1/16 and 1/16D.
            lastDisplayStep16 = (patLen == 1)
                ? (1 + mpc::clamp((int)(stepPhase * 4.0f), 0, 3) * 4)
                : (1 + mpc::clamp((stepIdx * 16) / patLen, 0, 15));
            phraseCursor_ += stepsPerSample;
            if (phraseCursor_ >= (double)patLen) phraseCursor_ -= (double)patLen;

            const float stepAcc = (float)phrase.accent[stepIdx] * 0.1f;
            const float stepVow = (float)phrase.vowel[stepIdx] * 0.1f;
            const bool isSniffStep = ((phrase.sniffMask >> stepIdx) & 1u) != 0u;

            // Detect every step boundary (including single-step Pulse wraps where stepIdx stays 0!)
            bool stepWrapped = (stepIdx != lastStepIdx_) || (stepPhase < prevStepPhase_ - 0.35f);
            prevStepPhase_ = stepPhase;
            lastStepIdx_ = stepIdx;
            if (suppressNextStepSlap_) {
                stepWrapped = false;
                suppressNextStepSlap_ = false;
            }
            if (stepWrapped && effWobbleDepth > 0.04f && stepAcc >= 0.65f) {
                const float trigAmt = stepAcc * effWobbleDepth;
                slapPitchEnv_ = std::max(slapPitchEnv_, snapAmt01 * trigAmt * 0.85f);
                slapClickEnv_ = std::max(slapClickEnv_, snapAmt01 * trigAmt * 0.90f);
                if (slapPitchEnv_ > 0.015f) {
                    boreLinMix_ = 1.0f;
                    ctrlRemaining = 0;
                }
                if (throatMode == 3) {
                    barkTransient_ = std::max(barkTransient_, trigAmt * 0.75f);
                }
                if (smpMode == 2 && smpSlot > 0 && smpSlot <= (int)sampleBank_.size()) {
                    smpPlayPos_ = 0.0;
                    smpPlaying_ = true;
                    smpFadeEnv_ = 0.0f;
                }
            }

            const float rawShape = evalStepShape(phrase.curve, stepPhase, snapAmt01);
            const float chaosMod = (phraseIdx == 23) ? (0.5f + 0.5f * chaosLfo_.process()) : 1.0f;
            const float wobbleEnv = wobbleSlew_.process(rawShape * stepAcc * chaosMod);
            const float sniffEnv = (isSniffStep && stepPhase < 0.48f)
                ? (4.0f * (stepPhase / 0.48f) * (1.0f - (stepPhase / 0.48f)))
                : 0.0f;

            const float glideNote = noteSmoother_.process();
            const float drift = driftLfo_.process() * (driftAmt01 / 0.35f);
            slapPitchEnv_ *= slapPitchDecayCoef_;
            slapClickEnv_ *= slapClickDecayCoef_;

            // Fast 4-sample control update during active tongue-slap pitch sweep (16-sample otherwise),
            // paired with per-sample linear ramping of boreHalfPeriodSamples_ for zero zipper noise.
            if (ctrlRemaining <= 0) {
                const int nextCtrlSpan = std::max(1, std::min((slapPitchEnv_ > 0.005f) ? 4 : 16, n - s));
                ctrlRemaining = nextCtrlSpan;

                const float pitchSnapSt = slapPitchEnv_ * 11.0f; // up to +11 st intra-oral pressure thump
                const float rawHz = mpc::noteToHz(glideNote + tuneSt + pitchBendSt_ + pitchSnapSt);
                const float droneHz = mpc::clamp(rawHz * (1.0f + drift * 0.0023f), 24.0f, 580.0f);
                curBorePeriodSamples_ = (float)sr_ / droneHz;
                const float targetBoreDelay = std::max(2.0f, 0.5f * curBorePeriodSamples_);
                if (snapBoreDelay_) {
                    boreHalfPeriodSamples_ = targetBoreDelay;
                    boreDelayInc_ = 0.0f;
                    snapBoreDelay_ = false;
                } else {
                    boreDelayInc_ = (targetBoreDelay - boreHalfPeriodSamples_) / (float)nextCtrlSpan;
                }

                pulseOsc_.setFrequency(droneHz);
                sawOsc_.setFrequency(droneHz);
                reedSine_.setFrequency(droneHz);
                subOsc_.setFrequency(droneHz * 0.5f);
                curPulsePw_ = mpc::clamp(0.10f + 0.032f * mpc::clamp(drift, -1.2f, 1.2f), 0.06f, 0.14f);
                pulseOsc_.setPulseWidth(curPulsePw_);

                // Vocal-cord throat oscillator tuning
                float throatHz = droneHz * 0.5f;
                if (throatMode == 1)      throatHz = droneHz * 1.006f + 0.45f;
                else if (throatMode == 2) throatHz = droneHz * 1.498f;
                else if (throatMode == 3) throatHz = droneHz * (0.96f + 1.35f * barkTransient_);
                throatOsc_.setFrequency(mpc::clamp(throatHz, 18.0f, 2400.0f));

                tootOsc_.setFrequency(mpc::clamp(droneHz * tootRatio, 40.0f, 3400.0f));
                slapFilter_.set(680.0f + 1650.0f * slapClickEnv_, 0.66f + 0.18f * snapAmt01);

                // Hoist post-formant drive & reciprocal loudness compensation to control rate
                const float ctrlEdge = mpc::clamp((effLipDrive - 0.20f) * 1.25f, 0.0f, 1.0f);
                const float ctrlEdgeSq = ctrlEdge * ctrlEdge;
                postDrive_ = 1.0f + 2.4f * ctrlEdgeSq;
                postComp_ = 1.0f / ((1.0f + 1.05f * ctrlEdgeSq) * (0.88f + 0.36f * effLipDrive));

                // Formant sweep: manual base + phrase vowel throw + tongue-slap vowel whip + sniff pinch + CC1/AT
                // Gentle +0.10 AT vowel warmth and headroom-scaled +0.06 formant Q avoid 3 kHz 'I' / high-Q whistling.
                const float exprBoost = 0.35f * controllers_.modWheel() + 0.10f * at;
                const float phraseThrow = effWobbleDepth * (0.68f * wobbleEnv * (0.35f + 0.65f * stepVow) + 0.18f * bodyEnv_);
                const float slapWhip = slapPitchEnv_ * 0.42f;
                const float sniffPinch = sniffEnv * sniffAmt01 * effWobbleDepth * 0.22f;
                const float morphPos = mpc::clamp(baseVowel + phraseThrow + slapWhip + sniffPinch + exprBoost, 0.0f, 1.0f);
                const float focus = mpc::clamp(0.15f + 0.78f * vowelPeak01 + 0.12f * baseBreath + 0.06f * at * (1.0f - vowelPeak01), 0.0f, 1.0f);
                formantsL_.update(morphPos, focus, 1.0f);
                formantsR_.update(morphPos, focus, f23ScaleR);
                lastMorphViz = morphPos;

                // Control-rate Sample Layer pitch increment (zero std::pow per sample)
                if (smpSlot > 0 && smpSlot <= (int)sampleBank_.size()) {
                    const auto& clip = sampleBank_[(size_t)(smpSlot - 1)];
                    const double semi = smpTrack ? (double)(glideNote + smpTuneSt - 36.0f) : (double)smpTuneSt;
                    const double pitchRatio = std::pow(2.0, semi / 12.0);
                    smpRateInc_ = mpc::clamp((clip.sampleRate / sr_) * pitchRatio, 0.0625, 16.0);
                }
            }

            // Sample Layer playback engine (early-exit zero overhead when Off or Mix == 0)
            const bool smpSlotValid = (smpSlot > 0 && smpSlot <= (int)sampleBank_.size());
            float sampleOut = 0.0f;
            if (smpSlotValid && smpMix > 0.001f && smpPlaying_) {
                const auto& clip = sampleBank_[(size_t)(smpSlot - 1)];
                const size_t len = clip.data.size();
                if (len > 1) {
                    const size_t idx0 = (size_t)smpPlayPos_;
                    if (idx0 < len) {
                        const size_t idx1 = (idx0 + 1 < len) ? (idx0 + 1) : ((smpMode == 1) ? 0 : idx0);
                        const float frac = (float)(smpPlayPos_ - (double)idx0);
                        sampleOut = (clip.data[idx0] + frac * (clip.data[idx1] - clip.data[idx0])) * smpFadeEnv_;
                        if (smpFadeEnv_ < 1.0f) smpFadeEnv_ = std::min(1.0f, smpFadeEnv_ + smpFadeInc_);
                    }
                    smpPlayPos_ += smpRateInc_;
                    if (smpPlayPos_ >= (double)len) {
                        if (smpMode == 1) {
                            while (smpPlayPos_ >= (double)len) smpPlayPos_ -= (double)len;
                        } else {
                            smpPlaying_ = false;
                        }
                    }
                }
            }
            if (smpRoute == 0 && smpSlotValid && smpPlaying_ && smpMix > 0.001f) {
                if (smpExcEnv_ < 1.0f) smpExcEnv_ = std::min(1.0f, smpExcEnv_ + smpFadeInc_);
            } else if (smpExcEnv_ > 0.0f) {
                smpExcEnv_ = std::max(0.0f, smpExcEnv_ - smpExcReleaseInc_);
            }

            // Stage 1: Lip-Reed & Throat Exciter
            // Lip Drive morphs continuously from soft rounded flute-wood sine (0%) -> eucalyptus pulse/saw (35%) -> wavefolded brassy snarl (100%)
            const float breathAmt = mpc::clamp(baseBreath + 0.20f * at * (1.0f - 0.50f * baseBreath), 0.0f, 1.0f);
            const float dcFreePulse = pulseOsc_.process() - (2.0f * curPulsePw_ - 1.0f);
            const float sawSig = sawOsc_.process();
            const float sineSig = reedSine_.process();
            const float softBlend = mpc::clamp(1.0f - effLipDrive * 1.65f, 0.0f, 1.0f);
            const float edgeBlend = mpc::clamp((effLipDrive - 0.20f) * 1.25f, 0.0f, 1.0f);
            float rawExc = softBlend * (0.80f * sineSig + 0.20f * dcFreePulse)
                         + (1.0f - softBlend) * (0.56f * dcFreePulse + 0.44f * sawSig);

            if (smpRoute == 0 && smpMix > 0.001f && smpExcEnv_ > 0.0f) {
                // Cap Exciter blend at 90% and fade out after one-shot end (or Off slot)
                // so the bore always retains lip-reed excitation and never dies mid-note.
                const float excMix = std::min(smpMix, 0.90f) * smpExcEnv_;
                const float excSample = fastTanh(sampleOut * 1.8f);
                rawExc = (1.0f - excMix) * rawExc + excMix * excSample;
            }

            // Sung vocal-cord throat modulation (AM + harmonic growl sidebands into the lips)
            barkTransient_ *= barkDecayCoef_;
            if (throatAmt > 0.001f) {
                const float voxWave = fastTanh(throatOsc_.process() * 1.6f);
                const float barkBoost = (throatMode == 3) ? (0.55f + 0.75f * barkTransient_) : 1.0f;
                const float modAmt = mpc::clamp(throatAmt * barkBoost, 0.0f, 1.15f);
                rawExc = rawExc * (1.0f - 0.38f * modAmt + 0.78f * modAmt * voxWave) + 0.24f * modAmt * voxWave;
            }

            const float whiteOrPink = pink_.process();
            const float breathNz = breathFilter_.process(whiteOrPink, SVF::Mode::Bandpass) * (0.08f + 0.52f * breathAmt);
            const float sniffNz = sniffFilter_.process(whiteOrPink, SVF::Mode::Bandpass) * (sniffEnv * sniffAmt01 * (0.25f + 0.65f * effWobbleDepth));

            // Continuous-slope asymmetric lip saturation + high-drive sinusoidal wavefolder
            const float driveGain = 0.72f + 2.65f * effLipDrive + 0.60f * breathAmt + 0.32f * effWobbleDepth * wobbleEnv;
            const float u = (rawExc + breathNz + sniffNz) * driveGain;
            const float tanhCore = fastTanh(u + (0.10f + 0.26f * effLipDrive) * u * u);
            const float folded = fastSin01(0.25f + u * (0.18f + 0.52f * edgeBlend));
            const float exciter = excDcBlocker_.process((1.0f - 0.52f * edgeBlend) * tanhCore + (0.64f * edgeBlend) * folded);

            // Physical hardwood palate "TOK / TA-KA" click + bore knock transient (soft-clipped for headroom)
            const float rawClick = slapClickEnv_ * (1.5f * dcFreePulse + 2.0f * whiteOrPink);
            const float woodKnock = fastTanh(slapFilter_.process(rawClick, SVF::Mode::Bandpass) * 1.6f) * 0.68f;

            // Stage 2: 1D Closed-Open / Conical Waveguide Bore
            // Smooth per-sample delay ramping + crossfade to readLinear during fast Tongue-Slap / glide sweeps
            // prevents 1st-order allpass integer-boundary state chirps inside the feedback loop.
            boreHalfPeriodSamples_ += boreDelayInc_;
            --ctrlRemaining;
            if (slapPitchEnv_ > 0.005f || std::fabs(boreDelayInc_) > 0.025f) {
                boreLinMix_ += boreLinAtkCoef_ * (1.0f - boreLinMix_);
            } else {
                boreLinMix_ *= boreLinRelCoef_;
                if (boreLinMix_ < 1.0e-4f) boreLinMix_ = 0.0f;
            }
            float boreTap = boreDelay_.readAllpass(boreHalfPeriodSamples_);
            if (boreLinMix_ > 0.0f) {
                const float tapLin = boreDelay_.readLinear(boreHalfPeriodSamples_);
                boreTap += boreLinMix_ * (tapLin - boreTap);
            }
            // Apply wood damping outside the feedback loop so its phase delay never detunes the bore.
            const float loopSample = fastTanh((exciter * 0.45f + woodKnock * 0.55f)
                                              - boreTap * boreFbGain
                                              + flareAsym * boreTap * boreTap);
            boreDelay_.write(loopSample);
            const float damped = boreDampLp_.process(boreTap);

            const float boreOut = boreDcBlocker_.process(0.38f * exciter + 0.72f * damped + 0.38f * woodKnock);

            // Stage 3: Post-bore Overblow Toot & 160 Hz Mono Sub / 100% Wet Stereo Formants
            tootTransient_ *= tootDecayCoef_;
            const float velScale = 1.0f - velExpr01 + velExpr01 * velNorm_;
            const float tootAt = at * baseToot * 0.15f;
            const float tootAmt = mpc::clamp(baseToot * 0.45f + tootTransient_ * velScale * (0.25f + 0.85f * baseToot) + tootAt, 0.0f, 1.0f);
            const float tootSat = fastTanh(tootOsc_.process() * (1.25f + 0.75f * tootAmt)) * tootAmt * 0.52f;
            const float droneDuck = 1.0f - 0.35f * mpc::clamp(tootTransient_ * (0.2f + 0.8f * baseToot) + 0.4f * tootAt, 0.0f, 1.0f);
            const float boreDucked = boreOut * droneDuck;

            const float boreAbs = std::fabs(boreDucked);
            bodyEnv_ = (boreAbs > bodyEnv_)
                ? (envAtkCoef_ * (bodyEnv_ - boreAbs) + boreAbs)
                : (envRelCoef_ * (bodyEnv_ - boreAbs) + boreAbs);

            // Sub-bass split: strictly mono center + zero-crossing PLL phase-locked -1 Oct reinforcement
            const float subSplit = subLp_.process(boreDucked);
            const float trigSig = subTrigLp_.process(subSplit);
            ++subEdgeSamples_;
            if (trigSig > subPosPeak_) subPosPeak_ = trigSig;
            if (trigSig < subNegPeak_) subNegPeak_ = trigSig;
            const int minSubEdge = std::max(8, (int)(0.65f * curBorePeriodSamples_));
            if (prevSubTrig_ <= 0.0f && trigSig > 0.0f && subEdgeSamples_ >= minSubEdge
                && (subPosPeak_ - subNegPeak_) > 2.0e-3f) {
                const float p = wrapPhase(subOsc_.phase() + subPhaseOffset_);
                // Symmetric modulo-0.5 cycle phase error keeps positive and negative sub-octave
                // half-cycles equal in duration (zero DC offset even under strong bore asymmetry).
                const float modHalf = p - 0.5f * std::floor(p * 2.0f);
                const float err = (modHalf > 0.25f) ? (modHalf - 0.5f) : modHalf;
                subPhaseRemaining_ = mpc::clamp(-0.25f * err, -0.12f, 0.12f);
                subEdgeSamples_ = 0;
                subPosPeak_ = 0.0f;
                subNegPeak_ = 0.0f;
            } else if (subEdgeSamples_ > minSubEdge * 3) {
                subPhaseRemaining_ *= 0.995f;
            }
            prevSubTrig_ = trigSig;
            const float dSubPhi = subPhaseRemaining_ * subPllSlewCoef_;
            subPhaseOffset_ = wrapPhase(subPhaseOffset_ + dSubPhi);
            subPhaseRemaining_ -= dSubPhi;

            const float subOct = subOsc_.process(subPhaseOffset_) * (0.36f * std::max(0.0f, subWeight - 0.25f)) * droneDuck;
            const float subGain = (0.78f + 0.95f * subWeight) * subModelScale;
            const float subMono = subSplit * subGain + subOct;

            // Feed upper harmonics + direct lip-buzz edge (+ optional Layer sample) through pre-formant saturator
            const float sampleLayerSig = (smpRoute == 1 && smpMix > 0.001f)
                ? (sampleHp_.process(sampleOut) * smpMix * 1.25f)
                : 0.0f;
            const float buzzRaw = (boreDucked - subSplit) * (0.76f + 0.55f * effLipDrive)
                                + (0.32f * edgeBlend) * exciter
                                + sampleLayerSig;
            const float preFormDrive = 1.0f + 3.2f * effLipDrive * effLipDrive;
            const float buzzShaped = (preFormDrive > 1.02f) ? (fastTanh(buzzRaw * preFormDrive) * (1.0f + 0.35f * effLipDrive)) : buzzRaw;
            const float rawFormL = formantsL_.process(buzzShaped);
            const float rawFormR = formantsR_.process(buzzShaped);
            const float formantsOutL = fastTanh(rawFormL * postDrive_) * postComp_;
            const float formantsOutR = fastTanh(rawFormR * postDrive_) * postComp_;

            // Tongue Snap deepens rhythmic mouth-occlusion between strokes and snaps open on accents
            const float snapGate = 1.0f - (effWobbleDepth * snapAmt01 * 0.58f * (1.0f - wobbleEnv));
            const float puffGain = snapGate * (1.0f + effWobbleDepth * 0.24f * (wobbleEnv - 0.25f)) + 0.22f * slapPitchEnv_;
            const float snapClickDirect = woodKnock * 0.46f;
            const float vocalL = (subMono + formantsOutL * 1.42f) * puffGain + tootSat + snapClickDirect;
            const float vocalR = (subMono + formantsOutR * 1.42f) * puffGain + tootSat + snapClickDirect;

            // Stage 4: ADSR Contour, Aftertouch Presence Swell, Stereo Acoustic Space, Out Gain & Safety Limiter
            const float ampVel = (1.0f - 0.48f * velExpr01) + 0.48f * velExpr01 * velNorm_;
            const float gainScale = 0.86f * amp * ampVel * (1.0f + 0.12f * at) * outGain;
            float L = vocalL * gainScale;
            float R = vocalR * gainScale;

            space_.processFrame(spaceMode, spaceMix, L, R);
            limiter_.processFrame(L, R);
            if (std::isnan(L) || std::isinf(L)) L = 0.0f;
            if (std::isnan(R) || std::isinf(R)) R = 0.0f;
            outL[s] = L;
            if (outR) outR[s] = R;

            const float breathVizInst = mpc::clamp(0.55f * bodyEnv_ * 2.2f + 0.45f * effWobbleDepth * wobbleEnv, 0.0f, 1.0f);
            if (breathVizInst > blockPeakBreath) blockPeakBreath = breathVizInst;
        }

        while (midiIdx < ctx.numMidiEvents) {
            handleMidi(ctx.midi[midiIdx++], glideMs, velExpr01, ctx.transport.playing, pocketOffs, phrase.length);
        }

        // Preset sync & throttled UI visualizer telemetry (guarded after state-load settle)
        if (++blocksSinceReset_ > 4) {
            if (currentProgram_ != lastProgram_) {
                lastProgram_ = currentProgram_;
                requestDisplayUpdate();
                for (int i = 0; i < kNumParams; ++i) {
                    if (param(i).automatable) {
                        notifyHostParameterChanged(i);
                    }
                }
            }

            const float breathViz = ampEnv_.isActive() ? blockPeakBreath : 0.0f;
            const float vowelViz = ampEnv_.isActive() ? lastMorphViz : (get(kVowelMorph) * 0.01f);
            const int stepViz = ampEnv_.isActive() ? lastDisplayStep16 : 0;
            set(kVizBreath, breathViz);
            set(kVizVowel, vowelViz);
            set(kVizStep, (float)stepViz);

            if (stepViz != lastSentStepViz_) {
                lastSentStepViz_ = stepViz;
                notifyHostParameterChanged(kVizStep);
            }

            samplesSinceNotify_ += n;
            const int notifyInterval = std::max(128, (int)(sr_ / 30.0));
            if (samplesSinceNotify_ >= notifyInterval) {
                samplesSinceNotify_ = 0;
                if (std::fabs(breathViz - lastSentBreathViz_) > 0.008f) {
                    lastSentBreathViz_ = breathViz;
                    notifyHostParameterChanged(kVizBreath);
                }
                if (std::fabs(vowelViz - lastSentVowelViz_) > 0.008f) {
                    lastSentVowelViz_ = vowelViz;
                    notifyHostParameterChanged(kVizVowel);
                }
            }
        }
    }

private:
    static constexpr int kMaxHeld = 16;
    static constexpr int kMaxSampleSlots = 16;
    static constexpr size_t kMaxFramesPerSlot = 720000u;  // 15 s @ 48 kHz (~2.88 MB)
    static constexpr size_t kMaxTotalFrames = 8388608u;   // 32 MB total across all slots

    struct SampleSlot {
        std::string name;         // Filename stem (for diagnostics)
        std::vector<float> data;  // Mono-summed, peak-normalized to -1.0 dBFS
        double sampleRate = 44100.0;
        bool valid = false;
    };

    static bool hasWavExtension(const std::string& fn)
    {
        if (fn.size() < 4) return false;
        const size_t n = fn.size();
        return fn[n - 4] == '.'
            && std::tolower((unsigned char)fn[n - 3]) == 'w'
            && std::tolower((unsigned char)fn[n - 2]) == 'a'
            && std::tolower((unsigned char)fn[n - 1]) == 'v';
    }

    // Deterministic WAV bank loader (non-RT; called once from prepare()).
    void loadSampleBank()
    {
        samplesLoaded_ = true;
        sampleBank_.clear();

        const std::string dir = mpc::contentFolder() + "/Samples";
        std::vector<std::string> files;

#if defined(_WIN32)
        const std::string pattern = dir + "/*";
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
                const std::string fn(fd.cFileName);
                if (!fn.empty() && fn[0] != '.' && hasWavExtension(fn)) {
                    files.push_back(fn);
                }
            } while (FindNextFileA(h, &fd) != 0);
            FindClose(h);
        }
#else
        if (DIR* d = opendir(dir.c_str())) {
            while (struct dirent* ent = readdir(d)) {
                const std::string fn(ent->d_name);
                if (!fn.empty() && fn[0] != '.' && hasWavExtension(fn)) {
                    files.push_back(fn);
                }
            }
            closedir(d);
        }
#endif

        std::sort(files.begin(), files.end());

        size_t totalFrames = 0;
        for (const auto& fn : files) {
            if ((int)sampleBank_.size() >= kMaxSampleSlots) break;

            ::dsp::WavData w;
            if (!::dsp::loadWav(dir + "/" + fn, w)) continue;
            if (w.numFrames() < 2 || w.sampleRate <= 0.0 || w.numChannels() < 1) continue;

            const size_t frames = std::min(w.numFrames(), kMaxFramesPerSlot);
            if (totalFrames + frames > kMaxTotalFrames) break;

            SampleSlot slot;
            slot.name = fn.substr(0, fn.size() - 4);
            slot.sampleRate = w.sampleRate;
            slot.data.resize(frames);

            const int numCh = w.numChannels();
            const float invCh = 1.0f / (float)numCh;
            float maxAbs = 0.0f;
            for (size_t i = 0; i < frames; ++i) {
                float sum = 0.0f;
                for (int c = 0; c < numCh; ++c) {
                    sum += w.channels[(size_t)c][i];
                }
                const float v = sum * invCh;
                slot.data[i] = v;
                const float a = std::fabs(v);
                if (a > maxAbs) maxAbs = a;
            }
            if (maxAbs > 1.0e-4f) {
                const float scale = 0.89125f / maxAbs; // -1.0 dBFS target
                for (size_t i = 0; i < frames; ++i) {
                    slot.data[i] *= scale;
                }
            }

            slot.valid = true;
            totalFrames += frames;
            sampleBank_.push_back(std::move(slot));
        }
    }

    static inline float evalStepShape(StepCurve curve, float p, float snap01) noexcept
    {
        switch (curve) {
            case StepCurve::Perc: {
                const float atk = 0.20f - 0.14f * snap01; // 20% -> 6% fast tongue snap
                if (p < atk) {
                    const float t = p / atk;
                    return t * t * (3.0f - 2.0f * t);
                }
                const float d = (1.0f - p) / (1.0f - atk);
                const float d2 = d * d;
                return d2 * ((1.0f - 0.55f * snap01) + 0.55f * snap01 * d);
            }
            case StepCurve::Bounce: {
                const float s = fastSin01(0.5f * p); // 0 -> 1 -> 0 arch
                return mpc::clamp(s * (0.75f + 0.25f * s), 0.0f, 1.0f);
            }
            case StepCurve::Chop: {
                const float gateLen = 0.72f - 0.34f * snap01;
                if (p < 0.05f) return p * 20.0f;
                if (p < gateLen) return 1.0f;
                if (p < gateLen + 0.10f) return 1.0f - (p - gateLen) * 10.0f;
                return 0.0f;
            }
            case StepCurve::Tide: {
                // Smooth asymmetric inhale/exhale tide
                if (p < 0.62f) {
                    const float t = p * (1.0f / 0.62f);
                    return t * t * (3.0f - 2.0f * t);
                }
                const float d = (1.0f - p) * (1.0f / 0.38f);
                return d * d * (3.0f - 2.0f * d);
            }
            case StepCurve::Reverse:
            default: {
                if (p < 0.90f) {
                    const float t = p * (1.0f / 0.90f);
                    return t * t * (0.65f + 0.35f * t);
                }
                const float d = (1.0f - p) * 10.0f;
                return d * d;
            }
        }
    }

    void handleMidi(const mpc::MidiEvent& ev, float glideMs, float velExpr01,
                    bool transportPlaying, float pocketOffs, uint8_t patLen) noexcept
    {
        if (ev.isNoteOn()) {
            const int note = ev.note();
            const float vel = mpc::clamp((float)ev.velocity() / 127.0f, 0.05f, 1.0f);
            const bool wasHeld = (heldCount_ > 0);
            const bool freshAttack = (!wasHeld && !ampEnv_.isActive());

            removeHeld(note);
            if (heldCount_ < kMaxHeld) {
                heldNotes_[heldCount_++] = note;
            } else {
                for (int i = 1; i < kMaxHeld; ++i) heldNotes_[i - 1] = heldNotes_[i];
                heldNotes_[kMaxHeld - 1] = note;
            }

            rawPolyAt_ = 0.0f;
            if (freshAttack) {
                rawChanAt_ = 0.0f;
            }
            atHoldoffSamples_ = (int)(0.080 * sr_);
            currentNote_ = note;
            velNorm_ = vel;
            if (freshAttack || glideMs <= 1.0f) {
                noteSmoother_.snap((float)note);
                if (freshAttack) {
                    pulseOsc_.resetPhase();
                    sawOsc_.resetPhase(0.17f);
                    reedSine_.resetPhase();
                    subOsc_.resetPhase();
                    throatOsc_.resetPhase();
                    tootOsc_.resetPhase();
                    boreDcBlocker_.reset();
                    excDcBlocker_.reset();
                    subTrigLp_.reset();
                    snapBoreDelay_ = true;
                    prevSubTrig_ = 0.0f;
                    subPosPeak_ = 0.0f;
                    subNegPeak_ = 0.0f;
                    subEdgeSamples_ = 0;
                    subPhaseOffset_ = 0.0f;
                    subPhaseRemaining_ = 0.0f;
                    smpPlayPos_ = 0.0;
                    smpFadeEnv_ = 0.0f;
                    smpExcEnv_ = 0.0f;
                    const int slotIdx = mpc::clamp(getInt(kSampleSlot), 0, kMaxSampleSlots);
                    smpPlaying_ = (slotIdx > 0 && slotIdx <= (int)sampleBank_.size());
                    if (!transportPlaying) {
                        double p = std::fmod(-(double)pocketOffs, (double)patLen);
                        if (p < 0.0) p += (double)patLen;
                        phraseCursor_ = p;
                        lastStepIdx_ = -1;
                        prevStepPhase_ = 1.0f;
                    }
                }
            } else {
                noteSmoother_.setTarget((float)note);
            }

            const float hitStrength = (1.0f - velExpr01) * 0.65f + velExpr01 * vel;
            const float snap01 = get(kTongueSnap) * 0.01f;
            tootTransient_ = std::max(tootTransient_, hitStrength);
            slapPitchEnv_ = std::max(slapPitchEnv_, hitStrength * snap01);
            slapClickEnv_ = std::max(slapClickEnv_, hitStrength * snap01);
            if (slapPitchEnv_ > 0.015f) boreLinMix_ = 1.0f;
            barkTransient_ = std::max(barkTransient_, hitStrength);
            forceCtrlUpdate_ = true;
            if (!wasHeld) {
                ampEnv_.noteOn();
            }
        } else if (ev.isNoteOff()) {
            removeHeld(ev.note());
            if (heldCount_ > 0) {
                currentNote_ = heldNotes_[heldCount_ - 1];
                noteSmoother_.setTarget((float)currentNote_);
                rawPolyAt_ = 0.0f;
                forceCtrlUpdate_ = true;
            } else if (!sustainDown_) {
                rawPolyAt_ = 0.0f;
                rawChanAt_ = 0.0f;
                ampEnv_.noteOff();
            } else {
                rawPolyAt_ = 0.0f;
                rawChanAt_ = 0.0f;
            }
        } else if (ev.isAllNotesOff()) {
            heldCount_ = 0;
            sustainDown_ = false;
            rawPolyAt_ = 0.0f;
            rawChanAt_ = 0.0f;
            ampEnv_.noteOff();
        } else if (ev.isPitchBend()) {
            pitchBendSt_ = ((float)ev.pitchBend() / 8192.0f) * 2.0f;
            forceCtrlUpdate_ = true;
        } else if (ev.status() == 0xA0) {
            // Polyphonic Key Pressure (0xA0): native default on MPC standalone pads
            if (ev.data[1] == currentNote_ || heldCount_ <= 1) {
                rawPolyAt_ = (float)ev.data[2] / 127.0f;
            }
        } else if (ev.isAftertouch()) {
            rawChanAt_ = (float)ev.data[1] / 127.0f;
        } else {
            if (ev.isController()) {
                const int ccNum = ev.controller();
                if (ccNum == 64) {
                    const bool wasDown = sustainDown_;
                    sustainDown_ = (ev.controllerValue() >= 64);
                    if (wasDown && !sustainDown_ && heldCount_ == 0) {
                        rawPolyAt_ = 0.0f;
                        rawChanAt_ = 0.0f;
                        ampEnv_.noteOff();
                    }
                } else if (ccNum == 121) {
                    sustainDown_ = false;
                    rawPolyAt_ = 0.0f;
                    rawChanAt_ = 0.0f;
                }
            }
            controllers_.handle(ev);
        }
    }

    void removeHeld(int note) noexcept
    {
        for (int i = 0; i < heldCount_; ++i) {
            if (heldNotes_[i] == note) {
                for (int j = i + 1; j < heldCount_; ++j) heldNotes_[j - 1] = heldNotes_[j];
                --heldCount_;
                return;
            }
        }
    }

    void addPreset(const char* name, std::initializer_list<std::pair<int, float>> overrides)
    {
        std::vector<float> v((size_t)numParams());
        for (int i = 0; i < numParams(); ++i) v[(size_t)i] = param(i).def;
        for (const auto& o : overrides) {
            if (o.first >= 0 && o.first < numParams()) v[(size_t)o.first] = o.second;
        }
        addProgram(name, std::move(v));
    }

    void addBuiltInPrograms()
    {
        // =====================================================================
        // BANK 1: CORE & FOUNDATIONS (0..7)
        // =====================================================================
        addPreset("Init Eucalyptus", {});

        addPreset("Earth Drone", {
            {kVowelMorph, 26.0f}, {kBreathGrowl, 32.0f}, {kWobbleRate, 3.0f}, {kWobbleDepth, 42.0f},
            {kBoreDamp, 44.0f}, {kSubWeight, 45.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 18.0f}
        });

        addPreset("Aether Digiridood", {
            {kVowelMorph, 34.0f}, {kBreathGrowl, 42.0f}, {kWobbleRate, 6.0f}, {kWobbleDepth, 68.0f},
            {kPhrasePat, 1.0f}, {kSniffChuff, 58.0f}, {kTongueSnap, 62.0f}, {kBoreDamp, 32.0f},
            {kSubWeight, 48.0f}, {kTootBlend, 42.0f}, {kVowelPeak, 58.0f}, {kBodyWidth, 62.0f},
            {kSpaceType, 1.0f}, {kSpaceMix, 22.0f}
        });

        addPreset("Hollow Eucalyptus", {
            {kVowelMorph, 68.0f}, {kBreathGrowl, 24.0f}, {kWobbleRate, 1.0f}, {kWobbleDepth, 36.0f},
            {kPhrasePat, 20.0f}, {kBoreDamp, 68.0f}, {kBoreModel, 3.0f}, {kTootBlend, 18.0f},
            {kTootHarm, 0.0f}, {kAttack, 42.0f}, {kRelease, 220.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 28.0f}
        });

        addPreset("Overblow Toot", {
            {kVowelMorph, 20.0f}, {kBreathGrowl, 38.0f}, {kWobbleRate, 6.0f}, {kWobbleDepth, 38.0f},
            {kPhrasePat, 2.0f}, {kTongueSnap, 68.0f}, {kBoreDamp, 18.0f}, {kTootBlend, 82.0f},
            {kTootHarm, 1.0f}, {kGlide, 12.0f}, {kAttack, 5.0f}
        });

        addPreset("Psy Acid Didge", {
            {kOutGain, -5.0f}, {kVowelMorph, 42.0f}, {kBreathGrowl, 55.0f}, {kWobbleRate, 7.0f},
            {kWobbleDepth, 76.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 15.0f}, {kTongueSnap, 70.0f},
            {kBoreDamp, 24.0f}, {kSubWeight, 55.0f}, {kVowelPeak, 82.0f}, {kLipDrive, 62.0f}, {kBodyWidth, 65.0f}
        });

        addPreset("Campfire Ironbark", {
            {kVowelMorph, 48.0f}, {kBreathGrowl, 36.0f}, {kWobbleRate, 3.0f}, {kWobbleDepth, 46.0f},
            {kPhrasePat, 2.0f}, {kBoreModel, 3.0f}, {kBoreDamp, 56.0f}, {kSubWeight, 52.0f},
            {kWoodDrift, 78.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 32.0f}, {kSpaceSize, 42.0f}
        });

        addPreset("Pure Sub Cylinder", {
            {kVowelMorph, 78.0f}, {kBreathGrowl, 18.0f}, {kWobbleRate, 1.0f}, {kWobbleDepth, 25.0f},
            {kBoreModel, 1.0f}, {kBoreDamp, 62.0f}, {kSubWeight, 78.0f}, {kTootBlend, 12.0f},
            {kTootHarm, 2.0f}, {kLipDrive, 24.0f}, {kBodyWidth, 25.0f}
        });

        // =====================================================================
        // BANK 2: AETH: — AETHER ELF SIGNATURE GROOVES & TRIP-HOP (8..19)
        // =====================================================================
        addPreset("AETH: Forest Bounce", {
            {kVowelMorph, 28.0f}, {kBreathGrowl, 38.0f}, {kWobbleRate, 4.0f}, {kWobbleDepth, 72.0f},
            {kPhrasePat, 1.0f}, {kSniffChuff, 64.0f}, {kTongueSnap, 58.0f}, {kBoreDamp, 30.0f},
            {kSubWeight, 46.0f}, {kTootBlend, 36.0f}, {kTootHarm, 0.0f}, {kVowelPeak, 62.0f},
            {kSpaceType, 3.0f}, {kSpaceMix, 28.0f}, {kSpaceSize, 52.0f}, {kBodyWidth, 68.0f}
        });

        addPreset("AETH: Elf Wakata", {
            {kVowelMorph, 22.0f}, {kBreathGrowl, 44.0f}, {kWobbleRate, 6.0f}, {kWobbleDepth, 76.0f},
            {kPhrasePat, 2.0f}, {kSniffChuff, 72.0f}, {kTongueSnap, 75.0f}, {kBoreDamp, 26.0f},
            {kSubWeight, 44.0f}, {kVowelPeak, 66.0f}, {kLipDrive, 46.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 24.0f}
        });

        addPreset("AETH: Trip-Hop Mist", {
            {kVowelMorph, 56.0f}, {kBreathGrowl, 48.0f}, {kWobbleRate, 3.0f}, {kWobbleDepth, 58.0f},
            {kPhrasePat, 6.0f}, {kPocketOffs, 14.0f}, {kSniffChuff, 45.0f}, {kBoreModel, 3.0f},
            {kBoreDamp, 52.0f}, {kSubWeight, 62.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 36.0f}, {kSpaceSize, 58.0f}
        });

        addPreset("AETH: Sniff & Whip", {
            {kVowelMorph, 18.0f}, {kBreathGrowl, 52.0f}, {kWobbleRate, 6.0f}, {kWobbleDepth, 82.0f},
            {kPhrasePat, 3.0f}, {kSniffChuff, 88.0f}, {kTongueSnap, 78.0f}, {kVowelPeak, 74.0f},
            {kBoreDamp, 22.0f}, {kTootBlend, 45.0f}, {kBodyWidth, 64.0f}
        });

        addPreset("AETH: Canopy Dub", {
            {kOutGain, -3.5f}, {kVowelMorph, 62.0f}, {kBreathGrowl, 34.0f}, {kWobbleRate, 3.0f},
            {kWobbleDepth, 68.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 17.0f}, {kSniffChuff, 50.0f},
            {kBoreDamp, 48.0f}, {kSubWeight, 74.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 42.0f}, {kSpaceSize, 66.0f}
        });

        addPreset("AETH: Pixie Stutter", {
            {kVowelMorph, 26.0f}, {kBreathGrowl, 36.0f}, {kWobbleRate, 7.0f}, {kWobbleDepth, 78.0f},
            {kPhrasePat, 10.0f}, {kTongueSnap, 84.0f}, {kSniffChuff, 55.0f}, {kBoreModel, 2.0f},
            {kBoreDamp, 20.0f}, {kVowelPeak, 70.0f}, {kSpaceType, 3.0f}, {kSpaceMix, 26.0f}
        });

        addPreset("AETH: Mossy Sub Roll", {
            {kOutGain, -3.5f}, {kVowelMorph, 38.0f}, {kBreathGrowl, 35.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 70.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 19.0f}, {kTongueSnap, 60.0f},
            {kBoreModel, 3.0f}, {kBoreDamp, 44.0f}, {kSubWeight, 72.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 20.0f}
        });

        addPreset("AETH: Cheeky Triplet", {
            {kVowelMorph, 30.0f}, {kBreathGrowl, 40.0f}, {kWobbleRate, 5.0f}, {kWobbleDepth, 74.0f},
            {kPhrasePat, 4.0f}, {kTongueSnap, 64.0f}, {kSniffChuff, 52.0f}, {kVowelPeak, 65.0f},
            {kTootBlend, 48.0f}, {kTootHarm, 0.0f}, {kBodyWidth, 58.0f}
        });

        addPreset("AETH: Bristol Dusk", {
            {kVowelMorph, 52.0f}, {kBreathGrowl, 44.0f}, {kWobbleRate, 6.0f}, {kWobbleDepth, 56.0f},
            {kPhrasePat, 18.0f}, {kPocketOffs, 12.0f}, {kThroatGrowl, 28.0f}, {kThroatTune, 1.0f},
            {kBoreDamp, 50.0f}, {kSubWeight, 60.0f}, {kGlide, 48.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 34.0f}
        });

        addPreset("AETH: Sunlit Bell", {
            {kVowelMorph, 14.0f}, {kBreathGrowl, 30.0f}, {kWobbleRate, 4.0f}, {kWobbleDepth, 54.0f},
            {kPhrasePat, 11.0f}, {kBoreModel, 2.0f}, {kBoreDamp, 18.0f}, {kTootBlend, 62.0f},
            {kTootHarm, 0.0f}, {kVowelPeak, 54.0f}, {kSpaceType, 3.0f}, {kSpaceMix, 32.0f}
        });

        addPreset("AETH: Moonlit Tide", {
            {kVowelMorph, 44.0f}, {kBreathGrowl, 32.0f}, {kWobbleRate, 0.0f}, {kWobbleDepth, 64.0f},
            {kPhrasePat, 20.0f}, {kSniffChuff, 40.0f}, {kBoreDamp, 46.0f}, {kSubWeight, 54.0f},
            {kAttack, 65.0f}, {kRelease, 290.0f}, {kSpaceType, 3.0f}, {kSpaceMix, 48.0f}, {kSpaceSize, 72.0f}
        });

        addPreset("AETH: Digiri Master", {
            {kOutGain, -3.5f}, {kVowelMorph, 32.0f}, {kBreathGrowl, 42.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 75.0f}, {kPhrasePat, 19.0f}, {kPocketOffs, 18.0f}, {kSniffChuff, 66.0f},
            {kTongueSnap, 68.0f}, {kSubWeight, 54.0f}, {kTootBlend, 46.0f}, {kThroatGrowl, 24.0f},
            {kThroatTune, 3.0f}, {kVowelPeak, 64.0f}, {kLipDrive, 48.0f}, {kBodyWidth, 66.0f},
            {kSpaceType, 1.0f}, {kSpaceMix, 25.0f}
        });

        // =====================================================================
        // BANK 3: PSY: — PSYTRANCE, GOA & FOREST DRIVERS (20..31)
        // =====================================================================
        addPreset("PSY: Rolling Gallop", {
            {kOutGain, -3.5f}, {kVowelMorph, 36.0f}, {kBreathGrowl, 30.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 82.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 5.0f}, {kPocketOffs, 26.0f},
            {kTongueSnap, 82.0f}, {kBoreDamp, 28.0f}, {kSubWeight, 68.0f}, {kVowelPeak, 68.0f},
            {kLipDrive, 56.0f}, {kWoodDrift, 12.0f}, {kAttack, 4.0f}, {kRelease, 85.0f}
        });

        addPreset("PSY: Goa 303 Tube", {
            {kOutGain, -3.5f}, {kVowelMorph, 24.0f}, {kBreathGrowl, 28.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 86.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 15.0f}, {kTongueSnap, 76.0f},
            {kBoreModel, 1.0f}, {kBoreDamp, 14.0f}, {kVowelPeak, 92.0f}, {kLipDrive, 68.0f}, {kGlide, 34.0f}
        });

        addPreset("PSY: Darkpsy Chainsaw", {
            {kOutGain, -4.5f}, {kVowelMorph, 30.0f}, {kBreathGrowl, 52.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 80.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 16.0f}, {kTongueSnap, 88.0f},
            {kBoreModel, 2.0f}, {kBoreDamp, 12.0f}, {kThroatGrowl, 65.0f}, {kThroatTune, 0.0f},
            {kVowelPeak, 78.0f}, {kLipDrive, 86.0f}, {kBodyWidth, 72.0f}
        });

        addPreset("PSY: Forest Swamp", {
            {kOutGain, -3.5f}, {kVowelMorph, 50.0f}, {kBreathGrowl, 48.0f}, {kWobbleRate, 7.0f},
            {kWobbleDepth, 78.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 23.0f}, {kSniffChuff, 62.0f},
            {kBoreModel, 3.0f}, {kBoreDamp, 38.0f}, {kThroatGrowl, 38.0f}, {kThroatTune, 3.0f},
            {kVowelPeak, 84.0f}, {kWoodDrift, 72.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 28.0f}
        });

        addPreset("PSY: Kick-Pocket Didge", {
            {kOutGain, -3.5f}, {kVowelMorph, 34.0f}, {kBreathGrowl, 32.0f}, {kWobbleRate, 1.0f},
            {kWobbleDepth, 76.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 0.0f}, {kPocketOffs, 36.0f},
            {kTongueSnap, 65.0f}, {kSubWeight, 72.0f}, {kVowelPeak, 64.0f}, {kLipDrive, 52.0f}
        });

        addPreset("PSY: Zenonesque Groove", {
            {kOutGain, -3.5f}, {kVowelMorph, 58.0f}, {kBreathGrowl, 26.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 68.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 9.0f}, {kTongueSnap, 80.0f},
            {kBoreModel, 1.0f}, {kBoreDamp, 42.0f}, {kSubWeight, 66.0f}, {kVowelPeak, 72.0f},
            {kLipDrive, 48.0f}, {kWoodDrift, 16.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 18.0f}
        });

        addPreset("PSY: Full-On Screamer", {
            {kOutGain, -4.0f}, {kVowelMorph, 16.0f}, {kBreathGrowl, 40.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 84.0f}, {kPhrasePat, 22.0f}, {kTongueSnap, 74.0f}, {kBoreModel, 2.0f},
            {kBoreDamp, 10.0f}, {kTootBlend, 64.0f}, {kTootHarm, 3.0f}, {kVowelPeak, 88.0f}, {kLipDrive, 72.0f}
        });

        addPreset("PSY: Triplet Vortex", {
            {kOutGain, -3.5f}, {kVowelMorph, 32.0f}, {kBreathGrowl, 38.0f}, {kWobbleRate, 5.0f},
            {kWobbleDepth, 80.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 4.0f}, {kPocketOffs, 20.0f},
            {kTongueSnap, 72.0f}, {kSubWeight, 64.0f}, {kVowelPeak, 74.0f}, {kLipDrive, 58.0f}
        });

        addPreset("PSY: Ozora Sunrise", {
            {kVowelMorph, 28.0f}, {kBreathGrowl, 36.0f}, {kWobbleRate, 6.0f}, {kWobbleDepth, 70.0f},
            {kPhrasePat, 1.0f}, {kSniffChuff, 56.0f}, {kBoreDamp, 28.0f}, {kSubWeight, 52.0f},
            {kTootBlend, 48.0f}, {kTootHarm, 0.0f}, {kVowelPeak, 68.0f}, {kBodyWidth, 74.0f},
            {kSpaceType, 3.0f}, {kSpaceMix, 36.0f}, {kSpaceSize, 64.0f}
        });

        addPreset("PSY: Hi-Tech Chatter", {
            {kOutGain, -5.0f}, {kVowelMorph, 22.0f}, {kBreathGrowl, 34.0f}, {kWobbleRate, 7.0f},
            {kWobbleDepth, 86.0f}, {kPhrasePat, 10.0f}, {kTongueSnap, 92.0f}, {kBoreModel, 1.0f},
            {kBoreDamp, 15.0f}, {kVowelPeak, 86.0f}, {kLipDrive, 64.0f}, {kAttack, 3.0f}, {kRelease, 65.0f}
        });

        addPreset("PSY: Alien Didgeridoo", {
            {kOutGain, -4.0f}, {kVowelMorph, 40.0f}, {kBreathGrowl, 42.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 78.0f}, {kPhrasePat, 8.0f}, {kBoreModel, 2.0f}, {kBoreDamp, 18.0f},
            {kThroatGrowl, 62.0f}, {kThroatTune, 2.0f}, {kTootBlend, 52.0f}, {kTootHarm, 3.0f},
            {kVowelPeak, 84.0f}, {kSpaceType, 3.0f}, {kSpaceMix, 28.0f}
        });

        addPreset("PSY: Bush Prog Pluck", {
            {kVowelMorph, 34.0f}, {kBreathGrowl, 26.0f}, {kWobbleRate, 6.0f}, {kWobbleDepth, 52.0f},
            {kDroneTune, -12.0f}, {kPhrasePat, 2.0f}, {kTongueSnap, 85.0f}, {kBoreDamp, 30.0f},
            {kSubWeight, 65.0f}, {kVowelPeak, 72.0f}, {kAttack, 3.0f}, {kDecay, 195.0f},
            {kSustain, 22.0f}, {kRelease, 110.0f}
        });

        // =====================================================================
        // BANK 4: TRAD: — AUTHENTIC TIMBER, BUSHCRAFT & REGIONAL TUBES (32..41)
        // =====================================================================
        addPreset("TRAD: Arnhem Yidaki", {
            {kVowelMorph, 20.0f}, {kBreathGrowl, 42.0f}, {kWobbleRate, 6.0f}, {kWobbleDepth, 64.0f},
            {kPhrasePat, 2.0f}, {kSniffChuff, 68.0f}, {kTongueSnap, 76.0f}, {kBoreModel, 0.0f},
            {kBoreDamp, 24.0f}, {kTootBlend, 58.0f}, {kTootHarm, 1.0f}, {kVowelPeak, 56.0f},
            {kLipDrive, 48.0f}, {kWoodDrift, 46.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 20.0f}
        });

        addPreset("TRAD: Maguk Mago", {
            {kVowelMorph, 58.0f}, {kBreathGrowl, 34.0f}, {kWobbleRate, 3.0f}, {kWobbleDepth, 48.0f},
            {kPhrasePat, 3.0f}, {kSniffChuff, 46.0f}, {kTongueSnap, 42.0f}, {kBoreModel, 3.0f},
            {kBoreDamp, 58.0f}, {kSubWeight, 58.0f}, {kTootBlend, 32.0f}, {kTootHarm, 0.0f},
            {kWoodDrift, 55.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 26.0f}
        });

        addPreset("TRAD: Termite Bloodwood", {
            {kVowelMorph, 36.0f}, {kBreathGrowl, 38.0f}, {kWobbleRate, 6.0f}, {kWobbleDepth, 58.0f},
            {kPhrasePat, 1.0f}, {kTongueSnap, 58.0f}, {kBoreModel, 0.0f}, {kBoreDamp, 36.0f},
            {kSubWeight, 48.0f}, {kLipDrive, 44.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 30.0f}, {kSpaceSize, 35.0f}
        });

        addPreset("TRAD: Desert Mallee", {
            {kVowelMorph, 28.0f}, {kBreathGrowl, 62.0f}, {kWobbleRate, 3.0f}, {kWobbleDepth, 52.0f},
            {kPhrasePat, 2.0f}, {kSniffChuff, 70.0f}, {kBoreModel, 1.0f}, {kBoreDamp, 34.0f},
            {kLipDrive, 54.0f}, {kWoodDrift, 64.0f}, {kBodyWidth, 32.0f}
        });

        addPreset("TRAD: Agave Quiote", {
            {kVowelMorph, 15.0f}, {kBreathGrowl, 32.0f}, {kWobbleRate, 6.0f}, {kWobbleDepth, 60.0f},
            {kPhrasePat, 10.0f}, {kTongueSnap, 72.0f}, {kBoreModel, 2.0f}, {kBoreDamp, 16.0f},
            {kSubWeight, 30.0f}, {kTootBlend, 54.0f}, {kTootHarm, 0.0f}, {kAttack, 6.0f}
        });

        addPreset("TRAD: Bamboo PVC", {
            {kVowelMorph, 46.0f}, {kBreathGrowl, 26.0f}, {kWobbleRate, 3.0f}, {kWobbleDepth, 54.0f},
            {kPhrasePat, 0.0f}, {kTongueSnap, 64.0f}, {kBoreModel, 1.0f}, {kBoreDamp, 28.0f},
            {kTootBlend, 48.0f}, {kTootHarm, 2.0f}, {kLipDrive, 38.0f}, {kWoodDrift, 18.0f}
        });

        addPreset("TRAD: Dingo Howl", {
            {kOutGain, -3.5f}, {kVowelMorph, 24.0f}, {kBreathGrowl, 48.0f}, {kWobbleRate, 3.0f},
            {kWobbleDepth, 72.0f}, {kPhrasePat, 12.0f}, {kTongueSnap, 74.0f}, {kThroatGrowl, 76.0f},
            {kThroatTune, 3.0f}, {kVowelPeak, 68.0f}, {kLipDrive, 58.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 24.0f}
        });

        addPreset("TRAD: Kookaburra Laugh", {
            {kOutGain, -3.5f}, {kVowelMorph, 18.0f}, {kBreathGrowl, 46.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 84.0f}, {kPhrasePat, 13.0f}, {kTongueSnap, 86.0f}, {kBoreModel, 2.0f},
            {kTootBlend, 72.0f}, {kTootHarm, 3.0f}, {kThroatGrowl, 48.0f}, {kThroatTune, 3.0f}, {kVowelPeak, 74.0f}
        });

        addPreset("TRAD: Kangaroo Hop", {
            {kVowelMorph, 32.0f}, {kBreathGrowl, 40.0f}, {kWobbleRate, 4.0f}, {kWobbleDepth, 76.0f},
            {kPhrasePat, 11.0f}, {kSniffChuff, 60.0f}, {kTongueSnap, 70.0f}, {kVowelPeak, 64.0f},
            {kSubWeight, 50.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 22.0f}
        });

        addPreset("TRAD: Dusty Outback", {
            {kVowelMorph, 40.0f}, {kBreathGrowl, 68.0f}, {kWobbleRate, 2.0f}, {kWobbleDepth, 50.0f},
            {kPhrasePat, 20.0f}, {kSniffChuff, 58.0f}, {kBoreDamp, 46.0f}, {kWoodDrift, 82.0f},
            {kSpaceType, 2.0f}, {kSpaceMix, 38.0f}, {kSpaceSize, 62.0f}
        });

        // =====================================================================
        // BANK 5: ROAR: — THROAT SINGING, VOCAL GROWLS & BEAST BASS (42..51)
        // =====================================================================
        addPreset("ROAR: Tuva Kargyraa", {
            {kOutGain, -4.0f}, {kVowelMorph, 64.0f}, {kBreathGrowl, 38.0f}, {kWobbleRate, 1.0f},
            {kWobbleDepth, 48.0f}, {kPhrasePat, 14.0f}, {kBoreModel, 3.0f}, {kBoreDamp, 40.0f},
            {kSubWeight, 62.0f}, {kThroatGrowl, 80.0f}, {kThroatTune, 0.0f}, {kVowelPeak, 72.0f},
            {kLipDrive, 60.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 32.0f}
        });

        addPreset("ROAR: Fifth Chant", {
            {kOutGain, -4.0f}, {kVowelMorph, 44.0f}, {kBreathGrowl, 34.0f}, {kWobbleRate, 1.0f},
            {kWobbleDepth, 52.0f}, {kPhrasePat, 20.0f}, {kThroatGrowl, 72.0f}, {kThroatTune, 2.0f},
            {kVowelPeak, 76.0f}, {kLipDrive, 52.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 36.0f}
        });

        addPreset("ROAR: Dingo Pack", {
            {kOutGain, -4.0f}, {kVowelMorph, 26.0f}, {kBreathGrowl, 52.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 78.0f}, {kPhrasePat, 12.0f}, {kTongueSnap, 80.0f}, {kBoreModel, 2.0f},
            {kThroatGrowl, 88.0f}, {kThroatTune, 3.0f}, {kVowelPeak, 70.0f}, {kLipDrive, 72.0f}
        });

        addPreset("ROAR: Mongolian Cave", {
            {kOutGain, -4.0f}, {kVowelMorph, 38.0f}, {kBreathGrowl, 30.0f}, {kWobbleRate, 0.0f},
            {kWobbleDepth, 62.0f}, {kPhrasePat, 20.0f}, {kThroatGrowl, 68.0f}, {kThroatTune, 0.0f},
            {kVowelPeak, 90.0f}, {kBoreDamp, 26.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 54.0f}, {kSpaceSize, 78.0f}
        });

        addPreset("ROAR: Bullroarer Spin", {
            {kOutGain, -3.5f}, {kVowelMorph, 50.0f}, {kBreathGrowl, 58.0f}, {kWobbleRate, 2.0f},
            {kWobbleDepth, 74.0f}, {kPhrasePat, 20.0f}, {kThroatGrowl, 64.0f}, {kThroatTune, 1.0f},
            {kWoodDrift, 85.0f}, {kBodyWidth, 82.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 40.0f}
        });

        addPreset("ROAR: DidjeZilla", {
            {kOutGain, -5.0f}, {kVowelMorph, 34.0f}, {kBreathGrowl, 56.0f}, {kWobbleRate, 3.0f},
            {kWobbleDepth, 70.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 14.0f}, {kTongueSnap, 78.0f},
            {kBoreModel, 3.0f}, {kBoreDamp, 28.0f}, {kSubWeight, 88.0f}, {kThroatGrowl, 82.0f},
            {kThroatTune, 0.0f}, {kLipDrive, 84.0f}, {kBodyWidth, 70.0f}
        });

        addPreset("ROAR: Cyber Gargoyle", {
            {kOutGain, -4.5f}, {kVowelMorph, 28.0f}, {kBreathGrowl, 44.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 82.0f}, {kPhrasePat, 16.0f}, {kTongueSnap, 86.0f}, {kBoreModel, 1.0f},
            {kBoreDamp, 14.0f}, {kThroatGrowl, 74.0f}, {kThroatTune, 2.0f}, {kVowelPeak, 82.0f}, {kLipDrive, 78.0f}
        });

        addPreset("ROAR: Talking Shaman", {
            {kOutGain, -4.0f}, {kVowelMorph, 12.0f}, {kBreathGrowl, 40.0f}, {kWobbleRate, 3.0f},
            {kWobbleDepth, 88.0f}, {kPhrasePat, 22.0f}, {kSniffChuff, 65.0f}, {kThroatGrowl, 58.0f},
            {kThroatTune, 1.0f}, {kVowelPeak, 84.0f}, {kLipDrive, 56.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 26.0f}
        });

        addPreset("ROAR: Brass Horn Snarl", {
            {kOutGain, -4.5f}, {kVowelMorph, 18.0f}, {kBreathGrowl, 46.0f}, {kWobbleRate, 3.0f},
            {kWobbleDepth, 45.0f}, {kBoreModel, 2.0f}, {kBoreDamp, 14.0f}, {kTootBlend, 76.0f},
            {kTootHarm, 2.0f}, {kThroatGrowl, 48.0f}, {kThroatTune, 1.0f}, {kLipDrive, 76.0f},
            {kSpaceType, 2.0f}, {kSpaceMix, 34.0f}
        });

        addPreset("ROAR: Feral Undertone", {
            {kOutGain, -4.0f}, {kVowelMorph, 56.0f}, {kBreathGrowl, 50.0f}, {kWobbleRate, 3.0f},
            {kWobbleDepth, 76.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 21.0f}, {kBoreModel, 3.0f},
            {kSubWeight, 70.0f}, {kThroatGrowl, 76.0f}, {kThroatTune, 0.0f}, {kLipDrive, 68.0f}
        });

        // =====================================================================
        // BANK 6: POLY: — POLYRHYTHMIC, EUCLIDEAN & BROKEN-BEAT ENGINES (52..61)
        // =====================================================================
        addPreset("POLY: 3 Against 4", {
            {kVowelMorph, 30.0f}, {kBreathGrowl, 38.0f}, {kWobbleRate, 6.0f}, {kWobbleDepth, 78.0f},
            {kPhrasePat, 7.0f}, {kSniffChuff, 58.0f}, {kTongueSnap, 68.0f}, {kVowelPeak, 68.0f},
            {kSubWeight, 50.0f}, {kBodyWidth, 64.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 22.0f}
        });

        addPreset("POLY: 5-8 Euclidean", {
            {kVowelMorph, 26.0f}, {kBreathGrowl, 42.0f}, {kWobbleRate, 6.0f}, {kWobbleDepth, 76.0f},
            {kPhrasePat, 8.0f}, {kSniffChuff, 62.0f}, {kTongueSnap, 72.0f}, {kBoreDamp, 28.0f},
            {kTootBlend, 44.0f}, {kVowelPeak, 66.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 20.0f}
        });

        addPreset("POLY: 7-16 Ritual", {
            {kVowelMorph, 36.0f}, {kBreathGrowl, 40.0f}, {kWobbleRate, 6.0f}, {kWobbleDepth, 74.0f},
            {kPhrasePat, 9.0f}, {kSniffChuff, 54.0f}, {kTongueSnap, 66.0f}, {kSubWeight, 56.0f},
            {kThroatGrowl, 32.0f}, {kThroatTune, 0.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 28.0f}
        });

        addPreset("POLY: Dotted Spiral", {
            {kVowelMorph, 24.0f}, {kBreathGrowl, 36.0f}, {kWobbleRate, 4.0f}, {kWobbleDepth, 80.0f},
            {kPhrasePat, 2.0f}, {kSniffChuff, 60.0f}, {kTongueSnap, 64.0f}, {kVowelPeak, 72.0f},
            {kSpaceType, 3.0f}, {kSpaceMix, 32.0f}, {kBodyWidth, 70.0f}
        });

        addPreset("POLY: Triplet Gallop", {
            {kOutGain, -3.5f}, {kVowelMorph, 32.0f}, {kBreathGrowl, 34.0f}, {kWobbleRate, 7.0f},
            {kWobbleDepth, 82.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 5.0f}, {kTongueSnap, 78.0f},
            {kSubWeight, 64.0f}, {kVowelPeak, 70.0f}, {kLipDrive, 54.0f}
        });

        addPreset("POLY: UK Broken Didge", {
            {kOutGain, -3.5f}, {kVowelMorph, 42.0f}, {kBreathGrowl, 38.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 74.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 18.0f}, {kPocketOffs, 15.0f},
            {kTongueSnap, 72.0f}, {kSubWeight, 68.0f}, {kTootBlend, 40.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 22.0f}
        });

        addPreset("POLY: 16-Bar Turnaround", {
            {kVowelMorph, 30.0f}, {kBreathGrowl, 42.0f}, {kWobbleRate, 3.0f}, {kWobbleDepth, 72.0f},
            {kPhrasePat, 19.0f}, {kSniffChuff, 66.0f}, {kTongueSnap, 62.0f}, {kSubWeight, 52.0f},
            {kTootBlend, 42.0f}, {kVowelPeak, 62.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 24.0f}
        });

        addPreset("POLY: Stepped Formants", {
            {kOutGain, -4.5f}, {kVowelMorph, 10.0f}, {kBreathGrowl, 30.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 90.0f}, {kPhrasePat, 22.0f}, {kTongueSnap, 82.0f}, {kBoreModel, 1.0f},
            {kBoreDamp, 20.0f}, {kVowelPeak, 86.0f}, {kLipDrive, 52.0f}, {kBodyWidth, 68.0f}
        });

        addPreset("POLY: Offbeat Skank", {
            {kVowelMorph, 34.0f}, {kBreathGrowl, 44.0f}, {kWobbleRate, 3.0f}, {kWobbleDepth, 78.0f},
            {kPhrasePat, 17.0f}, {kSniffChuff, 68.0f}, {kTongueSnap, 70.0f}, {kSubWeight, 60.0f},
            {kTootBlend, 48.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 30.0f}
        });

        addPreset("POLY: Polyrhythm Cave", {
            {kVowelMorph, 40.0f}, {kBreathGrowl, 38.0f}, {kWobbleRate, 5.0f}, {kWobbleDepth, 74.0f},
            {kPhrasePat, 7.0f}, {kTongueSnap, 64.0f}, {kBoreModel, 3.0f}, {kSubWeight, 56.0f},
            {kSpaceType, 2.0f}, {kSpaceMix, 46.0f}, {kSpaceSize, 68.0f}
        });

        // =====================================================================
        // BANK 7: SUB: — DUB, BASS MUSIC, DNB & SOUND-SYSTEM WEIGHT (62..71)
        // =====================================================================
        addPreset("SUB: Sound System D1", {
            {kOutGain, -4.5f}, {kVowelMorph, 72.0f}, {kBreathGrowl, 22.0f}, {kWobbleRate, 1.0f},
            {kWobbleDepth, 38.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 14.0f}, {kBoreModel, 3.0f},
            {kBoreDamp, 64.0f}, {kSubWeight, 94.0f}, {kTootBlend, 14.0f}, {kBodyWidth, 35.0f}
        });

        addPreset("SUB: Reece Didgeridoo", {
            {kOutGain, -4.5f}, {kVowelMorph, 46.0f}, {kBreathGrowl, 38.0f}, {kWobbleRate, 0.0f},
            {kWobbleDepth, 58.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 20.0f}, {kSubWeight, 78.0f},
            {kThroatGrowl, 66.0f}, {kThroatTune, 1.0f}, {kVowelPeak, 68.0f}, {kLipDrive, 72.0f},
            {kGlide, 88.0f}, {kBodyWidth, 78.0f}
        });

        addPreset("SUB: Wobble Dub 1/8T", {
            {kOutGain, -4.0f}, {kVowelMorph, 60.0f}, {kBreathGrowl, 32.0f}, {kWobbleRate, 5.0f},
            {kWobbleDepth, 84.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 11.0f}, {kTongueSnap, 62.0f},
            {kSubWeight, 82.0f}, {kVowelPeak, 76.0f}, {kLipDrive, 64.0f}, {kBodyWidth, 66.0f}
        });

        addPreset("SUB: Neurofunk Bore", {
            {kOutGain, -4.5f}, {kVowelMorph, 34.0f}, {kBreathGrowl, 42.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 82.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 16.0f}, {kTongueSnap, 84.0f},
            {kBoreModel, 2.0f}, {kBoreDamp, 18.0f}, {kSubWeight, 76.0f}, {kThroatGrowl, 52.0f},
            {kThroatTune, 1.0f}, {kVowelPeak, 82.0f}, {kLipDrive, 78.0f}, {kGlide, 55.0f}
        });

        addPreset("SUB: Deep Meditate", {
            {kOutGain, -4.0f}, {kVowelMorph, 76.0f}, {kBreathGrowl, 24.0f}, {kWobbleRate, 0.0f},
            {kWobbleDepth, 46.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 14.0f}, {kBoreModel, 3.0f},
            {kBoreDamp, 60.0f}, {kSubWeight, 86.0f}, {kAttack, 55.0f}, {kRelease, 280.0f},
            {kSpaceType, 2.0f}, {kSpaceMix, 28.0f}
        });

        addPreset("SUB: Half-Time Slap", {
            {kOutGain, -4.0f}, {kVowelMorph, 40.0f}, {kBreathGrowl, 36.0f}, {kWobbleRate, 3.0f},
            {kWobbleDepth, 64.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 2.0f}, {kTongueSnap, 90.0f},
            {kSubWeight, 80.0f}, {kLipDrive, 62.0f}, {kAttack, 3.0f}, {kDecay, 320.0f},
            {kSustain, 42.0f}, {kRelease, 130.0f}
        });

        addPreset("SUB: Reverse Vacuum", {
            {kOutGain, -4.0f}, {kVowelMorph, 48.0f}, {kBreathGrowl, 40.0f}, {kWobbleRate, 1.0f},
            {kWobbleDepth, 86.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 21.0f}, {kSniffChuff, 72.0f},
            {kSubWeight, 78.0f}, {kVowelPeak, 74.0f}, {kLipDrive, 58.0f}
        });

        addPreset("SUB: Glide Bomb", {
            {kOutGain, -4.5f}, {kVowelMorph, 52.0f}, {kBreathGrowl, 34.0f}, {kWobbleRate, 1.0f},
            {kWobbleDepth, 44.0f}, {kDroneTune, -12.0f}, {kGlide, 185.0f}, {kBoreModel, 2.0f},
            {kSubWeight, 88.0f}, {kTootBlend, 54.0f}, {kTootHarm, 0.0f}, {kLipDrive, 66.0f}
        });

        addPreset("SUB: Tectonic Plate", {
            {kOutGain, -4.5f}, {kVowelMorph, 68.0f}, {kBreathGrowl, 36.0f}, {kWobbleRate, 0.0f},
            {kWobbleDepth, 52.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 14.0f}, {kBoreModel, 3.0f},
            {kBoreDamp, 74.0f}, {kSubWeight, 90.0f}, {kThroatGrowl, 48.0f}, {kThroatTune, 0.0f}, {kLipDrive, 60.0f}
        });

        addPreset("SUB: Clean 808 Pipe", {
            {kOutGain, -3.5f}, {kVowelMorph, 82.0f}, {kBreathGrowl, 12.0f}, {kWobbleDepth, 15.0f},
            {kDroneTune, -12.0f}, {kTongueSnap, 88.0f}, {kBoreModel, 1.0f}, {kBoreDamp, 82.0f},
            {kSubWeight, 92.0f}, {kTootBlend, 18.0f}, {kLipDrive, 30.0f}, {kAttack, 2.0f},
            {kDecay, 340.0f}, {kSustain, 0.0f}, {kRelease, 180.0f}, {kBodyWidth, 0.0f}
        });

        // =====================================================================
        // BANK 8: PLUK: — PERCUSSIVE TONGUE-SLAPS, STABS & MELODIC LEADS (72..79)
        // =====================================================================
        addPreset("PLUK: Tongue Slap", {
            {kOutGain, 0.0f}, {kVowelMorph, 28.0f}, {kBreathGrowl, 36.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 48.0f}, {kTongueSnap, 96.0f}, {kSniffChuff, 55.0f}, {kBoreDamp, 26.0f},
            {kSubWeight, 52.0f}, {kAttack, 2.0f}, {kDecay, 145.0f}, {kSustain, 0.0f},
            {kRelease, 95.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 24.0f}
        });

        addPreset("PLUK: Toot Trumpet", {
            {kOutGain, -3.0f}, {kVowelMorph, 16.0f}, {kBreathGrowl, 30.0f}, {kWobbleRate, 3.0f},
            {kWobbleDepth, 32.0f}, {kTongueSnap, 65.0f}, {kBoreModel, 2.0f}, {kBoreDamp, 14.0f},
            {kTootBlend, 92.0f}, {kTootHarm, 2.0f}, {kGlide, 28.0f}, {kAttack, 5.0f},
            {kDecay, 420.0f}, {kSustain, 65.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 28.0f}
        });

        addPreset("PLUK: Jaw Harp Bounce", {
            {kOutGain, -1.5f}, {kVowelMorph, 24.0f}, {kBreathGrowl, 28.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 80.0f}, {kPhrasePat, 10.0f}, {kTongueSnap, 90.0f}, {kBoreModel, 1.0f},
            {kBoreDamp, 12.0f}, {kVowelPeak, 90.0f}, {kLipDrive, 64.0f}, {kAttack, 2.0f},
            {kDecay, 230.0f}, {kSustain, 26.0f}, {kRelease, 110.0f}
        });

        addPreset("PLUK: Hollow Knock", {
            {kOutGain, -0.5f}, {kVowelMorph, 56.0f}, {kBreathGrowl, 20.0f}, {kWobbleDepth, 20.0f},
            {kTongueSnap, 95.0f}, {kBoreModel, 3.0f}, {kBoreDamp, 48.0f}, {kSubWeight, 64.0f},
            {kTootBlend, 28.0f}, {kTootHarm, 0.0f}, {kAttack, 2.0f}, {kDecay, 105.0f},
            {kSustain, 0.0f}, {kRelease, 85.0f}, {kSpaceType, 1.0f}, {kSpaceMix, 30.0f}
        });

        addPreset("PLUK: Acid Pluck", {
            {kOutGain, -1.5f}, {kVowelMorph, 20.0f}, {kBreathGrowl, 24.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 68.0f}, {kPhrasePat, 15.0f}, {kTongueSnap, 84.0f}, {kBoreDamp, 14.0f},
            {kVowelPeak, 94.0f}, {kLipDrive, 66.0f}, {kAttack, 2.0f}, {kDecay, 180.0f},
            {kSustain, 14.0f}, {kRelease, 100.0f}, {kSpaceType, 3.0f}, {kSpaceMix, 24.0f}
        });

        addPreset("PLUK: Screaming Hoot", {
            {kOutGain, -3.5f}, {kVowelMorph, 14.0f}, {kBreathGrowl, 38.0f}, {kWobbleRate, 5.0f},
            {kWobbleDepth, 44.0f}, {kTongueSnap, 72.0f}, {kBoreModel, 2.0f}, {kBoreDamp, 12.0f},
            {kTootBlend, 86.0f}, {kTootHarm, 3.0f}, {kGlide, 45.0f}, {kAttack, 6.0f},
            {kSpaceType, 2.0f}, {kSpaceMix, 34.0f}
        });

        addPreset("PLUK: Sniff Perc", {
            {kOutGain, 0.0f}, {kVowelMorph, 32.0f}, {kBreathGrowl, 82.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 76.0f}, {kPhrasePat, 3.0f}, {kSniffChuff, 96.0f}, {kTongueSnap, 88.0f},
            {kBoreDamp, 30.0f}, {kAttack, 2.0f}, {kDecay, 115.0f}, {kSustain, 0.0f}, {kRelease, 75.0f}
        });

        addPreset("PLUK: Rubber Tube", {
            {kOutGain, -1.0f}, {kVowelMorph, 44.0f}, {kBreathGrowl, 30.0f}, {kWobbleRate, 4.0f},
            {kWobbleDepth, 66.0f}, {kPhrasePat, 11.0f}, {kTongueSnap, 82.0f}, {kBoreModel, 2.0f},
            {kThroatGrowl, 62.0f}, {kThroatTune, 3.0f}, {kVowelPeak, 74.0f}, {kAttack, 3.0f},
            {kDecay, 250.0f}, {kSustain, 18.0f}, {kRelease, 120.0f}
        });

        // =====================================================================
        // BANK 9: ATMO: — RITUAL CAVES, AETHER PADS & CINEMATIC DRONES (80..89)
        // =====================================================================
        addPreset("ATMO: Cathedral Trees", {
            {kOutGain, -3.5f}, {kVowelMorph, 38.0f}, {kBreathGrowl, 34.0f}, {kWobbleRate, 0.0f},
            {kWobbleDepth, 58.0f}, {kPhrasePat, 20.0f}, {kBoreDamp, 40.0f}, {kSubWeight, 52.0f},
            {kTootBlend, 36.0f}, {kTootHarm, 0.0f}, {kVowelPeak, 66.0f}, {kBodyWidth, 82.0f},
            {kAttack, 165.0f}, {kRelease, 380.0f}, {kSpaceType, 3.0f}, {kSpaceMix, 64.0f}, {kSpaceSize, 84.0f}
        });

        addPreset("ATMO: Red Canyon", {
            {kVowelMorph, 32.0f}, {kBreathGrowl, 42.0f}, {kWobbleRate, 1.0f}, {kWobbleDepth, 50.0f},
            {kPhrasePat, 3.0f}, {kBoreDamp, 44.0f}, {kSubWeight, 56.0f}, {kWoodDrift, 62.0f},
            {kAttack, 60.0f}, {kRelease, 340.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 58.0f}, {kSpaceSize, 78.0f}
        });

        addPreset("ATMO: Bioluminescent", {
            {kOutGain, -3.5f}, {kVowelMorph, 26.0f}, {kBreathGrowl, 30.0f}, {kWobbleRate, 0.0f},
            {kWobbleDepth, 66.0f}, {kPhrasePat, 1.0f}, {kBoreModel, 2.0f}, {kBoreDamp, 28.0f},
            {kTootBlend, 48.0f}, {kTootHarm, 0.0f}, {kVowelPeak, 74.0f}, {kWoodDrift, 68.0f},
            {kBodyWidth, 88.0f}, {kAttack, 120.0f}, {kRelease, 400.0f},
            {kSpaceType, 3.0f}, {kSpaceMix, 70.0f}, {kSpaceSize, 88.0f}
        });

        addPreset("ATMO: Dreamtime Cave", {
            {kOutGain, -3.5f}, {kVowelMorph, 54.0f}, {kBreathGrowl, 38.0f}, {kWobbleRate, 1.0f},
            {kWobbleDepth, 54.0f}, {kPhrasePat, 9.0f}, {kBoreModel, 3.0f}, {kBoreDamp, 52.0f},
            {kSubWeight, 62.0f}, {kThroatGrowl, 36.0f}, {kThroatTune, 0.0f}, {kAttack, 85.0f},
            {kRelease, 420.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 60.0f}, {kSpaceSize, 82.0f}
        });

        addPreset("ATMO: Frozen Tundra", {
            {kVowelMorph, 46.0f}, {kBreathGrowl, 84.0f}, {kWobbleRate, 0.0f}, {kWobbleDepth, 56.0f},
            {kPhrasePat, 20.0f}, {kSniffChuff, 64.0f}, {kBoreModel, 1.0f}, {kBoreDamp, 22.0f},
            {kVowelPeak, 78.0f}, {kWoodDrift, 75.0f}, {kBodyWidth, 80.0f}, {kAttack, 150.0f},
            {kRelease, 390.0f}, {kSpaceType, 3.0f}, {kSpaceMix, 68.0f}, {kSpaceSize, 86.0f}
        });

        addPreset("ATMO: Astral Choir", {
            {kOutGain, -4.0f}, {kVowelMorph, 22.0f}, {kBreathGrowl, 28.0f}, {kWobbleRate, 0.0f},
            {kWobbleDepth, 62.0f}, {kPhrasePat, 20.0f}, {kThroatGrowl, 52.0f}, {kThroatTune, 2.0f},
            {kTootBlend, 44.0f}, {kTootHarm, 2.0f}, {kVowelPeak, 84.0f}, {kBodyWidth, 86.0f},
            {kAttack, 195.0f}, {kRelease, 430.0f}, {kSpaceType, 3.0f}, {kSpaceMix, 66.0f}, {kSpaceSize, 85.0f}
        });

        addPreset("ATMO: Subterranean", {
            {kOutGain, -4.5f}, {kVowelMorph, 66.0f}, {kBreathGrowl, 44.0f}, {kWobbleRate, 0.0f},
            {kWobbleDepth, 52.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 23.0f}, {kBoreModel, 3.0f},
            {kBoreDamp, 66.0f}, {kSubWeight, 80.0f}, {kThroatGrowl, 42.0f}, {kThroatTune, 0.0f},
            {kAttack, 110.0f}, {kRelease, 410.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 52.0f}, {kSpaceSize, 80.0f}
        });

        addPreset("ATMO: Solar Eclipse", {
            {kOutGain, -3.5f}, {kVowelMorph, 34.0f}, {kBreathGrowl, 36.0f}, {kWobbleRate, 2.0f},
            {kWobbleDepth, 60.0f}, {kPhrasePat, 20.0f}, {kBoreModel, 2.0f}, {kThroatGrowl, 46.0f},
            {kThroatTune, 1.0f}, {kTootBlend, 50.0f}, {kTootHarm, 1.0f}, {kAttack, 140.0f},
            {kRelease, 380.0f}, {kSpaceType, 3.0f}, {kSpaceMix, 58.0f}, {kSpaceSize, 76.0f}
        });

        addPreset("ATMO: Endless Breath", {
            {kVowelMorph, 40.0f}, {kBreathGrowl, 34.0f}, {kWobbleRate, 1.0f}, {kWobbleDepth, 42.0f},
            {kPhrasePat, 19.0f}, {kSniffChuff, 38.0f}, {kTongueSnap, 24.0f}, {kBoreDamp, 46.0f},
            {kSubWeight, 54.0f}, {kAttack, 75.0f}, {kRelease, 350.0f},
            {kSpaceType, 1.0f}, {kSpaceMix, 36.0f}, {kSpaceSize, 55.0f}
        });

        addPreset("ATMO: Void Horizon", {
            {kOutGain, -4.5f}, {kVowelMorph, 72.0f}, {kBreathGrowl, 32.0f}, {kWobbleRate, 0.0f},
            {kWobbleDepth, 48.0f}, {kDroneTune, -12.0f}, {kPhrasePat, 14.0f}, {kBoreModel, 3.0f},
            {kBoreDamp, 70.0f}, {kSubWeight, 78.0f}, {kBodyWidth, 90.0f}, {kAttack, 210.0f},
            {kRelease, 450.0f}, {kSpaceType, 3.0f}, {kSpaceMix, 74.0f}, {kSpaceSize, 92.0f}
        });

        // =====================================================================
        // BANK 10: FX: — SCI-FI, CREATURE & EXPERIMENTAL SOUND DESIGN (90..95)
        // =====================================================================
        addPreset("FX: Alien Spaceship", {
            {kOutGain, -4.5f}, {kVowelMorph, 30.0f}, {kBreathGrowl, 46.0f}, {kWobbleRate, 4.0f},
            {kWobbleDepth, 84.0f}, {kPhrasePat, 21.0f}, {kBoreModel, 2.0f}, {kBoreDamp, 12.0f},
            {kTootBlend, 68.0f}, {kTootHarm, 3.0f}, {kThroatGrowl, 70.0f}, {kThroatTune, 2.0f},
            {kVowelPeak, 88.0f}, {kGlide, 140.0f}, {kSpaceType, 3.0f}, {kSpaceMix, 62.0f}, {kSpaceSize, 84.0f}
        });

        addPreset("FX: Swamp Creature", {
            {kOutGain, -4.0f}, {kVowelMorph, 42.0f}, {kBreathGrowl, 54.0f}, {kWobbleRate, 3.0f},
            {kWobbleDepth, 82.0f}, {kPhrasePat, 23.0f}, {kSniffChuff, 76.0f}, {kTongueSnap, 78.0f},
            {kBoreModel, 3.0f}, {kThroatGrowl, 88.0f}, {kThroatTune, 3.0f}, {kVowelPeak, 88.0f},
            {kLipDrive, 72.0f}, {kWoodDrift, 92.0f}, {kGlide, 115.0f}, {kSpaceType, 2.0f}, {kSpaceMix, 38.0f}
        });

        addPreset("FX: Didje Talkbox", {
            {kOutGain, -4.0f}, {kVowelMorph, 8.0f}, {kBreathGrowl, 24.0f}, {kWobbleRate, 6.0f},
            {kWobbleDepth, 94.0f}, {kPhrasePat, 22.0f}, {kTongueSnap, 85.0f}, {kBoreModel, 2.0f},
            {kBoreDamp, 10.0f}, {kThroatGrowl, 42.0f}, {kThroatTune, 1.0f}, {kVowelPeak, 90.0f},
            {kLipDrive, 78.0f}, {kWoodDrift, 10.0f}
        });

        addPreset("FX: Wind Tunnel", {
            {kOutGain, -3.5f}, {kVowelMorph, 50.0f}, {kBreathGrowl, 100.0f}, {kWobbleRate, 2.0f},
            {kWobbleDepth, 76.0f}, {kPhrasePat, 3.0f}, {kSniffChuff, 92.0f}, {kBoreModel, 1.0f},
            {kBoreDamp, 20.0f}, {kVowelPeak, 84.0f}, {kWoodDrift, 88.0f},
            {kSpaceType, 2.0f}, {kSpaceMix, 60.0f}, {kSpaceSize, 82.0f}
        });

        addPreset("FX: Laser Didgeridoo", {
            {kOutGain, -4.0f}, {kVowelMorph, 18.0f}, {kBreathGrowl, 32.0f}, {kWobbleRate, 7.0f},
            {kWobbleDepth, 80.0f}, {kPhrasePat, 10.0f}, {kTongueSnap, 100.0f}, {kBoreModel, 1.0f},
            {kBoreDamp, 8.0f}, {kTootBlend, 84.0f}, {kTootHarm, 3.0f}, {kThroatGrowl, 80.0f},
            {kThroatTune, 3.0f}, {kVowelPeak, 92.0f}, {kAttack, 2.0f}, {kDecay, 210.0f}, {kSustain, 25.0f}
        });

        addPreset("FX: Full Aether Chaos", {
            {kOutGain, -4.5f}, {kVowelMorph, 28.0f}, {kBreathGrowl, 56.0f}, {kWobbleRate, 7.0f},
            {kWobbleDepth, 88.0f}, {kPhrasePat, 7.0f}, {kPocketOffs, 18.0f}, {kSniffChuff, 78.0f},
            {kTongueSnap, 84.0f}, {kBoreModel, 2.0f}, {kBoreDamp, 18.0f}, {kSubWeight, 68.0f},
            {kTootBlend, 58.0f}, {kTootHarm, 3.0f}, {kThroatGrowl, 68.0f}, {kThroatTune, 3.0f},
            {kVowelPeak, 86.0f}, {kLipDrive, 74.0f}, {kWoodDrift, 76.0f}, {kBodyWidth, 84.0f},
            {kSpaceType, 3.0f}, {kSpaceMix, 44.0f}, {kSpaceSize, 74.0f}
        });
    }

    double sr_ = 44100.0;

    // Synthesis & DSP modules
    PolyBlepOsc pulseOsc_, sawOsc_;
    WavetableSine reedSine_, subOsc_, throatOsc_, tootOsc_;
    DriftLFO driftLfo_, chaosLfo_;
    PinkNoise pink_{0x2468ACE0u};
    SVF breathFilter_, sniffFilter_, slapFilter_;
    DelayLine boreDelay_;
    OnePoleLP boreDampLp_, subLp_, subTrigLp_, wobbleSlew_;
    OnePoleHP boreDcBlocker_, sampleHp_;
    DCBlocker excDcBlocker_;
    VocalTractFormants formantsL_, formantsR_;
    AetherSpace space_;
    SafetyLimiter limiter_;
    ADSR ampEnv_;
    MidiControllers controllers_;

    // Smoothers
    Smoother noteSmoother_, outGainSmoother_, vowelSmoother_, breathSmoother_, lipDriveSmoother_;
    Smoother tootSmoother_, throatSmoother_, subSmoother_, spaceMixSmoother_, sampleMixSmoother_, polyAtSmoother_;

    // OPx4-Style Sample Layer bank & playback state
    std::vector<SampleSlot> sampleBank_;
    bool samplesLoaded_ = false;
    double smpPlayPos_ = 0.0;
    double smpRateInc_ = 1.0;
    bool smpPlaying_ = false;
    int lastSmpSlot_ = 0;
    float smpFadeEnv_ = 1.0f;
    float smpFadeInc_ = 0.01f;
    float smpExcEnv_ = 0.0f;
    float smpExcReleaseInc_ = 0.001f;

    // Voice & modulation runtime state
    int heldNotes_[kMaxHeld] = {};
    int heldCount_ = 0;
    int currentNote_ = -1;
    bool sustainDown_ = false;
    bool snapBoreDelay_ = true;
    bool forceCtrlUpdate_ = true;
    bool suppressNextStepSlap_ = false;
    int activeWobbleIdx_ = 3;
    int pendingWobbleIdx_ = 3;
    int wobbleDebounceSamples_ = 0;
    int atHoldoffSamples_ = 0;
    float rawPolyAt_ = 0.0f;
    float rawChanAt_ = 0.0f;
    float velNorm_ = 0.8f;
    float pitchBendSt_ = 0.0f;
    float curPulsePw_ = 0.10f;
    float boreHalfPeriodSamples_ = 300.0f;
    float boreDelayInc_ = 0.0f;
    float boreLinMix_ = 0.0f;
    float boreLinAtkCoef_ = 0.037f;
    float boreLinRelCoef_ = 0.996f;
    float curBorePeriodSamples_ = 600.0f;
    float prevSubTrig_ = 0.0f;
    float subPosPeak_ = 0.0f;
    float subNegPeak_ = 0.0f;
    int subEdgeSamples_ = 0;
    float subPhaseOffset_ = 0.0f;
    float subPhaseRemaining_ = 0.0f;
    float subPllSlewCoef_ = 0.0028f;
    float postDrive_ = 1.0f;
    float postComp_ = 1.0f;
    float tootTransient_ = 0.0f;
    float slapPitchEnv_ = 0.0f;
    float slapClickEnv_ = 0.0f;
    float barkTransient_ = 0.0f;
    float tootDecayCoef_ = 0.9998f;
    float slapPitchDecayCoef_ = 0.9988f;
    float slapClickDecayCoef_ = 0.995f;
    float barkDecayCoef_ = 0.9997f;
    float bodyEnv_ = 0.0f;
    float envAtkCoef_ = 0.997f;
    float envRelCoef_ = 0.9998f;
    double phraseCursor_ = 0.0;
    int lastStepIdx_ = -1;
    float prevStepPhase_ = 1.0f;

    // UI telemetry & program sync state
    int blocksSinceReset_ = 0;
    int samplesSinceNotify_ = 0;
    float lastSentBreathViz_ = -1.0f;
    float lastSentVowelViz_ = -1.0f;
    int lastSentStepViz_ = -1;
    int lastProgram_ = 0;
};

MPC_PLUGIN_ENTRY(Didje)
