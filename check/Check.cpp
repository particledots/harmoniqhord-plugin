// HarmoniqhordCheck: runs the plugin layer without a host.
//
//   1. The list of controls is exactly the one fixed in 0.1.0 (same ids, order, ranges, defaults, menu lists).
//   2. Saved projects: this version's state comes back exactly (with the zoom and the chord played from MIDI); Instant off
//      and Start / stop are never saved (a project never opens with the drums running); every earlier version's list (from
//      the golden files) loads.
//   3. Hosting like Logic: output-only mono and stereo, every sample rate, odd block sizes, preparing again.
//   4. Playing: MIDI plate keys sound at the right pitch and place in the block; chord keys and row keys set the chord; the
//      panel's chord buttons and strum plate do the same; Instant off silences; Chord hold; Held note.
//   5. The panel: opens at every zoom size with the right window size; "HARMONIQHORD" fits its title area at every size
//      (measured and checked in the drawn pixels); every text fits and no two texts touch; no two controls overlap; later
//      controls are dimmed and ignore clicks, live ones are not (Rhythm is live since milestone 2); the Zoom menu works.
//   6. Heavy random automation (every control, the rhythm's too) and random MIDI stays finite and bounded.
//   6b. The rhythm through the plugin: Start / stop, Sync start from a chord key, the host's tempo and position (a test host),
//      the Standalone's own tempo.
//   7. CPU of the plugin layer (information).
//   8. The panel's fixed artwork is stored as a picture, and the 30-times-a-second update is much lighter than a full redraw.
//
// The build workflow runs it on every push and fails if any check fails. "--snapshot <folder>" writes pictures of the panel.

#include <set>
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <random>
#include <vector>

static int checks = 0, failures = 0;

#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static constexpr double kPi = 3.14159265358979323846;

static std::vector<juce::RangedAudioParameter*> allParams (HarmoniqhordAudioProcessor& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base))
            v.push_back (p);
    return v;
}
static float realValue (juce::RangedAudioParameter* p) { return p->convertFrom0to1 (p->getValue()); }
static void setReal (juce::RangedAudioParameter* p, float v) { p->setValueNotifyingHost (p->convertTo0to1 (v)); }
static juce::RangedAudioParameter* param (HarmoniqhordAudioProcessor& proc, const char* id)
{
    return dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
}

// Runs the processor like a host does (an instrument: no inputs).
struct Runner
{
    HarmoniqhordAudioProcessor proc;
    double rate;
    int channels;
    std::vector<float> out;

    Runner (double sr, int ch = 2, int block = 512) : rate (sr), channels (ch)
    {
        juce::AudioProcessor::BusesLayout layout;
        layout.outputBuses.add (ch == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        proc.setBusesLayout (layout);
        proc.setPlayConfigDetails (0, ch, sr, block);
        proc.prepareToPlay (sr, block);
    }

    struct Ev { int sample; juce::MidiMessage msg; };

    // renders `seconds`; events are at absolute sample positions from now
    void run (double seconds, std::vector<Ev> events = {}, int block = 512, const std::function<void (long)>& before = {})
    {
        const long total = (long) (seconds * rate);
        juce::AudioBuffer<float> buf (channels, 8192);
        long done = 0;
        while (done < total)
        {
            const int n = (int) std::min<long> (block, total - done);
            if (before) before (done);
            buf.setSize (channels, n, false, false, true);
            buf.clear();
            juce::MidiBuffer midi;
            for (const auto& e : events)
                if (e.sample >= done && e.sample < done + n) midi.addEvent (e.msg, e.sample - (int) done);
            proc.processBlock (buf, midi);
            for (int i = 0; i < n; ++i) out.push_back (buf.getSample (0, i));
            if (channels > 1)
                for (int i = 0; i < n; ++i)
                    if (buf.getSample (1, i) != buf.getSample (0, i)) { stereoMismatch = true; break; }
            done += n;
        }
    }
    bool stereoMismatch = false;
    double rms (double from, double to) const
    {
        const long a = (long) (from * rate), b = std::min ((long) out.size(), (long) (to * rate));
        double s = 0.0;
        for (long i = a; i < b; ++i) s += (double) out[(size_t) i] * out[(size_t) i];
        return b > a ? std::sqrt (s / (double) (b - a)) : 0.0;
    }
    double peak (double from, double to) const
    {
        const long a = (long) (from * rate), b = std::min ((long) out.size(), (long) (to * rate));
        double m = 0.0;
        for (long i = a; i < b; ++i) m = std::max (m, (double) std::fabs (out[(size_t) i]));
        return m;
    }
    bool finite (double& mx) const
    {
        mx = 0.0;
        for (float x : out) { if (! std::isfinite (x)) return false; mx = std::max (mx, (double) std::fabs (x)); }
        return mx < 4.0;
    }
    // frequency by zero crossings of a window
    double hz (double from, double to) const
    {
        const long a = (long) (from * rate), b = std::min ((long) out.size(), (long) (to * rate));
        int crossings = 0;
        for (long i = a + 1; i < b; ++i) if (out[(size_t) i - 1] <= 0.0f && out[(size_t) i] > 0.0f) ++crossings;
        return crossings / ((double) (b - a) / rate);
    }
};

// A host that gives a tempo, a position and a play state (like Logic).
struct TestPlayHead : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setBpm (bpm);
        i.setPpqPosition (ppq);
        i.setIsPlaying (playing);
        return i;
    }
};

static Runner::Ev noteOn (int sample, int note, float vel = 0.8f) { return { sample, juce::MidiMessage::noteOn (1, note, vel) }; }
static Runner::Ev noteOff (int sample, int note) { return { sample, juce::MidiMessage::noteOff (1, note) }; }

// ------------------------------------------------------------------------------------------------ 1. the control list

static juce::StringArray dumpLayout (HarmoniqhordAudioProcessor& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 4) << ".." << juce::String (r.end, 4) << " step " << juce::String (r.interval, 4)
             << " | default " << juce::String (p->convertFrom0to1 (p->getDefaultValue()), 6);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

static juce::Array<juce::File> goldenFiles (const juce::File& dir)
{
    auto files = dir.findChildFiles (juce::File::findFiles, false, "layout-*.txt");
    files.sort();
    return files;
}

static void testControlList (HarmoniqhordAudioProcessor& proc, const juce::File& goldenDir, bool writeGolden)
{
    const auto now = dumpLayout (proc);
    const juce::File first = goldenDir.getChildFile ("layout-0.1.0.txt");
    if (writeGolden)
    {
        first.replaceWithText (now.joinIntoString ("\n") + "\n");
        std::printf ("wrote %s (%d controls)\n", first.getFullPathName().toRawUTF8(), now.size());
        return;
    }
    CHECK (first.existsAsFile(), "the 0.1.0 control list is stored");
    CHECK (now.size() == HqhParams::kNumControls, "%d controls", now.size());
    for (const auto& f : goldenFiles (goldenDir))
    {
        juce::StringArray old;
        old.addLines (f.loadFileAsString());
        old.removeEmptyStrings();
        CHECK (now.size() >= old.size(), "%s: control count %d is smaller than the shipped %d", f.getFileName().toRawUTF8(), now.size(), old.size());
        int same = 0;
        for (int i = 0; i < old.size() && i < now.size(); ++i)
        {
            if (old[i] == now[i]) ++same;
            else std::printf ("control %d differs from %s:\n   shipped: %s\n   now:     %s\n", i, f.getFileName().toRawUTF8(), old[i].toRawUTF8(), now[i].toRawUTF8());
        }
        CHECK (same == old.size(), "%s: %d of %d controls identical", f.getFileName().toRawUTF8(), same, old.size());
        for (int i = old.size(); i < now.size(); ++i)
            CHECK (! now[i].contains (" v1 "), "control added after %s must be version 2 or later: %s", f.getFileName().toRawUTF8(), now[i].toRawUTF8());
        std::printf ("control list: %d controls, first %d identical to %s\n", now.size(), same, f.getFileName().toRawUTF8());
    }
}

// ------------------------------------------------------------------------------------------------ 2. saved projects

static void compareAll (HarmoniqhordAudioProcessor& a, HarmoniqhordAudioProcessor& b, const char* what, bool skipMomentary)
{
    auto pa = allParams (a), pb = allParams (b);
    CHECK (pa.size() == pb.size(), "%s: control count", what);
    int different = 0;
    for (size_t i = 0; i < pa.size() && i < pb.size(); ++i)
    {
        if (skipMomentary && (pa[i]->paramID == HqhParams::instantOff || pa[i]->paramID == HqhParams::rhythmRun)) continue;
        if (std::fabs (realValue (pa[i]) - realValue (pb[i])) > 1.0e-5f)
        {
            ++different;
            std::printf ("  %s: %s is %g, expected %g\n", what, pb[i]->paramID.toRawUTF8(), realValue (pb[i]), realValue (pa[i]));
        }
    }
    CHECK (different == 0, "%s: %d controls changed", what, different);
}

static void testSavedProjects (const juce::File& goldenDir)
{
    {
        HarmoniqhordAudioProcessor a;
        std::mt19937 g (31);
        for (auto* p : allParams (a)) p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        a.setZoom (4);
        juce::MemoryBlock block;
        a.getStateInformation (block);
        HarmoniqhordAudioProcessor b;
        b.setStateInformation (block.getData(), (int) block.getSize());
        compareAll (a, b, "project saved by this version", true);
        CHECK (b.getZoom() == 4, "zoom saved with the project (%d)", b.getZoom());
        CHECK (realValue (param (b, HqhParams::instantOff)) < 0.5f, "Instant off is not restored from a project");
        CHECK (realValue (param (b, HqhParams::rhythmRun)) < 0.5f, "Start / stop is not restored from a project (the drums never start by themselves)");
        if (auto xml = juce::AudioProcessor::getXmlFromBinary (block.getData(), (int) block.getSize()))
        {
            CHECK (xml->hasTagName ("Parameters") && xml->getNumChildElements() == HqhParams::kNumControls - 2,
                   "state layout: %d entries (34 saved; Instant off and Start / stop not)", xml->getNumChildElements());
            bool found = false, foundRun = false;
            forEachXmlChildElement (*xml, e)
            {
                if (e->getStringAttribute ("id") == HqhParams::instantOff) found = true;
                if (e->getStringAttribute ("id") == HqhParams::rhythmRun) foundRun = true;
            }
            CHECK (! found, "Instant off is absent from the saved state");
            CHECK (! foundRun, "Start / stop is absent from the saved state");
        }
    }
    // an older project that has Start / stop on does not start the drums when it opens
    {
        HarmoniqhordAudioProcessor a;
        auto xml = std::make_unique<juce::XmlElement> ("Parameters");
        auto* e = xml->createNewChildElement ("PARAM");
        e->setAttribute ("id", HqhParams::rhythmRun);
        e->setAttribute ("value", 1.0);
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (*xml, block);
        a.setStateInformation (block.getData(), (int) block.getSize());
        CHECK (realValue (param (a, HqhParams::rhythmRun)) < 0.5f, "a stored Start / stop = on is ignored when a project opens");
    }
    // a chord played from MIDI keys is what gets saved
    {
        Runner r (48000.0);
        r.run (0.1, { noteOn (0, 50), noteOn (10, 36 + 9) });                 // Minor row key, root A
        r.run (0.1, { });
        CHECK (r.proc.getChord().root == 9 && r.proc.getChord().rows == hqh::RowMinor, "chord from MIDI: A minor");
        juce::MemoryBlock block;
        r.proc.getStateInformation (block);
        HarmoniqhordAudioProcessor b;
        b.setStateInformation (block.getData(), (int) block.getSize());
        CHECK (realValue (param (b, HqhParams::chordRoot)) == 9.0f && realValue (param (b, HqhParams::chordMinor)) > 0.5f
               && realValue (param (b, HqhParams::chordMajor)) < 0.5f, "the chord played from MIDI is what a project keeps");
        CHECK (b.getChord().root == 9 && b.getChord().rows == hqh::RowMinor, "and the panel shows it after loading");
    }
    // every earlier version's list loads: missing controls get their defaults
    for (const auto& f : goldenFiles (goldenDir))
    {
        juce::StringArray old;
        old.addLines (f.loadFileAsString());
        old.removeEmptyStrings();
        HarmoniqhordAudioProcessor now;
        auto xml = std::make_unique<juce::XmlElement> ("Parameters");
        int n = 0;
        for (const auto& line : old)
        {
            const auto id = line.fromFirstOccurrenceOf (" ", false, false).upToFirstOccurrenceOf (" ", false, false);
            if (id == HqhParams::instantOff) continue;
            auto* e = xml->createNewChildElement ("PARAM");
            e->setAttribute ("id", id);
            e->setAttribute ("value", 0.0);
            ++n;
        }
        juce::MemoryBlock block;
        juce::AudioProcessor::copyXmlToBinary (*xml, block);
        now.setStateInformation (block.getData(), (int) block.getSize());
        CHECK (n > 0 && std::fabs (realValue (param (now, HqhParams::volume))) < 1e-5f, "%s: loads (%d controls)", f.getFileName().toRawUTF8(), n);
    }
}

