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
    recordBuffer.setSize (2, 44100 * 180); // hasta ~3 min a 44.1k
    recordBuffer.clear();
}

AleAdlibEngineAudioProcessor::~AleAdlibEngineAudioProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout AleAdlibEngineAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // 0 = ADL, 1 = BRV, 2 = STT
    params.push_back (std::make_unique<juce::AudioParameterInt> ("MODE", "Mode", 0, 2, 0));

    // Modo 0: ADL (Ad-Libs)
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "ADL_MIX", "Mix", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.70f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "ADL_PITCH", "Pitch", juce::NormalisableRange<float> (-12.0f, 12.0f, 1.0f), 7.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "ADL_GATE", "Gate", juce::NormalisableRange<float> (-55.0f, -12.0f, 0.5f), -30.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "ADL_DUCK", "Duck", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.80f));

    // Modo 1: BRV (Back Reverb)
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "BRV_AMT", "Amount", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.75f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "BRV_LEN", "Length ms", juce::NormalisableRange<float> (150.0f, 1200.0f, 5.0f), 550.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "BRV_TONE", "Tone", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.50f));

    // Modo 2: STT (Stutter)
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "STT_AMT", "Amount", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.75f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "STT_SLICE", "Slice ms", juce::NormalisableRange<float> (35.0f, 240.0f, 1.0f), 95.0f));
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "STT_REP", "Repeats", juce::NormalisableRange<float> (2.0f, 12.0f, 1.0f), 6.0f));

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

    const int maxSamples = static_cast<int> (currentSampleRate * 180.0) + 1;
    if (recordBuffer.getNumSamples() < maxSamples)
        recordBuffer.setSize (2, maxSamples, false, true, false);

    envFast = 0.0f;
    duckGain = 1.0f;
    hpL = hpR = lpL = lpR = 0.0f;
}

void AleAdlibEngineAudioProcessor::releaseResources() {}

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

void AleAdlibEngineAudioProcessor::toggleRecording()
{
    if (! recordingActive.load())
    {
        recordedMode = static_cast<int> (apvts.getRawParameterValue ("MODE")->load());
        recordedSamples = 0;
        recordBuffer.clear();
        recordingActive.store (true);

        const char* tag = recordedMode == modeAdlib ? "ADL" : (recordedMode == modeBackReverb ? "BRV" : "STT");
        const juce::SpinLock::ScopedLockType lock (reinterpret_cast<juce::SpinLock&> (statusLock));
        statusMessage = "REC [" + juce::String (tag) + "] // PLAY ACAPELLA, THEN PRESS REC";
    }
    else
    {
        recordingActive.store (false);
        const int count = recordedSamples;
        const int modeToRender = recordedMode;

        if (count < static_cast<int> (currentSampleRate * 0.25))
        {
            const juce::SpinLock::ScopedLockType lock (reinterpret_cast<juce::SpinLock&> (statusLock));
            statusMessage = "TOO SHORT // RECORD FULL ACAPELLA TAKE";
            return;
        }

        juce::AudioBuffer<float> captured (2, count);
        captured.copyFrom (0, 0, recordBuffer, 0, 0, count);
        captured.copyFrom (1, 0, recordBuffer, 1, 0, count);

        juce::AudioBuffer<float> rendered;
        renderModeBuffer (modeToRender, captured, rendered);

        const juce::File outFile = exportCapturedTake (modeToRender);
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        if (auto* wav = fm.findFormatForFileExtension ("wav"))
        {
            if (auto stream = outFile.createOutputStream())
            {
                if (auto writer = std::unique_ptr<juce::AudioFormatWriter> (
                        wav->createWriterFor (stream.release(), currentSampleRate, 2, 24, {}, 0)))
                {
                    writer->writeFromAudioSampleBuffer (rendered, 0, rendered.getNumSamples());
                    lastExportFile = outFile;

                    const char* tag = modeToRender == modeAdlib ? "ADL" : (modeToRender == modeBackReverb ? "BRV" : "STT");
                    const juce::SpinLock::ScopedLockType lock (reinterpret_cast<juce::SpinLock&> (statusLock));
                    statusMessage = "EXPORTED [" + juce::String (tag) + "] -> " + outFile.getFileName();
                    return;
                }
            }
        }

        const juce::SpinLock::ScopedLockType lock (reinterpret_cast<juce::SpinLock&> (statusLock));
        statusMessage = "EXPORT FAILED // CHECK DOCUMENTS FOLDER";
    }
}

