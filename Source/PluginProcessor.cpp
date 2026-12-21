#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>
#ifndef NOMINMAX
#define NOMINMAX
#endif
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
        "ADLIB_AMT", "Ad-Lib", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.65f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "ADLIB_PITCH", "Pitch Semi", juce::NormalisableRange<float> (-12.0f, 12.0f, 1.0f), 7.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "SENS_DB", "Listen Gate", juce::NormalisableRange<float> (-55.0f, -12.0f, 0.5f), -32.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "DUCK_AMT", "Ducking", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.75f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "BACK_REV", "Back Rev", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.40f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "REV_LEN_MS", "Rev Len", juce::NormalisableRange<float> (120.0f, 900.0f, 5.0f), 420.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "STUTTER_AMT", "Stutter", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.45f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "STUTTER_MS", "Slice ms", juce::NormalisableRange<float> (35.0f, 220.0f, 1.0f), 90.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "STUTTER_REP", "Repeats", juce::NormalisableRange<float> (2.0f, 12.0f, 1.0f), 6.0f));

    return { params.begin(), params.end() };
}

const juce::String AleAdlibEngineAudioProcessor::getName() const { return JucePlugin_Name; }

bool AleAdlibEngineAudioProcessor::acceptsMidi() const { return false; }
bool AleAdlibEngineAudioProcessor::producesMidi() const { return false; }
bool AleAdlibEngineAudioProcessor::isMidiEffect() const { return false; }
double AleAdlibEngineAudioProcessor::getTailLengthSeconds() const { return 1.5; }
int AleAdlibEngineAudioProcessor::getNumPrograms() { return 1; }
int AleAdlibEngineAudioProcessor::getCurrentProgram() { return 0; }
void AleAdlibEngineAudioProcessor::setCurrentProgram (int) {}
const juce::String AleAdlibEngineAudioProcessor::getProgramName (int) { return {}; }
void AleAdlibEngineAudioProcessor::changeProgramName (int, const juce::String&) {}

void AleAdlibEngineAudioProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;

    const int listenSamples = static_cast<int> (currentSampleRate * 2.0) + 1;
    listenBuffer.setSize (2, listenSamples);
    listenBuffer.clear();
    listenWritePos = 0;

    const int maxRevSamples = static_cast<int> (currentSampleRate * 1.2) + 1;
    reverseBuffer.setSize (2, maxRevSamples);
    reverseBuffer.clear();

    const int maxStutterSamples = static_cast<int> (currentSampleRate * 0.35) + 1;
    stutterBuffer.setSize (2, maxStutterSamples);
    stutterBuffer.clear();

    envFast = envSlow = 0.0f;
    duckGain = 1.0f;
    silenceCounter = 0;
    adlibArmed = false;
    adlibPlaying = false;
    backRevActive = false;
    stutterActive = false;
    stutterCooldown = 0;
    hpL = hpR = lpL = lpR = 0.0f;
    revTaps.fill (0.0f);
}

