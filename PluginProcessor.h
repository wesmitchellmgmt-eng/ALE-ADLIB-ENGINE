#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>

class ALEAudioProcessor : public juce::AudioProcessor
{
public:
    ALEAudioProcessor();

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>& buffer,
                      juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;

    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;

    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destinationData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState params;

private:
    struct GrainTap
    {
        bool active = false;
        double readPos = 0.0;
        double speed = 1.0;
        int age = 0;
        int length = 1;
    };

    float readRingInterpolated(const std::vector<float>& ring, double position) const noexcept;
    static float hannWindow(float phase01) noexcept;

    double currentSampleRate = 44100.0;

    int ringSize = 1;
    int writePosition = 0;

    std::vector<float> ringLeft;
    std::vector<float> ringRight;

    // Doble grano para transiciones suaves en pitch/stutter
    std::array<GrainTap, 2> taps;
    int activeTapIndex = 0;
    int triggerCountdown = 0;

    // Respuesta/eco vocal suave en estéreo
    std::vector<float> echoBufferL;
    std::vector<float> echoBufferR;
    int echoWritePos = 0;

    // Filtrado ligero con juce::dsp para limpiar el retorno vocal
    juce::dsp::IIR::Filter<float> hpFilterL;
    juce::dsp::IIR::Filter<float> hpFilterR;
    juce::dsp::IIR::Filter<float> lpFilterL;
    juce::dsp::IIR::Filter<float> lpFilterR;

    // Suavizado de automatización
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> mixSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> delayMsSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> pitchSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> stutterSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> enableSmoothed;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ALEAudioProcessor)
};
