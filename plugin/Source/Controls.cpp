#include "Controls.h"
#include <HqhFontData.h>

using namespace HqhStyle;

// ------------------------------------------------------------------------------------------------ fonts

namespace
{
    juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }
    struct Faces
    {
        juce::Typeface::Ptr regular = load (HqhFontData::SpaceGroteskRegular_ttf, HqhFontData::SpaceGroteskRegular_ttfSize);
        juce::Typeface::Ptr medium  = load (HqhFontData::SpaceGroteskMedium_ttf, HqhFontData::SpaceGroteskMedium_ttfSize);
        juce::Typeface::Ptr title   = load (HqhFontData::MarcellusRegular_ttf, HqhFontData::MarcellusRegular_ttfSize);
    };
    Faces& faces() { static Faces f; return f; }

    juce::Font make (juce::Typeface::Ptr face, float size, float spacing)
    {
        // If a font could not be read for any reason, fall back to the system font rather than draw nothing.
        juce::FontOptions o = face != nullptr ? juce::FontOptions (face) : juce::FontOptions();
        juce::Font f (o.withPointHeight (size));
        if (spacing > 0.0f)
            f = f.withExtraKerningFactor (spacing / f.getHeight());
        return f;
    }
}

juce::Font HqhStyle::font (float size, bool medium, float spacing)
{
    return make (medium ? faces().medium : faces().regular, size, spacing);
}

juce::Font HqhStyle::titleFont()
{
    return make (faces().title, titleSize, 8.0f);
}

juce::Font HqhStyle::serifFont (float size, float spacing)
{
    return make (faces().title, size, spacing);
}

juce::String HqhDraw::noteName (int midi)
{
    return juce::String (hqh::kRootNames[((midi % 12) + 12) % 12]) + juce::String (midi / 12 - 2);
}

// ------------------------------------------------------------------------------------------------ look

HqhLookAndFeel::HqhLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, menu());
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, lampFill());
    setColour (juce::PopupMenu::highlightedTextColourId, text());
    setColour (juce::ComboBox::textColourId, text());
    setColour (juce::ComboBox::backgroundColourId, panel());
    setColour (juce::ComboBox::outlineColourId, gold());
    setColour (juce::ComboBox::arrowColourId, gold());
    setColour (juce::BubbleComponent::backgroundColourId, menu());
    setColour (juce::BubbleComponent::outlineColourId, gold());
    setColour (juce::TooltipWindow::textColourId, text());
    setColour (juce::Label::textColourId, text());
}

void HqhLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                       juce::Slider&)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float u = juce::jmin (r.getWidth(), r.getHeight()) / 62.0f;     // one panel unit
    const auto c = r.getCentre();
    auto disc = [&] (float radius, juce::Colour fill, juce::Colour line, float lw)
    {
        g.setColour (fill);
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour (line);
        g.drawEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f, lw);
    };
    disc (22.0f * u, skirt(), skirtLine(), 1.2f * u);
    disc (16.0f * u, cap(), capLine(), 0.8f * u);

    const float a = start + pos * (end - start);
    const float sx = std::sin (a), sy = -std::cos (a);
    juce::Path p;
    p.startNewSubPath (c.x + 5.0f * u * sx, c.y + 5.0f * u * sy);
    p.lineTo (c.x + 15.0f * u * sx, c.y + 15.0f * u * sy);
    g.setColour (pointer());
    g.strokePath (p, juce::PathStrokeType (2.0f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void HqhLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (gold());
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.8f);
    juce::Path chevron;
    const float cx = (float) w - 13.0f, cy = (float) h * 0.5f;
    chevron.startNewSubPath (cx - 4.0f, cy - 2.5f);
    chevron.lineTo (cx, cy + 2.5f);
    chevron.lineTo (cx + 4.0f, cy - 2.5f);
    g.strokePath (chevron, juce::PathStrokeType (0.9f));
}

void HqhLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBorderSize (juce::BorderSize<int> (0));
    label.setBounds (0, 0, box.getWidth() - 14, box.getHeight());
    label.setJustificationType (juce::Justification::centred);
    label.setFont (font (11.0f, false, 1.0f));
}

// ------------------------------------------------------------------------------------------------ knob

HqhKnob::HqhKnob (juce::AudioProcessorValueTreeState& state, const char* paramId)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    setPopupDisplayEnabled (true, true, nullptr);
    setVelocityModeParameters (0.6, 1, 0.0, true, juce::ModifierKeys::shiftModifier);   // hold Shift for fine moves
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *this);
    if (auto* p = state.getParameter (paramId))
        setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));   // double-click: back to default
}

// ------------------------------------------------------------------------------------------------ round button

