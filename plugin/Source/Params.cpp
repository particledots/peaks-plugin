#include "Params.h"

namespace upk::params
{
namespace
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

    juce::ParameterID pid (const juce::String& s) { return { s, 1 }; }

    juce::String channelName (int ch, const char* what) { return juce::String (ch + 1) + " " + what; }

    void addChoice (Layout& l, const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (pid (id), name, items, def));
    }

    void addPercent (Layout& l, const juce::String& id, const juce::String& name, float def)
    {
        auto attributes = juce::AudioParameterFloatAttributes()
            .withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); })
            .withValueFromStringFunction ([] (const juce::String& s) { return s.getFloatValue(); });
        l.add (std::make_unique<juce::AudioParameterFloat> (pid (id), name, juce::NormalisableRange<float> (0.0f, 100.0f), def, attributes));
    }

    void addButton (Layout& l, int ch)
    {
        l.add (std::make_unique<juce::AudioParameterBool> (pid (id (ch, "Button")), channelName (ch, "Trigger button"), false));
    }

    juce::StringArray notes (const char* first = nullptr)
    {
        juce::StringArray s;
        if (first != nullptr) s.add (first);
        for (int n = 0; n < 128; ++n) s.add (noteName (n));
        return s;
    }
}

juce::String id (int channel, const char* what) { return "ch" + juce::String (channel + 1) + what; }
juce::String knobId (int channel, int knob) { return id (channel, "Knob") + juce::String (knob + 1); }

juce::String noteName (int note)
{
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[note % 12]) + juce::String (note / 12 - 2);
}

Layout drumsLayout()
{
    Layout l;
    addChoice (l, "outputMode", "Output", { "Mix", "Split" }, 0);
    for (int ch = 0; ch < 2; ++ch)
    {
        addChoice (l, id (ch, "Function"), channelName (ch, "Function"), { "Bass drum", "Snare drum", "Hi-hat", "FM drum" }, ch == 0 ? 0 : 1);
        for (int k = 0; k < 4; ++k)
            addPercent (l, knobId (ch, k), channelName (ch, "Knob ") + juce::String (k + 1), 50.0f);
        addChoice (l, id (ch, "Note"), channelName (ch, "Trigger note"), notes(), ch == 0 ? 36 : 38);
        addPercent (l, id (ch, "Velocity"), channelName (ch, "Velocity"), 50.0f);
        addPercent (l, id (ch, "Level"), channelName (ch, "Level"), 80.0f);
        addButton (l, ch);
    }
    return l;
}

Layout modLayout()
{
    juce::StringArray scales { "Off", "Major (Ionian)", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Aeolian (Natural Minor)",
                               "Locrian", "Harmonic Minor", "Melodic Minor", "Harmonic Major", "Hungarian Minor",
                               "Phrygian Dominant", "Double Harmonic (Byzantine)", "Neapolitan Minor", "Neapolitan Major",
                               "Enigmatic", "Major Pentatonic", "Minor Pentatonic", "Blues", "Hirajoshi", "In Sen", "Kumoi",
                               "Iwato", "Whole Tone", "Octatonic (Whole-Half)", "Octatonic (Half-Whole)", "Prometheus",
                               "Chromatic" };
    const float knobDefaults[2][4] = { { 55.0f, 10.0f, 50.0f, 50.0f }, { 10.0f, 40.0f, 50.0f, 45.0f } };

    Layout l;
    l.add (std::make_unique<juce::AudioParameterInt> (pid ("midiChannel"), "MIDI channel", 1, 16, 7));
    for (int ch = 0; ch < 2; ++ch)
    {
        addChoice (l, id (ch, "Function"), channelName (ch, "Function"),
                   { "Envelope (ADSR)", "Envelope (AD)", "LFO", "Tap LFO", "Bouncing ball", "Mini sequencer",
                     "Pulse shaper", "Pulse randomizer" }, ch == 0 ? (int) kLfo : (int) kAdsr);
        for (int k = 0; k < 4; ++k)
            addPercent (l, knobId (ch, k), channelName (ch, "Knob ") + juce::String (k + 1), knobDefaults[ch][k]);
        addChoice (l, id (ch, "Note"), channelName (ch, "Trigger note"), notes ("Any"), 0);
        addChoice (l, id (ch, "ResetNote"), channelName (ch, "Reset note"), notes ("Off"), 0);
        addChoice (l, id (ch, "SendAs"), channelName (ch, "Send as"), { "CC", "Note", "Both" }, 0);
        addChoice (l, id (ch, "OutNote"), channelName (ch, "Output note"), notes(), ch == 0 ? 36 : 38);
        addChoice (l, id (ch, "Snap"), channelName (ch, "Pitch Snap"), { "Off", "Semitones", "Steps" }, 0);
        addChoice (l, id (ch, "Scale"), channelName (ch, "Pitch Scale"), scales, 0);
        addChoice (l, id (ch, "Key"), channelName (ch, "Key"), { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0);
        addButton (l, ch);
    }
    return l;
}
}
