#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

class ALEAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit ALEAudioProcessorEditor(ALEAudioProcessor&);
    ~ALEAudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    ALEAudioProcessor& audioProcessor;

    struct KnobControl
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    KnobControl mixKnob;
    KnobControl delayKnob;
    KnobControl pitchKnob;
    KnobControl stutterKnob;

    juce::TextButton enableButton{ "ENGINE ON" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> enableAttachment;

    void configureKnob(KnobControl& knob, const juce::String& text, const juce::String& paramId);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ALEAudioProcessorEditor)
};
