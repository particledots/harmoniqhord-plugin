#include "PluginEditor.h"

using namespace HqhStyle;
using Kind = HqhSegments::Kind;

namespace
{
    // Row tops (panel units). Each row's knobs sit 40 units under its top line.
    constexpr float kRowA = 56.5f, kRowAH = 176.0f;
    constexpr float kRowB = 244.5f, kRowC = 368.5f, kRowKnobH = 112.0f;
    constexpr float kRowD = 492.5f, kRowDH = 150.0f;
    constexpr float kLeftX = 14.5f, kLeftW = 540.0f, kRightX = 566.5f, kRightW = 299.0f;
    constexpr float kGapX = 560.5f;                       // the lane between the two columns
    constexpr float kFlowY = 130.0f;                      // chord -> plate line
    constexpr float kKnobDy = 40.0f, kNameDy = 50.0f, kValueDy = 64.0f;

    // The Bass sequencer section (milestone 4). Its frame sits where Rhythm sat; Rhythm and Keyboard move down by seqExtra.
    constexpr float kSeqY = kRowD, kSeqH = 258.0f;
    constexpr float kSeqDy = (float) HqhStyle::seqExtra;
    constexpr float kSeqRing = 25.0f;                     // the section's knobs are a little smaller than the others
    constexpr float kMenuY = kSeqY + 48.0f, kMenuH = 22.0f;       // the row of menus
    constexpr float kPatY = kSeqY + 21.0f, kPatH = 20.0f;         // the row of pattern buttons (later)
    constexpr float kLaneHeadY = kSeqY + 85.0f, kLaneY = kSeqY + 93.0f, kLanePitch = 19.5f, kLaneH = 16.0f;
    constexpr float kLaneX = 92.0f, kStepPitch = 26.6f, kStepW = 24.0f;
    constexpr float kKnobRow1 = kSeqY + 120.0f, kKnobRow2 = kKnobRow1 + 84.0f;

    juce::StringArray upperNames (juce::StringArray a) { for (auto& s : a) s = s.toUpperCase(); return a; }
    const juce::Font& capsFont() { static const juce::Font f = font (11.0f, false, 2.0f); return f; }
    const juce::Font& rowFont()  { static const juce::Font f = font (11.0f, false, 1.5f); return f; }

    juce::Path run (std::initializer_list<juce::Point<float>> pts)
    {
        juce::Path p;
        std::vector<juce::Point<float>> v (pts);
        p.startNewSubPath (v[0]);
        for (size_t i = 1; i < v.size(); ++i) p.lineTo (v[i]);
        return p.createPathWithRoundedCorners (4.0f);
    }
    void stroke (juce::Graphics& g, const juce::Path& p, float w = 0.9f)
    {
        g.setColour (gold());
        g.strokePath (p, juce::PathStrokeType (w));
    }
    void node (juce::Graphics& g, float x, float y)
    {
        g.setColour (panel());
        g.fillEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f);
        g.setColour (gold());
        g.drawEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f, 0.9f);
    }
}

namespace
{
    // ---- the Bass sequencer section: the parts that do not exist yet, drawn dimmed (milestone 4). Everything here is artwork only:
    // no control sits under it. The section's frame title says so ("DIMMED PARTS LATER").
    void dimPill (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& label, const juce::String& value)
    {
        const float a = dimAlpha;
        const auto b = r.reduced (0.5f);
        g.setColour (gold().withAlpha (a));
        g.drawRoundedRectangle (b, b.getHeight() * 0.5f, 0.7f);
        textIn (g, label, font (11.0f, false, 1.2f), b.getX() + 12.0f, b.getCentreY() + 4.0f, muted().withAlpha (a), juce::Justification::centredLeft);
        if (value.isNotEmpty())
        {
            textIn (g, value, font (11.0f, false, 1.0f), b.getRight() - 24.0f, b.getCentreY() + 4.0f, text().withAlpha (a), juce::Justification::centredRight);
            juce::Path chevron;
            const float cx = b.getRight() - 13.0f, cy = b.getCentreY();
            chevron.startNewSubPath (cx - 4.0f, cy - 2.5f);
            chevron.lineTo (cx, cy + 2.5f);
            chevron.lineTo (cx + 4.0f, cy - 2.5f);
            g.strokePath (chevron, juce::PathStrokeType (0.9f));
        }
    }

