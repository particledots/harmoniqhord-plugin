// The step lanes of the Bass sequencer (milestone 4, second and third slice). Plain C++17, no JUCE.
//
// What it holds. 16 patterns, each with seven lanes of 16 steps: PITCH, PROB, GATE and ACCENT (second slice), RATCH, OCT and COND
// (third slice). The first four hold a whole number 0 to 100 (the height of the bar on the panel); the other three hold a small
// number each (see below). The patterns are saved with the project but are NOT controls (they cannot be automated); which pattern is
// played IS a control (Bass pattern), so it can be automated.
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
//   RATCH   (third slice) how many times the note is struck inside its step: 1 to 4, evenly spaced. 1 = a single note, as before.
//           Each hit lasts the step's gate length, but never longer than its own slot (so a long gate gives re-struck, joined notes
//           and a short gate gives separate short ones).
//   OCT     (third slice) the note is moved by whole octaves: stored as 0 to 4 for -2 .. +2 (2 = no change). A note that would
//           leave the bass range is moved back by octaves.
//   COND    (third slice) the step plays only on some passes: stored as an index into kSeqConds. A "pass" is one go through the
//           rhythm's bar (16, 12 or 8 steps), counted from the song position (host playing) or from Start, so it is worked out from
//           the step count and stays locked to the host and to loops. "-" = every pass; "A:B" = the A-th pass of every B ("1:2" =
//           passes 1, 3, 5 ..., "2:2" = passes 2, 4, 6 ...); "!1" = every pass except the first. A step that does not play on this
//           pass is a rest (Prob is only asked when the condition is met).
// The knobs Prob, Gate and Accent are global: Prob multiplies every step's chance (100 % = as drawn), Gate scales every gate
// (the middle = as drawn), Accent is the accent depth.
//
// The four edit buttons (REVERSE, INVERSE, TRANSPOSE, MUTATE) are one-click changes to the pattern on screen (seqApplyEdit below).

#pragma once