void HqhDraw::roundButton (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& label, bool lit)
{
    const float cx = r.getX() + 20.0f, cy = r.getCentreY();
    if (lit)
    {
        g.setColour (lamp().withAlpha (0.18f));
        g.fillEllipse (cx - 19.0f, cy - 19.0f, 38.0f, 38.0f);
        g.setColour (lampFill());
        g.fillEllipse (cx - roundR, cy - roundR, roundR * 2.0f, roundR * 2.0f);
        g.setColour (lamp());
        g.drawEllipse (cx - roundR, cy - roundR, roundR * 2.0f, roundR * 2.0f, 1.4f);
    }
    else
    {
        g.setColour (skirt());
        g.fillEllipse (cx - roundR, cy - roundR, roundR * 2.0f, roundR * 2.0f);
        g.setColour (gold());
        g.drawEllipse (cx - roundR, cy - roundR, roundR * 2.0f, roundR * 2.0f, 1.1f);
    }
    const auto f = font (labelSize, false, labelSpacing);
    textIn (g, label, f, cx + roundR + roundTextGap, cy + 4.0f, text(), juce::Justification::centredLeft);
}

// ------------------------------------------------------------------------------------------------ switches

HqhSegments::HqhSegments (juce::RangedAudioParameter& p, juce::StringArray l, Kind k, int first, int cols)
    : param (p), labels (std::move (l)), kind (k), firstValue (first), columns (juce::jmax (1, cols)),
      attachment (p, [this] (float v) { selected = juce::roundToInt (v) - firstValue; repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
}

float HqhSegments::naturalWidth (const juce::String& label, Kind k)
{
    const float t = textWidth (label, HqhDraw::labelSize, false, HqhDraw::labelSpacing);
    if (k == Kind::Round) return 20.0f + HqhDraw::roundR + HqhDraw::roundTextGap + t + 4.0f;
    return 17.0f + t + 4.0f;                                           // Option: lamp, gap, label
}

int HqhSegments::cellAt (juce::Point<float> p) const
{
    const int n = labels.size();
    if (kind == Kind::List)
        return juce::jlimit (0, n - 1, (int) (p.y / (float) getHeight() * (float) n));
    if (kind == Kind::Grid)
    {
        const int rowsN = (n + columns - 1) / columns;
        const int c = juce::jlimit (0, columns - 1, (int) (p.x / (float) getWidth() * (float) columns));
        const int r = juce::jlimit (0, rowsN - 1, (int) (p.y / (float) getHeight() * (float) rowsN));
        return juce::jmin (n - 1, r * columns + c);
    }
    return juce::jlimit (0, n - 1, (int) (p.x / (float) getWidth() * (float) n));
}

void HqhSegments::choose (int i)
{
    if (! isEnabled()) return;
    if (isToggle())
    {
        attachment.setValueAsCompleteGesture (selected == 1 ? 0.0f : 1.0f);
        return;
    }
    if (i < 0 || i >= labels.size() || dimmedCells.containsKey (juce::String (i))) return;     // a cell that does not exist yet
    attachment.setValueAsCompleteGesture ((float) (i + firstValue));
}

void HqhSegments::mouseDown (const juce::MouseEvent& e)
{
    choose (isToggle() ? 0 : cellAt (e.position));
}

void HqhSegments::paint (juce::Graphics& g)
{
    const ScopedOrigin origin (this);
    const auto b = getLocalBounds().toFloat();
    const int n = labels.size();
    const auto f = font (11.0f, false, 1.2f);
    auto cellDim = [&] (int i) { return dimmedCells.containsKey (juce::String (i)); };
    auto tagOf = [&] (int i) { return dimmedCells[juce::String (i)]; };

    switch (kind)
    {
        case Kind::Round:
            HqhDraw::roundButton (g, b, labels[0], selected == 1);
            return;

        case Kind::Option:
        {
            const bool on = selected == 1;
            drawLamp (g, b.getX() + 8.0f, b.getCentreY(), on, on ? 3.2f : 3.0f);
            textIn (g, labels[0], font (HqhDraw::labelSize, false, 1.3f), b.getX() + 17.0f, b.getCentreY() + 4.0f,
                    on ? text() : soft(), juce::Justification::centredLeft);
            return;
        }

        case Kind::List:
        {
            const float rowH = b.getHeight() / (float) n;
            for (int i = 0; i < n; ++i)
            {
                const float cy = b.getY() + rowH * ((float) i + 0.5f);
                const bool on = selected == i;
                drawLamp (g, b.getX() + 9.0f, cy, on, on ? 3.2f : 3.0f);
                textIn (g, labels[i], f, b.getX() + 18.0f, cy + 4.0f, on ? text() : muted(), juce::Justification::centredLeft);
            }
            return;
        }

        case Kind::Grid:
        {
            const int rowsN = (n + columns - 1) / columns;
            const float gap = 4.0f;
            const float cw = (b.getWidth() - gap * (float) (columns - 1)) / (float) columns;
            const float ch = (b.getHeight() - gap * (float) (rowsN - 1)) / (float) rowsN;
            for (int i = 0; i < n; ++i)
            {
                const int c = i % columns, r = i / columns;
                const auto cell = juce::Rectangle<float> (b.getX() + (float) c * (cw + gap), b.getY() + (float) r * (ch + gap), cw, ch).reduced (0.5f);
                const bool on = selected == i;
                if (on)
                {
                    g.setColour (lampFill());
                    g.fillRoundedRectangle (cell, cell.getHeight() * 0.5f);
                }
                g.setColour (on ? lamp() : gold());
                g.drawRoundedRectangle (cell, cell.getHeight() * 0.5f, on ? 1.1f : 0.7f);
                textIn (g, labels[i], font (11.0f, false, 1.0f), cell.getCentreX(), cell.getCentreY() + 4.0f,
                        on ? text() : muted(), juce::Justification::centred);
            }
            return;
        }

        case Kind::Pill:
        {
            const auto r = b.reduced (0.5f);
            g.setColour (gold());
            g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.7f);
            const float cw = r.getWidth() / (float) n;
            for (int i = 1; i < n; ++i)
                g.fillRect (r.getX() + cw * (float) i - 0.35f, r.getY() + 0.5f, 0.7f, r.getHeight() - 1.0f);
            for (int i = 0; i < n; ++i)
            {
                const bool on = selected == i;
                const float cx = r.getX() + cw * ((float) i + 0.5f), cy = r.getCentreY();
                const float tw = widthOf (labels[i], f);
                if (cellDim (i))
                {
                    // does not exist yet: faint label and its milestone tag
                    const auto tag = tagOf (i);
                    const auto tf = font (10.0f, false, 1.0f);
                    const float tagW = tag.isEmpty() ? 0.0f : widthOf (tag, tf) + 6.0f;
                    const float left = cx - (tw + tagW) * 0.5f;
                    textIn (g, labels[i], f, left, cy + 4.0f, muted().withMultipliedAlpha (dimAlpha + 0.1f), juce::Justification::centredLeft);
                    if (tag.isNotEmpty())
                        textIn (g, tag, tf, left + tw + 6.0f, cy + 4.0f, goldText(), juce::Justification::centredLeft);
                    continue;
                }
                textIn (g, labels[i], f, cx, cy + 4.0f, on ? text() : muted(), juce::Justification::centred);
                if (on)
                    drawLamp (g, cx - tw * 0.5f - 7.0f, cy, true, 2.2f);
            }
            return;
        }
    }
}

