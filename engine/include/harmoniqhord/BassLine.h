// The bass line of the Auto bass, as a pure function of the step count (milestone 4, first slice). Plain C++17, no JUCE.
//
// What it does. Every bass step of the chosen rhythm (the letters R T F S O of its "bass" row) is one slot. Four controls shape
// what each slot plays:
//
//   Direction  the order the slots of the bar are read in. Forward is the rhythm as written. Pendulum, Drunk walk, Random
//              no-repeat and Chance mix are the play orders carried over from Fractal-Garden / Dotriaconta-tone (Bryn's own code).
//   Vary       how often a slot is changed: a note dropped, a note moved, or a note added on a rest. 0 = never (the line is exactly
//              the rhythm's). The first slot of every bar is never touched. Kick, snare and the other drums are never touched.
//   Notes      the pool for the changes: "Chord only" (chord notes) or "Chord + scale" (a moved note shifts one step of the scale;
//              an added note is a passing note, a scale step above or below the note that comes next).
//   Scale      one of 28 scales, rooted on the chord's root.
//   Seed       the dice. The same seed gives the same line every time.
//   Root       (second slice) the root of the scale: the chord's root ("follows the chord", the default) or a fixed note.
//   Sequenced  (second slice) when on, the notes are not read from the rhythm's bass row but from the step lanes (SeqBass.h): Pitch,
//              Prob, Gate and Accent of the chosen pattern, shaped by the Prob, Gate and Accent knobs. Direction, Vary, Notes, Scale,
//              Root and Seed work on that line exactly as they do on the rhythm's own. The lanes are 16 steps; a rhythm with fewer
//              steps in its bar (Waltz 12, March 8) reads the first 12 or 8. (Third slice) three more lanes: Ratch (hits per step),
//              Oct (moves the note by octaves) and Cond (the step plays only on some passes of the bar, see SeqBass.h).
//
// Everything is a pure function of the step count k (steps since the start of the song's grid when the host is playing, since
// Start otherwise): there is no state, so the result is the same whatever the block size, after a loop or a jump, and in every
// instance with the same settings. That is what keeps it locked to the host.

#pragma once

#include "RhythmPatterns.h"
#include "Scales.h"
#include "SeqBass.h"

#include <cstdint>

namespace hqh
{
    inline constexpr int kBassBase = 36;           // the bass is the chord's root in MIDI 36 .. 47 (+ up to an octave)
    inline constexpr int kBassLowest = 28;         // changed notes are folded into this range (octaves)
    inline constexpr int kBassHighest = 70;

    enum Direction { DirForward = 0, DirPendulum = 1, DirDrunk = 2, DirRandomNoRepeat = 3, DirChanceMix = 4 };
    // The ORDER of these lists is frozen: they are the menus of the Bass direction and Bass notes controls.
    inline constexpr const char* kDirectionNames[] = { "Forward", "Pendulum", "Drunk walk", "Random no-repeat", "Chance mix" };
    inline constexpr int kNumDirections = (int) (sizeof (kDirectionNames) / sizeof (kDirectionNames[0]));

    enum BassNotes { BassNotesChord = 0, BassNotesScale = 1 };
    inline constexpr const char* kBassNotesNames[] = { "Chord only", "Chord + scale" };
    inline constexpr int kNumBassNotes = 2;

    inline constexpr int kBassSeedMax = 999;

    struct BassSettings
    {
        int direction = DirForward;
        float vary = 0.0f;               // 0 to 1
        int seed = 0;                    // 0 to kBassSeedMax
        int scale = 0;                   // index into kScaleNames
        int notes = BassNotesChord;
        int scaleRoot = -1;              // the Root menu: -1 = follows the chord, 0 to 11 = a fixed note (second slice)
        // the Sequenced bass (second slice): the step lanes of the chosen pattern and the three knobs that shape them
        bool seqOn = false;
        float prob = 1.0f;               // Prob knob: multiplies every step's chance (1 = as drawn)
        float gateAmt = 0.5f;            // Gate knob: the middle = as drawn
        float accentAmt = 0.5f;          // Accent knob: how much louder accented steps are
        SeqPattern seq;
        // Chain (fourth slice): when on and any pattern has plays, the pattern that plays on each bar is picked from chainPats by chainPlays;
        // `seq` (the chosen pattern) is then only what the panel shows and edits. chainPats is only filled while the chain is on.
        bool chainOn = false;
        std::uint8_t chainPlays[kSeqPatterns] = {};
        SeqPattern chainPats[kSeqPatterns];
        // the plain bass of milestone 2 and 3: nothing changes
        bool isPlain() const { return direction == DirForward && vary <= 0.0f && ! seqOn; }
    };

    // What a slot plays: a note or a rest. gate (in steps) and level are only given by the Sequenced bass; gate 0 = the rhythm's own
    // bass length, level 1 = full.
    // ratchet (third slice): how many times the note is struck inside its step (1 = once; only the Sequenced bass gives more).
    struct BassNote { bool play = false; int midi = 0; float gate = 0.0f; float level = 1.0f; int ratchet = 1; };

    // The semitones above the chord's root of a bass letter (R T F S O).
    int bassOffsetOf (char letter, int rows);

    // Which step of the pattern's bass row slot k reads (0 .. steps - 1). k may be negative (a count-in before bar 1).
    int bassStepIndex (long long k, int steps, const BassSettings&);

    // The pattern (0 to 15) the chain plays at slot k, or -1 when the chain is off, empty, or the bass is not the Sequenced bass. steps = the rhythm's bar length.
    int bassChainPattern (long long k, int steps, const BassSettings&);

    // What slot k plays for a chord (root = pitch class 0 .. 11, rows = the chord type bits): a note or a rest.
    BassNote bassSlot (const PatternDef&, long long k, int root, int rows, const BassSettings&);
}