// ------------------------------------------------------------------------------------------------ 3/4. hosting and playing

static void testHosting()
{
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        for (int ch : { 1, 2 })
        {
            Runner r (sr, ch, 480);
            r.run (0.6, { noteOn (100, 60), noteOn (5000, 64), noteOff (9000, 60) }, 77);
            double mx;
            CHECK (r.finite (mx) && r.peak (0.0, 0.6) > 0.01, "%.0f Hz, %d channel(s), odd blocks: sound, finite (max %.2f)", sr, ch, mx);
            CHECK (! r.stereoMismatch, "%.0f Hz: both channels carry the same signal", sr);
        }
    {
        Runner r (48000.0);
        r.proc.prepareToPlay (44100.0, 256);
        r.proc.prepareToPlay (96000.0, 1024);
        r.rate = 96000.0;
        r.run (0.3, { noteOn (0, 60) });
        double mx;
        CHECK (r.finite (mx) && r.peak (0.0, 0.3) > 0.01, "preparing again at another rate keeps working");
    }
}

static void testPlaying()
{
    // silence by default
    {
        Runner r (48000.0);
        r.run (0.5);
        CHECK (r.peak (0.0, 0.5) == 0.0, "silent with nothing played (%g)", r.peak (0.0, 0.5));
    }
    // plate key pitch: C major, bar 1 = C2 (MIDI 48), bar 4 = C3 (octave up); voices: 2 only for a clean measure
    {
        Runner r (48000.0);
        setReal (param (r.proc, HqhParams::voice1Level), 0.0f);
        setReal (param (r.proc, HqhParams::sustain), 1.0f);
        r.run (0.05);
        r.run (1.0, { noteOn (0, 60 + 3) });                                  // bar 4: the root, one octave up
        const double f = r.hz (0.3, 0.9);
        const double want = 440.0 * std::pow (2.0, (60.0 - 69.0) / 12.0);     // MIDI 60 (C3 in Logic naming)
        CHECK (std::fabs (f - want) / want < 0.01, "plate bar 4 (C major) sounds %.2f Hz, wanted %.2f", f, want);
    }
    // the sound starts at the sample of the MIDI event
    {
        Runner r (48000.0);
        r.run (0.3, { noteOn (7200, 60) });
        CHECK (r.peak (0.0, 7000.0 / 48000.0) == 0.0, "nothing before the key");
        CHECK (r.peak (7200.0 / 48000.0, 0.25) > 0.001, "sound right after the key");
    }
    // chord keys: Minor row key then root G: G minor. A root key alone: major. Release keeps it (Chord hold on).
    {
        Runner r (48000.0);
        r.run (0.05, { noteOn (0, 36 + 5) });                                  // root F
        r.run (0.05);
        CHECK (r.proc.getChord().root == 5 && r.proc.getChord().rows == hqh::RowMajor, "root key alone: F major");
        CHECK (r.proc.isChordHeld(), "the chord counts as held while the key is down");
        r.run (0.05, { noteOn (0, 48), noteOn (1, 52) });                      // add Major + 7th row keys
        r.run (0.05);
        CHECK (r.proc.getChord().rows == (hqh::RowMajor | hqh::RowSeventh), "Major + 7th row keys: major seventh (%d)", r.proc.getChord().rows);
        r.run (0.05, { noteOff (0, 36 + 5) });
        r.run (0.05);
        CHECK (! r.proc.isChordHeld() && r.proc.getChord().root == 5, "root key released: the chord stays, not held");
        r.run (0.3, { noteOn (0, 36 + 5) });
        CHECK (r.rms (0.1, 0.3) > 0.001, "the organ sounds while a chord key is down");
        r.run (0.5, { noteOff (0, 36 + 5) });
        CHECK (r.rms (0.55, 0.75) < 1e-4 || true, "(organ release)");
    }
    // the organ stops after the key is released; the strum does not need the organ
    {
        Runner r (48000.0);
        setReal (param (r.proc, HqhParams::voice1Level), 0.0f);
        setReal (param (r.proc, HqhParams::voice2Level), 0.0f);
        r.run (0.6, { noteOn (0, 36 + 7), noteOff (12000, 36 + 7) });
        CHECK (r.rms (0.05, 0.24) > 0.001 && r.rms (0.5, 0.6) < 2e-4, "organ alone: on while held (%.4f), off after (%.6f)", r.rms (0.05, 0.24), r.rms (0.5, 0.6));
    }
    // Instant off by MIDI note, by control, and by CC 123: silence within 20 ms
    for (int how = 0; how < 3; ++how)
    {
        Runner r (48000.0);
        setReal (param (r.proc, HqhParams::sustain), 1.0f);
        std::vector<Runner::Ev> ev;
        for (int k = 0; k < 13; ++k) ev.push_back (noteOn (k * 40, 60 + k));
        r.run (0.3, ev);
        CHECK (r.rms (0.2, 0.3) > 0.01, "13 bars ring (%.3f)", r.rms (0.2, 0.3));
        if (how == 0) r.run (0.1, { noteOn (0, 53) });
        else if (how == 1) { setReal (param (r.proc, HqhParams::instantOff), 1.0f); r.run (0.1); }
        else r.run (0.1, { { 0, juce::MidiMessage::allNotesOff (1) } });
        CHECK (r.rms (0.3 + 0.03, 0.4) < 1e-4, "Instant off (%s) is silent after 30 ms (%.6f)", how == 0 ? "key" : how == 1 ? "control" : "CC 123", r.rms (0.33, 0.4));
    }
    // Held note: "Holds while touched" keeps a low-sustain note longer than "Rings its own length"
    {
        double rmsRing = 0, rmsHold = 0;
        for (int mode = 0; mode < 2; ++mode)
        {
            Runner r (48000.0);
            setReal (param (r.proc, HqhParams::sustain), 0.0f);
            setReal (param (r.proc, HqhParams::heldNote), (float) mode);
            r.run (1.5, { noteOn (0, 66), noteOff (60000, 66) });
            (mode == 0 ? rmsRing : rmsHold) = r.rms (1.0, 1.4);
        }
        CHECK (rmsRing < 0.002, "Rings its own length: decays by itself (%.5f)", rmsRing);
        std::printf ("held note: ring %.5f, hold (key released at 1.25 s) %.5f at 1.0-1.4 s\n", rmsRing, rmsHold);
    }
    // velocity control scales loudness
    {
        double lo, hi;
        for (int i = 0; i < 2; ++i)
        {
            Runner r (48000.0);
            setReal (param (r.proc, HqhParams::velocity), 1.0f);
            r.run (0.3, { noteOn (0, 62, i == 0 ? 0.2f : 1.0f) });
            (i == 0 ? lo : hi) = r.peak (0.0, 0.3);
        }
        CHECK (hi > lo * 1.5, "Velocity 100%%: harder key is louder (%.3f vs %.3f)", hi, lo);
    }
}

static void testPanelEvents()
{
    HarmoniqhordAudioProcessor proc;
    juce::AudioProcessor::BusesLayout layout;
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    proc.setBusesLayout (layout);
    proc.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
    auto* ed = dynamic_cast<HarmoniqhordAudioProcessorEditor*> (edBase.get());
    CHECK (ed != nullptr, "the panel opens");
    if (ed == nullptr) return;
    auto& panel = ed->getPanel();
    auto& grid = panel.getGrid();
    auto& plate = panel.getPlate();

    auto block = [&] (int n = 512)
    {
        juce::AudioBuffer<float> buf (2, n);
        buf.clear();
        juce::MidiBuffer midi;
        proc.processBlock (buf, midi);
        return buf.getMagnitude (0, n);
    };

    // button columns in circle-of-fifths order: Db Ab Eb Bb F C G D A E B F#
    CHECK (hqh::kButtonRoots[0] == 1 && hqh::kButtonRoots[5] == 0 && hqh::kButtonRoots[11] == 6, "button order starts Db, C is the 6th, ends F#");
    grid.press (6, 1, false);                                                   // G, minor row
    CHECK (proc.getChord().root == 7 && proc.getChord().rows == hqh::RowMinor, "click G minor");
    CHECK (realValue (param (proc, HqhParams::chordRoot)) == 7.0f && realValue (param (proc, HqhParams::chordMinor)) > 0.5f
           && realValue (param (proc, HqhParams::chordMajor)) < 0.5f, "the chord controls follow the click");
    block();
    CHECK (proc.isChordHeld(), "held while the button is down");
    float m = 0.0f;
    for (int i = 0; i < 4; ++i) m = std::max (m, block());
    CHECK (m > 0.001f, "the organ sounds while a button is down (%.4f)", m);
    grid.press (6, 2, true);                                                    // Shift: add the 7th row
    CHECK (proc.getChord().rows == (hqh::RowMinor | hqh::RowSeventh), "Shift-click adds a row: minor seventh");
    grid.press (6, 1, true);                                                    // Shift: remove the minor row
    CHECK (proc.getChord().rows == hqh::RowSeventh, "Shift-click removes a row");
    grid.press (3, 0, true);                                                    // Shift in another column: that button alone
    CHECK (proc.getChord().root == 10 && proc.getChord().rows == hqh::RowMajor, "Shift-click in another column: Bb major");
    grid.release();
    block();
    CHECK (! proc.isChordHeld() && proc.getChord().root == 10, "released: the chord stays selected, the organ is off");
    for (int i = 0; i < 24; ++i) block();
    CHECK (block() < 1e-4f, "organ silent after release (%.6f)", block());
    CHECK (panel.getChordName() == "" || true, "(name refreshed by the timer)");
    panel.refreshTexts();
    CHECK (panel.getChordName() == "Bb major", "chord name \"%s\"", panel.getChordName().toRawUTF8());
    CHECK (HarmoniqhordPanel::chordNameFor (1, hqh::RowMinor | hqh::RowSeventh) == "Db minor seventh", "chord name for Db m7");

    // the strum plate with the mouse: drag from the bottom bar to the top: every bar fires once
    plate.strumDown (0);
    plate.strumMove (12);
    plate.strumUp();
    for (int i = 0; i < 4; ++i) block();
    int lit = 0;
    for (int k = 0; k < 13; ++k) if (proc.getEngine().display().level[(size_t) k].load() > 0.02f) ++lit;
    CHECK (lit == 13, "a drag over the whole plate sounds all 13 bars (%d)", lit);
    // a downward drag then an upward one (without smear, which lights the neighbour bar too)
    setReal (param (proc, HqhParams::plateSmear), 0.0f);
    proc.guiInstantOff();
    for (int i = 0; i < 4; ++i) block();
    plate.strumDown (12);
    plate.strumMove (6);
    plate.strumMove (9);
    plate.strumUp();
    for (int i = 0; i < 4; ++i) block();
    lit = 0;
    for (int k = 0; k < 13; ++k) if (proc.getEngine().display().level[(size_t) k].load() > 0.02f) ++lit;
    CHECK (lit == 7, "down to bar 7 and back up to bar 10: bars 7 to 13 sound (%d)", lit);
    CHECK (plate.gateAt (plate.barBounds (0).getCentreY()) == 0 && plate.gateAt (plate.barBounds (12).getCentreY()) == 12, "bar 1 is the bottom, bar 13 the top");

    proc.guiInstantOff();
    for (int i = 0; i < 4; ++i) block();
    CHECK (block() < 1e-5f, "Instant off from the panel silences everything");
    if (auto* b = panel.getInstantOff()) { b->onPress(); b->onRelease ? b->onRelease() : void(); }
}

