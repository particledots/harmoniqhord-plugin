// The step lanes of the Bass sequencer (milestone 4, second slice). Plain C++17, no JUCE.
//
// What it holds. 16 patterns, each with four lanes of 16 steps: PITCH, PROB, GATE and ACCENT. Every value is a whole number 0 to
// 100 (the height of the bar on the panel). The patterns are saved with the project but are NOT controls (they cannot be
// automated); which pattern is played IS a control (Bass pattern), so it can be automated.
//
// What each lane means for one step of the bass line:
//   PITCH   how high the note is. 0 = the lowest note of the pool, 100 = the highest. The pool is two octaves, from the root up
//           to the root two octaves higher, and what is in it depends on the Notes menu: "Chord only" = the chord's notes
//           (root, third, fifth, repeated in each octave, ending on the top root), "Chord + scale" = every note of the chosen
//           scale. The bar is snapped to the nearest note of the pool, so the line is always in tune with the chord or scale.
//           50 is always the root one octave up.
//   PROB    the chance that the step plays, 0 to 100 %. 0 = a rest. A chance below 100 % is drawn from the seed and the step
//           count (no running random stream), so the same Seed gives the same line every time and after any host jump.
//   GATE    how long the note sounds: 0 to 100 % of two steps (50 % = one step). The Gate knob scales every step's gate.
//   ACCENT  how strong the note is. 0 = plain, 100 = accented. The Accent knob sets how much louder an accented note is than a
//           plain one (0 = no difference).
// The knobs Prob, Gate and Accent are global: Prob multiplies every step's chance (100 % = as drawn), Gate scales every gate
// (the middle = as drawn), Accent is the accent depth.

#pragma once