    // A knob that has no control yet: the same ring, skirt and cap as the real ones, dimmed, with its name.
    void dimKnob (juce::Graphics& g, float cx, float cy, float ring, float angleDeg, const char* name)
    {
        const float a = dimAlpha, u = ring * 2.0f / 62.0f;
        juce::Path arc;
        arc.addCentredArc (cx, cy, ring, ring, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
        g.setColour (gold().withAlpha (a));
        g.strokePath (arc, juce::PathStrokeType (0.9f));
        const float d = ring * 0.70710678f;
        g.fillEllipse (cx - d - 1.8f, cy + d - 1.8f, 3.6f, 3.6f);
        g.fillEllipse (cx + d - 1.8f, cy + d - 1.8f, 3.6f, 3.6f);
        g.setColour (skirt().withAlpha (a));
        g.fillEllipse (cx - 22.0f * u, cy - 22.0f * u, 44.0f * u, 44.0f * u);
        g.setColour (skirtLine().withAlpha (a));
        g.drawEllipse (cx - 22.0f * u, cy - 22.0f * u, 44.0f * u, 44.0f * u, 1.2f * u);
        g.setColour (cap().withAlpha (a));
        g.fillEllipse (cx - 16.0f * u, cy - 16.0f * u, 32.0f * u, 32.0f * u);
        const float r = juce::degreesToRadians (angleDeg), sx = std::sin (r), sy = -std::cos (r);
        juce::Path p;
        p.startNewSubPath (cx + 5.0f * u * sx, cy + 5.0f * u * sy);
        p.lineTo (cx + 15.0f * u * sx, cy + 15.0f * u * sy);
        g.setColour (pointer().withAlpha (a));
        g.strokePath (p, juce::PathStrokeType (2.0f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        textIn (g, name, capsFont(), cx, cy + 50.0f * ring / 31.0f, text().withAlpha (a), juce::Justification::centred);
    }

    void drawSeqLater (juce::Graphics& g)
    {
        const float a = dimAlpha;
        // Chain (later). The pattern buttons, Sequenced bass, Root and the Pitch / Prob / Gate / Accent lanes are live (second slice).
        dimPill (g, { 540.0f, kPatY - 1.0f, 124.0f, 22.0f }, "CHAIN", juce::String::fromUTF8 ("1\xc2\xb7" "3\xc2\xb7" "3\xc2\xb7" "2"));

        // the step lanes: Pitch, Prob, Gate and Accent are live (their own components); the three below are still artwork
        struct Lane { const char* name; int kind; const char* v[16]; float h[16]; };
        static const Lane lanes[7] = {
            { "PITCH",  0, {}, { .35f, .5f, .35f, .7f, .35f, .5f, .9f, .5f, .35f, .5f, .35f, .7f, .35f, .6f, .8f, .5f } },
            { "PROB",   0, {}, { 1, 1, .75f, 1, 1, .5f, 1, .75f, 1, 1, .75f, 1, 1, .5f, 1, .9f } },
            { "RATCH",  1, { "1", "1", "1", "2", "1", "1", "1", "3", "1", "1", "1", "2", "1", "1", "1", "4" }, {} },
            { "GATE",   0, {}, { .6f, .6f, .9f, .4f, .6f, .6f, 1, .4f, .6f, .6f, .9f, .4f, .6f, .6f, 1, .3f } },
            { "ACCENT", 0, {}, { 1, 0, 0, .6f, 1, 0, 0, .6f, 1, 0, 0, .6f, 1, 0, 0, .6f } },
            { "OCT",    1, { "0", "0", "0", "+1", "0", "0", "-1", "0", "0", "0", "0", "+1", "0", "0", "-1", "0" }, {} },
            { "COND",   1, { "-", "-", "1:2", "-", "-", "-", "3:4", "-", "-", "-", "1:2", "-", "-", "-", "!1", "-" }, {} },
        };
        for (int c = 0; c < 16; ++c)
            textIn (g, juce::String (c + 1), font (8.5f, false, 0.2f), kLaneX + (float) c * kStepPitch + kStepW * 0.5f, kLaneHeadY + 3.0f, faint().withAlpha (0.6f), juce::Justification::centred);
        for (int l = 0; l < 7; ++l)
        {
            const float y = kLaneY + (float) l * kLanePitch;
            const bool live = l == 0 || l == 1 || l == 3 || l == 4;
            textIn (g, lanes[l].name, font (9.5f, false, 1.2f), 34.0f, y + 11.5f, live ? muted() : muted().withAlpha (a), juce::Justification::centredLeft);
            if (live) continue;
            for (int c = 0; c < 16; ++c)
            {
                const auto r = juce::Rectangle<float> (kLaneX + (float) c * kStepPitch, y, kStepW, kLaneH).reduced (0.5f);
                g.setColour (skirt().withAlpha (a));
                g.fillRoundedRectangle (r, 3.0f);
                g.setColour (skirtLine().withAlpha (1.0f));
                g.drawRoundedRectangle (r, 3.0f, 0.8f);
                const juce::String t = lanes[l].v[c];
                const bool quiet = t == "1" || t == "0" || t == "-";
                textIn (g, t, font (9.0f, false, 0.2f), r.getCentreX(), r.getCentreY() + 3.2f, (quiet ? faint() : text()).withAlpha (quiet ? a + 0.3f : a), juce::Justification::centred);
            }
        }
        // branch buttons under the lanes
        const char* br[4] = { "REVERSE", "INVERSE", "TRANSPOSE", "MUTATE" };
        const float bx[4] = { 92.0f, 176.0f, 260.0f, 360.0f }, bw[4] = { 78.0f, 78.0f, 94.0f, 78.0f };
        for (int i = 0; i < 4; ++i)
        {
            const auto r = juce::Rectangle<float> (bx[i], kLaneY + 7.0f * kLanePitch + 4.0f, bw[i], 20.0f).reduced (0.5f);
            g.setColour (gold().withAlpha (a));
            g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.7f);
            textIn (g, br[i], font (9.5f, false, 1.1f), r.getCentreX(), r.getCentreY() + 3.5f, muted().withAlpha (a), juce::Justification::centred);
        }
        // the knobs that have no control yet
        dimKnob (g, 580.0f, kKnobRow2, kSeqRing, -70.0f, "SWING");
        dimKnob (g, 740.0f, kKnobRow2, kSeqRing, 0.0f, "LOOP");
        dimPill (g, { 790.0f, kKnobRow2 - 11.0f, 66.0f, 22.0f }, "ROLL", {});
    }
}

const std::vector<HarmoniqhordPanel::KnobSpec>& HarmoniqhordPanel::knobSpecs()
{
    using namespace HqhParams;
    const float yB = kRowB + kKnobDy, yC = kRowC + kKnobDy, yD = kRowD + 55.0f;
    static const std::vector<KnobSpec> specs = {
        // Levels
        { volume,       "VOLUME",    62.0f,  yB, 0 }, { voice1Level, "VOICE 1",  162.0f, yB, 0 },
        { voice2Level,  "VOICE 2",   262.0f, yB, 0 }, { sustain,     "SUSTAIN",  362.0f, yB, 0 },
        { chordVolume,  "CHORD",     462.0f, yB, 0 },
        // Tune the voice
        { tune,         "TUNING",    72.0f,  yC, 0 }, { brightness,  "BRIGHTNESS", 178.0f, yC, 0 },
        { vibratoRate,  "VIB. RATE", 284.0f, yC, 0 }, { vibratoDepth, "VIB. DEPTH", 390.0f, yC, 0 },
        { decayTilt,    "DECAY TILT", 496.0f, yC, 0 }, { plateSmear,   "SMEAR",   602.0f, yC, 0 },
        { velocity,     "VELOCITY",  708.0f, yC, 0 }, { plateOctave, "PLATE OCT.", 814.0f, yC, 0 },
        // Rhythm (cy is its place with the Bass sequencer hidden)
        { rhythmVolume, "RHYTHM",    380.0f, yD, 0, 2 }, { tempo,       "TEMPO",    448.0f, yD, 0, 2 },
        { bassVolume,   "BASS",      516.0f, yD, 0, 2 },
        // Keyboard (later)
        { keyboardVolume, "KEY VOL.", 616.0f, yD, 2, 2 }, { keyboardOctave, "OCTAVE", 716.0f, yD, 2, 2 },
        { transpose,    "TRANSPOSE", 816.0f, yD, 2, 2 },
        // Bass sequencer (milestone 4): Vary, Seed, Prob, Gate and Accent are live; Swing and Loop are drawn dimmed in the artwork (no control yet)
        { bassVary,     "VARY",      580.0f, kKnobRow1, 0, 1, kSeqRing }, { bassSeed,     "SEED",     660.0f, kKnobRow1, 0, 1, kSeqRing },
        { bassProb,     "PROB",     740.0f, kKnobRow1, 0, 1, kSeqRing }, { bassGate,     "GATE",     820.0f, kKnobRow1, 0, 1, kSeqRing },
        { bassAccent,   "ACCENT",   660.0f, kKnobRow2, 0, 1, kSeqRing },
    };
    return specs;
}

juce::String HarmoniqhordPanel::chordNameFor (int root, int rows)
{
    const auto& s = hqh::chordShape (rows);
    return juce::String (hqh::kRootNames[((root % 12) + 12) % 12]) + " " + s.word;
}

// ================================================================================================ panel

HarmoniqhordPanel::HarmoniqhordPanel (HarmoniqhordAudioProcessor& p) : proc (p), grid (p), plate (p)
{
    setLookAndFeel (&lnf);
    using namespace HqhParams;

    backdrop.setBounds (0, 0, panelW, HqhStyle::panelHeightFor (proc.isSeqShown()));
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // Header: mode and Zoom
    segs (mode, { "84 CHORD", "27 CHORD" }, { 22, 14, 190, 22 }, Kind::Pill);
    for (int i = 0; i < HarmoniqhordAudioProcessor::kNumZooms; ++i)
        zoomMenu.addItem ("ZOOM " + juce::String (juce::roundToInt (HarmoniqhordAudioProcessor::kZooms[i] * 100.0f)) + "%", i + 1);
    zoomMenu.setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
    zoomMenu.setBounds (758, 14, 100, 22);
    zoomMenu.setName ("Zoom");
    zoomMenu.onChange = [this]
    {
        const int z = zoomMenu.getSelectedId() - 1;
        if (z >= 0 && onZoomChosen) onZoomChosen (z);
    };
    addAndMakeVisible (zoomMenu);
    seqToggle.setBounds (642, 14, 104, 22);
    seqToggle.setComponentID ("Bass sequencer shown");
    seqToggle.setOn (proc.isSeqShown());
    seqToggle.onChange = [this] (bool on)
    {
        proc.setSeqShown (on);
        applyLayout();
        if (onLayoutChanged) onLayoutChanged();
    };
    addAndMakeVisible (seqToggle);

    // Chords: the 36 buttons, the chord name, Chord hold, Instant off
    grid.setTopLeftPosition (30, 76);
    addAndMakeVisible (grid);
    segs (chordHold, { "CHORD HOLD" }, { 290, 200, (int) std::ceil (HqhSegments::naturalWidth ("CHORD HOLD", Kind::Option)), 26 }, Kind::Option);
    instantOffOwned = std::make_unique<HqhButton> ("Instant off", "INSTANT OFF", true);
    instantOffButton = instantOffOwned.get();
    instantOffButton->setBounds (410, 196, (int) std::ceil (HqhSegments::naturalWidth ("INSTANT OFF", Kind::Round)), 34);
    instantOffButton->setComponentID ("Instant off");
    instantOffButton->onPress = [this] { proc.guiInstantOff(); instantOffButton->flash(); };
    addAndMakeVisible (*instantOffButton);

    // Strum plate
    plate.setBounds (596, 66, 240, plate.getHeight());
    addAndMakeVisible (plate);

    // Knobs
    for (const auto& k : knobSpecs()) knob (k);

    // Play options (three small lists)
    segs (heldNote,   { "Rings its own length", "Holds while touched" }, { 690, 260, 170, 30 }, Kind::List);
    segs (chordNotes, { "3 notes", "All chord notes" },                   { 690, 292, 170, 30 }, Kind::List);
    segs (quality,    { "Normal 2x", "High 4x" },                        { 690, 324, 170, 30 }, Kind::List);

    // Rhythm (live since milestone 2; the 27 mode's six buttons since milestone 3 take the place of the ten)
    {
        picker27 = std::make_unique<HqhRhythmPicker27> (
            *dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (rhythm27)),
            *dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (rhythm27b)),
            upperNames (HqhParams::rhythm27Names()), 3);
        picker27->setBounds (30, 514, 300, 48);
        picker27->setComponentID (rhythm27);
        addChildComponent (*picker27);
        lowParts.push_back ({ picker27.get(), picker27->getBounds() });
        lowParts.push_back ({ &segs (rhythm84, upperNames (HqhParams::rhythm84Names()), { 30, 514, 300, 48 }, Kind::Grid, 0, 5), { 30, 514, 300, 48 } });
        {
            const juce::Rectangle<int> r (30, 570, (int) std::ceil (HqhSegments::naturalWidth ("START / STOP", Kind::Round)), 34);
            lowParts.push_back ({ &segs (rhythmRun, { "START / STOP" }, r, Kind::Round), r });
        }
        float x = 30.0f;
        const struct { const char* id; const char* label; } opts[3] = { { syncStart, "SYNC START" }, { autoBass, "AUTO BASS" }, { tempoSync, "HOST TEMPO" } };
        for (const auto& o : opts)
        {
            const int w = (int) std::ceil (HqhSegments::naturalWidth (o.label, Kind::Option));
            const juce::Rectangle<int> r ((int) x, 610, w, 26);
            lowParts.push_back ({ &segs (o.id, { o.label }, r, Kind::Option), r });
            x += (float) w + 14.0f;
        }
    }

