// The panel's own controls: knobs, switches (pill rows, lamp lists, option lamps, round buttons, a grid of small buttons),
// action buttons, the chord button grid, the strum plate, and the look of menus and pop-ups.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include "PluginProcessor.h"
#include "Style.h"

class HqhLookAndFeel : public juce::LookAndFeel_V4
{
public:
    HqhLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return HqhStyle::font (11.0f, false, 1.0f); }
    juce::Font getPopupMenuFont() override { return HqhStyle::font (13.0f); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return HqhStyle::font (13.0f); }
    juce::Font getLabelFont (juce::Label&) override { return HqhStyle::font (11.0f, false, 1.0f); }
};

// A knob bound to one parameter: a black skirt with a cream cap and a dark pointer line. Its gold range arc is part of
// the panel's fixed artwork. The bounds are the arc's square (62 x 62 units), so the whole ring can be grabbed.
class HqhKnob : public juce::Slider
{
public:
    HqhKnob (juce::AudioProcessorValueTreeState&, const char* paramId);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A switch bound to one parameter, drawn in one of five ways:
//   Pill:   a row of choices in a gold pill; the chosen one is lit by a blue lamp.
//   List:   choices stacked with a lamp each.
//   Option: one on/off lamp with its label.
//   Round:  one on/off round button with its label.
//   Grid:   small pill buttons in rows and columns (the ten rhythms).
// firstValue: the parameter value of the first choice (a whole-number control from -1 to +1 has firstValue -1).
// A cell can be dimmed (it does not exist yet): drawn faint, with a milestone tag, and it ignores clicks.
class HqhSegments : public juce::Component
{
public:
    enum class Kind { Pill, List, Option, Round, Grid };
    HqhSegments (juce::RangedAudioParameter&, juce::StringArray labels, Kind kind, int firstValue = 0, int columns = 1);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int selectedIndex() const { return selected; }
    const juce::StringArray& getLabels() const { return labels; }
    bool isToggle() const { return kind == Kind::Option || kind == Kind::Round; }
    void setDimmedCell (int index, const juce::String& tag) { dimmedCells.set (juce::String (index), tag); }
    int cellAt (juce::Point<float>) const;
    void choose (int index);                          // what a click on a cell does

