// What both plugins share: no programs, saved state, the panel's zoom.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Params.h"

class UpkProcessor : public juce::AudioProcessor
{
public:
    static constexpr int kNumZooms = 6;
    static constexpr float kZooms[kNumZooms] = { 0.75f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f };

    UpkProcessor (const BusesProperties& buses, const char* stateName, juce::AudioProcessorValueTreeState::ParameterLayout layout);

    bool hasEditor() const override { return true; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& state() { return apvts; }
    int zoom() const;                    // index into kZooms
    void setZoom (int index);

    float value (const juce::String& id) const;      // a control's current value (any thread)

protected:
    // called after a saved state has been restored
    virtual void stateRestored() {}
    juce::AudioProcessorValueTreeState apvts;
};
