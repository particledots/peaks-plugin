#include "ModProcessor.h"

ModProcessor::ModProcessor()
    : UpkProcessor (BusesProperties(), "UnofficialPeaksMod", upk::params::modLayout())
{
}

bool ModProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet().isDisabled() && layouts.getMainInputChannelSet().isDisabled();
}
