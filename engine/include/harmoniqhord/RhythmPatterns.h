// The ten rhythm patterns, as plain text data. Plain C++17, no JUCE.
//
// No document gives the step patterns of the original (they sit in a closed ROM), so these are ORIGINAL: written here from
// general style conventions, not copied from anything. A complaint about one pattern is a text edit in this file and
// nothing else: the engine only reads this table.
//
// How to read a pattern. One bar is `steps` sixteenth notes (16 = 4/4, 12 = 3/4, 8 = 2/4); a beat is 4 steps.
// Every row has exactly `steps` characters, one per step:
//   drums (bd sd hh cl cy):  .  nothing    o  soft hit    x  normal hit    X  accent
//   bass:   .  nothing   R  the chord's root   T  its third   F  its fifth   S  a sixth   O  the root an octave up
//   chord:  .  nothing   x  an organ stab (only when a chord is held and the rhythm is running)
// The five drum rows are the five drum signals of the original's circuit: BD bass drum, SD snare, HH closed hat, CL claves,
// CY cymbal (here also the open hat of Disco and the ride of Swing).
// `shuffle`: 0 = straight; 1 = triplet feel (every "and" of a beat, steps 2, 6, 10 and 14, comes two thirds of a step late).
// `stabSteps`: how long an organ stab lasts. `bassSteps`: how long a bass note lasts.
// The names are the labels of the Rhythm control and must stay in this order (the control list is frozen).

#pragma once

namespace hqh
{
    inline constexpr int kNumRhythms84 = 10;
    inline constexpr int kMaxSteps = 16;

    struct PatternDef
    {
        const char* name;
        int steps;
        float shuffle;
        int stabSteps, bassSteps;
        const char *bd, *sd, *hh, *cl, *cy, *bass, *chord;
    };

    inline const PatternDef kPatterns84[kNumRhythms84] = {
        //   name       steps shuffle stab bass
        { "Rock 1",     16, 0.0f, 2, 2,
          /* bd    */ "X.......x.x.....",
          /* sd    */ "....X.......X...",
          /* hh    */ "X.x.x.x.X.x.x.x.",
          /* cl    */ "................",
          /* cy    */ "................",
          /* bass  */ "R.R.F.R.R.R.F.R.",
          /* chord */ "x...x...x...x..." },

        { "Rock 2",     16, 0.0f, 1, 2,
          /* bd    */ "X.....x.x.x.....",
          /* sd    */ "....X.......X..o",
          /* hh    */ "XoxoXoxoXoxoXoxo",
          /* cl    */ "................",
          /* cy    */ "................",
          /* bass  */ "R.R.R.R.R.R.R.F.",
          /* chord */ "x.x.x.x.x.x.x.x." },

        { "Disco",      16, 0.0f, 1, 2,
          /* bd    */ "X...X...X...X...",
          /* sd    */ "....X.......X...",
          /* hh    */ "o.o.o.o.o.o.o.o.",
          /* cl    */ "................",
          /* cy    */ "..x...x...x...x.",
          /* bass  */ "R.O.R.O.R.O.R.O.",
          /* chord */ "..x...x...x...x." },

        { "Latin",      16, 0.0f, 1, 2,
          /* bd    */ "X.....x.X.....x.",
          /* sd    */ "....o.......o...",
          /* hh    */ "o.o.o.o.o.o.o.o.",
          /* cl    */ "x..x..x...x.x...",
          /* cy    */ "................",
          /* bass  */ "R..R..R.R..R..R.",
          /* chord */ "..x..x..x..x..x." },

        { "Country",    16, 0.0f, 2, 4,
          /* bd    */ "X.......X.......",
          /* sd    */ "....x.......x...",
          /* hh    */ "o.o.o.o.o.o.o.o.",
          /* cl    */ "................",
          /* cy    */ "................",
          /* bass  */ "R.......F.......",
          /* chord */ "....x.......x..." },

        { "March",       8, 0.0f, 2, 4,
          /* bd    */ "X...x...",
          /* sd    */ "x.x.x.xx",
          /* hh    */ "........",
          /* cl    */ "........",
          /* cy    */ "........",
          /* bass  */ "R...F...",
          /* chord */ "..x...x." },

        { "Tango",      16, 0.0f, 1, 2,
          /* bd    */ "X...x...X...x...",
          /* sd    */ "......x.......x.",
          /* hh    */ "..x...x...x...x.",
          /* cl    */ "x..x....x..x....",
          /* cy    */ "................",
          /* bass  */ "R..R..F.R..R..F.",
          /* chord */ "x..x....x..x...." },

        { "Blues",      16, 1.0f, 1, 2,
          /* bd    */ "X.......x.......",
          /* sd    */ "....X.......X...",
          /* hh    */ "X.x.x.x.X.x.x.x.",
          /* cl    */ "................",
          /* cy    */ "................",
          /* bass  */ "R.T.F.S.O.S.F.T.",
          /* chord */ "..x...x...x...x." },

        { "Swing",      16, 1.0f, 2, 4,
          /* bd    */ "o...o...o...o...",
          /* sd    */ "......o.......o.",
          /* hh    */ "....x.......x...",
          /* cl    */ "................",
          /* cy    */ "x...x.x.x...x.x.",
          /* bass  */ "R...T...F...O...",
          /* chord */ "x.....x.....x..." },

        { "Waltz",      12, 0.0f, 2, 4,
          /* bd    */ "X...........",
          /* sd    */ "....x...x...",
          /* hh    */ "..o...o...o.",
          /* cl    */ "............",
          /* cy    */ "............",
          /* bass  */ "R...F...F...",
          /* chord */ "....x...x..." },
    };

