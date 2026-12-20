#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace
{
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> layout;

    layout.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "mix", 1 }, "ADLIB MIX",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.35f));

    layout.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "delay", 1 }, "DELAY",
        juce::NormalisableRange<float>(40.0f, 650.0f, 0.1f), 230.0f, "ms"));

    layout.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "pitch", 1 }, "PITCH",
        juce::NormalisableRange<float>(0.5f, 2.0f, 0.001f), 1.0f, "x"));

    layout.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ "stutter", 1 }, "STUTTER",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f), 0.0f));

    layout.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ "enable", 1 }, "ADLIB ENGINE ON", true));

    return { layout.begin(), layout.end() };
}
} // namespace

ALEAudioProcessor::ALEAudioProcessor()
    : AudioProcessor(
          BusesProperties()
              .withInput("Input", juce::AudioChannelSet::stereo(), true)
              .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      params(*this, nullptr, "ALE_PARAMETERS", createParameterLayout())
{
}

void ALEAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;

    ringSize = juce::jmax(1024, static_cast<int>(currentSampleRate * 2.0));
    ringLeft.assign(static_cast<size_t>(ringSize), 0.0f);
    ringRight.assign(static_cast<size_t>(ringSize), 0.0f);
    writePosition = 0;

    echoBufferL.assign(static_cast<size_t>(ringSize), 0.0f);
    echoBufferR.assign(static_cast<size_t>(ringSize), 0.0f);
    echoWritePos = 0;

    for (auto& tap : taps)
        tap = {};

    activeTapIndex = 0;
    triggerCountdown = 0;

    auto hpCoeffs = juce::dsp::IIR::Coefficients<float>::makeHighPass(currentSampleRate, 140.0f);
    auto lpCoeffs = juce::dsp::IIR::Coefficients<float>::makeLowPass(currentSampleRate, 7500.0f);

    hpFilterL.coefficients = hpCoeffs;
    hpFilterR.coefficients = hpCoeffs;
    lpFilterL.coefficients = lpCoeffs;
    lpFilterR.coefficients = lpCoeffs;

    hpFilterL.reset();
    hpFilterR.reset();
    lpFilterL.reset();
    lpFilterR.reset();

    const double rampSec = 0.02;
    mixSmoothed.reset(currentSampleRate, rampSec);
    delayMsSmoothed.reset(currentSampleRate, rampSec);
    pitchSmoothed.reset(currentSampleRate, rampSec);
    stutterSmoothed.reset(currentSampleRate, rampSec);
    enableSmoothed.reset(currentSampleRate, 0.015);

    mixSmoothed.setCurrentAndTargetValue(params.getRawParameterValue("mix")->load());
    delayMsSmoothed.setCurrentAndTargetValue(params.getRawParameterValue("delay")->load());
    pitchSmoothed.setCurrentAndTargetValue(params.getRawParameterValue("pitch")->load());
    stutterSmoothed.setCurrentAndTargetValue(params.getRawParameterValue("stutter")->load());
    enableSmoothed.setCurrentAndTargetValue(params.getRawParameterValue("enable")->load() > 0.5f ? 1.0f : 0.0f);
}

void ALEAudioProcessor::releaseResources()
{
    ringLeft.clear();
    ringRight.clear();
    echoBufferL.clear();
    echoBufferR.clear();
}

bool ALEAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto input = layouts.getMainInputChannelSet();
    const auto output = layouts.getMainOutputChannelSet();

    return input == output &&
           (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo());
}

float ALEAudioProcessor::readRingInterpolated(const std::vector<float>& ring, double position) const noexcept
{
    double wrapped = std::fmod(position, static_cast<double>(ringSize));
    if (wrapped < 0.0)
        wrapped += static_cast<double>(ringSize);

    const int indexA = static_cast<int>(wrapped) % ringSize;
    const int indexB = (indexA + 1) % ringSize;
    const float frac = static_cast<float>(wrapped - static_cast<double>(indexA));

    return ring[static_cast<size_t>(indexA)] * (1.0f - frac) +
           ring[static_cast<size_t>(indexB)] * frac;
}

float ALEAudioProcessor::hannWindow(float phase01) noexcept
{
    const float clamped = juce::jlimit(0.0f, 1.0f, phase01);
    return 0.5f * (1.0f - std::cos(juce::MathConstants<float>::twoPi * clamped));
}

void ALEAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                     juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused(midiMessages);

    const int channels = buffer.getNumChannels();
    const int samples = buffer.getNumSamples();

    if (channels == 0 || ringSize < 2)
        return;

    mixSmoothed.setTargetValue(params.getRawParameterValue("mix")->load());
    delayMsSmoothed.setTargetValue(params.getRawParameterValue("delay")->load());
    pitchSmoothed.setTargetValue(params.getRawParameterValue("pitch")->load());
    stutterSmoothed.setTargetValue(params.getRawParameterValue("stutter")->load());
    enableSmoothed.setTargetValue(params.getRawParameterValue("enable")->load() > 0.5f ? 1.0f : 0.0f);

    const float feedback = 0.32f;

    for (int i = 0; i < samples; ++i)
    {
        const float inputL = buffer.getSample(0, i);
        const float inputR = channels > 1 ? buffer.getSample(1, i) : inputL;

        const float mix = mixSmoothed.getNextValue();
        const float delayMs = delayMsSmoothed.getNextValue();
        const float pitch = pitchSmoothed.getNextValue();
        const float stutter = stutterSmoothed.getNextValue();
        const float enabledGate = enableSmoothed.getNextValue();

        ringLeft[static_cast<size_t>(writePosition)] = inputL;
        ringRight[static_cast<size_t>(writePosition)] = inputR;

        const int delaySamples = juce::jlimit(
            64,
            ringSize - 1,
            static_cast<int>(currentSampleRate * static_cast<double>(delayMs) * 0.001));

        const bool stutterActive = stutter > 0.03f;
        const int chopLength = juce::jmax(
            static_cast<int>(currentSampleRate * 0.035),
            static_cast<int>(currentSampleRate * (0.24 - 0.19 * static_cast<double>(stutter))));

        if (triggerCountdown <= 0)
        {
            activeTapIndex = 1 - activeTapIndex;
            auto& tap = taps[static_cast<size_t>(activeTapIndex)];

            double startPos = static_cast<double>(writePosition) - static_cast<double>(delaySamples);
            if (startPos < 0.0)
                startPos += static_cast<double>(ringSize);

            tap.active = true;
            tap.readPos = startPos;
            tap.speed = static_cast<double>(pitch);
            tap.age = 0;
            tap.length = stutterActive ? chopLength : juce::jmax(delaySamples, static_cast<int>(currentSampleRate * 0.18));

            triggerCountdown = stutterActive ? chopLength : juce::jmax(1, tap.length / 2);
        }
        --triggerCountdown;

        float grainL = 0.0f;
        float grainR = 0.0f;

        for (auto& tap : taps)
        {
            if (!tap.active)
                continue;

            const float phase = static_cast<float>(tap.age) / static_cast<float>(juce::jmax(1, tap.length));
            const float win = stutterActive ? (phase < 0.08f ? phase / 0.08f : (phase > 0.92f ? (1.0f - phase) / 0.08f : 1.0f))
                                            : hannWindow(phase);

            grainL += readRingInterpolated(ringLeft, tap.readPos) * win;
            grainR += readRingInterpolated(ringRight, tap.readPos) * win;

            tap.readPos += tap.speed;
            ++tap.age;

            if (tap.age >= tap.length)
                tap.active = false;
        }

        const float echoOutL = readRingInterpolated(
            echoBufferL, static_cast<double>(echoWritePos) - static_cast<double>(delaySamples));
        const float echoOutR = readRingInterpolated(
            echoBufferR, static_cast<double>(echoWritePos) - static_cast<double>(delaySamples));

        const float echoInL = juce::jlimit(-2.0f, 2.0f, grainL + echoOutL * feedback);
        const float echoInR = juce::jlimit(-2.0f, 2.0f, grainR + echoOutR * feedback);

        echoBufferL[static_cast<size_t>(echoWritePos)] = echoInL;
        echoBufferR[static_cast<size_t>(echoWritePos)] = echoInR;

        float wetL = hpFilterL.processSample(lpFilterL.processSample(grainL * 0.65f + echoOutL * 0.55f));
        float wetR = hpFilterR.processSample(lpFilterR.processSample(grainR * 0.65f + echoOutR * 0.55f));

        const float wetAmount = mix * enabledGate;
        const float outL = inputL * (1.0f - wetAmount * 0.25f) + wetL * wetAmount;
        const float outR = inputR * (1.0f - wetAmount * 0.25f) + wetR * wetAmount;

        buffer.setSample(0, i, outL);
        if (channels > 1)
            buffer.setSample(1, i, outR);

        writePosition = (writePosition + 1) % ringSize;
        echoWritePos = (echoWritePos + 1) % ringSize;
    }
}

juce::AudioProcessorEditor* ALEAudioProcessor::createEditor()
{
    return new ALEAudioProcessorEditor(*this);
}

bool ALEAudioProcessor::hasEditor() const
{
    return true;
}

const juce::String ALEAudioProcessor::getName() const
{
    return "ALE ADLIB ENGINE";
}

bool ALEAudioProcessor::acceptsMidi() const
{
    return false;
}

bool ALEAudioProcessor::producesMidi() const
{
    return false;
}

bool ALEAudioProcessor::isMidiEffect() const
{
    return false;
}

double ALEAudioProcessor::getTailLengthSeconds() const
{
    return 2.0;
}

int ALEAudioProcessor::getNumPrograms()
{
    return 1;
}

int ALEAudioProcessor::getCurrentProgram()
{
    return 0;
}

void ALEAudioProcessor::setCurrentProgram(int index)
{
    juce::ignoreUnused(index);
}

const juce::String ALEAudioProcessor::getProgramName(int index)
{
    juce::ignoreUnused(index);
    return {};
}

void ALEAudioProcessor::changeProgramName(int index, const juce::String& newName)
{
    juce::ignoreUnused(index, newName);
}

void ALEAudioProcessor::getStateInformation(juce::MemoryBlock& destinationData)
{
    auto state = params.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destinationData);
}

void ALEAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml && xml->hasTagName(params.state.getType()))
        params.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ALEAudioProcessor();
}
