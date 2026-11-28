// The HarmoniQhord panel, laid out at 880 x 660 units in the Anamnesis "gold sections" look and scaled to the window by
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
    void refreshTexts() { updateTexts(); }
    const juce::String& getChordName() const { return chordName; }
    static juce::String chordNameFor (int root, int rows);
    // Areas redrawn 30 times a second (panel units)
    static juce::Array<juce::Rectangle<int>> liveAreas();
    // All controls' places, for the check program
    struct KnobSpec { const char* id; const char* name; float cx, cy; int dim; };   // dim: 0 live, 2 = later (1 was Rhythm, now live)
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
    void applyZoom (int zoomIndex);

private:
    HarmoniqhordAudioProcessor& proc;
    HarmoniqhordPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HarmoniqhordAudioProcessorEditor)
};
