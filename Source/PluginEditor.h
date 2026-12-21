#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class AleAdlibEngineAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit AleAdlibEngineAudioProcessorEditor (AleAdlibEngineAudioProcessor&);
    ~AleAdlibEngineAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    AleAdlibEngineAudioProcessor& audioProcessor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AleAdlibEngineAudioProcessorEditor)
};
