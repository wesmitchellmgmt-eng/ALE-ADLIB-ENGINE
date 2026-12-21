#include "PluginProcessor.h"
#include "PluginEditor.h"

AleAdlibEngineAudioProcessor::AleAdlibEngineAudioProcessor()
    : AudioProcessor (BusesProperties()
#if ! JucePlugin_IsMidiEffect
#if ! JucePlugin_IsSynth
                      .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
#endif
                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
#endif
                      )
{
}

AleAdlibEngineAudioProcessor::~AleAdlibEngineAudioProcessor() = default;

const juce::String AleAdlibEngineAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool AleAdlibEngineAudioProcessor::acceptsMidi() const
{
   #if JucePlugin_WantsMidiInput
    return true;
   #else
    return false;
   #endif
}

bool AleAdlibEngineAudioProcessor::producesMidi() const
{
   #if JucePlugin_ProducesMidiOutput
    return true;
   #else
    return false;
   #endif
}

bool AleAdlibEngineAudioProcessor::isMidiEffect() const
{
   #if JucePlugin_IsMidiEffect
    return true;
   #else
    return false;
   #endif
}

double AleAdlibEngineAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int AleAdlibEngineAudioProcessor::getNumPrograms()
{
    return 1;
}

int AleAdlibEngineAudioProcessor::getCurrentProgram()
{
    return 0;
}

void AleAdlibEngineAudioProcessor::setCurrentProgram (int)
{
}

const juce::String AleAdlibEngineAudioProcessor::getProgramName (int)
{
    return {};
}

void AleAdlibEngineAudioProcessor::changeProgramName (int, const juce::String&)
{
}

void AleAdlibEngineAudioProcessor::prepareToPlay (double, int)
{
}

void AleAdlibEngineAudioProcessor::releaseResources()
{
}

bool AleAdlibEngineAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

#if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
#endif

    return true;
}

void AleAdlibEngineAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    auto totalNumInputChannels  = getTotalNumInputChannels();
    auto totalNumOutputChannels = getTotalNumOutputChannels();

    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());
}

bool AleAdlibEngineAudioProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* AleAdlibEngineAudioProcessor::createEditor()
{
    return new AleAdlibEngineAudioProcessorEditor (*this);
}

void AleAdlibEngineAudioProcessor::getStateInformation (juce::MemoryBlock&)
{
}

void AleAdlibEngineAudioProcessor::setStateInformation (const void*, int)
{
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AleAdlibEngineAudioProcessor();
}