// ------------------------------------------------------------------------------------------------ action button

HqhButton::HqhButton (juce::String l, juce::String s, bool r) : label (std::move (l)), shown (std::move (s)), round (r) {}

void HqhButton::paint (juce::Graphics& g)
{
    const ScopedOrigin origin (this);
    const bool on = down || flashFrames > 0;
    const auto b = getLocalBounds().toFloat();
    if (! isEnabled()) g.beginTransparencyLayer (dimAlpha);
    struct EndLayer { juce::Graphics& g; bool on; ~EndLayer() { if (on) g.endTransparencyLayer(); } } endLayer { g, ! isEnabled() };
    if (round)
    {
        HqhDraw::roundButton (g, b, shown, on);
        return;
    }
    const auto r = b.reduced (0.5f);
    if (on)
    {
        g.setColour (lampFill());
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    }
    g.setColour (on ? lamp() : gold());
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, on ? 1.1f : 0.7f);
    textIn (g, shown, font (small ? 9.5f : 11.0f, false, small ? 1.1f : 1.2f), r.getCentreX(), r.getCentreY() + (small ? 3.5f : 4.0f), text(), juce::Justification::centred);
}

void HqhButton::mouseDown (const juce::MouseEvent&)
{
    if (! isEnabled()) return;
    down = true;
    repaint();
    if (onPress) onPress();
}

void HqhButton::mouseUp (const juce::MouseEvent&)
{
    if (! down) return;
    down = false;
    repaint();
    if (onRelease) onRelease();
}

// ------------------------------------------------------------------------------------------------ header switch