juce::File AleAdlibEngineAudioProcessor::exportCapturedTake (int modeIndex)
{
    const char* tag = modeIndex == modeAdlib ? "ADL" : (modeIndex == modeBackReverb ? "BRV" : "STT");
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("ALE ADLIB ENGINE")
                   .getChildFile ("Exports");
    dir.createDirectory();

    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S");
    return dir.getChildFile ("ALE_" + juce::String (tag) + "_" + stamp + ".wav");
}

void AleAdlibEngineAudioProcessor::renderModeBuffer (int modeIndex,
                                                     const juce::AudioBuffer<float>& source,
                                                     juce::AudioBuffer<float>& outBuf) const
{
    const int total = source.getNumSamples();
    outBuf.setSize (2, total);
    outBuf.clear();

    const float* srcL = source.getReadPointer (0);
    const float* srcR = source.getNumChannels() > 1 ? source.getReadPointer (1) : srcL;
    float* dstL = outBuf.getWritePointer (0);
    float* dstR = outBuf.getWritePointer (1);

    // Analisis de energia por ventanas (~40 ms) para seleccionar los mejores segmentos
    const int winSize = juce::jmax (256, static_cast<int> (currentSampleRate * 0.04));
    const int numWins = (total + winSize - 1) / winSize;
    std::vector<float> winEnergy (static_cast<size_t> (numWins), 0.0f);
    float maxEnergy = 1e-6f;

    for (int w = 0; w < numWins; ++w)
    {
        const int start = w * winSize;
        const int end = juce::jmin (total, start + winSize);
        float sum = 0.0f;
        for (int i = start; i < end; ++i)
        {
            const float m = 0.5f * (std::abs (srcL[i]) + std::abs (srcR[i]));
            sum += m * m;
        }
        const float rms = std::sqrt (sum / static_cast<float> (juce::jmax (1, end - start)));
        winEnergy[static_cast<size_t> (w)] = rms;
        maxEnergy = juce::jmax (maxEnergy, rms);
    }

    if (modeIndex == modeAdlib)
    {
        const float mixAmt = apvts.getRawParameterValue ("ADL_MIX")->load();
        const float pitchSemi = apvts.getRawParameterValue ("ADL_PITCH")->load();
        const float gateLin = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("ADL_GATE")->load());
        const float duckAmt = apvts.getRawParameterValue ("ADL_DUCK")->load();
        const double pitchRatio = std::pow (2.0, pitchSemi / 12.0);
        const int segLen = juce::jmin (total, static_cast<int> (currentSampleRate * 0.42));

        float lpStateL = 0.0f, lpStateR = 0.0f, hpStateL = 0.0f, hpStateR = 0.0f;
        float panToggle = -0.65f;

        for (int w = 1; w < numWins; ++w)
        {
            const float normE = winEnergy[static_cast<size_t> (w)] / maxEnergy;
            const bool isPeak = winEnergy[static_cast<size_t> (w)] > gateLin && normE > 0.35f;
            const bool isDrop = w + 1 < numWins && winEnergy[static_cast<size_t> (w + 1)] < winEnergy[static_cast<size_t> (w)] * 0.45f;

            if (! (isPeak && isDrop))
                continue;

            // Colocar la respuesta justo despues de la frase (por debajo de la voz principal)
            const int placeStart = juce::jmin (total - 1, (w + 1) * winSize);
            const int srcStart = juce::jmax (0, w * winSize - segLen / 2);
            const int copyLen = juce::jmin (segLen, total - placeStart);

            panToggle = -panToggle;
            const float panL = panToggle < 0.0f ? 1.0f : 0.42f;
            const float panR = panToggle > 0.0f ? 1.0f : 0.42f;

            for (int k = 0; k < copyLen; ++k)
            {
                const double rPos = static_cast<double> (srcStart) + static_cast<double> (k) * pitchRatio;
                const int i0 = juce::jlimit (0, total - 1, static_cast<int> (rPos));
                const int i1 = juce::jmin (total - 1, i0 + 1);
                const float frac = static_cast<float> (rPos - std::floor (rPos));

                const float sL = srcL[i0] * (1.0f - frac) + srcL[i1] * frac;
                const float sR = srcR[i0] * (1.0f - frac) + srcR[i1] * frac;

                const float fadeIn = juce::jmin (1.0f, static_cast<float> (k) / (currentSampleRate * 0.03f));
                const float fadeOut = juce::jmin (1.0f, static_cast<float> (copyLen - k) / static_cast<float> (currentSampleRate * 0.09));
                const float env = fadeIn * fadeOut;

                hpStateL += 0.08f * (sL - hpStateL);
                hpStateR += 0.08f * (sR - hpStateR);
                lpStateL += 0.32f * ((sL - hpStateL) - lpStateL);
                lpStateR += 0.32f * ((sR - hpStateR) - lpStateR);

                const float duck = 1.0f - duckAmt * 0.35f;
                dstL[placeStart + k] += lpStateL * env * panL * mixAmt * 1.4f * duck;
                dstR[placeStart + k] += lpStateR * env * panR * mixAmt * 1.4f * duck;
            }
        }
    }
    else if (modeIndex == modeBackReverb)
    {
        const float amt = apvts.getRawParameterValue ("BRV_AMT")->load();
        const float lenMs = apvts.getRawParameterValue ("BRV_LEN")->load();
        const float tone = apvts.getRawParameterValue ("BRV_TONE")->load();
        const int revLen = juce::jlimit (256, total, static_cast<int> ((lenMs * 0.001f) * currentSampleRate));

        float lpLState = 0.0f, lpRState = 0.0f;
        const float alpha = 0.08f + tone * 0.45f;

        for (int w = 1; w < numWins; ++w)
        {
            const float normE = winEnergy[static_cast<size_t> (w)] / maxEnergy;
            if (normE < 0.45f)
                continue;

            const int hitPos = w * winSize;
            const int startPos = juce::jmax (0, hitPos - revLen);

            for (int k = 0; k < hitPos - startPos; ++k)
            {
                const int srcIdx = juce::jlimit (0, total - 1, hitPos - 1 - k);
                const float ramp = static_cast<float> (k) / static_cast<float> (juce::jmax (1, hitPos - startPos));
                const float env = ramp * ramp;

                lpLState += alpha * (srcL[srcIdx] - lpLState);
                lpRState += alpha * (srcR[srcIdx] - lpRState);

                dstL[startPos + k] += lpLState * env * amt * 1.3f;
                dstR[startPos + k] += lpRState * env * amt * 1.3f;
            }
        }
    }
    else // modeStutter
    {
        const float amt = apvts.getRawParameterValue ("STT_AMT")->load();
        const float sliceMs = apvts.getRawParameterValue ("STT_SLICE")->load();
        const int repeats = static_cast<int> (apvts.getRawParameterValue ("STT_REP")->load());
        const int sliceLen = juce::jlimit (128, static_cast<int> (currentSampleRate * 0.25),
                                           static_cast<int> ((sliceMs * 0.001f) * currentSampleRate));

        for (int w = 0; w < numWins; ++w)
        {
            const float normE = winEnergy[static_cast<size_t> (w)] / maxEnergy;
            if (normE < 0.55f)
                continue;

            const int srcStart = w * winSize;
            int cursor = srcStart;

            for (int r = 0; r < repeats && cursor < total; ++r)
            {
                const float decay = 1.0f - (static_cast<float> (r) / static_cast<float> (juce::jmax (1, repeats)));
                for (int k = 0; k < sliceLen && cursor < total; ++k, ++cursor)
                {
                    const int sIdx = juce::jmin (total - 1, srcStart + k);
                    dstL[cursor] += srcL[sIdx] * decay * amt * 1.25f;
                    dstR[cursor] += srcR[sIdx] * decay * amt * 1.25f;
                }
            }
            w += 3; // evitar saturar todo el tema
        }
    }

    // Normalizacion suave para evitar clipping
    float peak = 0.001f;
    for (int i = 0; i < total; ++i)
        peak = juce::jmax (peak, juce::jmax (std::abs (dstL[i]), std::abs (dstR[i])));

    if (peak > 0.92f)
    {
        const float g = 0.92f / peak;
        outBuf.applyGain (g);
    }
}

void AleAdlibEngineAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numChannels = buffer.getNumChannels();
    const int numSamples  = buffer.getNumSamples();
    if (numChannels == 0 || numSamples == 0)
        return;

    const int mode = static_cast<int> (apvts.getRawParameterValue ("MODE")->load());
    const float gateLin = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("ADL_GATE")->load());
    const float duckAmt = apvts.getRawParameterValue ("ADL_DUCK")->load();

    float* leftIn  = buffer.getWritePointer (0);
    float* rightIn = numChannels > 1 ? buffer.getWritePointer (1) : nullptr;

    float sumSq = 0.0f;
    const bool isRec = recordingActive.load();

    for (int i = 0; i < numSamples; ++i)
    {
        const float dryL = leftIn[i];
        const float dryR = rightIn != nullptr ? rightIn[i] : dryL;
        const float mag = 0.5f * (std::abs (dryL) + std::abs (dryR));
        sumSq += mag * mag;

        if (isRec && recordedSamples < recordBuffer.getNumSamples())
        {
            recordBuffer.setSample (0, recordedSamples, dryL);
            recordBuffer.setSample (1, recordedSamples, dryR);
            ++recordedSamples;
        }

        envFast = mag > envFast ? (mag * 0.35f + envFast * 0.65f) : (envFast * 0.995f);
        const float targetDuck = envFast >= gateLin ? (1.0f - duckAmt * 0.25f) : 1.0f;
        duckGain += (targetDuck - duckGain) * 0.01f;

        // En modo ADL se aplica un ligero realce de escucha; en BRV/STT se deja limpia para grabar
        const float scale = (mode == modeAdlib) ? duckGain : 1.0f;
        leftIn[i] = dryL * scale;
        if (rightIn != nullptr)
            rightIn[i] = dryR * scale;

        {
            const juce::SpinLock::ScopedLockType lock (reinterpret_cast<juce::SpinLock&> (scopeLock));
            scopeRing[static_cast<size_t> (scopeWritePos)] = dryL;
            scopeWritePos = (scopeWritePos + 1) % static_cast<int> (scopeRing.size());
        }
    }

    liveRms.store (std::sqrt (sumSq / static_cast<float> (numSamples)));
}

void AleAdlibEngineAudioProcessor::copyScopeSamples (std::array<float, 96>& dest, float& rmsOut, bool& activeOut) const
{
    {
        const juce::SpinLock::ScopedLockType lock (reinterpret_cast<juce::SpinLock&> (scopeLock));
        for (size_t i = 0; i < dest.size(); ++i)
            dest[i] = scopeRing[(static_cast<size_t> (scopeWritePos) + i) % dest.size()];
    }
    rmsOut = liveRms.load();
    activeOut = recordingActive.load();
}

juce::String AleAdlibEngineAudioProcessor::getStatusText() const
{
    const juce::SpinLock::ScopedLockType lock (reinterpret_cast<juce::SpinLock&> (statusLock));
    return statusMessage;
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
