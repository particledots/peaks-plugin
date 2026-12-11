// The complete list of controls of both plugins, for all milestones. After 0.1.0 nothing here is renamed, reordered,
// re-ranged or removed; new controls are only added at the end. UpkCheck holds a copy of the list and fails if it moves.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace upk::params
{
    // "ch1Function", "ch2Knob3", ...
    juce::String id (int channel, const char* what);
    juce::String knobId (int channel, int knob);

    // Note names as Logic shows them (60 = C3).
    juce::String noteName (int note);

    juce::AudioProcessorValueTreeState::ParameterLayout drumsLayout();
    juce::AudioProcessorValueTreeState::ParameterLayout modLayout();

    // Mod's function list, in the order of its menu.
    enum ModFunction { kAdsr = 0, kAd, kLfo, kTapLfo, kBall, kSequencer, kShaper, kRandomizer };
}
