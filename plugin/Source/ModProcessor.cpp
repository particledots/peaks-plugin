#include "ModProcessor.h"

using upk::params::id;
using upk::params::knobId;

namespace
{
    // the engine's outgoing MIDI, written into a MidiBuffer
    struct BufferSink : upk::MidiSink
    {
        explicit BufferSink (juce::MidiBuffer& b) : buffer (b) {}
        void cc (int offset, int channel, int number, int value) override
        {
            buffer.addEvent (juce::MidiMessage::controllerEvent (channel, number, value), offset);
        }
        void note (int offset, int channel, int pitch, int velocity) override
        {
            buffer.addEvent (velocity > 0 ? juce::MidiMessage::noteOn (channel, pitch, (juce::uint8) velocity)
                                          : juce::MidiMessage::noteOff (channel, pitch), offset);
        }
        juce::MidiBuffer& buffer;
    };
}

ModProcessor::ModProcessor()
    : UpkProcessor (BusesProperties(), "UnofficialPeaksMod", upk::params::modLayout())
{
    auto raw = [this] (const juce::String& paramId) { return apvts.getRawParameterValue (paramId); };
    midiChannel = raw ("midiChannel");
    for (int c = 0; c < 2; ++c)
    {
        auto& k = controls[(size_t) c];
        k.function = raw (id (c, "Function"));
        for (int i = 0; i < 4; ++i) k.knob[(size_t) i] = raw (knobId (c, i));
        k.note = raw (id (c, "Note"));
        k.resetNote = raw (id (c, "ResetNote"));
        k.sendAs = raw (id (c, "SendAs"));
        k.outNote = raw (id (c, "OutNote"));
        k.snap = raw (id (c, "Snap"));
        k.scale = raw (id (c, "Scale"));
        k.key = raw (id (c, "Key"));
        k.button = raw (id (c, "Button"));
    }
    out.ensureSize (1 << 16);
}

bool ModProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet().isDisabled() && layouts.getMainInputChannelSet().isDisabled();
}

void ModProcessor::readControls()
{
    auto whole = [] (const std::atomic<float>* v) { return juce::roundToInt (v->load()); };
    engine.setMidiChannel (whole (midiChannel));
    for (int c = 0; c < 2; ++c)
    {
        const auto& k = controls[(size_t) c];
        upk::ModSettings s;
        s.function = whole (k.function);
        for (size_t i = 0; i < 4; ++i) s.knob[i] = k.knob[i]->load() * 0.01f;
        s.note = whole (k.note) - 1;                // menu entry 0 is "Any"
        s.resetNote = whole (k.resetNote) - 1;      // menu entry 0 is "Off"
        s.sendAs = whole (k.sendAs);
        s.outNote = whole (k.outNote);
        s.snap = whole (k.snap);
        s.scale = whole (k.scale);
        s.key = whole (k.key);
        engine.setChannel (c, s);
    }
}

void ModProcessor::prepareToPlay (double sampleRate, int)
{
    readControls();
    engine.prepare (sampleRate);
    wasPlaying = false;
}

void ModProcessor::reset() { engine.reset(); }

void ModProcessor::stateRestored() { ignoreButtons.store (true); }

void ModProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const int n = buffer.getNumSamples();
    readControls();

    bool playing = wasPlaying;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            playing = position->getIsPlaying();
    if (playing && ! wasPlaying) engine.transportStarted();
    if (! playing && wasPlaying) engine.transportStopped();
    wasPlaying = playing;

    const bool ignore = ignoreButtons.exchange (false);
    for (int c = 0; c < 2; ++c)
    {
        const bool down = controls[(size_t) c].button->load() > 0.5f;
        if (down != buttonWasDown[c] && ! ignore) engine.button (c, down, 0);
        buttonWasDown[c] = down;
    }

    out.clear();
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int at = juce::jlimit (0, juce::jmax (0, n - 1), meta.samplePosition);
        bool taken = false;                         // a channel that sends notes uses up the notes that trigger it
        if (m.isNoteOn())       taken = engine.noteOn (m.getNoteNumber(), m.getVelocity(), m.getChannel(), at);
        else if (m.isNoteOff()) taken = engine.noteOff (m.getNoteNumber(), m.getChannel(), at);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.releaseAll (at);
        if (! taken) out.addEvent (meta.data, meta.numBytes, meta.samplePosition);
    }

    BufferSink sink (out);
    engine.process (n, sink);
    midi.clear();
    midi.addEvents (out, 0, -1, 0);
}

// Bypassed: what is on is switched off (once) and the notes pass straight through.
void ModProcessor::processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer& midi)
{
    BufferSink sink (midi);
    engine.bypass (sink);
}