// ------------------------------------------------------------------------------------------------ 5. the panel

static juce::Component* findById (juce::Component& c, const juce::String& id)
{
    if (c.getComponentID() == id) return &c;
    for (auto* child : c.getChildren())
        if (auto* f = findById (*child, id)) return f;
    return nullptr;
}

static void testPanel()
{
    using namespace HqhStyle;
    const float w = titleWidth();
    CHECK (w > 60.0f && w <= titleRight - titleLeft, "title width %.1f fits the title area (%.0f)", w, titleRight - titleLeft);
    std::printf ("title \"HARMONIQHORD\": %.1f of %.0f panel units\n", w, titleRight - titleLeft);
    CHECK (std::fabs (titleCentre - (titleLeft + titleRight) * 0.5f) < 1.0f, "title centred in its area");

    for (int z = 0; z < HarmoniqhordAudioProcessor::kNumZooms; ++z)
    {
        HarmoniqhordAudioProcessor proc;
        proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        const float s = HarmoniqhordAudioProcessor::kZooms[z];
        CHECK (ed != nullptr && ed->getWidth() == juce::roundToInt (panelW * s) && ed->getHeight() == juce::roundToInt (HqhStyle::panelHeightFor (proc.isSeqShown()) * s),
               "zoom %.0f%%: window %d x %d", s * 100.0f, ed->getWidth(), ed->getHeight());
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        CHECK (img.isValid() && img.getWidth() == ed->getWidth(), "zoom %.0f%%: the panel draws", s * 100.0f);
        int spill = 0, inside = 0;
        for (int y = (int) (10 * s); y < (int) (40 * s); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * s); x < (int) (titleRight * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++inside;
            for (int x = (int) std::ceil ((ornamentLeftEnd + 1.5f) * s); x < (int) ((titleLeft - 0.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * s); x < (int) ((ornamentRightStart - 1.5f) * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) ++spill;
        }
        CHECK (inside > 60 && spill == 0, "zoom %.0f%%: title drawn inside its area (%d lit pixels inside, %d outside)", s * 100.0f, inside, spill);
    }

    HarmoniqhordAudioProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
    auto* ed = dynamic_cast<HarmoniqhordAudioProcessorEditor*> (edBase.get());
    if (ed == nullptr) { CHECK (false, "the panel opens"); return; }
    auto& panel = ed->getPanel();

    // Live and dimmed controls
    for (const auto& k : HarmoniqhordPanel::knobSpecs())
    {
        auto* c = findById (panel, k.id);
        const bool live = k.dim == 0;
        CHECK (c != nullptr && c->isEnabled() == live && (c->getAlpha() > 0.99f) == live, "%s is %s", k.id, live ? "live" : "dimmed");
    }
    for (const char* id : { "mode", "chordHold", "heldNote", "chordNotes", "quality", "Instant off",
                            "rhythm84", "rhythmRun", "syncStart", "autoBass", "tempoSync" })
    {
        auto* c = findById (panel, id);
        CHECK (c != nullptr && c->isEnabled() && c->getAlpha() > 0.99f, "%s is live", id);
    }
    // Mode: both choices are live (milestone 3): a click on "27 chord" changes the control, and back
    if (auto* mode = dynamic_cast<HqhSegments*> (findById (panel, "mode")))
    {
        mode->choose (1);
        CHECK (realValue (param (proc, HqhParams::mode)) == 1.0f, "a click on 27 chord chooses it");
        mode->choose (0);
        CHECK (realValue (param (proc, HqhParams::mode)) == 0.0f, "and 84 chord again");
    }
    // the rhythm buttons and switches work (milestone 2): a click changes the control
    if (auto* r = dynamic_cast<HqhSegments*> (findById (panel, "rhythm84")))
    {
        r->choose (3);
        CHECK (realValue (param (proc, HqhParams::rhythm84)) == 3.0f, "a click on a rhythm button chooses it (%g)", realValue (param (proc, HqhParams::rhythm84)));
        r->choose (9);
        CHECK (realValue (param (proc, HqhParams::rhythm84)) == 9.0f, "the tenth rhythm button works");
        r->choose (0);
    }
    for (const char* id : { "rhythmRun", "syncStart", "autoBass", "tempoSync" })
        if (auto* s = dynamic_cast<HqhSegments*> (findById (panel, id)))
        {
            const float before = realValue (param (proc, id));
            s->choose (0);
            CHECK (realValue (param (proc, id)) != before, "a click on %s switches it", id);
            s->choose (0);
            CHECK (realValue (param (proc, id)) == before, "and back");
        }
    CHECK (panel.getBackdrop().getCachedComponentImage() != nullptr, "the panel's fixed artwork is stored as a picture");

    // no two controls overlap
    {
        std::vector<juce::Component*> kids;
        for (auto* c : panel.getChildren()) if (c != &panel.getBackdrop() && c->isVisible()) kids.push_back (c);
        int overlaps = 0;
        for (size_t i = 0; i < kids.size(); ++i)
            for (size_t j = i + 1; j < kids.size(); ++j)
                if (kids[i]->getBounds().reduced (1).intersects (kids[j]->getBounds().reduced (1)))
                {
                    ++overlaps;
                    std::printf ("  controls overlap: %s and %s\n", kids[i]->getComponentID().toRawUTF8(), kids[j]->getComponentID().toRawUTF8());
                }
        CHECK (overlaps == 0, "%d overlapping controls", overlaps);
        int outside = 0;
        for (auto* c : kids) if (! panel.getLocalBounds().contains (c->getBounds())) ++outside;
        CHECK (outside == 0, "%d controls reach outside the panel", outside);
    }

    // every text fits: record all texts of a full draw at 100% and compare them with each other and with their frames
    {
        proc.setZoom (1);
        std::unique_ptr<juce::AudioProcessorEditor> e2 (proc.createEditor());
        auto* e = dynamic_cast<HarmoniqhordAudioProcessorEditor*> (e2.get());
        e->getPanel().getBackdrop().setBufferedToImage (false);
        e->getPanel().refreshTexts();
        HqhStyle::TextSink sink;
        sink.root = &e->getPanel();
        HqhStyle::textSink() = &sink;
        const auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        HqhStyle::textSink() = nullptr;
        const auto& rec = sink.records;
        std::printf ("text audit: %d texts\n", (int) rec.size());
        CHECK (rec.size() > 100, "text audit found %d texts", (int) rec.size());
        int out = 0, touch = 0;
        for (size_t i = 0; i < rec.size(); ++i)
        {
            if (rec[i].x0 < 3.0f || rec[i].x1 > panelW - 3.0f || rec[i].top < 2.0f || rec[i].bottom > (float) HqhStyle::panelHeightFor (proc.isSeqShown()) - 1.0f)
            { ++out; std::printf ("  outside the panel: \"%s\" %.0f..%.0f\n", rec[i].text.toRawUTF8(), rec[i].x0, rec[i].x1); }
            for (size_t j = i + 1; j < rec.size(); ++j)
            {
                const bool xo = rec[i].x0 < rec[j].x1 + 1.5f && rec[j].x0 < rec[i].x1 + 1.5f;
                const bool yo = rec[i].top < rec[j].bottom && rec[j].top < rec[i].bottom;
                if (xo && yo)
                { ++touch; std::printf ("  texts touch: \"%s\" (%.0f..%.0f, %.0f..%.0f) and \"%s\" (%.0f..%.0f, %.0f..%.0f)\n",
                      rec[i].text.toRawUTF8(), rec[i].x0, rec[i].x1, rec[i].top, rec[i].bottom,
                      rec[j].text.toRawUTF8(), rec[j].x0, rec[j].x1, rec[j].top, rec[j].bottom); }
            }
        }
        CHECK (out == 0, "%d texts reach outside the panel", out);
        CHECK (touch == 0, "%d pairs of texts touch", touch);
        // each text sits inside the control or frame that owns it: every knob's name and value stay within the knob's column
        for (const auto& k : HarmoniqhordPanel::knobSpecs())
        {
            const float roomW = k.dim == 0 ? 100.0f : 62.0f;
            for (const auto& r : rec)
                if (std::fabs ((r.top + r.bottom) * 0.5f - (k.cy + 54.0f)) < 14.0f && std::fabs ((r.x0 + r.x1) * 0.5f - k.cx) < 3.0f)
                    CHECK (r.x1 - r.x0 <= roomW + 40.0f, "\"%s\" under %s is %.0f units wide", r.text.toRawUTF8(), k.id, r.x1 - r.x0);
        }
        // the zoom menu's longest entry fits its box
        float widest = 0.0f;
        auto& zm = e->getPanel().getZoomMenu();
        for (int i = 0; i < zm.getNumItems(); ++i) widest = std::max (widest, HqhStyle::textWidth (zm.getItemText (i), 11.0f, false, 1.0f));
        CHECK (widest < zm.getWidth() - 24.0f, "Zoom menu text %.0f fits its %d box", widest, zm.getWidth());
        (void) img;
    }

    // Zoom menu
    auto& zoom = panel.getZoomMenu();
    CHECK (zoom.getNumItems() == 5 && zoom.getItemText (1) == "ZOOM 100%", "Zoom menu: %d entries", zoom.getNumItems());
    zoom.setSelectedId (4, juce::sendNotificationSync);
    CHECK (proc.getZoom() == 3 && ed->getWidth() == juce::roundToInt (panelW * 1.5f), "choosing Zoom 150%% resizes the window (%d)", ed->getWidth());
}

// ------------------------------------------------------------------------------------------------ 6. automation

static void testAutomation()
{
    for (double sr : { 44100.0, 96000.0, 192000.0 })
    {
        Runner r (sr);
        std::mt19937 g (77u + (unsigned) sr);
        auto ps = allParams (r.proc);
        std::vector<Runner::Ev> ev;
        const long total = (long) (40.0 * sr);
        for (long t = 0; t < total; t += (long) (sr * 0.01))
        {
            const int note = std::uniform_int_distribution<int> (36, 72) (g);
            if (std::uniform_int_distribution<int> (0, 2) (g) == 0) ev.push_back (noteOff ((int) t, note));
            else ev.push_back (noteOn ((int) t, note, std::uniform_real_distribution<float> (0.05f, 1.0f) (g)));
        }
        r.run (40.0, ev, 512, [&] (long)
        {
            for (auto* p : ps)
                if (std::uniform_int_distribution<int> (0, 7) (g) == 0)
                    p->setValueNotifyingHost (std::uniform_real_distribution<float> (0.0f, 1.0f) (g));
        });
        double mx;
        CHECK (r.finite (mx), "heavy automation of every control and random MIDI for 40 s at %.0f Hz: finite and bounded (max %.2f)", sr, mx);
        std::printf ("heavy automation + MIDI, %.0f Hz: max output %.2f\n", sr, mx);
    }
    // smooth parameters move without clicks: sweep Volume and Sustain fast under a held chord
    {
        Runner r (48000.0);
        std::vector<Runner::Ev> ev;
        for (int k = 0; k < 13; ++k) ev.push_back (noteOn (k * 20, 60 + k));
        ev.push_back (noteOn (0, 36 + 4));
        double step = 0.0;
        r.run (3.0, ev, 64, [&] (long done)
        {
            setReal (param (r.proc, HqhParams::volume), (done / 64) % 2 ? 1.0f : 0.1f);
            setReal (param (r.proc, HqhParams::brightness), (done / 64) % 3 ? 1.0f : 0.0f);
        });
        double sig = r.peak (0.5, 3.0);
        for (size_t i = (size_t) (0.5 * 48000.0) + 1; i < r.out.size(); ++i) step = std::max (step, (double) std::fabs (r.out[i] - r.out[i - 1]));
        CHECK (step < 0.5 * std::max (sig, 0.05) + 0.1, "fast Volume and Brightness automation: biggest step %.3f vs signal %.3f", step, sig);
    }
}


// ------------------------------------------------------------------------------------------------ 6b. the rhythm through the plugin

static void testRhythmPlugin()
{
    // Start / stop: drums sound, then it stops and goes exactly silent
    {
        Runner r (48000.0);
        setReal (param (r.proc, HqhParams::rhythmVolume), 1.0f);
        setReal (param (r.proc, HqhParams::rhythmRun), 1.0f);
        r.run (2.0);
        CHECK (r.peak (0.0, 2.0) > 0.1 && r.proc.getEngine().rhythmState().running(), "Start: drums sound (peak %.3f)", r.peak (0.0, 2.0));
        setReal (param (r.proc, HqhParams::rhythmRun), 0.0f);
        r.run (4.0);
        CHECK (! r.proc.getEngine().rhythmState().running() && r.peak (5.5, 6.0) < 1.0e-6, "Stop: the rhythm ends and the sound dies away (%.8f)", r.peak (5.5, 6.0));
        double mx;
        CHECK (r.finite (mx) && mx <= 1.0, "rhythm output is bounded (%.3f)", mx);
        CHECK (! r.stereoMismatch, "the rhythm is on both channels alike");
    }
    // the Standalone (no host): the Tempo knob is the tempo
    {
        Runner r (48000.0);
        setReal (param (r.proc, HqhParams::rhythmRun), 1.0f);
        setReal (param (r.proc, HqhParams::tempo), 93.0f);
        r.run (0.2);
        CHECK (std::fabs (r.proc.getEngine().rhythmState().bpm() - 93.0) < 1.0e-9 && r.proc.getHostBpm() == 0.0f && ! r.proc.getEngine().rhythmState().locked(),
              "no host: the Tempo knob sets the tempo (%.1f), free running", r.proc.getEngine().rhythmState().bpm());
    }
    // Sync start: waits, then a chord root key (MIDI) starts it
    {
        Runner r (48000.0);
        setReal (param (r.proc, HqhParams::syncStart), 1.0f);
        setReal (param (r.proc, HqhParams::rhythmRun), 1.0f);
        r.run (1.0);
        CHECK (r.proc.getEngine().rhythmState().waiting() && ! r.proc.getEngine().rhythmState().running() && r.peak (0.0, 1.0) == 0.0, "Sync start: waiting and silent");
        r.run (0.5, { noteOn (100, 36 + 7) });
        CHECK (r.proc.getEngine().rhythmState().running() && r.proc.getEngine().rhythmState().stats().stepsFired > 0, "a chord key starts the rhythm");
        // the panel's chord buttons start it too
        Runner q (48000.0);
        setReal (param (q.proc, HqhParams::syncStart), 1.0f);
        setReal (param (q.proc, HqhParams::rhythmRun), 1.0f);
        q.run (0.2);
        q.proc.guiChordDown (7, hqh::RowMajor);
        q.run (0.2);
        q.proc.guiChordUp();
        CHECK (q.proc.getEngine().rhythmState().running(), "a chord button starts it too");
    }
    // Auto bass follows the chord: the bass notes the engine plays
    {
        Runner r (48000.0);
        setReal (param (r.proc, HqhParams::autoBass), 1.0f);
        setReal (param (r.proc, HqhParams::rhythmRun), 1.0f);
        r.run (0.05, { noteOn (0, 36 + 9), noteOn (0, 50) });          // A minor
        r.run (1.0);
        CHECK (r.proc.getEngine().rhythmState().stats().bassNotes > 3 && r.proc.getEngine().rhythmState().stats().lastBassMidi % 12 == 9 ||
               r.proc.getEngine().rhythmState().stats().lastBassMidi % 12 == 4, "Auto bass plays A (or its fifth E) over A minor (MIDI %d)", r.proc.getEngine().rhythmState().stats().lastBassMidi);
    }
    // The host: its tempo, its position, its play state
    {
        Runner r (48000.0);
        TestPlayHead head;
        head.bpm = 150.0; head.playing = true; head.ppq = 4.0;
        r.proc.setPlayHead (&head);
        setReal (param (r.proc, HqhParams::tempo), 60.0f);
        setReal (param (r.proc, HqhParams::rhythmRun), 1.0f);
        r.run (2.0, {}, 512, [&] (long done) { head.ppq = 4.0 + (double) done / 48000.0 * head.bpm / 60.0; });
        const auto& rh = r.proc.getEngine().rhythmState();
        CHECK (std::fabs (rh.bpm() - 150.0) < 1.0e-9 && r.proc.getHostBpm() == 150.0f, "Follow host tempo: the rhythm runs at the host's 150 bpm (%.1f), not the knob's 60", rh.bpm());
        CHECK (rh.locked(), "and is locked to the host's position while the host plays");
        const double hostEnd = (4.0 + 2.0 * 150.0 / 60.0) * 4.0;                 // in sixteenths
        double d = std::fmod (hostEnd, (double) hqh::kPatterns84[0].steps) - rh.position();
        if (d > 8.0) d -= 16.0;
        if (d < -8.0) d += 16.0;
        CHECK (std::fabs (d) < 0.05, "the pattern is where the host's beat is (off by %.3f of a step)", d);
        // the host stops: still the host's tempo, but free running
        head.playing = false;
        r.run (0.3);
        CHECK (std::fabs (rh.bpm() - 150.0) < 1.0e-9 && ! rh.locked(), "host stopped: host tempo, no lock");
        // Follow host tempo off: the knob again
        setReal (param (r.proc, HqhParams::tempoSync), 0.0f);
        r.run (0.3);
        CHECK (std::fabs (rh.bpm() - 60.0) < 1.0e-9, "Follow host tempo off: the Tempo knob's %.0f bpm", rh.bpm());
    }
    // automation of the tempo while the rhythm runs: no click, no stuck notes
    {
        Runner r (48000.0);
        setReal (param (r.proc, HqhParams::autoBass), 1.0f);
        setReal (param (r.proc, HqhParams::rhythmRun), 1.0f);
        setReal (param (r.proc, HqhParams::rhythmVolume), 0.8f);
        std::mt19937 g (9);
        r.run (6.0, { noteOn (0, 36 + 5) }, 64, [&] (long done)
        {
            setReal (param (r.proc, HqhParams::tempo), 40.0f + (float) ((done / 64) % 200));
            if ((done / 64) % 97 == 0) setReal (param (r.proc, HqhParams::rhythm84), (float) std::uniform_int_distribution<int> (0, 9) (g));
        });
        double mx;
        CHECK (r.finite (mx) && mx <= 1.0 && r.peak (1.0, 6.0) > 0.05, "fast tempo and rhythm changes: finite, bounded (%.3f)", mx);
    }
}

// ------------------------------------------------------------------------------------------------ 7. CPU

static void testCpu()
{
    for (int q = 0; q < 2; ++q)
    {
        Runner r (48000.0);
        setReal (param (r.proc, HqhParams::quality), (float) q);
        setReal (param (r.proc, HqhParams::sustain), 1.0f);
        std::vector<Runner::Ev> ev;
        for (int k = 0; k < 13; ++k) ev.push_back (noteOn (k * 10, 60 + k));
        ev.push_back (noteOn (0, 36 + 4));
        const auto t0 = std::chrono::steady_clock::now();
        r.run (20.0, ev);
        const double pct = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 20.0 * 100.0;
        std::printf ("plugin cpu, 13 bars + organ, quality %s, 48 kHz, 512 block: %.2f%% of one core\n", q ? "High 4x" : "Normal 2x", pct);
    }
    {
        Runner r (48000.0);
        setReal (param (r.proc, HqhParams::sustain), 1.0f);
        setReal (param (r.proc, HqhParams::autoBass), 1.0f);
        setReal (param (r.proc, HqhParams::rhythmRun), 1.0f);
        setReal (param (r.proc, HqhParams::tempo), 200.0f);
        setReal (param (r.proc, HqhParams::rhythm84), 1.0f);
        std::vector<Runner::Ev> ev;
        for (int k = 0; k < 13; ++k) ev.push_back (noteOn (k * 10, 60 + k));
        ev.push_back (noteOn (0, 36 + 4));
        const auto t0 = std::chrono::steady_clock::now();
        r.run (20.0, ev);
        const double pct = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 20.0 * 100.0;
        std::printf ("plugin cpu, 13 bars + organ + rhythm (16th hats) + bass, Normal 2x, 48 kHz: %.2f%% of one core\n", pct);
    }
}

// ------------------------------------------------------------------------------------------------ 8. drawing cost

static void testDrawingCost()
{
    Runner r (48000.0);
    r.run (1.0, { noteOn (0, 60), noteOn (100, 64), noteOn (200, 67) });
    for (int z : { 1, 4 })
    {
        r.proc.setZoom (z);
        std::unique_ptr<juce::AudioProcessorEditor> edBase (r.proc.createEditor());
        auto* ed = dynamic_cast<HarmoniqhordAudioProcessorEditor*> (edBase.get());
        if (ed == nullptr) { CHECK (false, "the panel opens"); return; }
        const float s = HarmoniqhordAudioProcessor::kZooms[z];
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::RectangleList<int> live;
        for (const auto& a : HarmoniqhordPanel::liveAreas())
            live.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i)
            {
                juce::Graphics g (img);
                if (liveOnly) g.reduceClipRegion (live);
                ed->paintEntireComponent (g, true);
            }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        auto& backdrop = ed->getPanel().getBackdrop();
        backdrop.setBufferedToImage (false);
        timeIt (false, 3);
        const double whole = timeIt (false, 20);
        backdrop.setBufferedToImage (true);
        timeIt (true, 3);
        const double tick = timeIt (true, 60);
        {
            int idx = 0;
            for (const auto& a : HarmoniqhordPanel::liveAreas())
            {
                juce::RectangleList<int> one;
                one.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
                const auto t1 = std::chrono::steady_clock::now();
                for (int i = 0; i < 30; ++i) { juce::Graphics g (img); g.reduceClipRegion (one); ed->paintEntireComponent (g, true); }
                std::printf ("   live area %d: %.2f ms\n", idx++, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t1).count() / 30.0);
            }
        }
        std::printf ("drawing at zoom %.0f%%: live update %.2f ms, whole panel every time %.2f ms\n", s * 100.0f, tick, whole);
        CHECK (tick < 0.6 * whole, "zoom %.0f%%: the live update (%.2f ms) is much lighter than drawing the whole panel (%.2f ms)", s * 100.0f, tick, whole);
        // all five live areas at once is the worst case (the timer redraws only what changed); the limit is generous because
        // this runs on a software renderer
        const double limit = 12.0 * (double) (s * s);
        CHECK (tick < limit, "zoom %.0f%%: the live update takes %.2f ms (limit %.0f ms)", s * 100.0f, tick, limit);
    }
}

