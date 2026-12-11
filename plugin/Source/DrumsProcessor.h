// Unofficial Peaks: the instrument (AU type aumu). MIDI notes in, the drum voices out.
#pragma once

#include <atomic>
#include <vector>

#include <upk/DrumEngine.h>

#include "Processor.h"

class DrumsProcessor final : public UpkProcessor
{
public:
    DrumsProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Unofficial Peaks"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    upk::DrumEngine& getEngine() { return engine; }

private:
    void stateRestored() override;
    void readControls();

    upk::DrumEngine engine;
    std::vector<float> spare;                   // for a host that gives only one output
    bool buttonWasDown[2] = { false, false };
    std::atomic<bool> ignoreButtons { false };  // after loading: a saved button is not a new press
    bool wasBypassed = false;
};
