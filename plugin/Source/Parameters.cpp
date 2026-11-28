#include "Parameters.h"
#include <harmoniqhord/Chords.h>
#include <harmoniqhord/Params.h>
#include <harmoniqhord/BassLine.h>
#include <harmoniqhord/SeqBass.h>

namespace HqhParams
{
namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
    using TextFn = std::function<juce::String (float, int)>;

    juce::String percent (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }

    juce::String signedInt (int v) { return (v > 0 ? "+" : "") + juce::String (v); }

    void addFloat (Layout& l, const char* id, const char* name, float lo, float hi, float def, TextFn text = percent, int version = 1)
    {
        l.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, version }, name, juce::NormalisableRange<float> (lo, hi, 0.0f), def,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction (std::move (text))));
    }
    void addInt (Layout& l, const char* id, const char* name, int lo, int hi, int def, std::function<juce::String (int, int)> text, int version = 1)
    {
        l.add (std::make_unique<juce::AudioParameterInt> (
            juce::ParameterID { id, version }, name, lo, hi, def,
            juce::AudioParameterIntAttributes().withStringFromValueFunction (std::move (text))));
    }
    void addChoice (Layout& l, const char* id, const char* name, const juce::StringArray& items, int def, int version = 1)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, version }, name, items, def));
    }
    void addBool (Layout& l, const char* id, const char* name, bool def, int version = 1)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, version }, name, def));
    }
}

juce::StringArray rootNames()
{
    juce::StringArray a;
    for (const char* n : hqh::kRootNames) a.add (n);
    return a;
}
juce::StringArray rhythm84Names() { return { "Rock 1", "Rock 2", "Disco", "Latin", "Country", "March", "Tango", "Blues", "Swing", "Waltz" }; }
juce::StringArray rhythm27Names() { return { "Rock", "Waltz", "Slow Rock", "Latin", "Fox Trot", "Swing" }; }