#include "Chords.h"
#include "Scales.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace hqh
{
    inline constexpr int kSeqPatterns = 16;
    inline constexpr int kSeqLanes = 4;
    inline constexpr int kSeqSteps = 16;
    inline constexpr int kSeqBytes = kSeqPatterns * kSeqLanes * kSeqSteps;       // 1024: the saved form
    inline constexpr int kSeqBase = 36;                                          // the lowest root: MIDI 36 + the root's pitch class (same as kBassBase)

    enum SeqLane { LanePitch = 0, LaneProb = 1, LaneGate = 2, LaneAccent = 3 };
    inline constexpr const char* kSeqLaneNames[kSeqLanes] = { "PITCH", "PROB", "GATE", "ACCENT" };

    // Where a lane is stored: pattern, lane, step -> byte number (the order of the saved form and of the panel's memory).
    inline constexpr int seqIndex (int pattern, int lane, int step) { return (pattern * kSeqLanes + lane) * kSeqSteps + step; }

    // ---- the starting patterns: four little lines that repeat (patterns 1, 5, 9, 13 are the first, and so on) ----
    // Written as text like the rhythms: R root, T third, F fifth, O root an octave up, . = a rest (chance 0).
    struct SeqStart { const char* notes; int gate; };
    inline constexpr SeqStart kSeqStarts[4] = {
        { "R.R.F.R.R.R.F.R.", 75 },       // the Rock 1 bass line
        { "R.O.R.O.R.O.R.O.", 60 },       // root and octave
        { "R.......F.......", 100 },      // two long notes
        { "R..R..R.R..R..F.", 70 },       // off-beat
    };
    // The PITCH value of each letter. The numbers are chosen so that the letter is the right note both in the chord pool and in the
    // pool of a seven-note or five-note scale (the fifth sits at 29: chord pool note 3, scale degree 5).
    inline constexpr int seqLetterPitch (char c) { return c == 'T' ? 14 : (c == 'F' ? 29 : (c == 'O' ? 50 : 0)); }

    struct SeqPattern
    {
        std::uint8_t v[kSeqLanes][kSeqSteps];
        SeqPattern();                                   // the first starting pattern
        explicit SeqPattern (int startIndex);           // the starting pattern of pattern number startIndex (0 to 15)
        bool operator== (const SeqPattern& o) const
        {
            for (int l = 0; l < kSeqLanes; ++l)
                for (int s = 0; s < kSeqSteps; ++s)
                    if (v[l][s] != o.v[l][s]) return false;
            return true;
        }
    };

    inline SeqPattern::SeqPattern (int startIndex)
    {
        const SeqStart& d = kSeqStarts[((startIndex % 4) + 4) % 4];
        for (int s = 0; s < kSeqSteps; ++s)
        {
            const char c = d.notes[s];
            v[LanePitch][s] = (std::uint8_t) seqLetterPitch (c);
            v[LaneProb][s] = (std::uint8_t) (c == '.' ? 0 : 100);
            v[LaneGate][s] = (std::uint8_t) d.gate;
            v[LaneAccent][s] = (std::uint8_t) (s % 4 == 0 ? 100 : 0);
        }
    }
    inline SeqPattern::SeqPattern() : SeqPattern (0) {}

    // ---- pitch ----

    // The fifth of the bass letter F: the same rule as the rhythm's own bass (a diminished chord has a flat fifth, an augmented a sharp one).
    inline int seqFifth (int rows)
    {
        const int r = normaliseRows (rows);
        return r == 3 ? 6 : (r == 7 ? 8 : 7);
    }

    // The notes a PITCH bar can land on, as semitones above the pool's root, lowest first. Returns how many (7 for the chord, 9 to 25 for a scale).
    inline int seqPitchPool (int rows, bool useScale, int scale, int* out)
    {
        int n = 0;
        if (! useScale)
        {
            const int r = normaliseRows (rows);
            const int t = chordShape (r).three[1], f = seqFifth (r);
            const int iv[3] = { 0, t, f };
            for (int oct = 0; oct < 2; ++oct)
                for (int i = 0; i < 3; ++i) out[n++] = iv[i] + 12 * oct;
            out[n++] = 24;
            return n;
        }
        const unsigned mask = scaleMask (scale);
        for (int s = 0; s <= 24; ++s)
            if (((mask >> (s % 12)) & 1u) != 0) out[n++] = s;
        return n;
    }

    // The MIDI note of a PITCH value. chordRoot = the chord's root (pitch class); scaleRoot = the Root menu (-1 = follows the chord).
    // With "Chord only" the Root menu has no say: the notes are the chord's own.
    inline int seqPitchMidi (int value, int chordRoot, int rows, bool useScale, int scale, int scaleRoot)
    {
        int pool[25];
        const int n = seqPitchPool (rows, useScale, scale, pool);
        const int pc = (useScale && scaleRoot >= 0) ? scaleRoot : chordRoot;
        const int v = std::min (100, std::max (0, value));
        const int i = std::min (n - 1, std::max (0, (int) std::lround ((double) v / 100.0 * (double) (n - 1))));
        return kSeqBase + ((pc % 12) + 12) % 12 + pool[i];
    }

    // ---- gate and accent ----

    inline constexpr float kSeqGateMinSteps = 0.1f, kSeqGateMaxSteps = 4.0f;

    // Note length in steps: the lane's value is 0 to 100 % of two steps; the Gate knob (0 to 1, the middle = as drawn) scales it by
    // 0.5 to 2 (a factor of two either way).
    inline float seqGateSteps (int laneValue, float gateKnob)
    {
        const double lane = (double) std::min (100, std::max (0, laneValue)) / 100.0 * 2.0;
        const double k = std::min (1.0, std::max (0.0, (double) gateKnob));
        const double g = lane * std::exp2 ((k - 0.5) * 2.0);
        return (float) std::min ((double) kSeqGateMaxSteps, std::max ((double) kSeqGateMinSteps, g));
    }

    // Strength 0.4 to 1: an accented step (100) is always 1; a plain step (0) is 1 - 0.6 x depth (the Accent knob, 0 to 1).
    inline float seqLevel (int laneValue, float accentKnob)
    {
        const double a = (double) std::min (100, std::max (0, laneValue)) / 100.0;
        const double d = std::min (1.0, std::max (0.0, (double) accentKnob));
        return (float) (1.0 - 0.6 * d * (1.0 - a));
    }

    // The strength of a plain (unaccented) step: used for a note that Vary adds.
    inline float seqPlainLevel (float accentKnob) { return seqLevel (0, accentKnob); }
}