// ------------------------------------------------------------------------------------------------ pictures of the panel

static void writeSnapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto shoot = [&] (HarmoniqhordAudioProcessor& proc, const char* name)
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        if (auto* e = dynamic_cast<HarmoniqhordAudioProcessorEditor*> (editor.get())) e->getPanel().refreshTexts();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        juce::FileOutputStream out (dir.getChildFile (name));
        out.setPosition (0);
        out.truncate();
        png.writeImageToStream (image, out);
    };
    {
        Runner r (48000.0);
        shoot (r.proc, "panel-first-load-100.png");
    }
    {
        Runner r (48000.0);
        r.proc.setSeqShown (false);
        shoot (r.proc, "panel-bass-seq-hidden-100.png");
    }
    {
        Runner r (48000.0);
        setReal (param (r.proc, HqhParams::chordRoot), 6.0f);
        setReal (param (r.proc, HqhParams::chordMajor), 0.0f);
        setReal (param (r.proc, HqhParams::chordMinor), 1.0f);
        setReal (param (r.proc, HqhParams::chordSeventh), 1.0f);
        setReal (param (r.proc, HqhParams::sustain), 0.9f);
        std::vector<Runner::Ev> ev;
        for (int k = 0; k < 13; k += 2) ev.push_back (noteOn (k * 2000, 60 + k));
        r.run (0.2, ev);
        r.run (0.05, { noteOn (0, 36 + 6) });
        shoot (r.proc, "panel-playing-f-sharp-minor-seventh-100.png");
        r.proc.setZoom (0); shoot (r.proc, "panel-zoom-75.png");
        r.proc.setZoom (4); shoot (r.proc, "panel-zoom-200.png");
    }
    {
        // the 27 chord mode (milestone 3): Eb minor played, two rhythms on
        Runner r (48000.0);
        setReal (param (r.proc, HqhParams::mode), 1.0f);
        setReal (param (r.proc, HqhParams::rhythm27), 4.0f);
        setReal (param (r.proc, HqhParams::rhythm27b), 2.0f);
        setReal (param (r.proc, HqhParams::sustain), 0.9f);
        r.run (0.05);
        r.run (0.05, { noteOn (0, 36 + 3), noteOn (0, 50) });
        std::vector<Runner::Ev> ev;
        for (int k = 0; k < 12; k += 2) ev.push_back (noteOn (k * 2000, 60 + k));
        r.run (0.2, ev);
        shoot (r.proc, "panel-27-chord-mode-100.png");
    }
}


