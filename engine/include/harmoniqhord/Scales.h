// The 28 scales of the bass sequencer (milestone 4). Plain C++17, no JUCE.
//
// The same 28 scales, in the same order and with the same names, as Fractal-Garden, Dotriaconta-tone and the Scripter scripts
// (Bryn's own code, carried over). Each scale is a set of semitones above its root (0 = the root, always in the set). In the
// bass sequencer the root is the chord's root, so "Minor Pentatonic" over a C chord is C minor pentatonic.
// The ORDER of the list is frozen: it is the Bass scale control's menu.

#pragma once

#include <initializer_list>

namespace hqh
{
    inline constexpr const char* kScaleNames[] = {
        "Major (Ionian)", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Aeolian (Natural Minor)", "Locrian",
        "Harmonic Minor", "Melodic Minor", "Harmonic Major", "Hungarian Minor", "Phrygian Dominant",
        "Double Harmonic (Byzantine)", "Neapolitan Minor", "Neapolitan Major", "Enigmatic",
        "Major Pentatonic", "Minor Pentatonic", "Blues", "Hirajoshi", "In Sen", "Kumoi", "Iwato",
        "Whole Tone", "Octatonic (Whole-Half)", "Octatonic (Half-Whole)", "Prometheus", "Chromatic" };
    inline constexpr int kNumScales = (int) (sizeof (kScaleNames) / sizeof (kScaleNames[0]));

    namespace scales_detail
    {
        constexpr unsigned M (std::initializer_list<int> semitones)
        {
            unsigned m = 0;
            for (int s : semitones) m |= 1u << s;
            return m;
        }
        inline constexpr unsigned kMasks[kNumScales] = {
            M ({ 0, 2, 4, 5, 7, 9, 11 }),                  // Major (Ionian)
            M ({ 0, 2, 3, 5, 7, 9, 10 }),                  // Dorian
            M ({ 0, 1, 3, 5, 7, 8, 10 }),                  // Phrygian
            M ({ 0, 2, 4, 6, 7, 9, 11 }),                  // Lydian
            M ({ 0, 2, 4, 5, 7, 9, 10 }),                  // Mixolydian
            M ({ 0, 2, 3, 5, 7, 8, 10 }),                  // Aeolian (Natural Minor)
            M ({ 0, 1, 3, 5, 6, 8, 10 }),                  // Locrian
            M ({ 0, 2, 3, 5, 7, 8, 11 }),                  // Harmonic Minor
            M ({ 0, 2, 3, 5, 7, 9, 11 }),                  // Melodic Minor
            M ({ 0, 2, 4, 5, 7, 8, 11 }),                  // Harmonic Major
            M ({ 0, 2, 3, 6, 7, 8, 11 }),                  // Hungarian Minor
            M ({ 0, 1, 4, 5, 7, 8, 10 }),                  // Phrygian Dominant
            M ({ 0, 1, 4, 5, 7, 8, 11 }),                  // Double Harmonic (Byzantine)
            M ({ 0, 1, 3, 5, 7, 8, 11 }),                  // Neapolitan Minor
            M ({ 0, 1, 3, 5, 7, 9, 11 }),                  // Neapolitan Major
            M ({ 0, 1, 4, 6, 8, 10, 11 }),                 // Enigmatic
            M ({ 0, 2, 4, 7, 9 }),                         // Major Pentatonic
            M ({ 0, 3, 5, 7, 10 }),                        // Minor Pentatonic
            M ({ 0, 3, 5, 6, 7, 10 }),                     // Blues
            M ({ 0, 2, 3, 7, 8 }),                         // Hirajoshi
            M ({ 0, 1, 5, 7, 10 }),                        // In Sen
            M ({ 0, 2, 3, 7, 9 }),                         // Kumoi
            M ({ 0, 1, 5, 6, 10 }),                        // Iwato
            M ({ 0, 2, 4, 6, 8, 10 }),                     // Whole Tone
            M ({ 0, 2, 3, 5, 6, 8, 9, 11 }),               // Octatonic (Whole-Half)
            M ({ 0, 1, 3, 4, 6, 7, 9, 10 }),               // Octatonic (Half-Whole)
            M ({ 0, 2, 4, 6, 9, 10 }),                     // Prometheus
            M ({ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }),  // Chromatic
        };
    }

    // The semitones of a scale as a bit mask (bit n set = n semitones above the root is in the scale). The index is clamped.
    inline unsigned scaleMask (int scale)
    {
        return scales_detail::kMasks[scale < 0 ? 0 : (scale >= kNumScales ? kNumScales - 1 : scale)];
    }

    inline int scaleSize (int scale)
    {
        const unsigned m = scaleMask (scale);
        int n = 0;
        for (int i = 0; i < 12; ++i) n += (int) ((m >> i) & 1u);
        return n;
    }

    // Is this pitch (any MIDI note) in the scale whose root is the pitch class rootPc?
    inline bool inScale (int scale, int rootPc, int midi)
    {
        const int rel = (((midi - rootPc) % 12) + 12) % 12;
        return ((scaleMask (scale) >> rel) & 1u) != 0;
    }

    // The next note of the scale above (dir = +1) or below (dir = -1) a pitch, whether or not the pitch itself is in the scale.
    inline int stepInScale (int scale, int rootPc, int midi, int dir)
    {
        dir = dir < 0 ? -1 : 1;
        int q = midi;
        for (int i = 0; i < 12; ++i)
        {
            q += dir;
            if (inScale (scale, rootPc, q)) return q;
        }
        return midi + dir;
    }
}
