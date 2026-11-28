// Colours, fonts and text helpers of the HarmoniQhord panel: the Anamnesis 0.3.1 "gold sections" look (approved 2026-11-27):
// black panel, gold hairline frames and flow lines, cream knob caps on black skirts, blue lamps as the only colour.

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace HqhStyle
{
    inline juce::Colour panel()       { return juce::Colour (0xFF0B0B0C); }
    inline juce::Colour window()      { return juce::Colour (0xFF0B0B0C); }   // behind the rounded panel corners
    inline juce::Colour gold()        { return juce::Colour (0xFFB08D57); }   // frames, lines, outlines
    inline juce::Colour goldText()    { return juce::Colour (0xFFD4B27A); }   // the title, section and row titles
    inline juce::Colour text()        { return juce::Colour (0xFFE8E1D0); }   // labels, chosen settings
    inline juce::Colour soft()        { return juce::Colour (0xFFB5AC98); }   // labels of switches that are off
    inline juce::Colour muted()       { return juce::Colour (0xFFA39886); }   // values, choices not chosen
    inline juce::Colour faint()       { return juce::Colour (0xFF5E574B); }
    inline juce::Colour lamp()        { return juce::Colour (0xFF4C9BFF); }   // lit lamps, the strum glow
    inline juce::Colour lampText()    { return juce::Colour (0xFF7DB6FF); }
    inline juce::Colour lampFill()    { return juce::Colour (0xFF1B3A66); }   // a lit button
    inline juce::Colour skirt()       { return juce::Colour (0xFF121212); }   // knob skirts, buttons, plate bars
    inline juce::Colour skirtLine()   { return juce::Colour (0xFF2E2A22); }
    inline juce::Colour cap()         { return juce::Colour (0xFFE9E2D2); }   // knob caps
    inline juce::Colour capLine()     { return juce::Colour (0xFFBFB6A2); }
    inline juce::Colour pointer()     { return juce::Colour (0xFF161514); }
    inline juce::Colour menu()        { return juce::Colour (0xFF16161A); }   // pop-up menus

    inline constexpr float dimAlpha = 0.38f;        // a control that does not exist yet (Rhythm, Keyboard, 27 chord)

    // The panel is designed at 880 x 660 units and scaled to the window (the Zoom menu). With the Bass sequencer section shown
    // (milestone 4) it is seqExtra units taller: the section sits above Rhythm and Keyboard and pushes them down. Hidden, the
    // panel is exactly the 0.3.0 panel.
    inline constexpr int panelW = 880;
    inline constexpr int panelH = 660;
    inline constexpr int seqExtra = 271;
    inline constexpr int panelHeightFor (bool seqShown) { return seqShown ? panelH + seqExtra : panelH; }

    // The title "HARMONIQHORD" is centred at x = titleCentre and must stay between titleLeft and titleRight at every zoom
    // (inside the two gold ornament lines; checked by HarmoniqhordCheck, also in the drawn pixels).
    inline constexpr float titleCentre = 420.0f;
    inline constexpr float titleLeft = 262.0f, titleRight = 578.0f, titleSize = 24.0f, titleBaseline = 33.0f;
    inline constexpr float ornamentLeftStart = 226.0f, ornamentLeftEnd = 252.0f, ornamentRightStart = 588.0f, ornamentRightEnd = 632.0f;

    // Space Grotesk (built in, so every Mac and the check measure the same). size = the draft's font size.
    // spacing = extra letter spacing in units (the draft's letter-spacing).
    juce::Font font (float size, bool medium = false, float spacing = 0.0f);
    // Marcellus (built in): the title and the chord name.
    juce::Font titleFont();
    juce::Font serifFont (float size, float spacing = 0.0f);

    inline float widthOf (const juce::String& s, const juce::Font& f)
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText (f, s, 0.0f, 0.0f);
        return ga.getBoundingBox (0, -1, true).getWidth();
    }
    inline float textWidth (const juce::String& s, float size, bool medium = false, float spacing = 0.0f)
    {
        return widthOf (s, font (size, medium, spacing));
    }
    inline float titleWidth() { return widthOf ("HARMONIQHORD", titleFont()); }

    // For the check program: while a sink is set, every text drawn through textIn() is recorded (panel units) so the check
    // can test that each text fits its place and that no two texts touch.
    struct TextRecord { juce::String text; float x0, x1, top, bottom; };
    struct TextSink { std::vector<TextRecord> records; juce::Component* root = nullptr; juce::Point<float> offset; };
    inline TextSink*& textSink() { static TextSink* s = nullptr; return s; }

    // Put at the top of a control's paint(): while the check records texts, the control's place in the panel is added.
    struct ScopedOrigin
    {
        explicit ScopedOrigin (juce::Component* c)
        {
            if (auto* sink = textSink())
            {
                saved = sink->offset;
                if (sink->root != nullptr && c != nullptr)
                    sink->offset = sink->root->getLocalPoint (c, juce::Point<int>()).toFloat();
                active = true;
            }
        }
        ~ScopedOrigin() { if (active) if (auto* sink = textSink()) sink->offset = saved; }
        juce::Point<float> saved; bool active = false;
    };

    inline void textIn (juce::Graphics& g, const juce::String& s, const juce::Font& f, float x, float y, juce::Colour c,
                        juce::Justification just)
    {
        const float asc = f.getAscent(), h = f.getHeight();
        const float w = 600.0f;
        juce::Rectangle<float> r;
        if (just == juce::Justification::centredLeft)       r = { x, y - asc, w, h };
        else if (just == juce::Justification::centredRight) r = { x - w, y - asc, w, h };
        else                                                 r = { x - w * 0.5f, y - asc, w, h };
        if (auto* sink = textSink())
        {
            const float tw = widthOf (s, f);
            float x0 = x;
            if (just == juce::Justification::centredRight) x0 = x - tw;
            else if (just != juce::Justification::centredLeft) x0 = x - tw * 0.5f;
            sink->records.push_back ({ s, x0 + sink->offset.x, x0 + tw + sink->offset.x, y - asc * 0.85f + sink->offset.y,
                                       y + f.getDescent() * 0.55f + sink->offset.y });
        }
        g.setColour (c);
        g.setFont (f);
        g.drawText (s, r, just, false);
    }

    // Text centred on x (or starting / ending at x), with y as its baseline, like the draft's SVG text.
    inline void textAt (juce::Graphics& g, const juce::String& s, float x, float y, juce::Colour c, float size = 11.0f,
                        juce::Justification just = juce::Justification::centred, bool medium = false, float spacing = 0.0f)
    {
        textIn (g, s, font (size, medium, spacing), x, y, c, just);
    }

    // A lamp: lit = blue with a soft halo; off = a thin ring.
    inline void drawLamp (juce::Graphics& g, float cx, float cy, bool lit, float r = 3.2f)
    {
        if (lit)
        {
            g.setColour (lamp().withAlpha (0.22f));
            g.fillEllipse (cx - r * 2.2f, cy - r * 2.2f, r * 4.4f, r * 4.4f);
            g.setColour (lamp());
            g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
        }
        else
        {
            g.setColour (muted());
            g.drawEllipse (cx - r + 0.3f, cy - r + 0.3f, r * 2.0f - 0.6f, r * 2.0f - 0.6f, 0.9f);
        }
    }
}
