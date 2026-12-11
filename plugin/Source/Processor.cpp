#include "Processor.h"

UpkProcessor::UpkProcessor (const BusesProperties& buses, const char* stateName, juce::AudioProcessorValueTreeState::ParameterLayout layout)
    : AudioProcessor (buses), apvts (*this, nullptr, stateName, std::move (layout))
{
    apvts.state.setProperty ("zoom", 1, nullptr);
}

float UpkProcessor::value (const juce::String& id) const
{
    if (auto* v = apvts.getRawParameterValue (id)) return v->load();
    jassertfalse;
    return 0.0f;
}

int UpkProcessor::zoom() const
{
    return juce::jlimit (0, kNumZooms - 1, (int) apvts.state.getProperty ("zoom", 1));
}

void UpkProcessor::setZoom (int index)
{
    apvts.state.setProperty ("zoom", juce::jlimit (0, kNumZooms - 1, index), nullptr);
}

void UpkProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto copy = apvts.copyState();
    if (auto xml = copy.createXml())
    {
        xml->setAttribute ("pluginVersion", UPK_VERSION);
        copyXmlToBinary (*xml, destData);
    }
}

void UpkProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            stateRestored();
        }
}
