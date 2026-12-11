// Unofficial Peaks Mod: the MIDI effect (AU type aumi) for the modulation and trigger functions.
// MIDI notes are the module's triggers; its outputs leave as MIDI CC (and notes), see engine/include/upk/ModEngine.h.
#pragma once

#include <array>
#include <atomic>

#include <upk/ModEngine.h>

#include "Processor.h"

class ModProcessor final : public UpkProcessor
{
public:
    ModProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    const juce::String getName() const override { return "Unofficial Peaks Mod"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    upk::ModEngine& getEngine() { return engine; }

private:
    void stateRestored() override;
    void readControls();

    // each channel's controls, looked up once (nothing is looked up by name while playing)
    struct Controls
    {
        std::atomic<float>* function = nullptr;
        std::array<std::atomic<float>*, 4> knob {};
        std::atomic<float> *note = nullptr, *resetNote = nullptr, *sendAs = nullptr, *outNote = nullptr,
                           *snap = nullptr, *scale = nullptr, *key = nullptr, *button = nullptr;
    };
    std::array<Controls, 2> controls;
    std::atomic<float>* midiChannel = nullptr;

    upk::ModEngine engine;
    juce::MidiBuffer out;
    bool buttonWasDown[2] = { false, false };
    std::atomic<bool> ignoreButtons { false };  // after loading: a saved button is not a new press
    bool wasPlaying = false;
};