    // Bass sequencer (milestone 4): three menus (Direction, Scale, Notes); Vary and Seed are knobs (in the knob list)
    {
        auto setup = [this] (juce::ComboBox& box, const char* id, const juce::StringArray& names, juce::Rectangle<int> r,
                             std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& att)
        {
            box.addItemList (names, 1);
            box.setBounds (r);
            box.setComponentID (id);
            box.setScrollWheelEnabled (false);
            att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.getValueTreeState(), id, box);
            addAndMakeVisible (box);
        };
        setup (directionBox, bassDirection, HqhParams::directionNames(), { 116, (int) kMenuY, 140, (int) kMenuH }, directionAtt);
        setup (scaleBox,     bassScale,     HqhParams::scaleNames(),     { 320, (int) kMenuY, 200, (int) kMenuH }, scaleAtt);
        setup (notesBox,     bassNotes,     HqhParams::bassNotesNames(), { 584, (int) kMenuY, 110, (int) kMenuH }, notesAtt);
        setup (rootBox,      bassRoot,      HqhParams::bassRootNames(),  { 744, (int) kMenuY, 116, (int) kMenuH }, rootAtt);
        // second slice: the 16 pattern buttons, Sequenced bass, and the four live step lanes (Pitch, Prob, Gate, Accent)
        {
            auto& pat = segs (bassPattern, HqhParams::bassPatternNames(), { 150, (int) kPatY, 380, (int) kPatH }, Kind::Grid, 0, 16);
            seqParts.push_back (&pat);
            const int w = (int) std::ceil (HqhSegments::naturalWidth ("SEQUENCED BASS", Kind::Option));
            auto& on = segs (bassSeqOn, { "SEQUENCED BASS" }, { 690, (int) kPatY - 1, w, 26 }, Kind::Option);
            seqParts.push_back (&on);
            const int laneOf[4] = { hqh::LanePitch, hqh::LaneProb, hqh::LaneGate, hqh::LaneAccent };
            const int rowOf[4] = { 0, 1, 3, 4 };
            for (int i = 0; i < 4; ++i)
            {
                lanes[i] = std::make_unique<HqhLane> (proc, laneOf[i]);
                lanes[i]->setTopLeftPosition ((int) kLaneX, (int) std::round (kLaneY + (float) rowOf[i] * kLanePitch));
                lanes[i]->setComponentID (juce::String ("Lane ") + hqh::kSeqLaneNames[laneOf[i]]);
                addAndMakeVisible (*lanes[i]);
                seqParts.push_back (lanes[i].get());
            }
        }
    }

    updateTexts();
    applyMode();
    applyLayout();
    startTimerHz (30);
}