juce::StringArray directionNames() { juce::StringArray a; for (const char* n : hqh::kDirectionNames) a.add (n); return a; }
juce::StringArray scaleNames()     { juce::StringArray a; for (const char* n : hqh::kScaleNames) a.add (n); return a; }
juce::StringArray bassNotesNames() { juce::StringArray a; for (const char* n : hqh::kBassNotesNames) a.add (n); return a; }
juce::StringArray bassRootNames()
{
    juce::StringArray a { "Follows chord" };
    for (const char* n : hqh::kRootNames) a.add (n);
    return a;
}
juce::StringArray bassPatternNames() { juce::StringArray a; for (int i = 1; i <= hqh::kSeqPatterns; ++i) a.add (juce::String (i)); return a; }

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    Layout l;
    const hqh::Params d;

    addFloat (l, volume, "Volume", 0.0f, 1.0f, d.volume);
    addFloat (l, tune, "Tuning", -100.0f, 100.0f, 0.0f, [] (float v, int) { return signedInt (juce::roundToInt (v)) + " c"; });
    addChoice (l, mode, "Mode", { "84 chord", "27 chord" }, 0);
    addFloat (l, voice1Level, "Voice 1 (wavy)", 0.0f, 1.0f, d.voice1);
    addFloat (l, voice2Level, "Voice 2", 0.0f, 1.0f, d.voice2);
    addFloat (l, sustain, "Sustain", 0.0f, 1.0f, d.sustain, [] (float v, int)
    {
        const double s = hqh::decaySeconds (v, 0.0f, 1);
        return s < 10.0 ? juce::String (s, 2) + " s" : juce::String (s, 1) + " s";
    });
    addFloat (l, chordVolume, "Chord (organ)", 0.0f, 1.0f, d.chordVolume);
    addChoice (l, chordRoot, "Chord root", rootNames(), 0);
    addBool (l, chordMajor, "Chord major", true);
    addBool (l, chordMinor, "Chord minor", false);
    addBool (l, chordSeventh, "Chord 7th", false);
    addBool (l, chordHold, "Chord hold", true);
    addBool (l, instantOff, "Instant off", false);
    addChoice (l, heldNote, "Held note", { "Rings its own length", "Holds while touched" }, hqh::HeldRings);
    addFloat (l, velocity, "Velocity", 0.0f, 1.0f, d.velocity);
    addInt (l, plateOctave, "Plate octave", -2, 2, 0, [] (int v, int) { return signedInt (v) + " oct"; });
    addFloat (l, decayTilt, "Decay tilt", -1.0f, 1.0f, 0.0f, [] (float v, int)
    {
        const int h = juce::roundToInt (v * 100.0f);
        return h == 0 ? juce::String ("0.00") : (h > 0 ? "+" : "-") + juce::String (std::abs (h) / 100.0, 2);
    });
    addFloat (l, plateSmear, "Plate smear", 0.0f, 1.0f, d.smear);
    addFloat (l, vibratoRate, "Vibrato rate", 1.0f, 10.0f, d.vibratoRate, [] (float v, int) { return juce::String (v, 1) + " Hz"; });
    addFloat (l, vibratoDepth, "Vibrato depth", 0.0f, 1.0f, d.vibratoDepth);
    addFloat (l, brightness, "Brightness", 0.0f, 1.0f, d.brightness);
    addChoice (l, chordNotes, "Chord notes", { "3 notes", "All chord notes" }, hqh::ChordNotesThree);
    addChoice (l, quality, "Quality", { "Normal 2x", "High 4x" }, hqh::QualityNormal);
    // milestone 2
    addFloat (l, rhythmVolume, "Rhythm vol", 0.0f, 1.0f, 0.5f);
    addFloat (l, tempo, "Tempo", 40.0f, 240.0f, 120.0f, [] (float v, int) { return juce::String (juce::roundToInt (v)) + " bpm"; });
    addBool (l, tempoSync, "Follow host tempo", true);
    addChoice (l, rhythm84, "Rhythm", rhythm84Names(), 0);
    addBool (l, rhythmRun, "Start / stop", false);
    addBool (l, syncStart, "Sync start", false);
    addBool (l, autoBass, "Auto bass", false);
    addFloat (l, bassVolume, "Bass vol", 0.0f, 1.0f, 0.5f);
    // milestone 3
    addChoice (l, rhythm27, "Rhythm (27 chord)", rhythm27Names(), 0);
    {
        juce::StringArray second { "None" };
        second.addArray (rhythm27Names());
        addChoice (l, rhythm27b, "Second rhythm (27 chord)", second, 0);
    }
    // later
    addFloat (l, keyboardVolume, "Keyboard vol", 0.0f, 1.0f, 0.0f);
    addInt (l, keyboardOctave, "Keyboard octave", -1, 1, 0, [] (int v, int) { return signedInt (v); });
    addInt (l, transpose, "Transpose", -11, 11, 0, [] (int v, int) { return signedInt (v) + " st"; });
    // milestone 4, the bass sequencer's first slice: appended at the end, ParameterID version 2 (the 36 above never change)
    addFloat (l, bassVary, "Bass vary", 0.0f, 1.0f, 0.0f, percent, 2);
    addChoice (l, bassDirection, "Bass direction", directionNames(), hqh::DirForward, 2);
    addChoice (l, bassScale, "Bass scale", scaleNames(), 0, 2);
    addChoice (l, bassNotes, "Bass notes", bassNotesNames(), hqh::BassNotesChord, 2);
    addInt (l, bassSeed, "Bass seed", 0, hqh::kBassSeedMax, 0, [] (int v, int) { return juce::String (v); }, 2);
    // milestone 4, the second slice: the Sequenced bass, appended at the end, ParameterID version 3 (the 41 above never change)
    addBool (l, bassSeqOn, "Sequenced bass", false, 3);
    addChoice (l, bassRoot, "Bass root", bassRootNames(), 0, 3);
    addChoice (l, bassPattern, "Bass pattern", bassPatternNames(), 0, 3);
    addFloat (l, bassProb, "Bass prob", 0.0f, 1.0f, 1.0f, percent, 3);
    addFloat (l, bassGate, "Bass gate", 0.0f, 1.0f, 0.5f, [] (float v, int) { return "x" + juce::String (std::exp2 ((v - 0.5f) * 2.0f), 2); }, 3);
    addFloat (l, bassAccent, "Bass accent", 0.0f, 1.0f, 0.5f, percent, 3);
    return l;
}
}
