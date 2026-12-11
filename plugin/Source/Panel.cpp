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

    void line (juce::Graphics& g, std::initializer_list<juce::Point<float>> points)
    {
        juce::Path p;
        bool first = true;      // (Path::isEmpty stays true until a line exists, so it cannot be used here)
        for (const auto& pt : points)
        {
            if (first) p.startNewSubPath (pt); else p.lineTo (pt);
            first = false;
        }
        g.setColour (gold());
        g.strokePath (p, juce::PathStrokeType (1.2f));
    }

    void arrow (juce::Graphics& g, float x, float y)
    {
        juce::Path p;
        p.addTriangle (x, y, x - 6.0f, y - 3.5f, x - 6.0f, y + 3.5f);
        g.setColour (gold());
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

    // Changes a menu's texts and keeps its choice shown. (The choice must be read before any text changes: a menu
    // whose shown text no longer matches an entry says it has no choice.)
    template <typename Change> void rewrite (juce::ComboBox& box, Change&& change)
    {
        const int chosen = box.getSelectedId();
        change();
        box.setSelectedId (0, juce::dontSendNotification);
        box.setSelectedId (chosen, juce::dontSendNotification);
    }

    juce::String signedNumber (double v)
    {
        const int n = juce::roundToInt (v);
        return (n > 0 ? "+" : "") + juce::String (n);
    }

    juce::String seconds (double s)
    {
        const double ms = s * 1000.0;
        if (ms < 9.95)   return juce::String (ms, 1) + " ms";
        if (ms < 999.5)  return juce::String (juce::roundToInt (ms)) + " ms";
        if (s < 9.95)    return juce::String (s, 1) + " s";
        return juce::String (juce::roundToInt (s)) + " s";
    }

    juce::String hertz (double hz)
    {
        const int places = hz < 0.1 ? 3 : hz < 1.0 ? 2 : hz < 99.95 ? 1 : 0;
        return juce::String (hz, places) + " Hz";
    }

    // the number under a modulation knob. k is the channel's value of the knob, 0..100.
    juce::String modValue (int function, int knob, float k, bool sendsNotes, int snap, int scale, int key)
    {
        using E = upk::ModEngine;
        const float v = k * 0.01f;
        switch (function)
        {
            case upk::kModAdsr:
            case upk::kModAd:
                if (function == upk::kModAdsr && knob == 2) return percent (k);
                return seconds (E::envelopeSeconds (v));
            case upk::kModLfo:
            case upk::kModTapLfo:
                if (knob == 0) return function == upk::kModLfo ? hertz (E::lfoHertz (v)) : percent (k);
                if (knob == 1)
                {
                    static const char* const shapes[5] = { "Sine", "Triangle", "Square", "Steps", "Noise" };
                    return shapes[juce::jlimit (0, 4, (E::knobToParameter (function, 1, v) * 5) >> 16)];
                }
                if (knob == 2) return signedNumber ((k - 50.0f) * 2.0);
                return signedNumber ((k - 50.0f) * 3.6) + juce::String::fromUTF8 ("\xc2\xb0");
            case upk::kModBall:
                return knob == 3 ? signedNumber ((k - 50.0f) * 2.0) : percent (k);
            case upk::kModSequencer:
                return sendsNotes ? upk::params::noteName (E::sequencerNote (v, snap, scale, key)) : signedNumber ((k - 50.0f) * 2.0);
            case upk::kModShaper:
                if (knob == 0) return seconds (E::preDelaySeconds (v));
                if (knob == 1) return seconds (E::lengthSeconds (v));
                if (knob == 2) return seconds (E::gapSeconds (v));
                return juce::String (E::pulseRepeats (v));
            case upk::kModRandomizer:
                if (knob == 2) return seconds (E::randomDelaySeconds (v));
                return percent (k);
            default: return {};
        }
    }
}

// ------------------------------------------------------------------------------------------------ live parts

