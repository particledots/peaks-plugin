#include "DrumsProcessor.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DrumsProcessor(); }
