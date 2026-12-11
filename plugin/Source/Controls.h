// The panels' own controls: knobs, menus, the round hold-to-play button, the two-lamp choice, and the look.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Style.h"

namespace UpStyle
{
    // Dimming: a dimmed control draws itself at dimAlpha (it still works, so it can be set up in advance).
    inline float dimOf (const juce::Component& c) { return (bool) c.getProperties()["dim"] ? dimAlpha : 1.0f; }
    inline void setDim (juce::Component& c, bool dim)
    {
        if ((bool) c.getProperties()["dim"] == dim) return;
        c.getProperties().set ("dim", dim);
        if (auto* box = dynamic_cast<juce::ComboBox*> (&c))
            box->setColour (juce::ComboBox::textColourId, text().withAlpha (dim ? dimAlpha : 1.0f));
        c.repaint();
    }

    inline juce::Font menuFont() { return font (11.5f); }
}

class UpLookAndFeel : public juce::LookAndFeel_V4
{
public:
    UpLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return UpStyle::menuFont(); }
    juce::Font getPopupMenuFont() override { return UpStyle::font (13.0f); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return UpStyle::font (13.0f); }
    juce::Font getLabelFont (juce::Label&) override { return UpStyle::menuFont(); }

    // The room a closed menu has for its text (panel units).
    static float menuTextRoom (const juce::ComboBox& box) { return (float) box.getWidth() - 26.0f; }
};

class UpKnob : public juce::Slider
{
public:
    UpKnob (juce::AudioProcessorValueTreeState&, const juce::String& paramId);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class UpMenu : public juce::ComboBox
{
public:
    UpMenu (juce::AudioProcessorValueTreeState&, const juce::String& paramId);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
};

// The round trigger button: on while the mouse holds it. The lamp also lights briefly when a note plays the channel.
class UpHoldButton : public juce::Component
{
public:
    explicit UpHoldButton (juce::RangedAudioParameter&);
    ~UpHoldButton() override { release(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { press(); }
    void mouseUp (const juce::MouseEvent&) override { release(); }
    void press();
    void release();
    void setFlash (bool on) { if (on != flash) { flash = on; repaint(); } }
    bool isLit() const { return down || flash; }
private:
    juce::RangedAudioParameter& param;
    bool held = false, down = false, flash = false;
    juce::ParameterAttachment attachment;
};
