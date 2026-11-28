// The ids of every control of HarmoniQhord, in their final order.
//
// IMPORTANT: these ids and their order were fixed in the first build (0.1.0, milestone 1) and must never change.
// Saved projects and automation refer to them. Controls for later milestones are already here (they are stored, and
// shown dimmed on the panel) so nothing has to be added in between. If something must be added one day, add it at the
// END with a new ParameterID version (2 for the first slice of milestone 4, 3 for the second).
//
// Plain C++ (no JUCE) so the engine self-test can compare this list with check/golden/params-1.txt.

#pragma once

namespace hqh
{
    namespace id
    {
        inline constexpr const char* volume         = "volume";
        inline constexpr const char* tune           = "tune";
        inline constexpr const char* mode           = "mode";
        inline constexpr const char* voice1Level    = "voice1Level";
        inline constexpr const char* voice2Level    = "voice2Level";
        inline constexpr const char* sustain        = "sustain";
        inline constexpr const char* chordVolume    = "chordVolume";
        inline constexpr const char* chordRoot      = "chordRoot";
        inline constexpr const char* chordMajor     = "chordMajor";
        inline constexpr const char* chordMinor     = "chordMinor";
        inline constexpr const char* chordSeventh   = "chordSeventh";
        inline constexpr const char* chordHold      = "chordHold";
        inline constexpr const char* instantOff     = "instantOff";
        inline constexpr const char* heldNote       = "heldNote";
        inline constexpr const char* velocity       = "velocity";
        inline constexpr const char* plateOctave    = "plateOctave";
        inline constexpr const char* decayTilt      = "decayTilt";
        inline constexpr const char* plateSmear     = "plateSmear";
        inline constexpr const char* vibratoRate    = "vibratoRate";
        inline constexpr const char* vibratoDepth   = "vibratoDepth";
        inline constexpr const char* brightness     = "brightness";
        inline constexpr const char* chordNotes     = "chordNotes";
        inline constexpr const char* quality        = "quality";
        // milestone 2
        inline constexpr const char* rhythmVolume   = "rhythmVolume";
        inline constexpr const char* tempo          = "tempo";
        inline constexpr const char* tempoSync      = "tempoSync";
        inline constexpr const char* rhythm84       = "rhythm84";
        inline constexpr const char* rhythmRun      = "rhythmRun";
        inline constexpr const char* syncStart      = "syncStart";
        inline constexpr const char* autoBass       = "autoBass";
        inline constexpr const char* bassVolume     = "bassVolume";
        // milestone 3
        inline constexpr const char* rhythm27       = "rhythm27";
        inline constexpr const char* rhythm27b      = "rhythm27b";
        // later
        inline constexpr const char* keyboardVolume = "keyboardVolume";
        inline constexpr const char* keyboardOctave = "keyboardOctave";
        inline constexpr const char* transpose      = "transpose";
        // milestone 4 (appended after the 36 of the first build, ParameterID version 2): the bass sequencer's first slice
        inline constexpr const char* bassVary       = "bassVary";
        inline constexpr const char* bassDirection  = "bassDirection";
        inline constexpr const char* bassScale      = "bassScale";
        inline constexpr const char* bassNotes      = "bassNotes";
        inline constexpr const char* bassSeed       = "bassSeed";
        // milestone 4, second slice (ParameterID version 3, appended after the 41 above): the Sequenced bass
        inline constexpr const char* bassSeqOn      = "bassSeqOn";
        inline constexpr const char* bassRoot       = "bassRoot";
        inline constexpr const char* bassPattern    = "bassPattern";
        inline constexpr const char* bassProb       = "bassProb";
        inline constexpr const char* bassGate       = "bassGate";
        inline constexpr const char* bassAccent     = "bassAccent";
    }

    inline constexpr int kNumParamsV1 = 36;        // the first build's list (check/golden/params-1.txt)
    inline constexpr int kNumParamsV2 = 41;        // with milestone 4's first five (check/golden/params-2.txt)
    inline constexpr int kNumParams = 47;          // with the second slice's six (check/golden/params-3.txt)

    inline constexpr const char* kParamIds[kNumParams] = {
        id::volume, id::tune, id::mode, id::voice1Level, id::voice2Level, id::sustain, id::chordVolume,
        id::chordRoot, id::chordMajor, id::chordMinor, id::chordSeventh, id::chordHold, id::instantOff,
        id::heldNote, id::velocity, id::plateOctave, id::decayTilt, id::plateSmear, id::vibratoRate,
        id::vibratoDepth, id::brightness, id::chordNotes, id::quality,
        id::rhythmVolume, id::tempo, id::tempoSync, id::rhythm84, id::rhythmRun, id::syncStart, id::autoBass,
        id::bassVolume, id::rhythm27, id::rhythm27b,
        id::keyboardVolume, id::keyboardOctave, id::transpose,
        id::bassVary, id::bassDirection, id::bassScale, id::bassNotes, id::bassSeed,
        id::bassSeqOn, id::bassRoot, id::bassPattern, id::bassProb, id::bassGate, id::bassAccent
    };
}
