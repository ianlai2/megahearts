#include <juce_audio_processors/juce_audio_processors.h>
juce::AudioProcessor* buildDevice(int);
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){ return buildDevice(DEVICE_INDEX); }