HarmoniqhordPanel::~HarmoniqhordPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

// What does nothing in the 27 mode: the OM-27 has one voice (the harp), so Voice 1 and its vibrato are not there, and it plays
// three-note chords only (no "Chord notes" choice).
bool HarmoniqhordPanel::dimmedIn27 (const juce::String& id)
{
    return id == HqhParams::voice1Level || id == HqhParams::vibratoRate || id == HqhParams::vibratoDepth || id == HqhParams::chordNotes;
}

bool HarmoniqhordPanel::knobDimmed (const KnobSpec& k) const
{
    return k.dim != 0 || (proc.isMode27() && dimmedIn27 (k.id));
}

void HarmoniqhordPanel::resized()
{
    backdrop.setBounds (getLocalBounds());
}

// Places everything for the shown / hidden state of the Bass sequencer section. Hidden, every control sits exactly where it sat
// in 0.3.0; shown, Rhythm and Keyboard sit seqExtra units lower and the section's own controls appear.
void HarmoniqhordPanel::applyLayout()
{
    const bool shown = proc.isSeqShown();
    const int dy = shown ? HqhStyle::seqExtra : 0;
    for (auto& part : lowParts)
        part.first->setBounds (part.second.translated (0, dy));
    const auto& specs = knobSpecs();
    for (size_t i = 0; i < specs.size() && i < knobs.size(); ++i)
    {
        const auto& k = specs[i];
        knobs[i]->setBounds (juce::roundToInt (k.cx - k.ring), juce::roundToInt (knobCy (k, shown) - k.ring),
                             juce::roundToInt (k.ring * 2.0f), juce::roundToInt (k.ring * 2.0f));
        knobs[i]->setVisible (knobVisible (k, shown));
    }
    for (auto* box : { &directionBox, &scaleBox, &notesBox, &rootBox }) box->setVisible (shown);
    for (auto* c : seqParts) c->setVisible (shown);
    seqToggle.setOn (shown);
    setSize (panelW, HqhStyle::panelHeightFor (shown));
    backdrop.setBounds (getLocalBounds());
    backdrop.repaint();
    repaint();
}