void HqhToggle::paint (juce::Graphics& g)
{
    const ScopedOrigin origin (this);
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (gold());
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.7f);
    drawLamp (g, r.getX() + 15.0f, r.getCentreY(), on, on ? 3.2f : 3.0f);
    textIn (g, label, font (11.0f, false, 1.2f), r.getX() + 27.0f, r.getCentreY() + 4.0f, on ? text() : soft(), juce::Justification::centredLeft);
}

// ------------------------------------------------------------------------------------------------ the chain row

HqhChainRow::HqhChainRow (HarmoniqhordAudioProcessor& p) : proc (p)
{
    setSize (HqhLane::bandW, juce::roundToInt (HqhLane::cellH));
}

int HqhChainRow::cellAt (float x) const
{
    return juce::jlimit (0, hqh::kSeqPatterns - 1, (int) std::floor ((x + (HqhLane::stepPitch - HqhLane::cellW) * 0.5f) / HqhLane::stepPitch));
}

juce::String HqhChainRow::cellText (int plays) const { return plays <= 0 ? juce::String ("-") : juce::String (plays) + "x"; }

void HqhChainRow::stepCell (int pattern, int direction)
{
    int v = proc.getChainPlays (pattern) + (direction < 0 ? -1 : 1);
    if (v > maxPlays) v = 0;
    if (v < 0) v = maxPlays;
    proc.setChainPlays (pattern, v);
    repaint();
}

void HqhChainRow::resetCell (int pattern) { proc.setChainPlays (pattern, 0); repaint(); }

void HqhChainRow::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    lastCell = cellAt (e.position.x);
    stepCell (lastCell, (e.mods.isRightButtonDown() || e.mods.isShiftDown()) ? -1 : 1);
    dragValue = proc.getChainPlays (lastCell);
}

void HqhChainRow::mouseDrag (const juce::MouseEvent& e)
{
    if (! isEnabled() || lastCell < 0) return;
    const int cell = cellAt (e.position.x);
    const int dir = cell >= lastCell ? 1 : -1;
    for (int c = lastCell; c != cell + dir; c += dir) proc.setChainPlays (c, dragValue);
    lastCell = cell;
    repaint();
}

void HqhChainRow::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (isEnabled()) resetCell (cellAt (e.position.x));
}

int HqhChainRow::signature() const
{
    int h = 29;
    for (int i = 0; i < hqh::kSeqPatterns; ++i) h = h * 31 + proc.getChainPlays (i);
    return h * 31 + (proc.isChainOn() ? 1 : 0) + 2 * proc.getSeqPattern() + 64 * (proc.getChainNow() + 2);
}

void HqhChainRow::paint (juce::Graphics& g)
{
    const ScopedOrigin origin (this);
    const float a = proc.isChainOn() ? 1.0f : 0.6f;
    const int chosen = proc.getSeqPattern(), now = proc.getChainNow();
    for (int c = 0; c < hqh::kSeqPatterns; ++c)
    {
        const auto r = juce::Rectangle<float> ((float) c * HqhLane::stepPitch, 0.0f, HqhLane::cellW, HqhLane::cellH).reduced (0.5f);
        const int v = proc.getChainPlays (c);
        g.setColour (skirt().withAlpha (a));
        g.fillRoundedRectangle (r, 3.0f);
        if (v > 0)
        {
            g.setColour (gold().withAlpha (0.12f + 0.07f * (float) v));
            g.fillRoundedRectangle (r.reduced (1.0f), 2.5f);
        }
        const bool hot = proc.isChainOn() && c == now;
        g.setColour (hot ? lamp() : (c == chosen ? gold().withAlpha (0.8f) : skirtLine().withAlpha (a)));
        g.drawRoundedRectangle (r, 3.0f, (hot || c == chosen) ? 1.2f : 0.8f);
        textIn (g, cellText (v), font (10.5f, false, 0.2f), r.getCentreX(), r.getCentreY() + 3.8f, (v > 0 ? text() : faint()).withAlpha (a), juce::Justification::centred);
    }
}

int HqhChainReadout::signature() const
{
    int h = 7;
    for (int i = 0; i < hqh::kSeqPatterns; ++i) h = h * 31 + proc.getChainPlays (i);
    return h * 31 + (proc.isChainOn() ? 1 : 0);
}

void HqhChainReadout::paint (juce::Graphics& g)
{
    const ScopedOrigin origin (this);
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float a = proc.isChainOn() ? 1.0f : 0.5f;
    g.setColour (gold().withAlpha (a));
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.7f);
    g.setColour (text().withAlpha (a));
    g.setFont (font (10.5f, false, 0.8f));
    g.drawText (proc.chainOrderText(), r.reduced (10.0f, 0.0f).translated (0.0f, 1.0f), juce::Justification::centred, true);
}

// ------------------------------------------------------------------------------------------------ 27 mode rhythm buttons