UpTag::UpTag (float s, juce::Colour c, float sp) : size (s), spacing (sp), colour (c) { setInterceptsMouseClicks (false, false); }

juce::Font UpTag::getFont() const { return font (size, false, spacing); }

void UpTag::setText (const juce::String& t) { if (t != text) { text = t; repaint(); } }

void UpTag::paint (juce::Graphics& g)
{
    if (text.isNotEmpty())
        textIn (g, text, getFont(), (float) getWidth() * 0.5f, size * 0.9f, colour.withMultipliedAlpha (dimOf (*this)), J::centred);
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

    for (int c = 0; c < 2; ++c)
    {
        const float y = kChannelY[c];
        frame (g, 16.0f, y, 624.0f, 190.0f, "CHANNEL " + juce::String (c + 1));
        put (g, "TRIGGER", 60.0f, y + 68.0f, muted(), 9.5f, J::centred, 1.5f);
        put (g, drums ? "click to play" : "hold to play", 60.0f, y + 131.0f, muted(), 9.0f);   // a drum ignores holding
        g.setColour (gold().withAlpha (0.35f));
        g.drawRoundedRectangle (166.0f, y + 50.0f, 298.0f, 118.0f, 5.0f, 0.8f);
        line (g, { { 77.0f, y + 100.0f }, { 166.0f, y + 100.0f } });
        arrow (g, 166.0f, y + 100.0f);
        line (g, { { 464.0f, y + 100.0f }, { (float) kScopeX, y + 100.0f } });
        arrow (g, (float) kScopeX, y + 100.0f);
        put (g, "OUTPUT", (float) kScopeX + kScopeW * 0.5f, y + 36.0f, muted(), 9.5f, J::centred, 1.5f);
        const juce::Rectangle<float> box ((float) kScopeX, y + 44.0f, (float) kScopeW, (float) kScopeH);
        g.setColour (gold());
        g.drawRoundedRectangle (box, 4.0f, 0.8f);
        const float dashes[2] = { 2.0f, 4.0f };
        g.setColour (gold().withMultipliedAlpha (0.6f));
        g.drawDashedLine ({ box.getX() + 4.0f, box.getCentreY(), box.getRight() - 4.0f, box.getCentreY() }, dashes, 2, 0.6f);
        if (drums)
        {
            put (g, "Velocity", 506.0f, y + 148.0f, text(), 10.0f);
            put (g, "Level", 598.0f, y + 148.0f, text(), 10.0f);
        }
    }

    // each channel's output runs down the right margin into the section below (the lines never cross)
    line (g, { { 620.0f, 156.0f }, { 664.0f, 156.0f }, { 664.0f, 506.0f }, { 452.0f, 506.0f } });
    line (g, { { 620.0f, 360.0f }, { 652.0f, 360.0f }, { 652.0f, 494.0f }, { 452.0f, 494.0f } });

    g.setColour (gold());
    g.drawRoundedRectangle (16.0f, 480.0f, 436.0f, 48.0f, 6.0f, 0.9f);
    const juce::String section = drums ? "OUTPUT" : "MIDI OUT";
    g.setColour (panel());
    g.fillRect (30.0f, 473.0f, widthOf (section, font (11.0f, false, 1.6f)) + 14.0f, 14.0f);
    put (g, section, 37.0f, 484.0f, goldText(), 11.0f, J::centredLeft, 1.6f);
    if (! drums)
    {
        put (g, "MIDI channel", 60.0f, 509.0f, text(), 11.0f, J::centredLeft);
        put (g, "Needs the Unofficial Peaks Mapper below it", 220.0f, 509.0f, muted(), 10.5f, J::centredLeft);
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

UpkPanel::UpkPanel (UpkProcessor& p) : proc (p), drums (dynamic_cast<DrumsProcessor*> (&p)), mod (dynamic_cast<ModProcessor*> (&p))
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
        else
            addModChannel (c, y);
    }
    if (isDrums())
        add (std::make_unique<UpOutputChoice> (*state.getParameter ("outputMode")), { 122, 494, 328, 22 }, "outputMode");
    else
        add (std::make_unique<UpMenu> (state, "midiChannel"), { 140, 494, 56, 22 }, "midiChannel");

    if (drums != nullptr)
    {
        drums->getEngine().setScopeActive (true);       // the engine records the output while the panel is open
        for (int c = 0; c < 2; ++c) lastHits[(size_t) c] = drums->getEngine().hitCount (c);
    }
    if (mod != nullptr)
    {
        mod->getEngine().setScopeActive (true);
        for (int c = 0; c < 2; ++c) lastHits[(size_t) c] = mod->getEngine().triggerCount (c);
    }
    timerCallback();
    startTimerHz (30);
}