    // The width this switch needs for its labels (Option and Round), in panel units.
    static float naturalWidth (const juce::String& label, Kind kind);

private:
    juce::RangedAudioParameter& param;
    juce::StringArray labels;
    Kind kind;
    int firstValue, columns;
    int selected = 0;
    juce::StringPairArray dimmedCells;               // index -> tag ("M3")
    juce::ParameterAttachment attachment;
};

// A button that does something (Instant off: round).
class HqhButton : public juce::Component
{
public:
    HqhButton (juce::String label, juce::String shownText, bool round);
    std::function<void()> onPress, onRelease;
    void flash() { flashFrames = 6; repaint(); }
    void tick() { if (flashFrames > 0 && --flashFrames == 0) repaint(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    const juce::String& getLabel() const { return label; }
    void setSmall (bool b) { small = b; repaint(); }        // the smaller pill of the sequencer's edit buttons

private:
    juce::String label, shown;
    bool round;
    bool small = false;
    bool down = false;
    int flashFrames = 0;
};

// The header switch of the Bass sequencer section: a gold pill with a lamp and a label. It keeps its own on / off (a panel
// setting, not a control) and calls onChange when clicked.
class HqhToggle : public juce::Component
{
public:
    HqhToggle (juce::String label, bool initial) : label (std::move (label)), on (initial) {}
    std::function<void (bool)> onChange;
    bool isOn() const { return on; }
    void setOn (bool b) { if (on != b) { on = b; repaint(); } }
    void click() { if (isEnabled()) { on = ! on; repaint(); if (onChange) onChange (on); } }      // what a mouse click does (also used by the check)
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { click(); }
    const juce::String& getLabel() const { return label; }
private:
    juce::String label;
    bool on;
};

namespace HqhDraw
{
    // A round button (Instant off) with its label, inside the area r.
    void roundButton (juce::Graphics&, juce::Rectangle<float> r, const juce::String& text, bool lit);
    inline constexpr float roundR = 13.0f;      // the button's radius
    inline constexpr float roundTextGap = 9.0f; // from the button's edge to its label
    inline constexpr float labelSize = 11.0f, labelSpacing = 1.6f;

    // "C2", "F#4": Logic's naming, middle C = C3 = MIDI 60.
    juce::String noteName (int midi);
}

// The 27 mode's six rhythm buttons: any two can be on together [V-manual]. They show two controls: "Rhythm (27 chord)" (the
// first rhythm) and "Second rhythm (27 chord)" (None, or the second). A click on a lit button lifts it (the second one takes the
// first's place if the first is lifted; one always stays on); a click on an unlit button adds it as the second rhythm, or
// replaces the second when two are on.
class HqhRhythmPicker27 : public juce::Component
{
public:
    HqhRhythmPicker27 (juce::RangedAudioParameter& first, juce::RangedAudioParameter& second, juce::StringArray labels, int columns);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    int cellAt (juce::Point<float>) const;
    void choose (int cell);                           // what a click does (also used by the check)
    int firstIndex() const { return a; }              // 0 .. 5
    int secondIndex() const { return b; }             // -1 = none
    const juce::StringArray& getLabels() const { return labels; }
private:
    void setFirst (int i);
    void setSecond (int i);                           // -1 = None
    juce::StringArray labels;
    int columns, a = 0, b = -1;
    juce::ParameterAttachment attA, attB;
};

// The 36 chord buttons: 12 roots (circle of fifths, Db to F#) in three rows: Major, Minor, 7th.
// Mouse down plays the chord (the organ sounds while the button is down); Shift-click in the same column adds or
// removes a row (two or three fingers together). Mouse up ends it.
// In the 27 mode only the nine OM-27 roots (Eb Bb F C G D A E B) work, one type at a time; the other three columns are
// drawn faint and ignore clicks.
class HqhChordGrid : public juce::Component
{
public:
    explicit HqhChordGrid (HarmoniqhordAudioProcessor&);
    static constexpr float pitchX = 43.0f, pitchY = 40.0f, buttonW = 38.5f, buttonH = 34.0f;
    static constexpr int columns = 12, rows = 3;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    juce::Rectangle<float> buttonBounds (int col, int row) const;
    void press (int col, int row, bool shift);        // what a click does (also used by the check)
    void release();
private:
    HarmoniqhordAudioProcessor& proc;
    bool pressed = false;
};

// The strum plate: 13 bars (12 in the 27 mode: the top bar is drawn faint and does nothing), the lowest at the bottom. Press and drag across the bars: every bar entered sounds once, in
// either direction; a tap sounds one. The bars glow with their level and show the note they play.
class HqhPlate : public juce::Component
{
public:
    explicit HqhPlate (HarmoniqhordAudioProcessor&);
    static constexpr float barH = 11.0f, barGap = 1.5f;
    static constexpr int bars = hqh::kNumGates;
    static constexpr float totalH = bars * barH + (bars - 1) * barGap;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    juce::Rectangle<float> barBounds (int gate) const;
    int gateAt (float y) const;
    void strumDown (int gate);                        // what the mouse does (also used by the check)
    void strumMove (int gate);
    void strumUp();
    // A number that changes when what the plate shows changes (levels, chord), so the panel redraws it only then.
    int signature() const;
private:
    int signatureMode() const;
    HarmoniqhordAudioProcessor& proc;
    int current = -1;
};

// One step lane of the Bass sequencer (milestone 4, second slice): 16 cells in a row, each a little bar. Press on a cell and move
// up or down to set its height (0 to 100); drag sideways to paint across the cells; double-click a cell to put it back to its
// starting value. PITCH also shows the note each bar gives (the chord, the Notes menu, the scale and the Root decide it). A cell whose
// step cannot play (Prob 0) is drawn faint; steps beyond the rhythm's bar length are drawn fainter; the step the bass is on is outlined.
// The lane edits the pattern chosen by the Bass pattern control.
class HqhLane : public juce::Component
{
public:
    HqhLane (HarmoniqhordAudioProcessor&, int lane);
    static constexpr float stepPitch = 26.6f, cellW = 24.0f, cellH = 21.0f;
    static constexpr int bandW = 423;                        // 15 x 26.6 + 24 rounded up
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { lastCell = -1; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    juce::Rectangle<float> cellBounds (int step) const;
    int cellAt (float x) const;                              // the nearest cell (the gaps belong to a neighbour)
    int valueAt (float y) const;                             // 0 (bottom) to 100 (top)
    void setCell (int step, int value);                      // what the mouse does (also used by the check)
    void resetCell (int step);
    int laneIndex() const { return lane; }
    bool isTextLane() const { return lane == hqh::LaneRatch || lane == hqh::LaneOct || lane == hqh::LaneCond; }   // click-to-step lanes
    void stepCell (int step, int direction);                 // text lanes: the next (or previous) value of the cell, round the ends
    juce::String cellText (int value) const;                 // what a text lane writes in a cell
    // A number that changes when what the lane shows changes, so the panel redraws it only then.
    int signature() const;
private:
    HarmoniqhordAudioProcessor& proc;
    int lane;
    int lastCell = -1;
    int dragValue = 0;
};

// The Chain row: one cell per pattern (1 to 16) with how many bars that pattern plays when the chain is on ("-" = left out, 1 to 8).
// Click a cell to step it up (right-click or Shift: down); drag across cells to paint the value; double-click puts it back to "-".
class HqhChainRow : public juce::Component
{
public:
    explicit HqhChainRow (HarmoniqhordAudioProcessor&);
    static constexpr int maxPlays = 8;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { lastCell = -1; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    int cellAt (float x) const;
    void stepCell (int pattern, int direction);              // what a click does (also used by the check)
    void resetCell (int pattern);
    juce::String cellText (int plays) const;
    int signature() const;
private:
    HarmoniqhordAudioProcessor& proc;
    int lastCell = -1, dragValue = 0;
};

// The order the chain plays in, for example "1·3·3·6" (a pattern number once for each of its bars), in the pattern row.
class HqhChainReadout : public juce::Component
{
public:
    explicit HqhChainReadout (HarmoniqhordAudioProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    int signature() const;
private:
    HarmoniqhordAudioProcessor& proc;
};