HqhRhythmPicker27::HqhRhythmPicker27 (juce::RangedAudioParameter& first, juce::RangedAudioParameter& second, juce::StringArray l, int cols)
    : labels (std::move (l)), columns (juce::jmax (1, cols)),
      attA (first, [this] (float v) { a = juce::jlimit (0, labels.size() - 1, juce::roundToInt (v)); repaint(); }, nullptr),
      attB (second, [this] (float v) { b = juce::roundToInt (v) - 1; if (b >= labels.size()) b = -1; repaint(); }, nullptr)
{
    attA.sendInitialUpdate();
    attB.sendInitialUpdate();
}

int HqhRhythmPicker27::cellAt (juce::Point<float> p) const
{
    const int n = labels.size();
    const int rowsN = (n + columns - 1) / columns;
    const int c = juce::jlimit (0, columns - 1, (int) (p.x / (float) getWidth() * (float) columns));
    const int r = juce::jlimit (0, rowsN - 1, (int) (p.y / (float) getHeight() * (float) rowsN));
    return juce::jmin (n - 1, r * columns + c);
}

void HqhRhythmPicker27::setFirst (int i)  { attA.setValueAsCompleteGesture ((float) i); }
void HqhRhythmPicker27::setSecond (int i) { attB.setValueAsCompleteGesture ((float) (i + 1)); }

void HqhRhythmPicker27::choose (int i)
{
    if (! isEnabled() || i < 0 || i >= labels.size()) return;
    if (i == a)
    {
        if (b >= 0) { const int keep = b; setFirst (keep); setSecond (-1); a = keep; b = -1; }      // the second takes the first's place
        return;                                                                                       // (one always stays on)
    }
    if (i == b) { setSecond (-1); b = -1; return; }
    setSecond (i);                                                                                    // adds, or replaces the second
    b = i;
}

void HqhRhythmPicker27::mouseDown (const juce::MouseEvent& e) { choose (cellAt (e.position)); }

void HqhRhythmPicker27::paint (juce::Graphics& g)
{
    const ScopedOrigin origin (this);
    const auto bnds = getLocalBounds().toFloat();
    const int n = labels.size();
    const int rowsN = (n + columns - 1) / columns;
    const float gap = 4.0f;
    const float cw = (bnds.getWidth() - gap * (float) (columns - 1)) / (float) columns;
    const float ch = (bnds.getHeight() - gap * (float) (rowsN - 1)) / (float) rowsN;
    for (int i = 0; i < n; ++i)
    {
        const int c = i % columns, r = i / columns;
        const auto cell = juce::Rectangle<float> (bnds.getX() + (float) c * (cw + gap), bnds.getY() + (float) r * (ch + gap), cw, ch).reduced (0.5f);
        const bool on = i == a || i == b;
        if (on)
        {
            g.setColour (lampFill());
            g.fillRoundedRectangle (cell, cell.getHeight() * 0.5f);
        }
        g.setColour (on ? lamp() : gold());
        g.drawRoundedRectangle (cell, cell.getHeight() * 0.5f, on ? 1.1f : 0.7f);
        textIn (g, labels[i], font (11.0f, false, 1.0f), cell.getCentreX(), cell.getCentreY() + 4.0f,
                on ? text() : muted(), juce::Justification::centred);
    }
}

// ------------------------------------------------------------------------------------------------ chord grid

HqhChordGrid::HqhChordGrid (HarmoniqhordAudioProcessor& p) : proc (p)
{
    setSize (juce::roundToInt ((columns - 1) * pitchX + buttonW) + 1, juce::roundToInt ((rows - 1) * pitchY + buttonH) + 1);
}

juce::Rectangle<float> HqhChordGrid::buttonBounds (int col, int row) const
{
    return { (float) col * pitchX + 0.5f, (float) row * pitchY + 0.5f, buttonW, buttonH };
}

