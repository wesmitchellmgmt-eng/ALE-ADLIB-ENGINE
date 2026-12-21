#include "PluginProcessor.h"
#include "PluginEditor.h"

AleAdlibEngineAudioProcessorEditor::AleAdlibEngineAudioProcessorEditor (AleAdlibEngineAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setSize (400, 300);
}

AleAdlibEngineAudioProcessorEditor::~AleAdlibEngineAudioProcessorEditor() = default;

void AleAdlibEngineAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (16.0f));
    g.drawFittedText ("ALE ADLIB ENGINE", getLocalBounds(), juce::Justification::centred, 1);
}

void AleAdlibEngineAudioProcessorEditor::resized()
{
}
