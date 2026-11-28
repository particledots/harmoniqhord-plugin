// What the sound engine is told by the plugin wrapper, and the few fixed numbers of the voice.
// Plain C++17, no JUCE.
//
// Labels used in the comments (same as in harmoniqhord-design-brief.md):
//   [V] verified from a published manual   [V-circuit] from a circuit write-up   [I] inferred   [D] a design choice of mine

#pragma once

#include <cmath>

namespace hqh
{
    inline constexpr int kNumGates  = 13;     // one gate per touch contact of the plate [V-circuit]
    inline constexpr int kNumGroups = 4;      // the four decay groups = the four octaves of the plate [I]
    inline constexpr int kNumGates27 = 12;    // the 27-chord mode: 12 touch circuits, no top-root bar [V-schematic: "same circuit x12"]

    enum HeldNote   { HeldRings = 0, HeldHolds = 1 };
    enum ChordNotes { ChordNotesThree = 0, ChordNotesAll = 1 };
    enum Quality    { QualityNormal = 0, QualityHigh = 1 };

    // Everything the engine reads from the controls. The continuous ones are smoothed inside the engine (about 20 ms);
    // the menus and whole numbers take effect at once (they only matter when a note starts).
    struct Params
    {
        float volume = 0.70f;
        float tuneCents = 0.0f;
        float voice1 = 0.50f;          // the wavy voice
        float voice2 = 0.50f;
        float sustain = 0.50f;
        float chordVolume = 0.50f;     // the organ
        float velocity = 0.50f;
        float decayTilt = 0.0f;
        float smear = 0.30f;
        float vibratoRate = 5.5f;
        float vibratoDepth = 0.50f;
        float brightness = 0.70f;
        float rhythmVolume = 0.50f;    // the drums (milestone 2)
        float bassVolume = 0.50f;      // the auto bass (milestone 2)
        int mode27 = 0;                // 1 = the "27 chord" mode (milestone 3): 12 bars, 9 roots x 3 types, one voice, chord memory
        int heldNote = HeldRings;
        int plateOctave = 0;
        int chordNotes = ChordNotesThree;
        int quality = QualityNormal;
    };

    // Starting guesses [I]/[D]: each is one number in one place, and each has a control on the panel.
    inline constexpr double kAttackSeconds     = 0.002;     // anti-click rise of a gate [D]
    inline constexpr double kDecayMinSeconds   = 0.12;      // Sustain 0: "banjo-like" [I]
    inline constexpr double kDecayMaxSeconds   = 6.0;       // Sustain 1 [I]
    inline constexpr double kVibratoMaxCents   = 30.0;      // Vibrato depth 1 (peak, either way) [D]
    inline constexpr double kOrganAttack       = 0.005;     // [D]
    inline constexpr double kOrganRelease      = 0.020;     // [D]
    inline constexpr double kKillSeconds       = 0.005;     // Instant off fade [D]
    inline constexpr double kQualityFadeSeconds = 0.010;    // Quality change cross-fade [D]
    inline constexpr double kSmoothSeconds     = 0.020;     // control smoothing [D]
    inline constexpr double kBrightLowHz       = 400.0;     // Brightness 0 [D]
    inline constexpr double kBrightHighHz      = 16000.0;   // Brightness 1 [D]

    inline int gateGroup (int gate) { const int g = gate / 3; return g > 3 ? 3 : g; }

    // How loud each bar of the plate is [V-schematic, read by eye]. The four resistor groups of the OM-84 schematic sit in
    // each gate's OUTPUT (R1-R4 33K, R5-R7 24K, R8-R10 18K, R11-R13 10K; groups of 4, 3, 3, 3 bars, bar 1 the lowest). They set
    // loudness, not decay: the decay parts are the same in every gate. Loudness is taken as 1/R, which is about 10 dB from the
    // lowest group to the highest. The amount is the one number to change if the ear wants less or more.
    inline constexpr int kNumLevelGroups = 4;
    inline constexpr double kGateOutputKOhm[kNumLevelGroups] = { 33.0, 24.0, 18.0, 10.0 };
    inline int levelGroup (int gate) { return gate < 4 ? 0 : (gate < 7 ? 1 : (gate < 10 ? 2 : 3)); }

    // The gain of each of the 13 gates: 1/R, scaled so the mean power of the 13 stays what it was when all bars were equal
    // (a strum is as loud as before; the highest bars come up, the lowest go down).
    inline void gateGains (float* out)
    {
        double g[kNumGates], sum = 0.0;
        for (int k = 0; k < kNumGates; ++k)
        {
            g[k] = kGateOutputKOhm[kNumLevelGroups - 1] / kGateOutputKOhm[levelGroup (k)];
            sum += g[k] * g[k];
        }
        const double norm = 1.0 / std::sqrt (sum / kNumGates);
        for (int k = 0; k < kNumGates; ++k) out[k] = (float) (g[k] * norm);
    }

    // The 27-chord mode [V-schematic, read by eye]: the same four output resistor values (33K, 24K, 18K, 10K) in groups of THREE
    // (R13-R15, R16-R18, R19-R21, R22-R24), 12 bars; the 13th (top-root) bar does not exist and gets no gain.
    inline int levelGroup27 (int gate) { return gate / 3 > 3 ? 3 : gate / 3; }
    inline void gateGains27 (float* out)
    {
        double g[kNumGates27], sum = 0.0;
        for (int k = 0; k < kNumGates27; ++k)
        {
            g[k] = kGateOutputKOhm[kNumLevelGroups - 1] / kGateOutputKOhm[levelGroup27 (k)];
            sum += g[k] * g[k];
        }
        const double norm = 1.0 / std::sqrt (sum / kNumGates27);
        for (int k = 0; k < kNumGates; ++k) out[k] = k < kNumGates27 ? (float) (g[k] * norm) : 0.0f;
    }

    // Time constant (seconds) of a gate's decay: Sustain sets it on an exponential curve, Decay tilt scales it by a power
    // of two per octave group (group 1.5 = the middle of the plate stays where Sustain puts it).
    inline double decaySeconds (float sustain, float tilt, int group)
    {
        const double s = sustain < 0.0f ? 0.0 : (sustain > 1.0f ? 1.0 : (double) sustain);
        const double base = kDecayMinSeconds * std::pow (kDecayMaxSeconds / kDecayMinSeconds, s);
        double t = base * std::pow (2.0, (double) tilt * ((double) group - 1.5));
        if (t < 0.02) t = 0.02;
        if (t > 30.0) t = 30.0;
        return t;
    }

    // The level a gate is struck at: Velocity 0 = always full, 1 = follows the key. The mouse strikes at 100/127.
    inline float strikeLevel (float velocityAmount, float velocity01)
    {
        const float v = velocity01 < 0.0f ? 0.0f : (velocity01 > 1.0f ? 1.0f : velocity01);
        const float a = (1.0f - velocityAmount) + velocityAmount * v;
        return a < 0.05f ? 0.05f : a;
    }
}