void HarmoniqhordPanel::applyMode()
{
    const bool m27 = proc.isMode27();
    lastMode27 = m27 ? 1 : 0;
    const auto& specs = knobSpecs();
    for (size_t i = 0; i < specs.size() && i < knobs.size(); ++i)
    {
        const bool d = knobDimmed (specs[i]);
        knobs[i]->setEnabled (! d);
        knobs[i]->setAlpha (d ? dimAlpha : 1.0f);
    }
    for (auto& s : segments)
    {
        const auto id = s->getComponentID();
        if (id == HqhParams::rhythm84) s->setVisible (! m27);
        if (dimmedIn27 (id)) { s->setEnabled (! m27); s->setAlpha (m27 ? dimAlpha : 1.0f); }
    }
    if (picker27 != nullptr) picker27->setVisible (m27);
    backdrop.repaint();
    repaint();
}

HqhKnob& HarmoniqhordPanel::knob (const KnobSpec& k)
{
    knobs.push_back (std::make_unique<HqhKnob> (proc.getValueTreeState(), k.id));
    auto& kn = *knobs.back();
    kn.setBounds (juce::roundToInt (k.cx - k.ring), juce::roundToInt (k.cy - k.ring), juce::roundToInt (k.ring * 2.0f), juce::roundToInt (k.ring * 2.0f));
    kn.setComponentID (k.id);
    if (k.dim != 0) { kn.setEnabled (false); kn.setAlpha (dimAlpha); }
    addAndMakeVisible (kn);
    return kn;
}