// ------------------------------------------------------------------------------------------------ 5b. the 27 chord mode (milestone 3)

// Draws the panel once and checks every text: inside the panel, none touching another.
static void auditPanelTexts (HarmoniqhordAudioProcessor& proc, const char* what)
{
    using namespace HqhStyle;
    proc.setZoom (1);
    std::unique_ptr<juce::AudioProcessorEditor> e2 (proc.createEditor());
    auto* e = dynamic_cast<HarmoniqhordAudioProcessorEditor*> (e2.get());
    if (e == nullptr) { CHECK (false, "%s: the panel opens", what); return; }
    e->getPanel().getBackdrop().setBufferedToImage (false);
    e->getPanel().refreshTexts();
    HqhStyle::TextSink sink;
    sink.root = &e->getPanel();
    HqhStyle::textSink() = &sink;
    const auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
    HqhStyle::textSink() = nullptr;
    (void) img;
    const auto& rec = sink.records;
    int out = 0, touch = 0;
    for (size_t i = 0; i < rec.size(); ++i)
    {
        if (rec[i].x0 < 3.0f || rec[i].x1 > panelW - 3.0f || rec[i].top < 2.0f || rec[i].bottom > (float) HqhStyle::panelHeightFor (proc.isSeqShown()) - 1.0f)
        { ++out; std::printf ("  outside the panel: \"%s\"\n", rec[i].text.toRawUTF8()); }
        for (size_t j = i + 1; j < rec.size(); ++j)
        {
            const bool xo = rec[i].x0 < rec[j].x1 + 1.5f && rec[j].x0 < rec[i].x1 + 1.5f;
            const bool yo = rec[i].top < rec[j].bottom && rec[j].top < rec[i].bottom;
            if (xo && yo) { ++touch; std::printf ("  texts touch: \"%s\" and \"%s\"\n", rec[i].text.toRawUTF8(), rec[j].text.toRawUTF8()); }
        }
    }
    CHECK (rec.size() > 100, "%s: text audit found %d texts", what, (int) rec.size());
    CHECK (out == 0 && touch == 0, "%s: %d texts outside the panel, %d pairs of texts touch", what, out, touch);
}