UpkPanel::~UpkPanel()
{
    stopTimer();
    if (drums != nullptr) drums->getEngine().setScopeActive (false);
    if (mod != nullptr) mod->getEngine().setScopeActive (false);
    for (auto* b : buttons) b->release();
    setLookAndFeel (nullptr);
}

juce::Component* UpkPanel::findControl (const juce::String& paramId) const
{
    for (const auto& [name, c] : byId)
        if (name == paramId) return c;
    return nullptr;
}

void UpkPanel::addModChannel (int c, int y)
{
    auto& state = proc.state();
    auto& x = extras[(size_t) c];
    x.sendsTitle = &add (std::make_unique<UpTag> (9.5f, muted(), 1.5f), { kScopeX, y + 139, kScopeW, 13 });
    x.sendsTitle->setText ("SENDS");
    x.sends = &add (std::make_unique<UpTag> (11.0f, text()), { kScopeX, y + 156, kScopeW, 15 });

    auto menu = [&] (const char* what, juce::Rectangle<int> bounds, const juce::String& tip) -> UpMenu*
    {
        auto& m = add (std::make_unique<UpMenu> (state, id (c, what)), bounds, id (c, what));
        m.setTooltip (tip);
        return &m;
    };
    x.sendAs    = menu ("SendAs", { kScopeX, y + 134, kScopeW, 20 }, "What leaves the plugin");
    x.outNote   = menu ("OutNote", { kScopeX, y + 160, kScopeW, 20 }, "The note each pulse plays");
    x.resetNote = menu ("ResetNote", { kScopeX, y + 160, kScopeW, 20 }, "A note that goes back to step 1");
    x.snap  = menu ("Snap", { 116, y + 170, 90, 16 }, "Pitch Snap for the sequencer's notes");
    x.scale = menu ("Scale", { 212, y + 170, 200, 16 }, "Scale for the sequencer's notes");
    x.key   = menu ("Key", { 418, y + 170, 66, 16 }, "Key of the scale");

    // the menus say what they are
    auto prefix = [] (UpMenu& m, const juce::String& before)
    {
        rewrite (m, [&] { for (int i = 0; i < m.getNumItems(); ++i) m.changeItemText (m.getItemId (i), before + m.getItemText (i)); });
    };
    rewrite (*x.snap, [&] { x.snap->changeItemText (1, "No snap"); });
    rewrite (*x.scale, [&] { x.scale->changeItemText (1, "No scale"); });
    prefix (*x.key, "Key ");
    prefix (*x.outNote, "Note ");
    prefix (*x.resetNote, "Reset: ");
}

// the knob names, values and dimming of one channel follow its function
void UpkPanel::refreshChannel (int c)
{
    if (mod != nullptr) { refreshModChannel (c); return; }
    const int function = juce::roundToInt (proc.value (id (c, "Function")));
    for (int k = 0; k < 4; ++k)
    {
        const float v = proc.value (knobId (c, k));
        const char* name = kDrumNames[juce::jlimit (0, 3, function)][k];
        const bool unused = juce::String::fromUTF8 (name) == juce::String::fromUTF8 ("\xe2\x80\x93");
        names[(size_t) c][(size_t) k]->setText (juce::String::fromUTF8 (name));
        values[(size_t) c][(size_t) k]->setText (unused ? juce::String() : drumValue (function, k, v));
        setDim (*knobs[(size_t) c][(size_t) k], unused);
        setDim (*names[(size_t) c][(size_t) k], unused);
        setDim (*values[(size_t) c][(size_t) k], unused);
    }
}