void HqhChordGrid::paint (juce::Graphics& g)
{
    const ScopedOrigin origin (this);
    const auto chord = proc.getChord();
    const bool held = proc.isChordHeld();
    const auto clip = g.getClipBounds();
    const bool m27 = proc.isMode27();
    for (int row = 0; row < rows; ++row)
        for (int col = 0; col < columns; ++col)
        {
            const int pc = hqh::kButtonRoots[col];
            const auto r = buttonBounds (col, row);
            if (! clip.intersects (r.expanded (3.0f).getSmallestIntegerContainer())) continue;       // (only what is being redrawn)
            if (m27 && ! hqh::root27Available (pc))
            {
                // the OM-27 has no such button: faint, like the controls that do not exist yet
                g.setColour (skirt().withAlpha (dimAlpha + 0.1f));
                g.fillRoundedRectangle (r, 6.0f);
                g.setColour (gold().withAlpha (dimAlpha));
                g.drawRoundedRectangle (r, 6.0f, 0.8f);
                textIn (g, hqh::kRootNames[pc], font (11.0f, false, 1.0f), r.getCentreX(), r.getCentreY() + 4.0f,
                        muted().withAlpha (dimAlpha), juce::Justification::centred);
                continue;
            }
            const bool sameRoot = pc == chord.root;
            const bool lit = sameRoot && (chord.rows & (1 << row)) != 0;
            if (lit && held)
            {
                g.setColour (lamp().withAlpha (0.18f));
                g.fillRoundedRectangle (r.expanded (2.5f), 8.0f);
            }
            g.setColour (lit ? lampFill() : skirt());
            g.fillRoundedRectangle (r, 6.0f);
            if (sameRoot && ! lit)
            {
                g.setColour (gold().withAlpha (0.13f));
                g.fillRoundedRectangle (r, 6.0f);
            }
            g.setColour (lit ? lamp() : gold());
            g.drawRoundedRectangle (r, 6.0f, lit ? 1.4f : 0.8f);
            textIn (g, hqh::kRootNames[pc], font (11.0f, false, 1.0f), r.getCentreX(), r.getCentreY() + 4.0f,
                    lit ? text() : (sameRoot ? soft() : muted()), juce::Justification::centred);
        }
}

void HqhChordGrid::press (int col, int row, bool shift)
{
    if (col < 0 || col >= columns || row < 0 || row >= rows) return;
    const int pc = hqh::kButtonRoots[col];
    const bool m27 = proc.isMode27();
    if (m27 && ! hqh::root27Available (pc)) return;       // no such button on the OM-27
    const int bit = 1 << row;
    const auto now = proc.getChord();
    int newRows = bit;
    if (shift && now.root == pc && ! m27)                 // (the 27 mode takes one type at a time)
    {
        newRows = now.rows ^ bit;                         // one more finger, or one finger lifted
        if (newRows == 0) newRows = bit;
    }
    pressed = true;
    proc.guiChordDown (pc, newRows);
    repaint();
}

void HqhChordGrid::release()
{
    if (! pressed) return;
    pressed = false;
    proc.guiChordUp();
    repaint();
}

void HqhChordGrid::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    const int col = (int) (e.position.x / pitchX), row = (int) (e.position.y / pitchY);
    if (col < 0 || row < 0) return;
    if (! buttonBounds (col, row).expanded (2.0f).contains (e.position)) return;     // the gaps between buttons do nothing
    press (col, row, e.mods.isShiftDown());
}

void HqhChordGrid::mouseUp (const juce::MouseEvent&) { release(); }

// ------------------------------------------------------------------------------------------------ strum plate

HqhPlate::HqhPlate (HarmoniqhordAudioProcessor& p) : proc (p)
{
    setSize (217, juce::roundToInt (totalH) + 1);
}

juce::Rectangle<float> HqhPlate::barBounds (int gate) const
{
    return { 0.5f, (float) (bars - 1 - gate) * (barH + barGap) + 0.5f, (float) getWidth() - 1.0f, barH };
}

int HqhPlate::signatureMode() const { return proc.isMode27() ? 1 : 0; }

int HqhPlate::gateAt (float y) const
{
    const int row = juce::jlimit (0, bars - 1, (int) std::floor (y / (barH + barGap)));
    return bars - 1 - row;
}

int HqhPlate::signature() const
{
    int h = 17;
    const auto& d = proc.getEngine().display();
    for (int k = 0; k < bars; ++k)
        h = h * 31 + (int) (d.level[(size_t) k].load (std::memory_order_relaxed) * 24.0f);
    const auto c = proc.getChord();
    const auto p = proc.readParams();
    return h * 31 + c.root + 16 * c.rows + 256 * p.chordNotes + 1024 * (p.plateOctave + 2) + 8192 * signatureMode();
}

