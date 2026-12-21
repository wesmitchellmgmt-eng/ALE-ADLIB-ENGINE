#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

AleAdlibEngineAudioProcessor::AleAdlibEngineAudioProcessor()
    : AudioProcessor (BusesProperties()
#if ! JucePlugin_IsMidiEffect
#if ! JucePlugin_IsSynth
                      .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
#endif
                      .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
#endif
                      ),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
}

AleAdlibEngineAudioProcessor::~AleAdlibEngineAudioProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout AleAdlibEngineAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "MIX_ADLIB", "Ad-Lib Mix", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.45f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "DELAY_MS", "Delay ms", juce::NormalisableRange<float> (60.0f, 650.0f, 1.0f), 240.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "FEEDBACK", "Feedback", juce::NormalisableRange<float> (0.0f, 0.85f, 0.01f), 0.35f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "GATE_DB", "Gate dB", juce::NormalisableRange<float> (-60.0f, -10.0f, 0.5f), -36.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "BW_COLOR", "B&N Color", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.70f));

    return { params.begin(), params.end() };
}

const juce::String AleAdlibEngineAudioProcessor::getName() const { return JucePlugin_Name; }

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

bool AleAdlibEngineAudioProcessor::isMidiEffect() const { return false; }
double AleAdlibEngineAudioProcessor::getTailLengthSeconds() const { return 1.0; }
int AleAdlibEngineAudioProcessor::getNumPrograms() { return 1; }
int AleAdlibEngineAudioProcessor::getCurrentProgram() { return 0; }
void AleAdlibEngineAudioProcessor::setCurrentProgram (int) {}
const juce::String AleAdlibEngineAudioProcessor::getProgramName (int) { return {}; }
void AleAdlibEngineAudioProcessor::changeProgramName (int, const juce::String&) {}

void AleAdlibEngineAudioProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    const int maxDelaySamples = static_cast<int> (currentSampleRate * 1.5) + 1;
    delayBuffer.setSize (2, maxDelaySamples);
    delayBuffer.clear();
    delayWritePos = 0;

    hpStateL = hpStateR = 0.0f;
    lpStateL = lpStateR = 0.0f;
    envFollower = 0.0f;
}

void AleAdlibEngineAudioProcessor::releaseResources()
{
    delayBuffer.setSize (0, 0);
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

    const int numChannels = buffer.getNumChannels();
    const int numSamples  = buffer.getNumSamples();
    if (numChannels == 0 || numSamples == 0)
        return;

    const float mixAdlib   = apvts.getRawParameterValue ("MIX_ADLIB")->load();
    const float delayMs    = apvts.getRawParameterValue ("DELAY_MS")->load();
    const float feedback   = apvts.getRawParameterValue ("FEEDBACK")->load();
    const float gateDb     = apvts.getRawParameterValue ("GATE_DB")->load();
    const float bwColor    = apvts.getRawParameterValue ("BW_COLOR")->load();

    const float gateLinear = juce::Decibels::decibelsToGain (gateDb);
    const int delayBufSize = delayBuffer.getNumSamples();
    const int delaySamples = std::clamp (static_cast<int> ((delayMs * 0.001f) * currentSampleRate),
                                         1, std::max (1, delayBufSize - 1));

    // Coeficientes sencillos de filtro pasa-banda para dar textura de ad-lib
    const float hpAlpha = 0.08f + bwColor * 0.12f;
    const float lpAlpha = 0.55f - bwColor * 0.32f;

    float* leftIn  = buffer.getWritePointer (0);
    float* rightIn = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;

    float* dLeft  = delayBuffer.getWritePointer (0);
    float* dRight = delayBuffer.getNumChannels() > 1 ? delayBuffer.getWritePointer (1) : dLeft;

    for (int i = 0; i < numSamples; ++i)
    {
        const float dryL = leftIn[i];
        const float dryR = rightIn != nullptr ? rightIn[i] : dryL;

        const float peak = std::max (std::abs (dryL), std::abs (dryR));
        envFollower = peak > envFollower ? (peak * 0.25f + envFollower * 0.75f)
                                         : (envFollower * 0.9995f);

        const float gatedL = envFollower >= gateLinear ? dryL : 0.0f;
        const float gatedR = envFollower >= gateLinear ? dryR : 0.0f;

        const int readPos = (delayWritePos - delaySamples + delayBufSize) % delayBufSize;
        const float wetReadL = dLeft[readPos];
        const float wetReadR = dRight[readPos];

        // Filtro HP + LP sobre la cola de ad-lib
        hpStateL += hpAlpha * (wetReadL - hpStateL);
        const float bandL = wetReadL - hpStateL;
        lpStateL += lpAlpha * (bandL - lpStateL);

        hpStateR += hpAlpha * (wetReadR - hpStateR);
        const float bandR = wetReadR - hpStateR;
        lpStateR += lpAlpha * (bandR - lpStateR);

        // Saturación suave tipo consola
        const float adlibL = std::tanh (lpStateL * (1.0f + bwColor * 1.4f));
        const float adlibR = std::tanh (lpStateR * (1.0f + bwColor * 1.4f));

        dLeft[delayWritePos]  = std::clamp (gatedL + adlibL * feedback, -2.0f, 2.0f);
        dRight[delayWritePos] = std::clamp (gatedR + adlibR * feedback, -2.0f, 2.0f);

        delayWritePos = (delayWritePos + 1) % delayBufSize;

        leftIn[i] = dryL + adlibL * mixAdlib;
        if (rightIn != nullptr)
            rightIn[i] = dryR + adlibR * mixAdlib;
    }
}

bool AleAdlibEngineAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* AleAdlibEngineAudioProcessor::createEditor()
{
    return new AleAdlibEngineAudioProcessorEditor (*this);
}

void AleAdlibEngineAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void AleAdlibEngineAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AleAdlibEngineAudioProcessor();
}