#include "Chords.h"
#include "Scales.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace hqh
{
    inline constexpr int kSeqPatterns = 16;
    inline constexpr int kSeqLanesV1 = 4;                                        // the lanes of 0.5.0 (the saved form "1:")
    inline constexpr int kSeqLanes = 7;
    inline constexpr int kSeqSteps = 16;
    inline constexpr int kSeqBytesV1 = kSeqPatterns * kSeqLanesV1 * kSeqSteps;   // 1024: the saved form of 0.5.0
    inline constexpr int kSeqBytes = kSeqPatterns * kSeqLanes * kSeqSteps;       // 1792: the saved form since 0.6.0 ("2:")
    inline constexpr int kSeqBase = 36;                                          // the lowest root: MIDI 36 + the root's pitch class (same as kBassBase)

    enum SeqLane { LanePitch = 0, LaneProb = 1, LaneGate = 2, LaneAccent = 3, LaneRatch = 4, LaneOct = 5, LaneCond = 6 };
    inline constexpr const char* kSeqLaneNames[kSeqLanes] = { "PITCH", "PROB", "GATE", "ACCENT", "RATCH", "OCT", "COND" };

    // Where a lane is stored: pattern, lane, step -> byte number (the order of the saved form and of the panel's memory).
    inline constexpr int seqIndex (int pattern, int lane, int step) { return (pattern * kSeqLanes + lane) * kSeqSteps + step; }
    // The same in the saved form of 0.5.0 (four lanes a pattern): used to open an older project.
    inline constexpr int seqIndexV1 (int pattern, int lane, int step) { return (pattern * kSeqLanesV1 + lane) * kSeqSteps + step; }

    // ---- the small lanes: ranges ----
    inline constexpr int kSeqRatchMax = 4;                  // RATCH 1 .. 4
    inline constexpr int kSeqOctRange = 2;                  // OCT -2 .. +2 (stored 0 .. 4)
    inline constexpr int kSeqOctLowest = 28;                // a moved note is brought back by octaves into 28 .. 83
    inline constexpr int kSeqOctHighest = 83;

    struct SeqCondDef { const char* name; int a; int b; };  // "a of every b"; b = 0: every pass; a = -1: every pass but the first
    inline constexpr int kSeqNumConds = 11;
    inline constexpr SeqCondDef kSeqConds[kSeqNumConds] = {
        { "-", 0, 0 }, { "1:2", 1, 2 }, { "2:2", 2, 2 }, { "1:3", 1, 3 }, { "2:3", 2, 3 }, { "3:3", 3, 3 },
        { "1:4", 1, 4 }, { "2:4", 2, 4 }, { "3:4", 3, 4 }, { "4:4", 4, 4 }, { "!1", -1, 0 } };

    inline constexpr int seqLaneMin (int lane) { return lane == LaneRatch ? 1 : 0; }
    inline constexpr int seqLaneMax (int lane)
    {
        return lane == LaneRatch ? kSeqRatchMax : (lane == LaneOct ? 2 * kSeqOctRange : (lane == LaneCond ? kSeqNumConds - 1 : 100));
    }
    inline constexpr int seqLaneDefault (int lane) { return lane == LaneRatch ? 1 : (lane == LaneOct ? kSeqOctRange : 0); }
    inline int seqClamp (int lane, int value)
    {
        const int l = std::min (kSeqLanes - 1, std::max (0, lane));
        return std::min (seqLaneMax (l), std::max (seqLaneMin (l), value));
    }
    // What the cell of a small lane shows: "1" .. "4", "-2" .. "+2" ("0" for no change), the condition's name.
    inline int seqRatchetOf (int v) { return std::min (kSeqRatchMax, std::max (1, v)); }
    inline int seqOctaveOf (int v) { return std::min (2 * kSeqOctRange, std::max (0, v)) - kSeqOctRange; }

    inline long long seqFloorDiv (long long a, long long b)
    {
        long long q = a / b;
        if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
        return q;
    }

    // Does a step with this condition play on this pass (0 = the first pass; negative = a count-in before bar 1)?
    inline bool seqCondPasses (int cond, long long pass)
    {
        const SeqCondDef& d = kSeqConds[std::min (kSeqNumConds - 1, std::max (0, cond))];
        if (d.a < 0) return pass != 0;
        if (d.b == 0) return true;
        const long long m = ((pass % d.b) + d.b) % d.b;
        return m == (long long) (d.a - 1);
    }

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

    // ---- Chain (fourth slice): the patterns play one after another by themselves. Each pattern has a number of PLAYS (0 = left out,
    // 1 to 8 = how many passes through the bar it plays); one pass is one bar of the rhythm. After the last pattern it starts again from
    // the first. Which pattern plays on a pass is worked out from the pass number alone (no counter is kept), so it is the same on every
    // play and stays locked to the host and to loop jumps.
    inline constexpr int kChainMaxPlays = 8;
    inline int seqChainTotal (const std::uint8_t* plays)
    {
        int t = 0;
        for (int i = 0; i < kSeqPatterns; ++i) t += std::min (kChainMaxPlays, (int) plays[i]);
        return t;
    }
    // The pattern (0 to 15) that plays on pass number `pass` (it may be negative: a count-in before bar 1), or -1 when no pattern has any plays.
    inline int seqChainPattern (const std::uint8_t* plays, long long pass)
    {
        const int total = seqChainTotal (plays);
        if (total <= 0) return -1;
        long long m = pass % total;
        if (m < 0) m += total;
        for (int i = 0; i < kSeqPatterns; ++i)
        {
            const int n = std::min (kChainMaxPlays, (int) plays[i]);
            if (m < n) return i;
            m -= n;
        }
        return -1;
    }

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
            v[LaneRatch][s] = (std::uint8_t) seqLaneDefault (LaneRatch);
            v[LaneOct][s] = (std::uint8_t) seqLaneDefault (LaneOct);
            v[LaneCond][s] = (std::uint8_t) seqLaneDefault (LaneCond);
        }
    }
    inline SeqPattern::SeqPattern() : SeqPattern (0) {}

    // Turns the saved form of 0.5.0 (1024 bytes, four lanes) into the present one (1792 bytes): the four lanes are copied, the three
    // new ones get the starting values (one hit, no octave shift, every pass).
    inline void seqUpgradeV1 (const std::uint8_t* v1, std::uint8_t* out)
    {
        for (int p = 0; p < kSeqPatterns; ++p)
        {
            const SeqPattern start (p);
            for (int l = 0; l < kSeqLanes; ++l)
                for (int s = 0; s < kSeqSteps; ++s)
                    out[seqIndex (p, l, s)] = l < kSeqLanesV1 ? (std::uint8_t) seqClamp (l, v1[seqIndexV1 (p, l, s)]) : start.v[l][s];
        }
    }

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

    // The OCT lane: the note moved by whole octaves (nothing happens at the middle value); a note that would leave 28 .. 83 is brought
    // back by octaves.
    inline int seqApplyOctave (int midi, int octValue)
    {
        const int o = seqOctaveOf (octValue);
        if (o == 0) return midi;
        int m = midi + 12 * o;
        while (m < kSeqOctLowest) m += 12;
        while (m > kSeqOctHighest) m -= 12;
        return m;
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

    // How long each hit of a ratcheted step lasts, in steps: the step's gate, but never longer than the hit's own slot (1 / hits of a step).
    // gateSteps <= 0 means "the rhythm's own bass length", which is one step for this purpose.
    inline float seqRatchetHitSteps (float gateSteps, int hits)
    {
        const int n = std::min (kSeqRatchMax, std::max (1, hits));
        return std::min (gateSteps > 0.0f ? gateSteps : 1.0f, 1.0f) / (float) n;
    }

    // ---- the four edit buttons ----

    enum SeqEdit { SeqEditReverse = 0, SeqEditInverse = 1, SeqEditTranspose = 2, SeqEditMutate = 3 };
    inline constexpr int kSeqNumEdits = 4;
    inline constexpr const char* kSeqEditNames[kSeqNumEdits] = { "REVERSE", "INVERSE", "TRANSPOSE", "MUTATE" };

    inline std::uint64_t seqMix64 (std::uint64_t x)
    {
        x += 0x9e3779b97f4a7c15ULL;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
        return x ^ (x >> 31);
    }
    // A number in [0, 1) from a key and a counter (nothing is kept between calls).
    inline double seqUnit (std::uint64_t key, std::uint64_t n)
    {
        const std::uint64_t h = seqMix64 (seqMix64 (key) ^ (n * 0xd1342543de82ef95ULL));
        return (double) (h >> 11) * (1.0 / 9007199254740992.0);
    }

    // Moves a PITCH value by whole notes of the pool (poolSize notes, 7 for the chord, up to 25 for a scale). The bar is first snapped to
    // its nearest note; delta +1 = the next note up. wrap: past the top it comes round to the bottom; otherwise it stops at the ends.
    inline int seqPitchMove (int value, int poolSize, int delta, bool wrap)
    {
        const int n = std::max (2, poolSize);
        const int i = std::min (n - 1, std::max (0, (int) std::lround ((double) std::min (100, std::max (0, value)) / 100.0 * (double) (n - 1))));
        int j = i + delta;
        j = wrap ? ((j % n) + n) % n : std::min (n - 1, std::max (0, j));
        return std::min (100, std::max (0, (int) std::lround ((double) j * 100.0 / (double) (n - 1))));
    }

    // One click of an edit button on the first `steps` steps of a pattern (the steps the chosen rhythm uses: 16, 12 or 8; the
    // steps after them are left alone). It changes the pattern for good (the panel keeps one step of undo).
    //   Reverse    the steps play backwards: whole steps move, every lane together.
    //   Inverse    PITCH is turned upside down inside the pattern's own range (the highest note becomes the lowest), and OCT is turned
    //              round (+1 becomes -1). Done twice it is the pattern again.
    //   Transpose  every PITCH moves up one note of the pool (the chord's, or the scale's, as the Notes menu says); past the top it comes
    //              round to the bottom.
    //   Mutate     about 60 % of the steps get a new PITCH (1 to 3 notes of the pool up or down, never past the ends), and about
    //              25 % of the steps change their gate (70 %: a new gate length; 30 %: the step is switched on or off by Prob).
    //              key picks the dice: a new key gives a new result, the same key the same.
    inline void seqApplyEdit (SeqPattern& p, int edit, int steps, int poolSize, std::uint64_t key)
    {
        const int L = std::min (kSeqSteps, std::max (1, steps));
        switch (edit)
        {
            case SeqEditReverse:
                for (int l = 0; l < kSeqLanes; ++l) std::reverse (p.v[l], p.v[l] + L);
                break;
            case SeqEditInverse:
            {
                int lo = 100, hi = 0;
                for (int s = 0; s < L; ++s) { lo = std::min (lo, (int) p.v[LanePitch][s]); hi = std::max (hi, (int) p.v[LanePitch][s]); }
                for (int s = 0; s < L; ++s)
                {
                    if (hi > lo) p.v[LanePitch][s] = (std::uint8_t) (lo + hi - (int) p.v[LanePitch][s]);
                    p.v[LaneOct][s] = (std::uint8_t) (2 * kSeqOctRange - seqClamp (LaneOct, p.v[LaneOct][s]));
                }
                break;
            }
            case SeqEditTranspose:
                for (int s = 0; s < L; ++s) p.v[LanePitch][s] = (std::uint8_t) seqPitchMove (p.v[LanePitch][s], poolSize, 1, true);
                break;
            case SeqEditMutate:
            {
                static const int kGates[8] = { 10, 25, 40, 50, 60, 75, 90, 100 };
                for (int s = 0; s < L; ++s)
                {
                    const std::uint64_t n = (std::uint64_t) s * 8u;
                    if (seqUnit (key, n + 0) < 0.60)
                    {
                        const double m = seqUnit (key, n + 1);
                        const int mag = m < 0.5 ? 1 : (m < 0.8 ? 2 : 3);
                        p.v[LanePitch][s] = (std::uint8_t) seqPitchMove (p.v[LanePitch][s], poolSize, seqUnit (key, n + 2) < 0.5 ? -mag : mag, false);
                    }
                    if (seqUnit (key, n + 3) < 0.25)
                    {
                        if (seqUnit (key, n + 4) < 0.70)
                            p.v[LaneGate][s] = (std::uint8_t) kGates[std::min (7, (int) (seqUnit (key, n + 5) * 8.0))];
                        else
                            p.v[LaneProb][s] = (std::uint8_t) (p.v[LaneProb][s] > 0 ? 0 : 100);
                    }
                }
                break;
            }
            default: break;
        }
    }
}
