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
