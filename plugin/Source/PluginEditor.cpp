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
        // Rhythm
        { rhythmVolume, "RHYTHM",    380.0f, yD, 0 }, { tempo,       "TEMPO",    448.0f, yD, 0 },
        { bassVolume,   "BASS",      516.0f, yD, 0 },
        // Keyboard (later)
        { keyboardVolume, "KEY VOL.", 616.0f, yD, 2 }, { keyboardOctave, "OCTAVE", 716.0f, yD, 2 },
        { transpose,    "TRANSPOSE", 816.0f, yD, 2 },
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

    backdrop.setBounds (0, 0, panelW, panelH);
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
        segs (rhythm84, upperNames (HqhParams::rhythm84Names()), { 30, 514, 300, 48 }, Kind::Grid, 0, 5);
        segs (rhythmRun, { "START / STOP" }, { 30, 570, (int) std::ceil (HqhSegments::naturalWidth ("START / STOP", Kind::Round)), 34 }, Kind::Round);
        float x = 30.0f;
        const struct { const char* id; const char* label; } opts[3] = { { syncStart, "SYNC START" }, { autoBass, "AUTO BASS" }, { tempoSync, "HOST TEMPO" } };
        for (const auto& o : opts)
        {
            const int w = (int) std::ceil (HqhSegments::naturalWidth (o.label, Kind::Option));
            segs (o.id, { o.label }, { (int) x, 610, w, 26 }, Kind::Option);
            x += (float) w + 14.0f;
        }
    }

    updateTexts();
    applyMode();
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
    kn.setBounds (juce::roundToInt (k.cx - kRing), juce::roundToInt (k.cy - kRing), 62, 62);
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
    for (size_t i = 0; i < specs.size(); ++i)
        if (i >= before.size() || before[i] != valueTexts[i])
            repaint ((int) specs[i].cx - 50, (int) (specs[i].cy + kValueDy - 12), 100, 17);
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
    textAt (g, "PARTICLEDOTS", 858.0f, 653.0f, faint(), 10.0f, juce::Justification::centredRight, false, 2.0f);

    struct Frame { float x, y, w, h; const char* title; bool dim; };
    const Frame frames[] = {
        { kLeftX,  kRowA, kLeftW,  kRowAH,    "CHORDS", false },
        { kRightX, kRowA, kRightW, kRowAH,    "STRUM PLATE", false },
        { kLeftX,  kRowB, kLeftW,  kRowKnobH, "LEVELS", false },
        { kRightX, kRowB, kRightW, kRowKnobH, "PLAY OPTIONS", false },
        { kLeftX,  kRowC, 851.0f,  kRowKnobH, "TUNE THE VOICE", false },
        { kLeftX,  kRowD, kLeftW,  kRowDH,    "RHYTHM", false },
        { kRightX, kRowD, kRightW, kRowDH,    "KEYBOARD  \xc2\xb7  LATER", true },
    };
    for (const auto& f : frames)
    {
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
        const float a = knobDimmed (k) ? dimAlpha : 1.0f;
        juce::Path arc;
        arc.addCentredArc (k.cx, k.cy, kRing, kRing, 0.0f, juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
        g.setColour (gold().withAlpha (a));
        g.strokePath (arc, juce::PathStrokeType (0.9f));
        const float d = kRing * 0.70710678f;
        g.fillEllipse (k.cx - d - 1.8f, k.cy + d - 1.8f, 3.6f, 3.6f);
        g.fillEllipse (k.cx + d - 1.8f, k.cy + d - 1.8f, 3.6f, 3.6f);
        // in the 27 mode Voice 2 is the OM-27's one voice, the harp
        const juce::String name = (m27 && juce::String (k.id) == HqhParams::voice2Level) ? juce::String ("HARP") : juce::String (k.name);
        textIn (g, name, capsFont(), k.cx, k.cy + kNameDy, text().withAlpha (a), juce::Justification::centred);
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
    for (size_t i = 0; i < specs.size() && i < valueTexts.size(); ++i)
        if (clip.intersects (juce::Rectangle<int> ((int) specs[i].cx - 50, (int) (specs[i].cy + kValueDy - 12), 100, 17)))
            textAt (g, valueTexts[i], specs[i].cx, specs[i].cy + kValueDy, muted().withAlpha (knobDimmed (specs[i]) ? dimAlpha : 1.0f), 11.0f);

    if (clip.intersects (juce::Rectangle<int> (26, 198, 250, 30)))
        textIn (g, chordName, serifFont (20.0f, 1.0f), 30.0f, 220.0f, text(), juce::Justification::centredLeft);
}

// ================================================================================================ editor

HarmoniqhordAudioProcessorEditor::HarmoniqhordAudioProcessorEditor (HarmoniqhordAudioProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void HarmoniqhordAudioProcessorEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = HarmoniqhordAudioProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void HarmoniqhordAudioProcessorEditor::paint (juce::Graphics& g) { g.fillAll (window()); }

void HarmoniqhordAudioProcessorEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) panelW));
}