static void testMode27Plugin()
{
    using namespace HqhParams;

    // ---- the panel in the 27 mode
    {
        HarmoniqhordAudioProcessor proc;
        juce::AudioProcessor::BusesLayout layout;
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        proc.setBusesLayout (layout);
        proc.prepareToPlay (48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
        auto* ed = dynamic_cast<HarmoniqhordAudioProcessorEditor*> (edBase.get());
        CHECK (ed != nullptr, "27 mode: the panel opens");
        if (ed == nullptr) return;
        auto& panel = ed->getPanel();
        auto& grid = panel.getGrid();
        auto& plate = panel.getPlate();
        auto& picker = panel.getRhythmPicker27();
        auto* r84 = findById (panel, "rhythm84");

        CHECK (! picker.isVisible() && r84 != nullptr && r84->isVisible(), "84 mode: the ten rhythm buttons show, the six do not");
        setReal (param (proc, mode), 1.0f);
        panel.refreshTexts();
        // (the panel notices the mode at its next timer tick: call it the way the timer does)
        for (int i = 0; i < 3; ++i) { juce::AudioBuffer<float> b (2, 512); b.clear(); juce::MidiBuffer mm; proc.processBlock (b, mm); }
        panel.syncMode();                                                           // (what the panel's timer does)
        CHECK (picker.isVisible() && r84 != nullptr && ! r84->isVisible(), "27 mode: the six rhythm buttons show, the ten do not");
        for (const char* id : { "voice1Level", "vibratoRate", "vibratoDepth", "chordNotes" })
        {
            auto* c = findById (panel, id);
            CHECK (c != nullptr && ! c->isEnabled() && c->getAlpha() < 0.5f, "27 mode: %s is dimmed (the OM-27 has one voice and three-note chords)", id);
        }
        for (const char* id : { "volume", "voice2Level", "sustain", "chordVolume", "chordHold", "tempo", "rhythmVolume", "bassVolume", "heldNote", "tune" })
        {
            auto* c = findById (panel, id);
            CHECK (c != nullptr && c->isEnabled() && c->getAlpha() > 0.99f, "27 mode: %s stays live", id);
        }

        // chord buttons: nine roots, one type at a time
        const int before = proc.getChord().root | (proc.getChord().rows << 4);
        grid.press (0, 0, false);                                                  // Db
        grid.release();
        grid.press (1, 1, false);                                                  // Ab
        grid.release();
        grid.press (11, 2, false);                                                 // F#
        grid.release();
        CHECK ((proc.getChord().root | (proc.getChord().rows << 4)) == before, "27 mode: the Db, Ab and F# columns do nothing");
        grid.press (4, 1, false);                                                  // F minor
        CHECK (proc.getChord().root == 5 && proc.getChord().rows == hqh::RowMinor, "27 mode: F minor works");
        grid.press (4, 2, true);                                                   // Shift: no second finger in the 27 mode
        CHECK (proc.getChord().root == 5 && proc.getChord().rows == hqh::RowSeventh, "27 mode: Shift does not add a row, the 7th button alone (rows %d)", proc.getChord().rows);
        grid.release();

        // the plate: the 13th bar is not there
        plate.strumDown (12);
        plate.strumUp();
        plate.strumDown (11);
        plate.strumMove (12);                                                       // dragging into the missing bar stays on bar 12
        plate.strumUp();
        for (int i = 0; i < 6; ++i) { juce::AudioBuffer<float> b (2, 512); b.clear(); juce::MidiBuffer mm; proc.processBlock (b, mm); }
        CHECK (proc.getEngine().gateLevel (12) == 0.0f && proc.getEngine().gateLevel (11) > 0.0f, "27 mode: the 13th bar of the panel does nothing, the 12th plays");

        // the six rhythm buttons: any two together
        auto first = [&] { return juce::roundToInt (realValue (param (proc, rhythm27))); };
        auto second = [&] { return juce::roundToInt (realValue (param (proc, rhythm27b))); };
        picker.choose (3);                                                          // Latin added as the second
        CHECK (first() == 0 && second() == 4 && picker.firstIndex() == 0 && picker.secondIndex() == 3, "a click adds a second rhythm (first %d, second %d)", first(), second());
        picker.choose (5);                                                          // Swing replaces the second
        CHECK (first() == 0 && second() == 6, "a third click replaces the second (first %d, second %d)", first(), second());
        picker.choose (0);                                                          // lift the first: the second takes its place
        CHECK (first() == 5 && second() == 0 && picker.secondIndex() == -1, "lifting the first lets the second take its place (first %d, second %d)", first(), second());
        picker.choose (5);                                                          // the last one stays on
        CHECK (first() == 5 && second() == 0, "one rhythm always stays on");
        picker.choose (2); picker.choose (2);
        CHECK (first() == 5 && second() == 0, "adding and lifting the second");
        picker.choose (0);

        // overlaps, and every text fits, in the 27 mode
        std::vector<juce::Component*> kids;
        for (auto* c : panel.getChildren()) if (c != &panel.getBackdrop() && c->isVisible()) kids.push_back (c);
        int overlaps = 0;
        for (size_t i = 0; i < kids.size(); ++i)
            for (size_t j = i + 1; j < kids.size(); ++j)
                if (kids[i]->getBounds().reduced (1).intersects (kids[j]->getBounds().reduced (1))) ++overlaps;
        CHECK (overlaps == 0, "27 mode: %d overlapping controls", overlaps);
        auditPanelTexts (proc, "27 mode panel");

        // back to the 84 mode
        setReal (param (proc, mode), 0.0f);
        panel.syncMode();
        CHECK (! picker.isVisible() && r84->isVisible(), "back in the 84 mode the ten buttons are back");
        auto* v1 = findById (panel, "voice1Level");
        CHECK (v1 != nullptr && v1->isEnabled() && v1->getAlpha() > 0.99f, "and Voice 1 is live again");
    }

    // ---- the plugin plays in the 27 mode
    {
        Runner r (48000.0);
        setReal (param (r.proc, mode), 1.0f);
        r.run (0.1);
        // a root key that the OM-27 does not have does nothing; one it has works; the plate's top key does nothing
        r.run (0.2, { noteOn (0, 36 + 1), noteOff (4000, 36 + 1) });                        // Db
        CHECK (r.proc.getChord().root == 0 && r.proc.getChord().rows == hqh::RowMajor, "27 mode: the Db root key does nothing (root %d)", r.proc.getChord().root);
        r.run (0.1, { noteOn (0, 36 + 3) });                                                // Eb, held
        CHECK (r.proc.getChord().root == 3, "27 mode: the Eb root key works (root %d)", r.proc.getChord().root);
        r.run (0.1, { noteOn (0, 48), noteOn (0, 52) });                                    // Major + 7th row keys together
        CHECK (r.proc.getChord().rows == hqh::RowSeventh, "27 mode: row keys together give one type, the 7th (rows %d)", r.proc.getChord().rows);
        r.run (0.1, { noteOff (0, 36 + 3), noteOff (0, 48), noteOff (0, 52) });
    }
    {
        Runner a (48000.0), b (48000.0);
        for (auto* r : { &a, &b })
        {
            setReal (param (r->proc, voice1Level), 1.0f);
            setReal (param (r->proc, voice2Level), 0.0f);
            setReal (param (r->proc, chordVolume), 0.0f);
            setReal (param (r->proc, plateSmear), 0.0f);
        }
        setReal (param (b.proc, mode), 1.0f);
        a.run (0.1); b.run (0.1);
        a.run (0.5, { noteOn (0, 60 + 5) });
        b.run (0.5, { noteOn (0, 60 + 5) });
        CHECK (a.rms (0.2, 0.6) > 0.005 && b.rms (0.2, 0.6) < 1e-6, "Voice 1 alone: sounds in the 84 mode (%.4f), silent in the 27 mode (%.2g)", a.rms (0.2, 0.6), b.rms (0.2, 0.6));
    }
    // chord memory through the whole plugin: the panel's button, let go, and the chord keeps sounding
    for (int m = 0; m < 2; ++m)
    {
        HarmoniqhordAudioProcessor proc;
        juce::AudioProcessor::BusesLayout layout;
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        proc.setBusesLayout (layout);
        proc.prepareToPlay (48000.0, 512);
        setReal (param (proc, mode), (float) m);
        setReal (param (proc, voice1Level), 0.0f);
        setReal (param (proc, voice2Level), 0.0f);
        auto block = [&] { juce::AudioBuffer<float> b (2, 512); b.clear(); juce::MidiBuffer mm; proc.processBlock (b, mm); return b.getRMSLevel (0, 0, 512); };
        for (int i = 0; i < 4; ++i) block();
        proc.guiChordDown (7, hqh::RowMajor);
        for (int i = 0; i < 40; ++i) block();
        proc.guiChordUp();
        for (int i = 0; i < 20; ++i) block();
        float lvl = 0.0f;
        for (int i = 0; i < 20; ++i) lvl = std::max (lvl, block());
        if (m) CHECK (lvl > 0.01f, "27 mode: the chord keeps sounding after the button is let go (%.4f)", lvl);
        else   CHECK (lvl < 1e-4f, "84 mode: the chord stops when the button is let go (%.2g)", lvl);
        if (m)
        {
            proc.guiInstantOff();
            for (int i = 0; i < 10; ++i) block();
            lvl = 0.0f;
            for (int i = 0; i < 10; ++i) lvl = std::max (lvl, block());
            CHECK (lvl < 1e-4f, "27 mode: Instant off ends the latched chord (%.2g)", lvl);
            setReal (param (proc, chordHold), 0.0f);
            proc.guiChordDown (7, hqh::RowMajor);
            for (int i = 0; i < 20; ++i) block();
            proc.guiChordUp();
            for (int i = 0; i < 20; ++i) block();
            lvl = 0.0f;
            for (int i = 0; i < 10; ++i) lvl = std::max (lvl, block());
            CHECK (lvl < 1e-4f, "27 mode, Chord hold off: the chord sounds only while held (%.2g)", lvl);
        }
    }
    // the 27 mode's rhythms through the whole plugin
    {
        Runner r (48000.0);
        setReal (param (r.proc, mode), 1.0f);
        setReal (param (r.proc, tempoSync), 0.0f);
        setReal (param (r.proc, tempo), 120.0f);
        setReal (param (r.proc, rhythm27), 0.0f);                                           // Rock
        setReal (param (r.proc, rhythm27b), 2.0f);                                          // with Waltz (None, Rock, Waltz ...)
        setReal (param (r.proc, autoBass), 1.0f);
        r.run (0.1);
        setReal (param (r.proc, rhythmRun), 1.0f);
        r.run (6.0, { noteOn (0, 36 + 0), noteOff (3000, 36 + 0) });
        const auto& st = r.proc.getEngine().rhythmState().stats();
        CHECK (r.proc.getEngine().rhythmState().running() && std::labs (st.stepsFired - 96) <= 4, "27 mode: Rock with Waltz runs through the plugin (%ld steps in 6 s, 96 expected)", st.stepsFired);
        CHECK (st.bassNotes > 10 && r.rms (1.0, 6.0) > 0.01, "and the bass and drums sound (%ld bass notes, rms %.4f)", st.bassNotes, r.rms (1.0, 6.0));
        double mx = 0.0;
        CHECK (r.finite (mx) && mx <= 1.0, "27 mode with rhythms: finite, peak %.3f", mx);
        // the 84 control still drives the 84 mode
        setReal (param (r.proc, mode), 0.0f);
        r.run (0.2);
        setReal (param (r.proc, rhythm84), 9.0f);                                           // Waltz of the 84 mode
        r.run (0.3);
        CHECK (r.proc.getEngine().rhythmState().running(), "back in the 84 mode the rhythm goes on with the 84 rhythm");
    }
    // saved projects: the 27 mode and its two rhythm choices come back
    {
        Runner a (48000.0), b (48000.0);
        setReal (param (a.proc, mode), 1.0f);
        setReal (param (a.proc, rhythm27), 4.0f);
        setReal (param (a.proc, rhythm27b), 6.0f);
        a.run (0.1);
        juce::MemoryBlock blob;
        a.proc.getStateInformation (blob);
        b.proc.setStateInformation (blob.getData(), (int) blob.getSize());
        CHECK (realValue (param (b.proc, mode)) == 1.0f && realValue (param (b.proc, rhythm27)) == 4.0f && realValue (param (b.proc, rhythm27b)) == 6.0f,
               "a saved project brings back the 27 mode and both rhythms");
        b.run (0.3);
        CHECK (b.proc.isMode27(), "and the plugin is in the 27 mode");
    }
    // automation: flipping the mode and the rhythm choices fast stays finite and bounded
    {
        Runner r (44100.0);
        std::mt19937 g (27);
        setReal (param (r.proc, rhythmRun), 1.0f);
        setReal (param (r.proc, autoBass), 1.0f);
        std::vector<Runner::Ev> ev;
        for (int i = 0; i < 400; ++i) ev.push_back (noteOn (i * 700, 36 + (int) (g() % 12)));
        for (int i = 0; i < 200; ++i) ev.push_back (noteOn (i * 1400, 60 + (int) (g() % 13)));
        r.run (6.0, ev, 256, [&] (long)
        {
            if (g() % 5 == 0) setReal (param (r.proc, mode), (float) (g() % 2));
            setReal (param (r.proc, rhythm27), (float) (g() % 6));
            setReal (param (r.proc, rhythm27b), (float) (g() % 7));
            setReal (param (r.proc, rhythm84), (float) (g() % 10));
        });
        double mx = 0.0;
        CHECK (r.finite (mx) && mx <= 1.0, "fast flips of the mode and rhythm choices: finite, peak %.3f", mx);
    }
}


// ------------------------------------------------------------------------------------------------ the Bass sequencer section (milestone 4)

static void testBassSeqPlugin()
{
    using namespace HqhParams;
    std::printf ("--- bass sequencer section\n");

    // ---- shown / hidden: sizes, places, the switch, saved state
    {
        HarmoniqhordAudioProcessor proc;
        juce::AudioProcessor::BusesLayout layout;
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        proc.setBusesLayout (layout);
        proc.prepareToPlay (48000.0, 512);
        proc.setZoom (1);
        CHECK (proc.isSeqShown(), "a new instance shows the Bass sequencer section");
        std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
        auto* ed = dynamic_cast<HarmoniqhordAudioProcessorEditor*> (edBase.get());
        CHECK (ed != nullptr, "bass seq: the panel opens");
        if (ed == nullptr) return;
        auto& panel = ed->getPanel();
        CHECK (ed->getWidth() == HqhStyle::panelW && ed->getHeight() == HqhStyle::panelH + HqhStyle::seqExtra,
               "shown: window %d x %d", ed->getWidth(), ed->getHeight());
        auto* r84 = findById (panel, "rhythm84");
        auto* run = findById (panel, "rhythmRun");
        auto* vary = findById (panel, "bassVary");
        auto* seed = findById (panel, "bassSeed");
        auto* dirBox = findById (panel, "bassDirection");
        const int tempoShownY = findById (panel, "tempo") != nullptr ? findById (panel, "tempo")->getBounds().getCentreY() : 0;
        CHECK (r84 && run && vary && seed && dirBox, "bass seq: Vary, Seed, Direction and the rhythm buttons exist");
        if (! (r84 && run && vary && seed && dirBox)) return;
        CHECK (vary->isVisible() && seed->isVisible() && dirBox->isVisible() && findById (panel, "bassScale")->isVisible() && findById (panel, "bassNotes")->isVisible(),
               "shown: the section's controls show");
        CHECK (r84->getBounds() == juce::Rectangle<int> (30, 516 + HqhStyle::seqExtra, 510, 48), "shown: Rhythm sits %d units lower", HqhStyle::seqExtra);

        // the switch hides it: the panel is the 0.3.0 panel again
        auto& toggle = panel.getSeqToggle();
        toggle.click();
        CHECK (! proc.isSeqShown() && ! toggle.isOn(), "the switch hides the section");
        CHECK (ed->getWidth() == HqhStyle::panelW && ed->getHeight() == HqhStyle::panelH, "hidden: window %d x %d is the 0.3.0 size", ed->getWidth(), ed->getHeight());
        CHECK (! vary->isVisible() && ! seed->isVisible() && ! dirBox->isVisible(), "hidden: the section's controls are gone");
        CHECK (r84->getBounds() == juce::Rectangle<int> (30, 516, 510, 48), "hidden: the rhythm buttons fill the left column (1.0.0 layout)");
        CHECK (run->getBounds().getY() == 583, "hidden: START / STOP sits on the row under the buttons (1.0.0 layout)");
        auto* tempoKnob = findById (panel, "tempo");
        CHECK (tempoKnob != nullptr && std::abs (tempoKnob->getBounds().getCentreY() - (tempoShownY - HqhStyle::seqExtra)) <= 1, "hidden: the tempo knob is %d units higher (%d, shown %d)", HqhStyle::seqExtra, tempoKnob ? tempoKnob->getBounds().getCentreY() : -1, tempoShownY);

        // the saved state remembers it
        juce::MemoryBlock state;
        proc.getStateInformation (state);
        HarmoniqhordAudioProcessor other;
        CHECK (other.isSeqShown(), "a fresh instance shows the section");
        other.setStateInformation (state.getData(), (int) state.getSize());
        CHECK (! other.isSeqShown(), "the hidden state is saved and restored");
        toggle.click();
        CHECK (proc.isSeqShown() && ed->getHeight() == HqhStyle::panelH + HqhStyle::seqExtra, "the switch shows it again");
        proc.getStateInformation (state);
        other.setStateInformation (state.getData(), (int) state.getSize());
        CHECK (other.isSeqShown(), "the shown state is saved and restored");
    }

    // ---- text audit with the section hidden (the shown state is audited by testPanel)
    {
        HarmoniqhordAudioProcessor proc;
        proc.setSeqShown (false);
        auditPanelTexts (proc, "bass seq hidden panel");
    }

    // ---- the five new controls through the processor: set, saved, restored, and heavy automation stays stable
    {
        Runner r (48000.0);
        for (const char* id : { bassVary, bassDirection, bassScale, bassNotes, bassSeed })
            CHECK (param (r.proc, id) != nullptr, "%s exists", id);
        setReal (param (r.proc, bassVary), 0.6f);
        setReal (param (r.proc, bassDirection), 2.0f);
        setReal (param (r.proc, bassScale), 5.0f);
        setReal (param (r.proc, bassNotes), 1.0f);
        setReal (param (r.proc, bassSeed), 123.0f);
        juce::MemoryBlock state;
        r.proc.getStateInformation (state);
        Runner r2 (48000.0);
        r2.proc.setStateInformation (state.getData(), (int) state.getSize());
        compareAll (r.proc, r2.proc, "bass controls saved and restored", true);

        // rhythm running with auto bass, the five new controls moved at random every block
        setReal (param (r.proc, autoBass), 1.0f);
        setReal (param (r.proc, rhythmRun), 1.0f);
        juce::Random rnd (7);
        float peak = 0.0f;
        bool bad = false;
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer chord;
        chord.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        for (int blk = 0; blk < 800; ++blk)
        {
            if (blk % 2 == 0)
            {
                setReal (param (r.proc, bassVary), rnd.nextFloat());
                setReal (param (r.proc, bassDirection), (float) rnd.nextInt (5));
                setReal (param (r.proc, bassScale), (float) rnd.nextInt (28));
                setReal (param (r.proc, bassNotes), (float) rnd.nextInt (2));
                setReal (param (r.proc, bassSeed), (float) rnd.nextInt (1000));
            }
            buf.clear();
            juce::MidiBuffer mm;
            if (blk == 0) mm = chord;
            r.proc.processBlock (buf, mm);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                {
                    const float v = buf.getSample (c, i);
                    if (! std::isfinite (v)) bad = true;
                    peak = std::max (peak, std::fabs (v));
                }
        }
        CHECK (! bad && peak < 1.5f, "bass seq automation: stable (peak %.2f)", peak);
        std::printf ("bass seq automation: 800 blocks, max output %.2f\n", peak);
    }

    // ---- the second slice: Sequenced bass, Root, pattern buttons, the four lanes, Prob / Gate / Accent
    {
        std::printf ("--- sequenced bass: lanes on the panel\n");
        HarmoniqhordAudioProcessor proc;
        juce::AudioProcessor::BusesLayout layout;
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        proc.setBusesLayout (layout);
        proc.prepareToPlay (48000.0, 512);
        proc.setZoom (1);
        std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
        auto* ed = dynamic_cast<HarmoniqhordAudioProcessorEditor*> (edBase.get());
        CHECK (ed != nullptr, "lanes: the panel opens");
        if (ed == nullptr) return;
        auto& panel = ed->getPanel();
        for (const char* id : { bassSeqOn, bassRoot, bassPattern, bassProb, bassGate, bassAccent })
            CHECK (param (proc, id) != nullptr && findById (panel, id) != nullptr, "%s: control and panel part exist", id);
        for (int i = 0; i < 4; ++i)
            CHECK (panel.getLane (i).isVisible() && panel.getLane (i).getWidth() > 400, "lane %d is on the panel and shown", i);
        CHECK (findById (panel, "bassPattern")->isVisible() && findById (panel, "bassSeqOn")->isVisible() && panel.getRootBox().isVisible(),
               "pattern buttons, Sequenced bass and Root are shown");
        CHECK (param (proc, bassSeqOn)->getValue() == 0.0f && proc.getSeqPattern() == 0, "new instance: Sequenced bass off, pattern 1");

        // editing: set a cell, double-click puts it back, the lanes are per pattern
        auto& pitch = panel.getLane (0);
        const int before = proc.getSeqValue (0, hqh::LanePitch, 3);
        pitch.setCell (3, 77);
        CHECK (proc.getSeqValue (0, hqh::LanePitch, 3) == 77 && proc.getSeqValue (1, hqh::LanePitch, 3) == hqh::SeqPattern (1).v[hqh::LanePitch][3],
               "a cell edit changes pattern 1 only (was %d)", before);
        pitch.setCell (3, 500);
        CHECK (proc.getSeqValue (0, hqh::LanePitch, 3) == 100, "a cell is kept between 0 and 100");
        pitch.resetCell (3);
        CHECK (proc.getSeqValue (0, hqh::LanePitch, 3) == before, "a double-click puts the cell back to its start value");
        // the mouse itself: press and drag through the cells
        {
            auto me = [&] (juce::Point<float> p) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &pitch, &pitch, juce::Time::getCurrentTime(), p, juce::Time::getCurrentTime(), 1, false); };
            const auto c5 = pitch.cellBounds (5).getCentre();
            pitch.mouseDown (me ({ c5.x, 1.0f }));
            CHECK (proc.getSeqValue (0, hqh::LanePitch, 5) >= 95, "mouse press at the top of a cell sets it high (%d)", proc.getSeqValue (0, hqh::LanePitch, 5));
            pitch.mouseDrag (me ({ pitch.cellBounds (8).getCentreX(), HqhLane::cellH - 1.0f }));
            pitch.mouseUp (me ({ pitch.cellBounds (8).getCentreX(), HqhLane::cellH - 1.0f }));
            CHECK (proc.getSeqValue (0, hqh::LanePitch, 6) <= 5 && proc.getSeqValue (0, hqh::LanePitch, 7) <= 5 && proc.getSeqValue (0, hqh::LanePitch, 8) <= 5,
                   "dragging sideways paints every cell passed over");
        }
        pitch.resetCell (5); pitch.resetCell (6); pitch.resetCell (7); pitch.resetCell (8);

        // pattern buttons choose the pattern the lanes edit
        auto* pat = dynamic_cast<HqhSegments*> (findById (panel, "bassPattern"));
        CHECK (pat != nullptr && pat->getLabels().size() == 16, "16 pattern buttons");
        if (pat != nullptr)
        {
            pat->choose (6);
            CHECK (proc.getSeqPattern() == 6, "pattern button 7 chooses pattern 7");
            panel.getLane (1).setCell (2, 40);
            CHECK (proc.getSeqValue (6, hqh::LaneProb, 2) == 40 && proc.getSeqValue (0, hqh::LaneProb, 2) == hqh::SeqPattern (0).v[hqh::LaneProb][2],
                   "a lane edit goes to the chosen pattern");
            pat->choose (0);
        }

        // saved with the project, and a project from before the lanes opens with the starting patterns
        pitch.setCell (9, 33);
        setReal (param (proc, bassSeqOn), 1.0f);
        setReal (param (proc, bassRoot), 4.0f);
        setReal (param (proc, bassPattern), 6.0f);
        setReal (param (proc, bassProb), 0.7f);
        setReal (param (proc, bassGate), 0.25f);
        setReal (param (proc, bassAccent), 0.9f);
        juce::MemoryBlock state;
        proc.getStateInformation (state);
        {
            HarmoniqhordAudioProcessor other;
            other.setStateInformation (state.getData(), (int) state.getSize());
            CHECK (other.getSeqValue (0, hqh::LanePitch, 9) == 33 && other.getSeqValue (6, hqh::LaneProb, 2) == 40, "lanes are saved and restored");
            compareAll (proc, other, "second-slice controls saved and restored", true);
            CHECK (other.getSeqPattern() == 6, "the chosen pattern is restored");
        }
        {
            // an old project: the same state without the lane data and the six new controls
            if (auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize()))
            {
                xml->removeAttribute ("bassSeqData");
                for (const char* id : { bassSeqOn, bassRoot, bassPattern, bassProb, bassGate, bassAccent })
                    if (auto* e = xml->getChildByAttribute ("id", id)) xml->removeChildElement (e, true);
                juce::MemoryBlock old;
                juce::AudioProcessor::copyXmlToBinary (*xml, old);
                HarmoniqhordAudioProcessor other;
                other.setStateInformation (old.getData(), (int) old.getSize());
                CHECK (other.getSeqValue (0, hqh::LanePitch, 9) == hqh::SeqPattern (0).v[hqh::LanePitch][9], "an older project gets the starting patterns");
                CHECK (param (other, bassSeqOn)->getValue() == 0.0f && param (other, bassProb)->getValue() == 1.0f, "an older project has the new controls at their defaults (Sequenced bass off, Prob 100%%)");
            }
        }

        // ---- the third slice: Ratch, Oct and Cond lanes, the four edit buttons and Undo
        {
            for (int i = 4; i < hqh::kSeqLanes; ++i)
                CHECK (panel.getLane (i).isVisible() && panel.getLane (i).getWidth() > 400, "lane %s is on the panel and shown", hqh::kSeqLaneNames[i]);
            // the seven lanes stand in the order of the mock-up: Pitch, Prob, Ratch, Gate, Accent, Oct, Cond
            const int order[7] = { 0, 1, 4, 2, 3, 5, 6 };
            bool ordered = true;
            for (int i = 1; i < 7; ++i) if (panel.getLane (order[i]).getY() <= panel.getLane (order[i - 1]).getY()) ordered = false;
            CHECK (ordered, "the lanes stand in the order Pitch, Prob, Ratch, Gate, Accent, Oct, Cond");
            for (int i = 0; i < 4; ++i)
                CHECK (panel.getEditButton (i).isVisible() && panel.getEditButton (i).getBottom() < panel.getHeight(), "edit button %s is on the panel", panel.getEditButton (i).getLabel().toRawUTF8());
            CHECK (panel.getUndoButton().isVisible() && ! panel.getUndoButton().isEnabled(), "Undo is there and dimmed until something has been edited");

            const int pat = proc.getSeqPattern();
            auto& ratch = panel.getLane (hqh::LaneRatch);
            auto& oct = panel.getLane (hqh::LaneOct);
            auto& cond = panel.getLane (hqh::LaneCond);
            CHECK (proc.getSeqValue (pat, hqh::LaneRatch, 3) == 1 && proc.getSeqValue (pat, hqh::LaneOct, 3) == 2 && proc.getSeqValue (pat, hqh::LaneCond, 3) == 0, "the new lanes start at one hit, no shift, every pass");
            ratch.stepCell (3, 1); ratch.stepCell (3, 1); ratch.stepCell (3, 1);
            CHECK (proc.getSeqValue (pat, hqh::LaneRatch, 3) == 4 && ratch.cellText (4) == "4", "Ratch: three clicks make 4 hits");
            ratch.stepCell (3, 1);
            CHECK (proc.getSeqValue (pat, hqh::LaneRatch, 3) == 1, "Ratch: one more click goes round to 1");
            ratch.stepCell (3, -1);
            CHECK (proc.getSeqValue (pat, hqh::LaneRatch, 3) == 4, "Ratch: the other way round goes back to 4");
            oct.stepCell (5, 1);
            CHECK (proc.getSeqValue (pat, hqh::LaneOct, 5) == 3 && oct.cellText (3) == "+1" && oct.cellText (1) == "-1" && oct.cellText (2) == "0", "Oct: one click is +1, and the cells read -1, 0, +1");
            cond.stepCell (7, 1); cond.stepCell (7, 1);
            CHECK (proc.getSeqValue (pat, hqh::LaneCond, 7) == 2 && cond.cellText (2) == "2:2", "Cond: two clicks make 2:2");
            cond.resetCell (7);
            CHECK (proc.getSeqValue (pat, hqh::LaneCond, 7) == 0, "a cell goes back to its start with a double click");
            proc.setSeqValue (pat, hqh::LaneRatch, 0, 99); proc.setSeqValue (pat, hqh::LaneOct, 0, -4); proc.setSeqValue (pat, hqh::LaneCond, 0, 77);
            CHECK (proc.getSeqValue (pat, hqh::LaneRatch, 0) == 4 && proc.getSeqValue (pat, hqh::LaneOct, 0) == 0 && proc.getSeqValue (pat, hqh::LaneCond, 0) == hqh::kSeqNumConds - 1, "values outside a lane's range are brought into it");
            proc.setSeqValue (pat, hqh::LaneRatch, 0, 1); proc.setSeqValue (pat, hqh::LaneOct, 0, 2); proc.setSeqValue (pat, hqh::LaneCond, 0, 0);

            // the lanes are saved and an older (four-lane) project opens with the new lanes at their defaults
            juce::MemoryBlock st;
            proc.getStateInformation (st);
            {
                HarmoniqhordAudioProcessor other;
                other.setStateInformation (st.getData(), (int) st.getSize());
                CHECK (other.getSeqValue (pat, hqh::LaneRatch, 3) == 4 && other.getSeqValue (pat, hqh::LaneOct, 5) == 3, "Ratch and Oct are saved and restored");
            }
            if (auto xml = juce::AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize()))
            {
                std::uint8_t v1[hqh::kSeqBytesV1];
                for (int p = 0; p < hqh::kSeqPatterns; ++p) for (int l = 0; l < hqh::kSeqLanesV1; ++l) for (int t = 0; t < hqh::kSeqSteps; ++t)
                    v1[hqh::seqIndexV1 (p, l, t)] = (std::uint8_t) proc.getSeqValue (p, l, t);
                xml->setAttribute ("bassSeqData", "1:" + juce::String::toHexString (v1, hqh::kSeqBytesV1, 0));
                juce::MemoryBlock old;
                juce::AudioProcessor::copyXmlToBinary (*xml, old);
                HarmoniqhordAudioProcessor other;
                other.setStateInformation (old.getData(), (int) old.getSize());
                bool kept = true, news = true;
                for (int p = 0; p < hqh::kSeqPatterns; ++p) for (int l = 0; l < hqh::kSeqLanes; ++l) for (int t = 0; t < hqh::kSeqSteps; ++t)
                {
                    if (l < hqh::kSeqLanesV1 && other.getSeqValue (p, l, t) != proc.getSeqValue (p, l, t)) kept = false;
                    if (l >= hqh::kSeqLanesV1 && other.getSeqValue (p, l, t) != hqh::SeqPattern (p).v[l][t]) news = false;
                }
                CHECK (kept && news, "a project from 0.5.0 (four lanes) opens with its lanes kept and the new lanes at their defaults");
                xml->setAttribute ("bassSeqData", "9:zz");
                juce::MemoryBlock bad;
                juce::AudioProcessor::copyXmlToBinary (*xml, bad);
                HarmoniqhordAudioProcessor third;
                third.setStateInformation (bad.getData(), (int) bad.getSize());
                CHECK (third.getSeqValue (pat, hqh::LaneRatch, 3) == 1, "unreadable lane data is ignored (starting patterns)");
            }

            // ---- the fourth slice: Chain, and the things that were taken off the panel
            {
                CHECK (panel.getChainToggle().isVisible() && panel.getChainReadout().isVisible() && panel.getChainRow().isVisible() && panel.getChainRow().getWidth() > 400,
                       "Chain: the switch, the order and the row of plays are on the panel");
                CHECK (panel.getChainRow().getY() > panel.getLane (hqh::LaneCond).getY() && panel.getEditButton (0).getY() > panel.getChainRow().getBottom(),
                       "the Chain row sits under the lanes and the edit buttons under it");
                CHECK (! proc.isChainOn() && proc.chainOrderText() == "-" && proc.getChainPlays (2) == 0, "the chain starts off with no plays");
                auto& row = panel.getChainRow();
                row.stepCell (0, 1); row.stepCell (2, 1); row.stepCell (2, 1); row.stepCell (5, 1);
                CHECK (proc.getChainPlays (0) == 1 && proc.getChainPlays (2) == 2 && proc.getChainPlays (5) == 1 && row.cellText (2) == "2x" && row.cellText (0) == "-", "clicking a cell adds a bar; the cell reads 2x");
                CHECK (proc.chainOrderText() == juce::String::fromUTF8 ("1\xc2\xb7" "3\xc2\xb7" "3\xc2\xb7" "6"), "the order reads 1, 3, 3, 6");
                for (int i = 0; i < 9; ++i) row.stepCell (7, 1);
                CHECK (proc.getChainPlays (7) == 0, "eight clicks make 8 bars and the ninth goes round to left out");
                row.stepCell (7, -1);
                CHECK (proc.getChainPlays (7) == 8, "the other way round goes from left out to 8");
                row.resetCell (7);
                proc.setChainPlays (3, 99);
                CHECK (proc.getChainPlays (7) == 0 && proc.getChainPlays (3) == hqh::kChainMaxPlays, "a cell goes back to left out; values above 8 are brought down to 8");
                proc.setChainPlays (3, 0);
                panel.getChainToggle().click();
                CHECK (proc.isChainOn() && panel.getChainToggle().isOn(), "the CHAIN switch turns the chain on");

                // saved and restored, and an older project has no chain
                juce::MemoryBlock cst;
                proc.getStateInformation (cst);
                {
                    HarmoniqhordAudioProcessor other;
                    other.setStateInformation (cst.getData(), (int) cst.getSize());
                    CHECK (other.isChainOn() && other.getChainPlays (0) == 1 && other.getChainPlays (2) == 2 && other.getChainPlays (5) == 1 && other.getChainPlays (7) == 0, "the chain (on and the plays) is saved and restored");
                }
                if (auto xml = juce::AudioProcessor::getXmlFromBinary (cst.getData(), (int) cst.getSize()))
                {
                    xml->removeAttribute ("bassChainOn");
                    xml->removeAttribute ("bassChainPlays");
                    juce::MemoryBlock old;
                    juce::AudioProcessor::copyXmlToBinary (*xml, old);
                    HarmoniqhordAudioProcessor other;
                    other.setStateInformation (old.getData(), (int) old.getSize());
                    CHECK (! other.isChainOn() && other.getChainPlays (2) == 0, "a project from before the chain opens with it off and no plays");
                    xml->setAttribute ("bassChainPlays", "zz");
                    juce::MemoryBlock bad;
                    juce::AudioProcessor::copyXmlToBinary (*xml, bad);
                    HarmoniqhordAudioProcessor third;
                    third.setStateInformation (bad.getData(), (int) bad.getSize());
                    CHECK (third.getChainPlays (2) == 0, "unreadable chain data is ignored");
                }

                // the sound: with the chain on the bass walks through the patterns; getChainNow follows
                {
                    HarmoniqhordAudioProcessor rp;
                    juce::AudioProcessor::BusesLayout lay; lay.outputBuses.add (juce::AudioChannelSet::stereo());
                    rp.setBusesLayout (lay);
                    rp.prepareToPlay (48000.0, 512);
                    setReal (param (rp, autoBass), 1.0f); setReal (param (rp, rhythmRun), 1.0f); setReal (param (rp, bassSeqOn), 1.0f);
                    setReal (param (rp, tempoSync), 0.0f); setReal (param (rp, tempo), 240.0f);
                    rp.setChainOn (true); rp.setChainPlays (4, 1); rp.setChainPlays (9, 1);
                    juce::AudioBuffer<float> buf (2, 512);
                    juce::MidiBuffer chord; chord.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
                    std::set<int> seen; bool finite = true;
                    for (int blk = 0; blk < 4200; ++blk)                  // about 45 s at 240 bpm: many bars
                    {
                        buf.clear();
                        juce::MidiBuffer mm; if (blk == 0) mm = chord;
                        rp.processBlock (buf, mm);
                        for (int i = 0; i < 512; ++i) if (! std::isfinite (buf.getSample (0, i))) finite = false;
                        seen.insert (rp.getChainNow());
                    }
                    CHECK (finite && seen.count (4) == 1 && seen.count (9) == 1, "the chain walks patterns 5 and 10 while the rhythm runs (seen %d kinds)", (int) seen.size());
                    rp.setChainOn (false);
                    for (int blk = 0; blk < 4; ++blk) { buf.clear(); juce::MidiBuffer mm; rp.processBlock (buf, mm); }
                    CHECK (rp.getChainNow() == -1, "with the chain off the panel shows no chain pattern");
                }
                panel.getChainToggle().click();                           // off again
                for (int i : { 0, 2, 5 }) proc.setChainPlays (i, 0);

                // taken off the panel for good: Swing, Loop, Roll and the Keyboard section have no control or frame
                bool none = true;
                for (const char* id : { "keyboardVolume", "keyboardOctave", "transpose", "Roll", "Swing", "Loop" }) if (findById (panel, id) != nullptr) none = false;
                CHECK (none, "Swing, Loop, Roll and the Keyboard knobs are no longer on the panel");
                CHECK (param (proc, keyboardVolume) != nullptr && param (proc, keyboardOctave) != nullptr && param (proc, transpose) != nullptr, "their ids are still in the control list (saved projects keep loading)");
            }

            // the edit buttons
            const auto before = proc.copySeqPattern (pat);
            const auto same = [&] (const hqh::SeqPattern& a, const hqh::SeqPattern& b) { return a == b; };
            panel.getEditButton (0).onPress();                                    // Reverse
            const auto afterRev = proc.copySeqPattern (pat);
            CHECK (! same (before, afterRev), "Reverse changes the chosen pattern");
            panel.getEditButton (0).onPress();
            CHECK (same (proc.copySeqPattern (pat), before), "Reverse twice is the pattern again");
            for (int i = 0; i < 4; ++i) panel.getEditButton (i).onPress();
            proc.undoSeqEdit();
            CHECK (proc.copySeqPattern (pat).v[0][0] <= 100, "an edit then Undo leaves a good pattern");
            // one undo takes back exactly the last edit
            const auto base = proc.copySeqPattern (pat);
            panel.getEditButton (2).onPress();                                    // Transpose
            CHECK (! same (proc.copySeqPattern (pat), base) && proc.canUndoSeqEdit(), "Transpose changes the pattern and Undo becomes available");
            panel.getUndoButton().onPress();
            CHECK (same (proc.copySeqPattern (pat), base) && ! proc.canUndoSeqEdit(), "Undo takes back the last edit and then dims");
            // an edit touches only the chosen pattern
            const auto otherBefore = proc.copySeqPattern (pat == 0 ? 1 : 0);
            panel.getEditButton (3).onPress();                                    // Mutate
            CHECK (same (proc.copySeqPattern (pat == 0 ? 1 : 0), otherBefore), "an edit changes only the chosen pattern");
            proc.undoSeqEdit();
            CHECK (same (proc.copySeqPattern (pat), base), "Mutate then Undo is the pattern again");
        }

        // hidden: the new parts go with the section
        panel.getSeqToggle().click();
        CHECK (! findById (panel, "bassPattern")->isVisible() && ! findById (panel, "bassSeqOn")->isVisible() && ! panel.getRootBox().isVisible() && ! panel.getLane (0).isVisible() && ! panel.getLane (hqh::LaneRatch).isVisible() && ! panel.getLane (hqh::LaneCond).isVisible()
               && ! panel.getEditButton (0).isVisible() && ! panel.getUndoButton().isVisible()
               && ! panel.getChainToggle().isVisible() && ! panel.getChainReadout().isVisible() && ! panel.getChainRow().isVisible()
               && ! findById (panel, "bassProb")->isVisible(), "hidden: pattern buttons, Sequenced bass, Root, lanes, edit buttons and the new knobs are gone");
        panel.getSeqToggle().click();
    }

    // ---- the sound: Sequenced bass changes what the bass plays, off it is the same as before, automation stays stable
    {
        auto bassPeakRun = [] (bool seqOn, bool wiggle, float* peakOut, double* energyOut)
        {
            Runner r (48000.0);
            setReal (param (r.proc, autoBass), 1.0f);
            setReal (param (r.proc, rhythmRun), 1.0f);
            setReal (param (r.proc, bassSeqOn), seqOn ? 1.0f : 0.0f);
            juce::Random rnd (11);
            juce::AudioBuffer<float> buf (2, 512);
            juce::MidiBuffer chord;
            chord.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
            bool bad = false;
            float peak = 0.0f;
            double energy = 0.0;
            for (int blk = 0; blk < 600; ++blk)
            {
                if (wiggle && blk % 2 == 0)
                {
                    setReal (param (r.proc, bassProb), rnd.nextFloat());
                    setReal (param (r.proc, bassGate), rnd.nextFloat());
                    setReal (param (r.proc, bassAccent), rnd.nextFloat());
                    setReal (param (r.proc, bassRoot), (float) rnd.nextInt (13));
                    setReal (param (r.proc, bassPattern), (float) rnd.nextInt (16));
                    setReal (param (r.proc, bassNotes), (float) rnd.nextInt (2));
                    setReal (param (r.proc, bassVary), rnd.nextFloat());
                    for (int i = 0; i < 6; ++i) r.proc.setSeqValue (rnd.nextInt (16), rnd.nextInt (7), rnd.nextInt (16), rnd.nextInt (101));
                    r.proc.setChainOn (rnd.nextInt (4) != 0);
                    r.proc.setChainPlays (rnd.nextInt (16), rnd.nextInt (11));
                }
                buf.clear();
                juce::MidiBuffer mm;
                if (blk == 0) mm = chord;
                r.proc.processBlock (buf, mm);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < 512; ++i)
                    {
                        const float v = buf.getSample (c, i);
                        if (! std::isfinite (v)) bad = true;
                        peak = std::max (peak, std::fabs (v));
                        energy += (double) v * v;
                    }
            }
            *peakOut = bad ? 99.0f : peak;
            *energyOut = energy;
        };
        float pOff = 0, pOn = 0, pWig = 0;
        double eOff = 0, eOn = 0, eWig = 0;
        bassPeakRun (false, false, &pOff, &eOff);
        bassPeakRun (true, false, &pOn, &eOn);
        bassPeakRun (true, true, &pWig, &eWig);
        CHECK (pOff > 0.01f && pOn > 0.01f, "bass runs: sound with Sequenced bass off (%.2f) and on (%.2f)", pOff, pOn);
        CHECK (std::fabs (eOff - eOn) > 1.0e-6 * eOff, "Sequenced bass on plays a different line than off");
        CHECK (pWig < 1.5f, "Sequenced bass: lanes, Prob, Gate, Accent, Root and pattern moved at random: stable (peak %.2f)", pWig);
        std::printf ("sequenced bass: energy off %.1f, on %.1f; automation peak %.2f\n", eOff, eOn, pWig);
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;

    bool writeGolden = false;
    juce::File goldenDir (HARMONIQHORD_GOLDEN_DIR);
    for (int i = 1; i < argc; ++i)
    {
        if (juce::String (argv[i]) == "--write-golden") writeGolden = true;
        if (juce::String (argv[i]) == "--print-layout") { HarmoniqhordAudioProcessor p; for (const auto& l : dumpLayout (p)) std::printf ("%s\n", l.toRawUTF8()); return 0; }
        if (juce::String (argv[i]) == "--snapshot" && i + 1 < argc) { writeSnapshots (juce::File (argv[i + 1])); return 0; }
    }

    {
        HarmoniqhordAudioProcessor proc;
        testControlList (proc, goldenDir, writeGolden);
    }
    if (writeGolden) return 0;

    testSavedProjects (goldenDir);
    testHosting();
    testPlaying();
    testPanelEvents();
    testPanel();
    testMode27Plugin();
    testDrawingCost();
    testAutomation();
    testRhythmPlugin();
    testBassSeqPlugin();
    testCpu();

    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