void HqhPlate::paint (juce::Graphics& g)
{
    const ScopedOrigin origin (this);
    const auto chord = proc.getChord();
    const auto P = proc.readParams();
    const auto& d = proc.getEngine().display();
    const bool m27 = proc.isMode27();
    for (int k = 0; k < bars; ++k)
    {
        const auto r = barBounds (k);
        if (! g.getClipBounds().intersects (r.getSmallestIntegerContainer())) continue;
        if (m27 && k >= hqh::kNumGates27)
        {
            // the OM-27 plate has 12 bars: the top one is not there
            g.setColour (skirt().withAlpha (dimAlpha + 0.1f));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (gold().withAlpha (dimAlpha));
            g.drawRoundedRectangle (r, 3.0f, 0.7f);
            continue;
        }
        const float level = juce::jlimit (0.0f, 1.0f, d.level[(size_t) k].load (std::memory_order_relaxed) * 1.15f);
        g.setColour (skirt());
        g.fillRoundedRectangle (r, 3.0f);
        if (level > 0.01f)
        {
            g.setColour (lamp().withAlpha (0.85f * level));
            g.fillRoundedRectangle (r, 3.0f);
        }
        const int midi = hqh::gateMidi (chord.root, chord.rows, P.chordNotes == hqh::ChordNotesAll && ! m27, P.plateOctave, k);
        const bool isRoot = ((midi - chord.root) % 12 + 12) % 12 == 0;
        g.setColour (isRoot ? goldText() : gold());
        g.drawRoundedRectangle (r, 3.0f, isRoot ? 1.0f : 0.7f);
        const auto ink = level > 0.55f ? panel() : (isRoot ? goldText() : text());
        textIn (g, HqhDraw::noteName (midi), font (10.0f, false, 0.8f), r.getX() + 9.0f, r.getCentreY() + 3.5f, ink, juce::Justification::centredLeft);
        textIn (g, juce::String (k + 1), font (10.0f, false, 0.5f), r.getRight() - 9.0f, r.getCentreY() + 3.5f,
                level > 0.55f ? panel() : muted(), juce::Justification::centredRight);
    }
}

void HqhPlate::strumDown (int gate)
{
    if (gate < 0 || gate >= (proc.isMode27() ? hqh::kNumGates27 : bars)) return;
    current = gate;
    proc.guiPlateOn (gate);
}

void HqhPlate::strumMove (int gate)
{
    const int top = proc.isMode27() ? hqh::kNumGates27 : bars;
    if (gate >= top) gate = top - 1;                              // (a bar that is not there: stay on the last one)
    if (current < 0 || gate < 0 || gate >= bars || gate == current) return;
    const int step = gate > current ? 1 : -1;
    for (int k = current + step; k != gate + step; k += step)      // every bar entered fires once
    {
        proc.guiPlateOff (current);
        proc.guiPlateOn (k);
        current = k;
    }
}

void HqhPlate::strumUp()
{
    if (current < 0) return;
    proc.guiPlateOff (current);
    current = -1;
}

void HqhPlate::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled() || e.mods.isRightButtonDown()) return;
    strumDown (gateAt (e.position.y));
}
void HqhPlate::mouseDrag (const juce::MouseEvent& e) { strumMove (gateAt (e.position.y)); }
void HqhPlate::mouseUp (const juce::MouseEvent&) { strumUp(); }

// ------------------------------------------------------------------------------------------------ step lanes

HqhLane::HqhLane (HarmoniqhordAudioProcessor& p, int l) : proc (p), lane (juce::jlimit (0, hqh::kSeqLanes - 1, l))
{
    setSize (bandW, juce::roundToInt (cellH));
}

juce::Rectangle<float> HqhLane::cellBounds (int step) const
{
    return { (float) step * stepPitch, 0.0f, cellW, cellH };
}

int HqhLane::cellAt (float x) const
{
    return juce::jlimit (0, hqh::kSeqSteps - 1, (int) std::floor ((x + (stepPitch - cellW) * 0.5f) / stepPitch));
}

juce::String HqhLane::cellText (int value) const
{
    if (lane == hqh::LaneRatch) return juce::String (value);
    if (lane == hqh::LaneOct)   return value == 2 ? juce::String ("0") : (value > 2 ? "+" : "") + juce::String (value - 2);
    if (lane == hqh::LaneCond)  return hqh::kSeqConds[juce::jlimit (0, hqh::kSeqNumConds - 1, value)].name;
    return juce::String (value);
}

void HqhLane::stepCell (int step, int direction)
{
    const int lo = hqh::seqLaneMin (lane), hi = hqh::seqLaneMax (lane);
    int v = proc.getSeqValue (proc.getSeqPattern(), lane, step) + (direction < 0 ? -1 : 1);
    if (v > hi) v = lo;
    if (v < lo) v = hi;
    setCell (step, v);
}

int HqhLane::valueAt (float y) const
{
    return juce::jlimit (0, 100, juce::roundToInt (100.0f * (1.0f - (y - 1.0f) / (cellH - 2.0f))));
}

void HqhLane::setCell (int step, int value)
{
    proc.setSeqValue (proc.getSeqPattern(), lane, step, value);
    repaint();
}

void HqhLane::resetCell (int step)
{
    proc.resetSeqStep (proc.getSeqPattern(), lane, step);
    repaint();
}