    // ---- the 27-chord mode (milestone 3) ------------------------------------------------------------------------------
    // The OM-27's owner's guide gives six rhythms, and says any two can be combined [V-manual]. Their step patterns are not in
    // any document I may use, so these six are ORIGINAL too (same reading rules as above). The names are the labels of the
    // "Rhythm (27 chord)" control and must stay in this order (the control list is frozen).
    // Two rhythms together [I]: both run on the same step clock, each looping at its own length (a 12-step Waltz against a
    // 16-step Rock meets again every 48 steps); the drums of both sound, the bass and the organ stabs follow the first one.
    inline constexpr int kNumRhythms27 = 6;

    inline const PatternDef kPatterns27[kNumRhythms27] = {
        { "Rock",       16, 0.0f, 2, 2,
          /* bd    */ "X.......X.x.....",
          /* sd    */ "....X.......X...",
          /* hh    */ "x.x.x.x.x.x.x.x.",
          /* cl    */ "................",
          /* cy    */ "................",
          /* bass  */ "R.R.R.R.F.F.R.R.",
          /* chord */ "x...x...x...x..." },

        { "Waltz",      12, 0.0f, 2, 4,
          /* bd    */ "X...........",
          /* sd    */ "....x...x...",
          /* hh    */ "o.o.o.o.o.o.",
          /* cl    */ "............",
          /* cy    */ "............",
          /* bass  */ "R.....F.F...",
          /* chord */ "....x...x..." },

        { "Slow Rock",  16, 1.0f, 4, 4,
          /* bd    */ "X.......X.....x.",
          /* sd    */ "........X.......",
          /* hh    */ "x.x.x.x.x.x.x.x.",
          /* cl    */ "................",
          /* cy    */ "................",
          /* bass  */ "R.....R.F.....T.",
          /* chord */ "x.......x......." },

        { "Latin",      16, 0.0f, 1, 2,
          /* bd    */ "X..x..x.X..x..x.",
          /* sd    */ "....o.......o...",
          /* hh    */ "o.o.o.o.o.o.o.o.",
          /* cl    */ "x..x..x...x.x...",
          /* cy    */ "................",
          /* bass  */ "R..R..F.R..R..F.",
          /* chord */ "..x..x..x..x..x." },

        { "Fox Trot",   16, 0.0f, 2, 4,
          /* bd    */ "X.......X.......",
          /* sd    */ "....o.......o...",
          /* hh    */ "x.o.x.o.x.o.x.o.",
          /* cl    */ "................",
          /* cy    */ "................",
          /* bass  */ "R...T...F...S...",
          /* chord */ "..x...x...x...x." },

        { "Swing",      16, 1.0f, 2, 4,
          /* bd    */ "o...o...o...o...",
          /* sd    */ "......o.......o.",
          /* hh    */ "....x.......x...",
          /* cl    */ "................",
          /* cy    */ "x...x.x.x...x.x.",
          /* bass  */ "R...T...F...T...",
          /* chord */ "x.....x.....x..." },
    };

    // The pattern of a rhythm choice in either mode (the index is clamped).
    inline const PatternDef& patternDef (bool mode27, int index)
    {
        if (mode27) return kPatterns27[index < 0 ? 0 : (index >= kNumRhythms27 ? kNumRhythms27 - 1 : index)];
        return kPatterns84[index < 0 ? 0 : (index >= kNumRhythms84 ? kNumRhythms84 - 1 : index)];
    }
    inline int numRhythms (bool mode27) { return mode27 ? kNumRhythms27 : kNumRhythms84; }
}
