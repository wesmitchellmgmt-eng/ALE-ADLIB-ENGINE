#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include "PluginProcessor.h"

class AleAdlibEngineAudioProcessorEditor : public juce::AudioProcessorEditor,
                                          private juce::Timer
{
public:
    explicit AleAdlibEngineAudioProcessorEditor (AleAdlibEngineAudioProcessor&);
    ~AleAdlibEngineAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct DigitalLookAndFeel : public juce::LookAndFeel_V4
    {
        void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                              float sliderPosProportional, float rotaryStartAngle,
                              float rotaryEndAngle, juce::Slider& slider) override;

        void drawLabel (juce::Graphics& g, juce::Label& label) override;
    };

    struct KnobSlot
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void timerCallback() override;
    void configureKnob (KnobSlot& slot, const juce::String& title, const juce::String& paramId);
    void drawCornerBrackets (juce::Graphics& g, juce::Rectangle<float> bounds, float len, float thickness) const;
    void drawGridBackground (juce::Graphics& g, juce::Rectangle<int> area) const;
    void drawScopeMonitor (juce::Graphics& g, juce::Rectangle<int> area) const;

    AleAdlibEngineAudioProcessor& audioProcessor;
    DigitalLookAndFeel digitalLnF;

    KnobSlot adlibAmt, adlibPitch, sensDb, duckAmt;
    KnobSlot backRev, revLenMs;
    KnobSlot stutterAmt, stutterMs, stutterRep;

    std::array<float, 96> scopeHistory {};
    float pulsePhase = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AleAdlibEngineAudioProcessorEditor)
};