void AleAdlibEngineAudioProcessor::releaseResources()
{
    listenBuffer.setSize (0, 0);
    reverseBuffer.setSize (0, 0);
    stutterBuffer.setSize (0, 0);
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

    const float adlibAmt    = apvts.getRawParameterValue ("ADLIB_AMT")->load();
    const float pitchSemi   = apvts.getRawParameterValue ("ADLIB_PITCH")->load();
    const float gateDb      = apvts.getRawParameterValue ("SENS_DB")->load();
    const float duckAmt     = apvts.getRawParameterValue ("DUCK_AMT")->load();
    const float backRevAmt  = apvts.getRawParameterValue ("BACK_REV")->load();
    const float revLenMs    = apvts.getRawParameterValue ("REV_LEN_MS")->load();
    const float stutterAmt  = apvts.getRawParameterValue ("STUTTER_AMT")->load();
    const float sliceMs     = apvts.getRawParameterValue ("STUTTER_MS")->load();
    const int   repeatsCfg  = static_cast<int> (apvts.getRawParameterValue ("STUTTER_REP")->load());

    const float gateLin = juce::Decibels::decibelsToGain (gateDb);
    const double pitchRatio = std::pow (2.0, pitchSemi / 12.0);

    const int listenSize = listenBuffer.getNumSamples();
    const int phraseWindow = std::min (listenSize - 1, static_cast<int> (currentSampleRate * 0.45));
    const int revTargetLen = std::clamp (static_cast<int> ((revLenMs * 0.001f) * currentSampleRate),
                                         200, reverseBuffer.getNumSamples() - 1);
    const int sliceTargetLen = std::clamp (static_cast<int> ((sliceMs * 0.001f) * currentSampleRate),
                                           120, stutterBuffer.getNumSamples() - 1);

    float* leftIn  = buffer.getWritePointer (0);
    float* rightIn = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;

    float* lBufL = listenBuffer.getWritePointer (0);
    float* lBufR = listenBuffer.getNumChannels() > 1 ? listenBuffer.getWritePointer (1) : lBufL;

    float* rBufL = reverseBuffer.getWritePointer (0);
    float* rBufR = reverseBuffer.getNumChannels() > 1 ? reverseBuffer.getWritePointer (1) : rBufL;

    float* sBufL = stutterBuffer.getWritePointer (0);
    float* sBufR = stutterBuffer.getNumChannels() > 1 ? stutterBuffer.getWritePointer (1) : sBufL;

    for (int i = 0; i < numSamples; ++i)
    {
        const float dryL = leftIn[i];
        const float dryR = rightIn != nullptr ? rightIn[i] : dryL;
        const float level = std::max (std::abs (dryL), std::abs (dryR));

        lBufL[listenWritePos] = dryL;
        lBufR[listenWritePos] = dryR;

        envFast = level > envFast ? (level * 0.35f + envFast * 0.65f) : (envFast * 0.996f);
        envSlow = level > envSlow ? (level * 0.05f + envSlow * 0.95f) : (envSlow * 0.9995f);

        const bool voiceActive = envFast >= gateLin;

        if (voiceActive)
        {
            adlibArmed = true;
            silenceCounter = 0;
        }
        else
        {
            ++silenceCounter;
        }

        const int releaseGap = static_cast<int> (currentSampleRate * 0.14);
        if (adlibArmed && ! voiceActive && silenceCounter >= releaseGap)
        {
            adlibArmed = false;
            adlibPlaying = true;
            adlibSamplesLeft = phraseWindow;
            adlibReadPos = static_cast<double> ((listenWritePos - phraseWindow + listenSize) % listenSize);
            adlibPan = (adlibPan >= 0.0f) ? -0.65f : 0.65f;

            if (backRevAmt > 0.01f)
            {
                backRevLength = revTargetLen;
                backRevPos = 0;
                backRevActive = true;
                for (int k = 0; k < backRevLength; ++k)
                {
                    const int srcIdx = (listenWritePos - 1 - k + listenSize * 2) % listenSize;
                    const float fade = static_cast<float> (k) / static_cast<float> (backRevLength);
                    rBufL[k] = lBufL[srcIdx] * fade;
                    rBufR[k] = lBufR[srcIdx] * fade;
                }
            }
        }

        if (stutterCooldown > 0)
            --stutterCooldown;

        if (! stutterActive && stutterCooldown == 0 && stutterAmt > 0.05f && level > gateLin * 2.2f)
        {
            stutterLen = sliceTargetLen;
            stutterPos = 0;
            stutterRepeatsLeft = repeatsCfg;
            stutterActive = true;
            stutterCooldown = static_cast<int> (currentSampleRate * 0.65);

            for (int k = 0; k < stutterLen; ++k)
            {
                const int srcIdx = (listenWritePos - stutterLen + k + listenSize * 2) % listenSize;
                sBufL[k] = lBufL[srcIdx];
                sBufR[k] = lBufR[srcIdx];
            }
        }

        const float targetDuck = voiceActive ? (1.0f - duckAmt * 0.72f) : 1.0f;
        duckGain += (targetDuck - duckGain) * 0.01f;

        float adlibL = 0.0f, adlibR = 0.0f;
        if (adlibPlaying && adlibSamplesLeft > 0)
        {
            const int idx0 = static_cast<int> (adlibReadPos) % listenSize;
            const int idx1 = (idx0 + 1) % listenSize;
            const float frac = static_cast<float> (adlibReadPos - std::floor (adlibReadPos));

            const float sL = lBufL[idx0] * (1.0f - frac) + lBufL[idx1] * frac;
            const float sR = lBufR[idx0] * (1.0f - frac) + lBufR[idx1] * frac;

            const float env = juce::jmin (1.0f, static_cast<float> (adlibSamplesLeft) / static_cast<float> (currentSampleRate * 0.06));
            const float panL = adlibPan < 0.0f ? 1.0f : (1.0f - adlibPan * 0.6f);
            const float panR = adlibPan > 0.0f ? 1.0f : (1.0f + adlibPan * 0.6f);

            adlibL = sL * env * panL;
            adlibR = sR * env * panR;

            adlibReadPos += pitchRatio;
            --adlibSamplesLeft;
            if (adlibSamplesLeft <= 0)
                adlibPlaying = false;
        }

        hpL += 0.09f * (adlibL - hpL);
        hpR += 0.09f * (adlibR - hpR);
        const float bandL = adlibL - hpL;
        const float bandR = adlibR - hpR;
        lpL += 0.35f * (bandL - lpL);
        lpR += 0.35f * (bandR - lpR);

        float revL = 0.0f, revR = 0.0f;
        if (backRevActive)
        {
            const float rawL = rBufL[backRevPos];
            const float rawR = rBufR[backRevPos];
            revTaps[5] = revTaps[4];
            revTaps[4] = revTaps[3];
            revTaps[3] = revTaps[2];
            revTaps[2] = revTaps[1];
            revTaps[1] = revTaps[0];
            revTaps[0] = 0.5f * (rawL + rawR) + 0.35f * revTaps[5];

            revL = (rawL * 0.65f + revTaps[2] * 0.35f) * backRevAmt;
            revR = (rawR * 0.65f + revTaps[4] * 0.35f) * backRevAmt;

            ++backRevPos;
            if (backRevPos >= backRevLength)
                backRevActive = false;
        }

        float stL = 0.0f, stR = 0.0f;
        if (stutterActive)
        {
            const float decay = static_cast<float> (stutterRepeatsLeft) / std::max (1, repeatsCfg);
            stL = sBufL[stutterPos] * decay * stutterAmt;
            stR = sBufR[stutterPos] * decay * stutterAmt;

            ++stutterPos;
            if (stutterPos >= stutterLen)
            {
                stutterPos = 0;
                --stutterRepeatsLeft;
                if (stutterRepeatsLeft <= 0)
                    stutterActive = false;
            }
        }

        const float wetL = (lpL * adlibAmt * 1.35f + revL + stL) * duckGain;
        const float wetR = (lpR * adlibAmt * 1.35f + revR + stR) * duckGain;

        leftIn[i] = std::tanh (dryL + wetL);
        if (rightIn != nullptr)
            rightIn[i] = std::tanh (dryR + wetR);

        listenWritePos = (listenWritePos + 1) % listenSize;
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
