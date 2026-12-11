#include "DrumsProcessor.h"

using upk::params::id;
using upk::params::knobId;

DrumsProcessor::DrumsProcessor()
    : UpkProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                    "UnofficialPeaks", upk::params::drumsLayout())
{
}

bool DrumsProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet().isDisabled()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void DrumsProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    spare.assign ((size_t) juce::jmax (1, samplesPerBlock), 0.0f);
    readControls();
    engine.prepare (sampleRate);
    setLatencySamples (engine.latencySamples());
}

void DrumsProcessor::reset() { engine.reset(); }

void DrumsProcessor::stateRestored() { ignoreButtons.store (true); }

void DrumsProcessor::readControls()
{
    engine.setSplit (value ("outputMode") > 0.5f);
    for (int c = 0; c < 2; ++c)
    {
        engine.setFunction (c, juce::roundToInt (value (id (c, "Function"))));
        for (int k = 0; k < 4; ++k) engine.setKnob (c, k, value (knobId (c, k)) * 0.01f);
        engine.setVelocityAmount (c, value (id (c, "Velocity")) * 0.01f);
        engine.setLevel (c, value (id (c, "Level")) * 0.01f);
    }
}

void DrumsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (wasBypassed) { engine.reset(); wasBypassed = false; }      // old tails do not come back after bypass
    readControls();

    // the on-screen (and automatable) trigger buttons
    const bool ignore = ignoreButtons.exchange (false);
    for (int c = 0; c < 2; ++c)
    {
        const bool down = value (id (c, "Button")) > 0.5f;
        if (down && ! buttonWasDown[c] && ! ignore) engine.trigger (c, 0, 127);
        buttonWasDown[c] = down;
    }

    // notes: one hit per note-on, on every channel whose trigger note it is; note-offs change nothing
    const int note[2] = { juce::roundToInt (value (id (0, "Note"))), juce::roundToInt (value (id (1, "Note"))) };
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (! m.isNoteOn()) continue;
        for (int c = 0; c < 2; ++c)
            if (m.getNoteNumber() == note[c])
                engine.trigger (c, juce::jlimit (0, juce::jmax (0, n - 1), meta.samplePosition), m.getVelocity());
    }
    midi.clear();

    if (buffer.getNumChannels() == 0 || n == 0) return;
    float* left = buffer.getWritePointer (0);
    if (buffer.getNumChannels() >= 2)
        engine.process (left, buffer.getWritePointer (1), n);
    else
    {
        for (int pos = 0; pos < n; pos += (int) spare.size())
        {
            const int len = juce::jmin (n - pos, (int) spare.size());
            engine.process (left + pos, spare.data(), len);
        }
    }
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, n);
}

void DrumsProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    buffer.clear();
    midi.clear();
    wasBypassed = true;
}