HqhSegments& HarmoniqhordPanel::segs (const char* id, juce::StringArray labels, juce::Rectangle<int> r, Kind kind, int first, int cols)
{
    auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.getValueTreeState().getParameter (id));
    jassert (prm != nullptr);
    segments.push_back (std::make_unique<HqhSegments> (*prm, std::move (labels), kind, first, cols));
    auto& s = *segments.back();
    s.setBounds (r);
    s.setComponentID (id);
    addAndMakeVisible (s);
    return s;
}

void HarmoniqhordPanel::updateTexts()
{
    const auto& specs = knobSpecs();
    valueTexts.resize (specs.size());
    for (size_t i = 0; i < specs.size(); ++i)
        if (auto* prm = proc.getValueTreeState().getParameter (specs[i].id))
            valueTexts[i] = prm->getCurrentValueAsText();
    // Tempo: while "Follow host tempo" is on and the host gives its tempo, the knob has no say: show the host's
    if (proc.getHostBpm() > 0.0f && proc.getValueTreeState().getRawParameterValue (HqhParams::tempoSync)->load() > 0.5f)
        for (size_t i = 0; i < specs.size(); ++i)
            if (juce::String (specs[i].id) == HqhParams::tempo)
                valueTexts[i] = "HOST " + juce::String (juce::roundToInt (proc.getHostBpm()));
    const auto c = proc.getChord();
    chordName = chordNameFor (c.root, c.rows);
}

juce::Array<juce::Rectangle<int>> HarmoniqhordPanel::liveAreas()
{
    juce::Array<juce::Rectangle<int>> a;
    a.add ({ 596, 66, 240, 163 });                                   // the plate bars
    a.add ({ 28, 74, 515, 118 });                                    // the 36 chord buttons
    a.add ({ 26, 198, 250, 30 });                                    // the chord name
    a.add ({ 14, (int) (kRowB + kKnobDy + kValueDy - 12), 540, 17 }); // Levels values
    a.add ({ 14, (int) (kRowC + kKnobDy + kValueDy - 12), 851, 17 }); // Tune values
    a.add ({ 530, (int) (kKnobRow1 + 64.0f * kSeqRing / 31.0f - 12.0f), 340, 17 });     // Bass sequencer: Vary, Seed, Prob and Gate values (when shown)
    a.add ({ 610, (int) (kKnobRow2 + 64.0f * kSeqRing / 31.0f - 12.0f), 100, 17 });     // Accent value
    return a;
}

