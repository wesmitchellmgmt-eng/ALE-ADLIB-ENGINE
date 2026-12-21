#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

class AleAdlibEngineAudioProcessor : public juce::AudioProcessor
{
public:
    AleAdlibEngineAudioProcessor();
    ~AleAdlibEngineAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    double currentSampleRate = 44100.0;

    juce::AudioBuffer<float> listenBuffer;
    int listenWritePos = 0;

    float envFast = 0.0f;
    float envSlow = 0.0f;
    float duckGain = 1.0f;
    int silenceCounter = 0;
    bool adlibArmed = false;

    bool adlibPlaying = false;
    double adlibReadPos = 0.0;
    int adlibSamplesLeft = 0;
    float adlibPan = 0.0f;

    juce::AudioBuffer<float> reverseBuffer;
    bool backRevActive = false;
    int backRevPos = 0;
    int backRevLength = 0;
    std::array<float, 6> revTaps { { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } };

    juce::AudioBuffer<float> stutterBuffer;
    bool stutterActive = false;
    int stutterLen = 0;
    int stutterPos = 0;
    int stutterRepeatsLeft = 0;
    int stutterCooldown = 0;

    float hpL = 0.0f, hpR = 0.0f;
    float lpL = 0.0f, lpR = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AleAdlibEngineAudioProcessor)
};
