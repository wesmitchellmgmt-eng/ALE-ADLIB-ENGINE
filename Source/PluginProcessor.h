#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <array>
#include <atomic>
#include <vector>

class AleAdlibEngineAudioProcessor : public juce::AudioProcessor
{
public:
    enum Mode
    {
        modeAdlib = 0,
        modeBackReverb = 1,
        modeStutter = 2
    };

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

    // Control de grabacion / renderizado por modo (ADL / BRV / STT)
    void toggleRecording();
    bool isRecording() const noexcept { return recordingActive.load(); }
    bool hasRenderedTake() const noexcept { return lastExportFile.existsAsFile(); }
    juce::File getLastExportFile() const { return lastExportFile; }
    juce::String getStatusText() const;

    // Lectura segura para el osciloscopio HUD
    void copyScopeSamples (std::array<float, 96>& dest, float& rmsOut, bool& activeOut) const;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::File exportCapturedTake (int modeIndex);
    void renderModeBuffer (int modeIndex, const juce::AudioBuffer<float>& source, juce::AudioBuffer<float>& outBuf) const;

    double currentSampleRate = 44100.0;

    // Grabacion completa de la acapella para analizar y renderizar
    std::atomic<bool> recordingActive { false };
    int recordedMode = modeAdlib;
    int recordedSamples = 0;
    juce::AudioBuffer<float> recordBuffer;

    // Estado en vivo de escucha / ducking
    float envFast = 0.0f;
    float duckGain = 1.0f;
    float hpL = 0.0f, hpR = 0.0f;
    float lpL = 0.0f, lpR = 0.0f;

    // Ring buffer de monitor para UI
    mutable juce::CriticalSection scopeLock;
    std::array<float, 96> scopeRing {};
    int scopeWritePos = 0;
    std::atomic<float> liveRms { 0.0f };

    juce::File lastExportFile;
    mutable juce::CriticalSection statusLock;
    juce::String statusMessage { "READY // ARM REC BEFORE ACAPELLA" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AleAdlibEngineAudioProcessor)
};
