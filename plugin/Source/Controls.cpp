#include "Controls.h"
#include <UpkFontData.h>

using namespace UpStyle;

// ------------------------------------------------------------------------------------------------ fonts

namespace
{
    juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }
    struct Faces
    {
        juce::Typeface::Ptr regular = load (UpkFontData::SpaceGroteskRegular_ttf, UpkFontData::SpaceGroteskRegular_ttfSize);
        juce::Typeface::Ptr medium  = load (UpkFontData::SpaceGroteskMedium_ttf, UpkFontData::SpaceGroteskMedium_ttfSize);
        juce::Typeface::Ptr title   = load (UpkFontData::MarcellusRegular_ttf, UpkFontData::MarcellusRegular_ttfSize);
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

juce::Font UpStyle::font (float size, bool medium, float spacing)
{
    return make (medium ? faces().medium : faces().regular, size, spacing);
}

juce::Font UpStyle::titleFont()
{
    return make (faces().title, titleSize, titleSpacing);
}

// ------------------------------------------------------------------------------------------------ look

UpLookAndFeel::UpLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, menu());
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, lampFill());
    setColour (juce::PopupMenu::highlightedTextColourId, text());
    setColour (juce::ComboBox::textColourId, text());
    setColour (juce::ComboBox::backgroundColourId, menu());
    setColour (juce::ComboBox::outlineColourId, gold());
    setColour (juce::ComboBox::arrowColourId, muted());
    setColour (juce::BubbleComponent::backgroundColourId, menu());
    setColour (juce::BubbleComponent::outlineColourId, gold());
    setColour (juce::TooltipWindow::textColourId, text());
    setColour (juce::Label::textColourId, text());
}

void UpLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end,
                                      juce::Slider& slider)
{
    const float a = dimOf (slider);
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float ring = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f - 2.0f;
    const bool big = ring > 20.0f;
    const float skirtR = ring - (big ? 5.0f : 3.0f), capR = skirtR * 0.72f;
    const auto c = r.getCentre();

    // the gold range arc is drawn by the knob, so a dimmed knob dims with its arc
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, ring, ring, 0.0f, start, end, true);
    g.setColour (gold().withMultipliedAlpha (a));
    g.strokePath (arc, juce::PathStrokeType (1.2f));

    auto disc = [&] (float radius, juce::Colour fill, juce::Colour line)
    {
        g.setColour (fill.withMultipliedAlpha (a));
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour (line.withMultipliedAlpha (a));
        g.drawEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f, 1.0f);
    };
    disc (skirtR, skirt(), skirtLine());
    disc (capR, cap(), capLine());

    const float angle = start + pos * (end - start);
    const float sx = std::sin (angle), sy = -std::cos (angle);
    const float from = big ? skirtR * 0.2f : 0.0f, to = big ? skirtR * 0.68f : capR - 0.5f;
    juce::Path p;
    p.startNewSubPath (c.x + from * sx, c.y + from * sy);
    p.lineTo (c.x + to * sx, c.y + to * sy);
    g.setColour (pointer().withMultipliedAlpha (a));
    g.strokePath (p, juce::PathStrokeType (big ? 2.0f : 1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void UpLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const float a = dimOf (box);
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (menu().withMultipliedAlpha (a));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (gold().withMultipliedAlpha (a));
    g.drawRoundedRectangle (r, 4.0f, 0.8f);
    const float s = h < 20 ? 0.8f : 1.0f;
    const float cx = (float) w - (h < 20 ? 10.5f : 13.0f), cy = (float) h * 0.5f;
    juce::Path chevron;
    chevron.startNewSubPath (cx - 4.0f * s, cy - 2.5f * s);
    chevron.lineTo (cx, cy + 2.5f * s);
    chevron.lineTo (cx + 4.0f * s, cy - 2.5f * s);
    g.setColour (muted().withMultipliedAlpha (a));
    g.strokePath (chevron, juce::PathStrokeType (1.2f));
}

void UpLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBorderSize (juce::BorderSize<int> (0));
    label.setBounds (8, 0, box.getWidth() - 26, box.getHeight());
    label.setJustificationType (juce::Justification::centredLeft);
    label.setMinimumHorizontalScale (1.0f);
    label.setFont (menuFont());
}

// ------------------------------------------------------------------------------------------------ knob and menu

UpKnob::UpKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setName (paramId);
    setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    setVelocityModeParameters (0.6, 1, 0.0, true, juce::ModifierKeys::shiftModifier);   // hold Shift for fine moves
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *this);
    if (auto* p = state.getParameter (paramId))
        setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));   // double-click: back to default
}

UpMenu::UpMenu (juce::AudioProcessorValueTreeState& state, const juce::String& paramId)
{
    setName (paramId);
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (paramId)))
        addItemList (p->choices, 1);
    else if (auto* i = dynamic_cast<juce::AudioParameterInt*> (state.getParameter (paramId)))
        for (int v = i->getRange().getStart(); v <= i->getRange().getEnd(); ++v)
            addItem (juce::String (v), v - i->getRange().getStart() + 1);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (state, paramId, *this);
}

// ------------------------------------------------------------------------------------------------ hold button

UpHoldButton::UpHoldButton (juce::RangedAudioParameter& p)
    : param (p), attachment (p, [this] (float v) { down = v > 0.5f; repaint(); }, nullptr)
{
    setName (p.getName (64));
    attachment.sendInitialUpdate();
}

void UpHoldButton::press()
{
    if (held) return;
    held = true;
    param.beginChangeGesture();
    param.setValueNotifyingHost (1.0f);
}

void UpHoldButton::release()
{
    if (! held) return;
    held = false;
    param.setValueNotifyingHost (0.0f);
    param.endChangeGesture();
}

void UpHoldButton::paint (juce::Graphics& g)
{
    const float a = dimOf (*this);
    const auto c = getLocalBounds().toFloat().getCentre();
    const bool lit = isLit();
    g.setColour ((lit ? lampFill() : skirt()).withMultipliedAlpha (a));
    g.fillEllipse (c.x - 17.0f, c.y - 17.0f, 34.0f, 34.0f);
    g.setColour (gold().withMultipliedAlpha (a));
    g.drawEllipse (c.x - 17.0f, c.y - 17.0f, 34.0f, 34.0f, 0.9f);
    if (lit)
        drawLamp (g, c.x, c.y, true, 4.5f);
    else
    {
        g.setColour (muted().withMultipliedAlpha (a));
        g.drawEllipse (c.x - 4.2f, c.y - 4.2f, 8.4f, 8.4f, 0.9f);
    }
}
