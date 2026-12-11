#include "Panel.h"

using namespace UpStyle;
using upk::params::id;
using upk::params::knobId;
using J = juce::Justification;

std::vector<UpkTextBox>*& upkTextLog() { static std::vector<UpkTextBox>* log = nullptr; return log; }

namespace
{
    constexpr float kChannelY[2] = { 70.0f, 274.0f };      // each channel frame's top; they are 190 high
    constexpr float kKnobX = 204.0f, kKnobStep = 74.0f;
    constexpr int kScopeX = 486, kScopeW = 134, kScopeH = 84;

    // Draws a text with its baseline at y (as in the approved draft) and records where it is.
    void put (juce::Graphics& g, const juce::String& s, float x, float y, juce::Colour c, float size = 11.0f,
              J just = J::centred, float spacing = 0.0f, const juce::Font* face = nullptr)
    {
        const auto f = face != nullptr ? *face : font (size, false, spacing);
        textIn (g, s, f, x, y, c, just);
        if (auto* log = upkTextLog())
        {
            const float w = widthOf (s, f);
            const float left = just == J::centredLeft ? x : just == J::centredRight ? x - w : x - w * 0.5f;
            auto box = juce::Rectangle<float> (left, y - size * 0.74f, w, size * 0.96f);      // capitals to descenders
            log->push_back ({ box, s });
        }
    }

    void frame (juce::Graphics& g, float x, float y, float w, float h, const juce::String& title)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (x, y, w, h, 6.0f, 0.9f);
        const float tw = widthOf (title, font (11.0f, false, 1.6f));
        g.setColour (panel());
        g.fillRect (x + 14.0f, y - 7.0f, tw + 14.0f, 14.0f);
        put (g, title, x + 21.0f, y + 4.0f, goldText(), 11.0f, J::centredLeft, 1.6f);
    }

    void line (juce::Graphics& g, std::initializer_list<juce::Point<float>> points, float alpha = 1.0f)
    {
        juce::Path p;
        bool first = true;      // (Path::isEmpty stays true until a line exists, so it cannot be used here)
        for (const auto& pt : points)
        {
            if (first) p.startNewSubPath (pt); else p.lineTo (pt);
            first = false;
        }
        g.setColour (gold().withMultipliedAlpha (alpha));
        g.strokePath (p, juce::PathStrokeType (1.2f));
    }

    void arrow (juce::Graphics& g, float x, float y, float alpha)
    {
        juce::Path p;
        p.addTriangle (x, y, x - 6.0f, y - 3.5f, x - 6.0f, y + 3.5f);
        g.setColour (gold().withMultipliedAlpha (alpha));
        g.fillPath (p);
    }

    juce::String percent (float v) { return juce::String (juce::roundToInt (v)) + "%"; }

    // what a knob is called and shows, for the drum functions
    const char* const kDrumNames[4][4] = { { "Pitch", "Punch", "Tone", "Decay" },
                                           { "Pitch", "Tone", "Snappy", "Decay" },
                                           { "\xe2\x80\x93", "\xe2\x80\x93", "\xe2\x80\x93", "\xe2\x80\x93" },
                                           { "Pitch", "FM amount", "Decay", "Colour" } };
    const char* const kModNames[8][4] = { { "Attack", "Decay", "Sustain", "Release" },
                                          { "Attack", "Decay", "\xe2\x80\x93", "\xe2\x80\x93" },
                                          { "Speed", "Shape", "Variation", "Phase" },
                                          { "Level", "Shape", "Variation", "Phase" },
                                          { "Gravity", "Bounce", "Height", "Throw" },
                                          { "Step 1", "Step 2", "Step 3", "Step 4" },
                                          { "Pre-delay", "Length", "Gap", "Repeats" },
                                          { "Accept", "Repeat", "Delay", "Jitter" } };

    juce::String drumValue (int function, int knob, float v)
    {
        if (function == upk::kHiHat) return {};
        if ((function == upk::kBassDrum || function == upk::kSnareDrum) && knob == 0)
        {
            const int n = juce::roundToInt ((v - 50.0f) * 2.0f);
            return (n > 0 ? "+" : "") + juce::String (n);
        }
        if (function == upk::kFmDrum && knob == 3)          // left of centre distorts, right of centre adds noise
        {
            const int n = juce::roundToInt ((v - 50.0f) * 2.0f);
            if (n == 0) return "Clean";
            return n < 0 ? "Drive " + juce::String (-n) + "%" : "Noise " + juce::String (n) + "%";
        }
        return percent (v);
    }
}

