// The HarmoniQhord panel, laid out at 880 x 660 units (931 with the Bass sequencer section shown) in the Anamnesis "gold sections" look and scaled to the window by
// the Zoom menu (75% to 200%).
//
// Drawing is split in two so the panel stays light:
//   - the fixed artwork (frames, titles, knob arcs and names, flow lines) is a child component drawn once into a stored
//     picture (redrawn only when the window opens or the zoom changes);
//   - 30 times a second only what changed is redrawn: the plate bars, the chord buttons, the chord name and the values.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"

class HarmoniqhordPanel : public juce::Component, private juce::Timer
{
public:
    explicit HarmoniqhordPanel (HarmoniqhordAudioProcessor&);
    ~HarmoniqhordPanel() override;

    void paintOverChildren (juce::Graphics&) override;

    std::function<void (int)> onZoomChosen;
    juce::ComboBox& getZoomMenu() { return zoomMenu; }
    juce::Component& getBackdrop() { return backdrop; }
    HqhChordGrid& getGrid() { return grid; }
    HqhPlate& getPlate() { return plate; }
    HqhRhythmPicker27& getRhythmPicker27() { return *picker27; }
    // What changes with the mode (milestone 3): which rhythm buttons show, and which controls do nothing in the 27 mode.
    static bool dimmedIn27 (const juce::String& id);
    void syncMode();                                  // notices a change of mode (the 30-a-second timer calls it; the check too)
    HqhButton* getInstantOff() { return instantOffButton; }
    // The Bass sequencer section (milestone 4): shown or hidden by the BASS SEQ switch in the header. Hidden, Rhythm
    // sit where they sat in 0.3.0; shown, they sit seqExtra units lower. A change of layout calls onLayoutChanged (the editor
    // then resizes the window).
    std::function<void()> onLayoutChanged;
    HqhToggle& getSeqToggle() { return seqToggle; }
    juce::ComboBox& getDirectionBox() { return directionBox; }
    juce::ComboBox& getScaleBox() { return scaleBox; }
    juce::ComboBox& getNotesBox() { return notesBox; }
    juce::ComboBox& getRootBox() { return rootBox; }
    HqhLane& getLane (int i) { return *lanes[i]; }
    HqhButton& getEditButton (int i) { return *editButtons[i]; }       // 0 Reverse, 1 Inverse, 2 Transpose, 3 Mutate
    HqhButton& getUndoButton() { return *undoButton; }
    HqhToggle& getChainToggle() { return chainToggle; }
    HqhChainRow& getChainRow() { return *chainRow; }
    HqhChainReadout& getChainReadout() { return *chainReadout; }      // by lane number: 0 Pitch, 1 Prob, 2 Gate, 3 Accent, 4 Ratch, 5 Oct, 6 Cond
    int panelHeight() const { return HqhStyle::panelHeightFor (proc.isSeqShown()); }
    void applyLayout();                               // places everything for the shown / hidden state
    void refreshTexts() { updateTexts(); }
    const juce::String& getChordName() const { return chordName; }
    static juce::String chordNameFor (int root, int rows);
    // Areas redrawn 30 times a second (panel units)
    static juce::Array<juce::Rectangle<int>> liveAreas();
    // All controls' places, for the check program
    // dim: 0 live, 2 = later (1 was Rhythm, now live). group: 0 always where it is, 1 = in the Bass sequencer section (only there
    // when it is shown), 2 = in the lower rows (Rhythm: moves down when the section is shown). cy is the place with the
    // section hidden. ring: the knob's gold ring (31 = the usual knob; the Bass sequencer's are smaller).
    struct KnobSpec { const char* id; const char* name; float cx, cy; int dim; int group = 0; float ring = 31.0f; };
    static float knobCy (const KnobSpec& k, bool seqShown) { return k.cy + ((k.group == 2 && seqShown) ? (float) HqhStyle::seqExtra : 0.0f); }
    static bool knobVisible (const KnobSpec& k, bool seqShown) { return k.group != 1 || seqShown; }
    static float nameDy (const KnobSpec& k) { return 50.0f * k.ring / 31.0f; }
    static float valueDy (const KnobSpec& k) { return 64.0f * k.ring / 31.0f; }
    static const std::vector<KnobSpec>& knobSpecs();
    static constexpr float kRing = 31.0f;

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (HarmoniqhordPanel& p) : owner (p) {}
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        HarmoniqhordPanel& owner;
    };

    void timerCallback() override;
    HqhKnob& knob (const KnobSpec&);
    HqhSegments& segs (const char* id, juce::StringArray labels, juce::Rectangle<int> r, HqhSegments::Kind kind, int first = 0, int cols = 1);
    void updateTexts();
    void applyMode();
    bool knobDimmed (const KnobSpec&) const;
    void paintBackdrop (juce::Graphics&);
    void resized() override;

    HarmoniqhordAudioProcessor& proc;
    HqhLookAndFeel lnf;
    Backdrop backdrop { *this };
    std::vector<std::unique_ptr<HqhKnob>> knobs;
    std::vector<std::unique_ptr<HqhSegments>> segments;
    HqhChordGrid grid;
    HqhPlate plate;
    std::unique_ptr<HqhRhythmPicker27> picker27;
    int lastMode27 = -1;
    HqhButton* instantOffButton = nullptr;
    std::unique_ptr<HqhButton> instantOffOwned;
    juce::ComboBox zoomMenu;
    HqhToggle seqToggle { "BASS SEQ", true };
    juce::ComboBox directionBox, scaleBox, notesBox, rootBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> directionAtt, scaleAtt, notesAtt, rootAtt;
    std::unique_ptr<HqhLane> lanes[7];                // by lane number: Pitch, Prob, Gate, Accent, Ratch, Oct, Cond
    int laneSig[7] = { 0, 0, 0, 0, 0, 0, 0 };
    std::unique_ptr<HqhButton> editButtons[4];        // Reverse, Inverse, Transpose, Mutate
    std::unique_ptr<HqhButton> undoButton;
    HqhToggle chainToggle { "CHAIN", false };         // Chain on / off (saved with the project, not a control)
    std::unique_ptr<HqhChainRow> chainRow;
    std::unique_ptr<HqhChainReadout> chainReadout;
    int chainSig = 0, chainReadSig = 0;
    std::vector<juce::Component*> seqParts;           // the second slice's controls: only there when the section is shown
    std::vector<std::pair<juce::Component*, juce::Rectangle<int>>> lowParts;     // Rhythm's controls and where they sit with the section hidden

    std::vector<juce::String> valueTexts;     // one per knob spec
    juce::String chordName;
    int lastPlateSig = 0, lastChordPacked = -1;
    bool lastHeld = false;
};

class HarmoniqhordAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit HarmoniqhordAudioProcessorEditor (HarmoniqhordAudioProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    HarmoniqhordPanel& getPanel() { return panel; }
    void applyZoom (int zoomIndex);                   // also the place that sizes the window to the panel

private:
    HarmoniqhordAudioProcessor& proc;
    HarmoniqhordPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmoniqhordAudioProcessorEditor)
};