void UpkPanel::refreshModChannel (int c)
{
    auto whole = [&] (const char* what) { return juce::roundToInt (proc.value (id (c, what))); };
    auto& x = extras[(size_t) c];
    const int function = juce::jlimit (0, 7, whole ("Function"));
    const int sendAs = whole ("SendAs");
    const bool pulse = upk::modIsPulse (function), sequencer = function == upk::kModSequencer;
    const bool notes = upk::modSendsNotes (function, sendAs);
    const juce::String ccs = c == 0 ? "CC 14 + 46" : "CC 15 + 47";

    if (function != x.function)
    {
        x.function = function;
        rewrite (*x.sendAs, [&]
        {
            x.sendAs->changeItemText (1, "Send " + (pulse ? juce::String (c == 0 ? "CC 85" : "CC 86") : ccs));
            x.sendAs->changeItemText (2, "Send notes");
            x.sendAs->changeItemText (3, "Send both");
        });
    }
    x.sends->setText (ccs);
    x.sendsTitle->setVisible (! (pulse || sequencer));
    x.sends->setVisible (! (pulse || sequencer));
    x.sendAs->setVisible (pulse || sequencer);
    x.outNote->setVisible (pulse && notes);
    x.resetNote->setVisible (sequencer);
    for (auto* m : { x.snap, x.scale, x.key }) m->setVisible (sequencer && notes);

    for (int k = 0; k < 4; ++k)
    {
        const auto name = juce::String::fromUTF8 (kModNames[function][k]);
        const bool unused = name == juce::String::fromUTF8 ("\xe2\x80\x93");
        names[(size_t) c][(size_t) k]->setText (name);
        values[(size_t) c][(size_t) k]->setText (unused ? juce::String()
            : modValue (function, k, proc.value (knobId (c, k)), notes, whole ("Snap"), whole ("Scale"), whole ("Key")));
        setDim (*knobs[(size_t) c][(size_t) k], unused);
        setDim (*names[(size_t) c][(size_t) k], unused);
        setDim (*values[(size_t) c][(size_t) k], unused);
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
        const auto i = (size_t) c;
        if (drums != nullptr)
        {
            auto& engine = drums->getEngine();
            const int hits = engine.hitCount (c);
            if (hits != lastHits[i]) { lastHits[i] = hits; flashTicks[i] = 4; }
            buttons[i]->setFlash (flashTicks[i] > 0);
            float points[upk::DrumEngine::kScopePoints];
            const int n = engine.scopeCopy (c, points);
            if (n != scopeCount[i] || hits != scopeHit[i])      // redraw only while the picture grows or is new
            {
                scopes[i]->setPoints (points, n);
                scopeCount[i] = n;
                scopeHit[i] = hits;
            }
        }
        else if (mod != nullptr)
        {
            auto& engine = mod->getEngine();
            const int count = engine.triggerCount (c);
            if (count != lastHits[i]) { lastHits[i] = count; flashTicks[i] = 4; }
            buttons[i]->setFlash (flashTicks[i] > 0 || engine.gateIsHigh (c));
            const int serial = engine.scopeSerial (c);
            if (serial != scopeCount[i])                        // the picture rolls on
            {
                float points[upk::ModEngine::kScopePoints];
                const int n = engine.scopeCopy (c, points);
                for (int p = 0; p < n; ++p) points[p] = points[p] * 2.0f - 1.0f;    // 0 at the bottom, full at the top
                scopes[i]->setPoints (points, n);
                scopeCount[i] = serial;
            }
        }
        if (flashTicks[i] > 0) --flashTicks[i];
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
