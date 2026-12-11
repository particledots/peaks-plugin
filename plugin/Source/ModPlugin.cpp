#include "ModProcessor.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ModProcessor(); }
