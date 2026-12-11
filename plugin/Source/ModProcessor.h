// Unofficial Peaks Mod: the MIDI effect (AU type aumi) for the modulation functions.
// 0.1.0 (milestone 1) has the full control list and the window; it passes notes through. The functions arrive in
// milestone 2.
#pragma once

#include "Processor.h"

class ModProcessor final : public UpkProcessor
{
public:
    ModProcessor();

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Unofficial Peaks Mod"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }
};
