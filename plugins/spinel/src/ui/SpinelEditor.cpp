#include "plugin/PluginProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>

namespace spinel
{

juce::AudioProcessorEditor* SpinelProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor (*this);
}

} // namespace spinel