void HqhLane::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    if (isTextLane())
    {
        // a click steps the cell to its next value (right-click or Shift: the one before); dragging then paints that value along
        lastCell = cellAt (e.position.x);
        stepCell (lastCell, (e.mods.isRightButtonDown() || e.mods.isShiftDown()) ? -1 : 1);
        dragValue = proc.getSeqValue (proc.getSeqPattern(), lane, lastCell);
        return;
    }
    if (e.mods.isRightButtonDown()) return;
    lastCell = cellAt (e.position.x);
    setCell (lastCell, valueAt (e.position.y));
}

void HqhLane::mouseDrag (const juce::MouseEvent& e)
{
    if (! isEnabled() || lastCell < 0) return;
    const int cell = cellAt (e.position.x);
    const int v = isTextLane() ? dragValue : valueAt (e.position.y);
    const int dir = cell >= lastCell ? 1 : -1;
    for (int c = lastCell; c != cell + dir; c += dir)       // every cell passed over gets the value (a fast sweep leaves no gaps)
        setCell (c, v);
    lastCell = cell;
}

void HqhLane::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    resetCell (cellAt (e.position.x));
}

int HqhLane::signature() const
{
    const int pat = proc.getSeqPattern();
    int h = 17;
    for (int s = 0; s < hqh::kSeqSteps; ++s) h = h * 31 + proc.getSeqValue (pat, lane, s);
    if (lane == hqh::LanePitch)
    {
        // the note names depend on the chord, Notes, Scale and Root
        const auto c = proc.getChord();
        h = h * 31 + c.root + 16 * c.rows + 128 * proc.seqPitchNow (0) + 4096 * proc.seqPitchNow (100) + 65536 * proc.seqPitchNow (50);
    }
    if (lane != hqh::LaneProb)
        for (int s = 0; s < hqh::kSeqSteps; ++s) h = h * 31 + (proc.getSeqValue (pat, hqh::LaneProb, s) > 0 ? 1 : 0);
    return h * 31 + proc.seqStepsNow() * 7 + proc.getSeqPlayStep() + 2;
}

void HqhLane::paint (juce::Graphics& g)
{
    const ScopedOrigin origin (this);
    const int pat = proc.getSeqPattern();
    const int steps = proc.seqStepsNow();
    const int playing = proc.getSeqPlayStep();
    for (int c = 0; c < hqh::kSeqSteps; ++c)
    {
        const auto r = cellBounds (c).reduced (0.5f);
        if (! g.getClipBounds().intersects (r.getSmallestIntegerContainer())) continue;
        const int v = proc.getSeqValue (pat, lane, c);
        const bool inBar = c < steps;
        const bool canPlay = lane == hqh::LaneProb || proc.getSeqValue (pat, hqh::LaneProb, c) > 0;
        const float a = inBar ? 1.0f : dimAlpha;
        g.setColour (skirt().withAlpha (a));
        g.fillRoundedRectangle (r, 3.0f);
        if (isTextLane())
        {
            const bool plain = v == hqh::seqLaneDefault (lane);
            const bool hotCell = c == playing && inBar;
            g.setColour (hotCell ? lamp() : skirtLine().withAlpha (a));
            g.drawRoundedRectangle (r, 3.0f, hotCell ? 1.2f : 0.8f);
            textIn (g, cellText (v), font (10.5f, false, 0.2f), r.getCentreX(), r.getCentreY() + 3.8f,
                    ((plain || ! canPlay) ? faint() : text()).withAlpha (plain ? a * 0.9f : a), juce::Justification::centred);
            continue;
        }
        float h = r.getHeight() * (float) v / 100.0f;
        if (lane == hqh::LanePitch) h = juce::jmax (h, 2.0f);                // a bar at the bottom is still a note
        if (h > 0.1f)
        {
            g.setColour (gold().withAlpha (a * (canPlay ? (lane == hqh::LanePitch ? 0.55f : 0.75f) : 0.28f)));
            g.fillRect (r.getX() + 1.0f, r.getBottom() - h, r.getWidth() - 2.0f, h);
        }
        const bool hot = c == playing && inBar;
        g.setColour (hot ? lamp() : skirtLine().withAlpha (a));
        g.drawRoundedRectangle (r, 3.0f, hot ? 1.2f : 0.8f);
        if (lane == hqh::LanePitch)
            textIn (g, HqhDraw::noteName (proc.seqPitchNow (v)), font (10.0f, false, 0.0f), r.getCentreX(), r.getCentreY() + 3.0f,
                    (canPlay ? text() : faint()).withAlpha (a), juce::Justification::centred);
    }
}