void HarmoniqhordPanel::syncMode()
{
    if ((proc.isMode27() ? 1 : 0) != lastMode27)
    {
        applyMode();
        grid.repaint();
        plate.repaint();
        lastPlateSig = plate.signature();
    }
}

void HarmoniqhordPanel::timerCallback()
{
    syncMode();
    const auto c = proc.getChord();
    const int packed = c.root | (c.rows << 4);
    const bool held = proc.isChordHeld();
    const bool chordChanged = packed != lastChordPacked || held != lastHeld;
    lastChordPacked = packed;
    lastHeld = held;

    const auto before = valueTexts;
    updateTexts();
    instantOffButton->tick();

    if (chordChanged)
    {
        grid.repaint();
        repaint (26, 198, 250, 30);
    }
    const int sig = plate.signature();
    if (sig != lastPlateSig) { lastPlateSig = sig; plate.repaint(); }

    const auto& specs = knobSpecs();
    const bool shown = proc.isSeqShown();
    if (shown)
        for (int i = 0; i < 4; ++i)
        {
            const int ls = lanes[i]->signature();
            if (ls != laneSig[i]) { laneSig[i] = ls; lanes[i]->repaint(); }
        }
    for (size_t i = 0; i < specs.size(); ++i)
        if ((i >= before.size() || before[i] != valueTexts[i]) && knobVisible (specs[i], shown))
            repaint ((int) specs[i].cx - 50, (int) (knobCy (specs[i], shown) + valueDy (specs[i]) - 12), 100, 17);
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void HarmoniqhordPanel::paintBackdrop (juce::Graphics& g)
{
    g.setColour (panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);

    // Header
    textIn (g, "HARMONIQHORD", titleFont(), titleCentre, titleBaseline, goldText(), juce::Justification::centred);
    g.setColour (gold());
    g.fillRect (ornamentLeftStart, 24.6f, ornamentLeftEnd - ornamentLeftStart, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, ornamentRightEnd - ornamentRightStart, 0.8f);
    g.fillEllipse (ornamentLeftStart - 1.8f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (ornamentRightEnd - 1.8f, 23.2f, 3.6f, 3.6f);
    const bool shown = proc.isSeqShown();
    const float dy = shown ? kSeqDy : 0.0f;                      // how far Rhythm and Keyboard sit below their 0.3.0 place
    textAt (g, "PARTICLEDOTS", 858.0f, 653.0f + dy, faint(), 10.0f, juce::Justification::centredRight, false, 2.0f);

    struct Frame { float x, y, w, h; const char* title; bool dim; bool show; };
    const Frame frames[] = {
        { kLeftX,  kRowA, kLeftW,  kRowAH,    "CHORDS", false, true },
        { kRightX, kRowA, kRightW, kRowAH,    "STRUM PLATE", false, true },
        { kLeftX,  kRowB, kLeftW,  kRowKnobH, "LEVELS", false, true },
        { kRightX, kRowB, kRightW, kRowKnobH, "PLAY OPTIONS", false, true },
        { kLeftX,  kRowC, 851.0f,  kRowKnobH, "TUNE THE VOICE", false, true },
        { kLeftX,  kSeqY, 851.0f,  kSeqH,     "BASS SEQUENCER  \xc2\xb7  DIMMED PARTS LATER", false, shown },
        { kLeftX,  kRowD + dy, kLeftW,  kRowDH,    "RHYTHM", false, true },
        { kRightX, kRowD + dy, kRightW, kRowDH,    "KEYBOARD  \xc2\xb7  LATER", true, true },
    };
    for (const auto& f : frames)
    {
        if (! f.show) continue;
        const float a = f.dim ? dimAlpha + 0.1f : 1.0f;
        g.setColour (gold().withAlpha (a));
        g.drawRoundedRectangle (f.x, f.y, f.w, f.h, 10.0f, 0.9f);
        const juce::String t = juce::String::fromUTF8 (f.title);
        const float tw = widthOf (t, capsFont());
        const float tx = f.x + 18.0f;
        g.setColour (panel());
        g.fillRect (tx - 6.0f, f.y - 5.0f, tw + 12.0f, 10.0f);
        textIn (g, t, capsFont(), tx, f.y + 4.0f, goldText().withAlpha (a), juce::Justification::centredLeft);
    }

    // Flow lines: chord -> plate, and plate -> voices (the lane between the columns)
    stroke (g, run ({ { kLeftX + kLeftW, kFlowY }, { kRightX, kFlowY } }));
    node (g, kLeftX + kLeftW, kFlowY);
    node (g, kRightX, kFlowY);
    stroke (g, run ({ { kGapX, kFlowY }, { kGapX, kRowB + kKnobDy }, { kLeftX + kLeftW, kRowB + kKnobDy } }));
    node (g, kLeftX + kLeftW, kRowB + kKnobDy);

    // Knob arcs and names
    const bool m27 = proc.isMode27();
    for (const auto& k : knobSpecs())
    {
        if (! knobVisible (k, shown)) continue;
        const float cy = knobCy (k, shown);
        const float a = knobDimmed (k) ? dimAlpha : 1.0f;
        juce::Path arc;
        arc.addCentredArc (k.cx, cy, k.ring, k.ring, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
        g.setColour (gold().withAlpha (a));
        g.strokePath (arc, juce::PathStrokeType (0.9f));
        const float d = k.ring * 0.70710678f;
        g.fillEllipse (k.cx - d - 1.8f, cy + d - 1.8f, 3.6f, 3.6f);
        g.fillEllipse (k.cx + d - 1.8f, cy + d - 1.8f, 3.6f, 3.6f);
        // in the 27 mode Voice 2 is the OM-27's one voice, the harp
        const juce::String name = (m27 && juce::String (k.id) == HqhParams::voice2Level) ? juce::String ("HARP") : juce::String (k.name);
        textIn (g, name, capsFont(), k.cx, cy + nameDy (k), text().withAlpha (a), juce::Justification::centred);
    }

    // The Bass sequencer section: its menus' titles, then the parts that come later
    if (shown)
    {
        textIn (g, "DIRECTION", rowFont(), 34.0f, kMenuY + 15.0f, goldText(), juce::Justification::centredLeft);
        textIn (g, "SCALE", rowFont(), 272.0f, kMenuY + 15.0f, goldText(), juce::Justification::centredLeft);
        textIn (g, "NOTES", rowFont(), 536.0f, kMenuY + 15.0f, goldText(), juce::Justification::centredLeft);
        textIn (g, "ROOT", rowFont(), 706.0f, kMenuY + 15.0f, goldText(), juce::Justification::centredLeft);
        textIn (g, "PATTERN", rowFont(), 34.0f, kPatY + 14.0f, goldText(), juce::Justification::centredLeft);
        drawSeqLater (g);
    }

    // Row titles of the play options
    const float lists[3] = { 260.0f, 292.0f, 324.0f };
    const char* names[3] = { "HELD NOTE", "CHORD NOTES", "QUALITY" };
    for (int i = 0; i < 3; ++i)
        textIn (g, names[i], rowFont(), 582.0f, lists[i] + 19.0f, (m27 && i == 1) ? goldText().withAlpha (dimAlpha) : goldText(), juce::Justification::centredLeft);
}

// ------------------------------------------------------------------------------------------------ live drawing

void HarmoniqhordPanel::paintOverChildren (juce::Graphics& g)
{
    const auto& specs = knobSpecs();
    const auto clip = g.getClipBounds();
    const bool shown = proc.isSeqShown();
    for (size_t i = 0; i < specs.size() && i < valueTexts.size(); ++i)
    {
        if (! knobVisible (specs[i], shown)) continue;
        const float cy = knobCy (specs[i], shown);
        if (clip.intersects (juce::Rectangle<int> ((int) specs[i].cx - 50, (int) (cy + valueDy (specs[i]) - 12), 100, 17)))
            textAt (g, valueTexts[i], specs[i].cx, cy + valueDy (specs[i]), muted().withAlpha (knobDimmed (specs[i]) ? dimAlpha : 1.0f), 11.0f);
    }

    if (clip.intersects (juce::Rectangle<int> (26, 198, 250, 30)))
        textIn (g, chordName, serifFont (20.0f, 1.0f), 30.0f, 220.0f, text(), juce::Justification::centredLeft);
}

// ================================================================================================ editor

HarmoniqhordAudioProcessorEditor::HarmoniqhordAudioProcessorEditor (HarmoniqhordAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    panel.onLayoutChanged = [this] { applyZoom (proc.getZoom()); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void HarmoniqhordAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = HarmoniqhordAudioProcessor::kZooms[proc.getZoom()];
    const int h = panel.panelHeight();
    panel.setBounds (0, 0, panelW, h);
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) h * s));
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) panelW));
}

void HarmoniqhordAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (window()); }

void HarmoniqhordAudioProcessorEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) panelW));
}
