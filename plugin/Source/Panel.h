// The panel of both plugins. The fixed artwork is drawn once into a stored picture (Backdrop); the live parts (knob
// names and values, the trigger lamps, the output pictures) are small components redrawn only when they change.
#pragma once

#include <array>
#include <memory>
#include <vector>

#include "Controls.h"
#include "DrumsProcessor.h"
#include "ModProcessor.h"

// Every text the panel draws can be recorded, so that the check program can prove that none collide.
struct UpkTextBox { juce::Rectangle<float> box; juce::String text; };
std::vector<UpkTextBox>*& upkTextLog();

// A live text (a knob's name or value).
class UpTag : public juce::Component
{
public:
    UpTag (float size, juce::Colour colour, float spacing = 0.0f);
    juce::Font getFont() const;
    float getSize() const { return size; }
    void setText (const juce::String&);
    const juce::String& getText() const { return text; }
    void paint (juce::Graphics&) override;
private:
    juce::String text;
    float size, spacing;
    juce::Colour colour;
};

// The picture of one channel's output since its last hit.
class UpScope : public juce::Component
{
public:
    void setPoints (const float* values, int count);
    const std::array<float, upk::DrumEngine::kScopePoints>& getPoints() const { return points; }
    int getCount() const { return count; }
    void paint (juce::Graphics&) override;
private:
    std::array<float, upk::DrumEngine::kScopePoints> points {};
    int count = 0;
};

// The two lamps of the drums' Output choice.
class UpOutputChoice : public juce::Component
{
public:
    explicit UpOutputChoice (juce::RangedAudioParameter&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    juce::RangedAudioParameter& param;
    int selected = 0;
    juce::ParameterAttachment attachment;
};

class UpkPanel : public juce::Component, private juce::Timer
{
public:
    explicit UpkPanel (UpkProcessor&);
    ~UpkPanel() override;

    void tickNow() { timerCallback(); }
    juce::Component& getBackdrop() { return backdrop; }
    juce::Component* findControl (const juce::String& parameterId) const;
    const std::vector<std::pair<juce::String, juce::Component*>>& controls() const { return byId; }
    juce::String knobName (int channel, int knob) const { return names[(size_t) channel][(size_t) knob]->getText(); }
    juce::String knobValue (int channel, int knob) const { return values[(size_t) channel][(size_t) knob]->getText(); }
    UpHoldButton& button (int channel) { return *buttons[(size_t) channel]; }
    UpScope& scope (int channel) { return *scopes[(size_t) channel]; }
    juce::Array<juce::Rectangle<int>> liveAreas() const;
    bool isDrums() const { return drums != nullptr; }
    std::function<void (int)> onZoomChosen;

private:
    struct Backdrop : juce::Component
    {
        bool drumsVariant = true;
        void paint (juce::Graphics& g) override { UpkPanel::paintArt (g, drumsVariant); }
    };
    static void paintArt (juce::Graphics&, bool drums);

    void timerCallback() override;
    void refreshChannel (int channel);
    void refreshModChannel (int channel);
    void addModChannel (int channel, int y);
    template <typename T> T& add (std::unique_ptr<T>, juce::Rectangle<int> bounds, const juce::String& id = {});

    UpkProcessor& proc;
    DrumsProcessor* drums = nullptr;
    ModProcessor* mod = nullptr;
    struct ModExtras        // the controls of one Mod channel that appear only for some functions
    {
        UpTag *sendsTitle = nullptr, *sends = nullptr;
        UpMenu *sendAs = nullptr, *outNote = nullptr, *resetNote = nullptr, *snap = nullptr, *scale = nullptr, *key = nullptr;
        int function = -1;
    };
    std::array<ModExtras, 2> extras {};
    UpLookAndFeel lnf;
    Backdrop backdrop;
    juce::ComboBox zoomMenu;
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<std::pair<juce::String, juce::Component*>> byId;
    std::array<std::array<UpTag*, 4>, 2> names {}, values {};
    std::array<std::array<UpKnob*, 4>, 2> knobs {};
    std::array<UpHoldButton*, 2> buttons {};
    std::array<UpScope*, 2> scopes {};
    std::array<int, 2> lastHits {}, flashTicks {}, scopeCount {}, scopeHit {};
};

class UpkEditor : public juce::AudioProcessorEditor
{
public:
    explicit UpkEditor (UpkProcessor&);
    void paint (juce::Graphics&) override;
    UpkPanel& getPanel() { return panel; }
    void setZoom (int index);
private:
    UpkProcessor& proc;
    UpkPanel panel;
    std::unique_ptr<juce::TooltipWindow> tooltips;
};
