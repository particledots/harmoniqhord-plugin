// The chord table and the plate's note map. Plain C++17, no JUCE.
//
// Three rows of buttons: Major, Minor, 7th. Pressed together they make the other four chord types [V] (the owner's
// manuals). A chord is a root (pitch class, 0 = C) plus a set of rows (a bit mask: 1 Major, 2 Minor, 4 7th);
// no row at all is read as Major.
//
// Notes with "3 notes" [I]: the circuit write-up reports three signals into the dividers, so a chord has three pitch
// classes; seventh chords then leave out the 5th. "All chord notes" [D] adds the 5th back to the sevenths.

#pragma once

#include <cmath>

namespace hqh
{
    enum RowBits { RowMajor = 1, RowMinor = 2, RowSeventh = 4 };

    inline constexpr int kNumRoots = 12;
    inline constexpr const char* kRootNames[kNumRoots] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

    // The root order of the buttons, left to right: the circle of fifths [V] (pitch classes).
    inline constexpr int kButtonRoots[kNumRoots] = { 1, 8, 3, 10, 5, 0, 7, 2, 9, 4, 11, 6 };

    struct ChordShape
    {
        const char* suffix;     // after the root name: "", "m", "7", "maj7", "m7", "aug", "dim"
        const char* word;       // "major", "minor", "seventh", ...
        int nThree;  int three[4];
        int nAll;    int all[4];
    };

    inline int normaliseRows (int rows) { rows &= 7; return rows == 0 ? RowMajor : rows; }

    inline const ChordShape& chordShape (int rows)
    {
        static const ChordShape table[8] = {
            /* 0 (unused) */ { "",     "major",         3, { 0, 4, 7 },  3, { 0, 4, 7 } },
            /* 1 Major    */ { "",     "major",         3, { 0, 4, 7 },  3, { 0, 4, 7 } },
            /* 2 Minor    */ { "m",    "minor",         3, { 0, 3, 7 },  3, { 0, 3, 7 } },
            /* 3 Maj+Min  */ { "dim",  "diminished",    3, { 0, 3, 6 },  3, { 0, 3, 6 } },
            /* 4 7th      */ { "7",    "seventh",       3, { 0, 4, 10 }, 4, { 0, 4, 7, 10 } },
            /* 5 Maj+7th  */ { "maj7", "major seventh", 3, { 0, 4, 11 }, 4, { 0, 4, 7, 11 } },
            /* 6 Min+7th  */ { "m7",   "minor seventh", 3, { 0, 3, 10 }, 4, { 0, 3, 7, 10 } },
            /* 7 all three*/ { "aug",  "augmented",     3, { 0, 4, 8 },  3, { 0, 4, 8 } },
        };
        return table[normaliseRows (rows)];
    }

    // The intervals of a chord (semitones above the root); returns how many (3 or 4).
    inline int chordIntervals (int rows, bool allNotes, int* out)
    {
        const ChordShape& s = chordShape (rows);
        const int n = allNotes ? s.nAll : s.nThree;
        const int* src = allNotes ? s.all : s.three;
        for (int i = 0; i < n; ++i) out[i] = src[i];
        return n;
    }

    // The plate [I]: gate k (0 = lowest) plays chord tone (k mod n) in octave (k div n) above the lowest root. With 3 notes
    // that is four octaves of three notes plus the top root: 13 gates. The lowest root is MIDI 48 + root (Logic name C2 for
    // C); Plate octave moves the whole plate by whole octaves.
    inline constexpr int kPlateBaseMidi = 48;

    inline int gateMidi (int root, int rows, bool allNotes, int plateOctave, int gate)
    {
        int iv[4];
        const int n = chordIntervals (rows, allNotes, iv);
        return kPlateBaseMidi + root + 12 * plateOctave + iv[gate % n] + 12 * (gate / n);
    }

    // The organ plays the chord in the octave from MIDI 48 + root, doubled one octave up [I].
    inline int organMidi (int root, int tone, int rows, bool allNotes)
    {
        int iv[4];
        const int n = chordIntervals (rows, allNotes, iv);
        return kPlateBaseMidi + root + iv[tone < n ? tone : n - 1];
    }

    // The 27-chord mode (milestone 3). The OM-27 has nine root buttons, Eb Bb F C G D A E B, in three rows Major, Minor, 7th
    // [V-schematic: the button matrix of the OM-27 service schematic]. They are the middle nine of the twelve columns here.
    // Its flip-flop chains are Root, 3rd and 5th/7th, so a chord has three notes, and a 7th button puts the 7th in the place
    // of the 5th [V-schematic: the 4001 logic ahead of the 5/7 chain]; that is the same "3 notes" rule as the 84 mode.
    inline bool root27Available (int pc)
    {
        return pc == 3 || pc == 10 || pc == 5 || pc == 0 || pc == 7 || pc == 2 || pc == 9 || pc == 4 || pc == 11;
    }
    // One button type at a time. [I] The manual does not say what two buttons pressed together do, so when more than one row
    // arrives (MIDI row keys together, automation, a chord left from the 84 mode) the 7th wins, then Minor.
    inline int single27 (int rows)
    {
        rows &= 7;
        return (rows & RowSeventh) ? RowSeventh : ((rows & RowMinor) ? RowMinor : RowMajor);
    }

    inline double midiToHz (double midi) { return 440.0 * std::exp2 ((midi - 69.0) / 12.0); }
}