// ------------------------------------------------------------------------------------------------ live parts

UpTag::UpTag (float s, juce::Colour c) : size (s), colour (c) { setInterceptsMouseClicks (false, false); }

void UpTag::setText (const juce::String& t) { if (t != text) { text = t; repaint(); } }

void UpTag::paint (juce::Graphics& g)
{
    if (text.isNotEmpty())
        textIn (g, text, font (size), (float) getWidth() * 0.5f, size * 0.9f, colour.withMultipliedAlpha (dimOf (*this)), J::centred);
}

void UpScope::setPoints (const float* v, int n)
{
    count = juce::jmin ((int) points.size(), n);
    for (int i = 0; i < count; ++i) points[(size_t) i] = v[i];
    repaint();
}

void UpScope::paint (juce::Graphics& g)
{
    if (count < 2) return;
    const float w = (float) getWidth(), h = (float) getHeight(), mid = h * 0.5f, half = h * 0.5f - 6.0f;
    juce::Path p;
    for (int i = 0; i < count; ++i)
    {
        const float x = 5.0f + (w - 10.0f) * (float) i / (float) (points.size() - 1);
        const float y = mid - juce::jlimit (-1.0f, 1.0f, points[(size_t) i]) * half;
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    g.setColour (text().withMultipliedAlpha (dimOf (*this)));
    g.strokePath (p, juce::PathStrokeType (1.2f));
}

UpOutputChoice::UpOutputChoice (juce::RangedAudioParameter& p)
    : param (p), attachment (p, [this] (float v) { selected = juce::roundToInt (v); repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
}

// bounds: x from 122 to 450, y from 494 to 516 (panel units)
void UpOutputChoice::paint (juce::Graphics& g)
{
    const char* labels[2] = { "Mix: both channels, both sides", "Split: 1 left, 2 right" };
    const float lampX[2] = { 8.0f, 208.0f };
    for (int i = 0; i < 2; ++i)
    {
        const bool on = selected == i;
        drawLamp (g, lampX[i], 11.0f, on, 3.2f);
        const float tx = lampX[i] + 12.0f;
        textIn (g, labels[i], font (11.0f), tx, 15.0f, (on ? text() : muted()), J::centredLeft);
        if (auto* log = upkTextLog())
            log->push_back ({ { (float) getX() + tx, (float) getY() + 15.0f - 8.1f, widthOf (labels[i], font (11.0f)), 10.6f }, labels[i] });
    }
}

void UpOutputChoice::mouseDown (const juce::MouseEvent& e)
{
    attachment.setValueAsCompleteGesture (e.x < 200 ? 0.0f : 1.0f);
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void UpkPanel::paintArt (juce::Graphics& g, bool drums)
{
    g.fillAll (panel());

    // header
    const auto title = titleFont();
    put (g, "UNOFFICIAL PEAKS", 340.0f, titleBaseline, goldText(), titleSize, J::centred, 0.0f, &title);
    line (g, { { 40.0f, 25.0f }, { ornamentLeftEnd - 4.0f, 25.0f } });
    line (g, { { ornamentRightStart + 4.0f, 25.0f }, { 640.0f, 25.0f } });
    for (float x : { ornamentLeftEnd - 4.0f, ornamentRightStart + 4.0f })
    {
        juce::Path d;
        d.addQuadrilateral (x, 21.0f, x + 4.0f, 25.0f, x, 29.0f, x - 4.0f, 25.0f);
        g.setColour (gold());
        g.fillPath (d);
    }
    put (g, drums ? "DRUMS" : "MODULATION", 340.0f, 49.0f, muted(), 9.5f, J::centred, 3.0f);
    put (g, "ZOOM", 570.0f, 48.0f, muted(), 9.0f, J::centredRight, 1.0f);

    const float a = drums ? 1.0f : dimAlpha;          // 0.1.0: the whole modulation panel waits for milestone 2
    for (int c = 0; c < 2; ++c)
    {
        const float y = kChannelY[c];
        frame (g, 16.0f, y, 624.0f, 190.0f, "CHANNEL " + juce::String (c + 1));
        put (g, "TRIGGER", 60.0f, y + 68.0f, muted().withMultipliedAlpha (a), 9.5f, J::centred, 1.5f);
        put (g, drums ? "click to play" : "hold to play", 60.0f, y + 131.0f, muted().withMultipliedAlpha (a), 9.0f);   // a drum ignores holding
        g.setColour (gold().withAlpha (0.35f * a));
        g.drawRoundedRectangle (166.0f, y + 50.0f, 298.0f, 118.0f, 5.0f, 0.8f);
        line (g, { { 77.0f, y + 100.0f }, { 166.0f, y + 100.0f } }, a);
        arrow (g, 166.0f, y + 100.0f, a);
        line (g, { { 464.0f, y + 100.0f }, { (float) kScopeX, y + 100.0f } }, a);
        arrow (g, (float) kScopeX, y + 100.0f, a);
        put (g, "OUTPUT", (float) kScopeX + kScopeW * 0.5f, y + 36.0f, muted().withMultipliedAlpha (a), 9.5f, J::centred, 1.5f);
        const juce::Rectangle<float> box ((float) kScopeX, y + 44.0f, (float) kScopeW, (float) kScopeH);
        g.setColour (gold().withMultipliedAlpha (a));
        g.drawRoundedRectangle (box, 4.0f, 0.8f);
        const float dashes[2] = { 2.0f, 4.0f };
        g.setColour (gold().withMultipliedAlpha (0.6f * a));
        g.drawDashedLine ({ box.getX() + 4.0f, box.getCentreY(), box.getRight() - 4.0f, box.getCentreY() }, dashes, 2, 0.6f);
        if (drums)
        {
            put (g, "Velocity", 506.0f, y + 148.0f, text(), 10.0f);
            put (g, "Level", 598.0f, y + 148.0f, text(), 10.0f);
        }
        else
        {
            put (g, "SENDS", 553.0f, y + 148.0f, muted().withMultipliedAlpha (a), 9.5f, J::centred, 1.5f);
            put (g, c == 0 ? "CC 14 + 46" : "CC 15 + 47", 553.0f, y + 166.0f, text().withMultipliedAlpha (a), 11.0f);
        }
    }

    // each channel's output runs down the right margin into the section below (the lines never cross)
    line (g, { { 620.0f, 156.0f }, { 664.0f, 156.0f }, { 664.0f, 506.0f }, { 452.0f, 506.0f } }, a);
    line (g, { { 620.0f, 360.0f }, { 652.0f, 360.0f }, { 652.0f, 494.0f }, { 452.0f, 494.0f } }, a);

    g.setColour (gold().withMultipliedAlpha (a));
    g.drawRoundedRectangle (16.0f, 480.0f, 436.0f, 48.0f, 6.0f, 0.9f);
    const juce::String section = drums ? "OUTPUT" : "MIDI OUT";
    g.setColour (panel());
    g.fillRect (30.0f, 473.0f, widthOf (section, font (11.0f, false, 1.6f)) + 14.0f, 14.0f);
    put (g, section, 37.0f, 484.0f, goldText().withMultipliedAlpha (a), 11.0f, J::centredLeft, 1.6f);
    if (! drums)
    {
        put (g, "MIDI channel", 60.0f, 509.0f, text().withMultipliedAlpha (a), 11.0f, J::centredLeft);
        put (g, "Needs the Unofficial Peaks Mapper below it", 220.0f, 509.0f, muted().withMultipliedAlpha (a), 10.5f, J::centredLeft);
        g.setColour (panel());
        g.fillRoundedRectangle (40.0f, 36.0f, 190.0f, 20.0f, 4.0f);
        g.setColour (gold());
        g.drawRoundedRectangle (40.0f, 36.0f, 190.0f, 20.0f, 4.0f, 1.0f);
        put (g, "ARRIVES IN MILESTONE 2", 135.0f, 50.0f, goldText(), 9.5f, J::centred, 1.2f);
    }
    put (g, "Not affiliated with the original maker", 340.0f, 545.0f, muted(), 9.0f);
}

// ------------------------------------------------------------------------------------------------ panel

template <typename T>
T& UpkPanel::add (std::unique_ptr<T> c, juce::Rectangle<int> bounds, const juce::String& paramId)
{
    c->setBounds (bounds);
    addAndMakeVisible (*c);
    auto& ref = *c;
    if (paramId.isNotEmpty()) byId.push_back ({ paramId, c.get() });
    owned.push_back (std::move (c));
    return ref;
}

UpkPanel::UpkPanel (UpkProcessor& p) : proc (p), drums (dynamic_cast<DrumsProcessor*> (&p))
{
    setLookAndFeel (&lnf);
    setSize (panelW, panelH);
    auto& state = proc.state();

    backdrop.drumsVariant = isDrums();
    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    for (int i = 0; i < UpkProcessor::kNumZooms; ++i)
        zoomMenu.addItem (juce::String (juce::roundToInt (UpkProcessor::kZooms[i] * 100.0f)) + "%", i + 1);
    zoomMenu.setName ("zoom");
    zoomMenu.setSelectedId (proc.zoom() + 1, juce::dontSendNotification);
    zoomMenu.setBounds (576, 37, 64, 16);
    zoomMenu.onChange = [this] { if (onZoomChosen) onZoomChosen (zoomMenu.getSelectedId() - 1); };
    addAndMakeVisible (zoomMenu);

    for (int c = 0; c < 2; ++c)
    {
        const int y = (int) kChannelY[c];
        auto& b = add (std::make_unique<UpHoldButton> (*state.getParameter (id (c, "Button"))), { 38, y + 78, 44, 44 }, id (c, "Button"));
        buttons[(size_t) c] = &b;
        add (std::make_unique<UpMenu> (state, id (c, "Note")), { 30, y + 143, 62, 22 }, id (c, "Note"));
        add (std::make_unique<UpMenu> (state, id (c, "Function")), { 180, y + 18, 170, 22 }, id (c, "Function"));
        for (int k = 0; k < 4; ++k)
        {
            const int cx = (int) (kKnobX + kKnobStep * (float) k), cy = y + 108;
            auto& knob = add (std::make_unique<UpKnob> (state, knobId (c, k)), { cx - 27, cy - 27, 54, 54 }, knobId (c, k));
            knobs[(size_t) c][(size_t) k] = &knob;
            names[(size_t) c][(size_t) k] = &add (std::make_unique<UpTag> (10.5f, text()), { cx - 36, y + 66, 72, 14 });
            values[(size_t) c][(size_t) k] = &add (std::make_unique<UpTag> (10.0f, muted()), { cx - 36, y + 136, 72, 14 });
        }
        scopes[(size_t) c] = &add (std::make_unique<UpScope>(), { kScopeX, y + 44, kScopeW, kScopeH });
        if (isDrums())
        {
            auto& v = add (std::make_unique<UpKnob> (state, id (c, "Velocity")), { 490, y + 152, 32, 32 }, id (c, "Velocity"));
            auto& l = add (std::make_unique<UpKnob> (state, id (c, "Level")), { 582, y + 152, 32, 32 }, id (c, "Level"));
            v.setTooltip ("How much a note's velocity changes the loudness");
            l.setTooltip ("Level of this channel");
        }
    }
    if (isDrums())
        add (std::make_unique<UpOutputChoice> (*state.getParameter ("outputMode")), { 122, 494, 328, 22 }, "outputMode");
    else
        add (std::make_unique<UpMenu> (state, "midiChannel"), { 140, 494, 56, 22 }, "midiChannel");

    if (! isDrums())
        for (auto& [name, c] : byId)
            setDim (*c, true);

    if (drums != nullptr)
    {
        drums->getEngine().setScopeActive (true);       // the engine records the output while the panel is open
        for (int c = 0; c < 2; ++c) lastHits[(size_t) c] = drums->getEngine().hitCount (c);
    }
    timerCallback();
    startTimerHz (30);
}

UpkPanel::~UpkPanel()
{
    stopTimer();
    if (drums != nullptr) drums->getEngine().setScopeActive (false);
    for (auto* b : buttons) b->release();
    setLookAndFeel (nullptr);
}

juce::Component* UpkPanel::findControl (const juce::String& paramId) const
{
    for (const auto& [name, c] : byId)
        if (name == paramId) return c;
    return nullptr;
}

// the knob names, values and dimming of one channel follow its function
void UpkPanel::refreshChannel (int c)
{
    const int function = juce::roundToInt (proc.value (id (c, "Function")));
    for (int k = 0; k < 4; ++k)
    {
        const float v = proc.value (knobId (c, k));
        const char* name = isDrums() ? kDrumNames[juce::jlimit (0, 3, function)][k] : kModNames[juce::jlimit (0, 7, function)][k];
        const bool unused = juce::String::fromUTF8 (name) == juce::String::fromUTF8 ("\xe2\x80\x93");
        names[(size_t) c][(size_t) k]->setText (juce::String::fromUTF8 (name));
        values[(size_t) c][(size_t) k]->setText (unused ? juce::String() : isDrums() ? drumValue (function, k, v) : percent (v));
        const bool dim = ! isDrums() || unused;
        setDim (*knobs[(size_t) c][(size_t) k], dim);
        setDim (*names[(size_t) c][(size_t) k], dim);
        setDim (*values[(size_t) c][(size_t) k], dim);
    }
}

juce::Array<juce::Rectangle<int>> UpkPanel::liveAreas() const
{
    juce::Array<juce::Rectangle<int>> a;
    for (int c = 0; c < 2; ++c)
    {
        a.add (scopes[(size_t) c]->getBounds());
        a.add (buttons[(size_t) c]->getBounds());
    }
    return a;
}

void UpkPanel::timerCallback()
{
    for (int c = 0; c < 2; ++c)
    {
        refreshChannel (c);
        if (drums == nullptr) continue;
        auto& engine = drums->getEngine();
        const int hits = engine.hitCount (c);
        if (hits != lastHits[(size_t) c]) { lastHits[(size_t) c] = hits; flashTicks[(size_t) c] = 4; }
        buttons[(size_t) c]->setFlash (flashTicks[(size_t) c] > 0);
        if (flashTicks[(size_t) c] > 0) --flashTicks[(size_t) c];
        float points[upk::DrumEngine::kScopePoints];
        const int n = engine.scopeCopy (c, points);
        if (n != scopeCount[(size_t) c] || hits != scopeHit[(size_t) c])   // redraw only while the picture grows or is new
        {
            scopes[(size_t) c]->setPoints (points, n);
            scopeCount[(size_t) c] = n;
            scopeHit[(size_t) c] = hits;
        }
    }
}

// ------------------------------------------------------------------------------------------------ window

UpkEditor::UpkEditor (UpkProcessor& p) : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    tooltips = std::make_unique<juce::TooltipWindow> (this, 600);
    for (const auto& [name, c] : panel.controls())
        if (auto* k = dynamic_cast<UpKnob*> (c))
            k->setPopupDisplayEnabled (true, false, this);
    panel.onZoomChosen = [this] (int z) { setZoom (z); };
    setZoom (proc.zoom());
}

void UpkEditor::setZoom (int index)
{
    proc.setZoom (index);
    const float z = UpkProcessor::kZooms[proc.zoom()];
    panel.setTransform (juce::AffineTransform::scale (z));
    setSize (juce::roundToInt (panelW * z), juce::roundToInt (panelH * z));
}

void UpkEditor::paint (juce::Graphics& g) { g.fillAll (window()); }

juce::AudioProcessorEditor* DrumsProcessor::createEditor() { return new UpkEditor (*this); }
juce::AudioProcessorEditor* ModProcessor::createEditor() { return new UpkEditor (*this); }
