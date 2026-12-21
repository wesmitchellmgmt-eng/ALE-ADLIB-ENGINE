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
    };

    struct KnobSlot
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void timerCallback() override;
    void setMode (int modeIndex);
    void updateModeVisibility();
    void configureKnob (KnobSlot& slot, const juce::String& title, const juce::String& paramId);
    void drawCornerBrackets (juce::Graphics& g, juce::Rectangle<float> bounds, float len, float thickness) const;

    AleAdlibEngineAudioProcessor& audioProcessor;
    DigitalLookAndFeel digitalLnF;

    // 3 casillas superiores para cambiar de seccion
    juce::TextButton tabAdl { "ADL" };
    juce::TextButton tabBrv { "BRV" };
    juce::TextButton tabStt { "STT" };

    // Botones de flujo de grabacion y envio a FL Studio
    juce::TextButton recButton  { "REC" };
    juce::TextButton sendButton { "SEND FL" };

    // Controles ADL
    KnobSlot adlMix, adlPitch, adlGate, adlDuck;
    // Controles BRV
    KnobSlot brvAmt, brvLen, brvTone;
    // Controles STT
    KnobSlot sttAmt, sttSlice, sttRep;

    std::array<float, 96> scopeSamples {};
    float liveRms = 0.0f;
    bool isRecordingUi = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AleAdlibEngineAudioProcessorEditor)
};
