#include "PluginProcessor.h"
#include "PluginEditor.h"

AleAdlibEngineAudioProcessorEditor::AleAdlibEngineAudioProcessorEditor (AleAdlibEngineAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setSize (540, 260);

    configureKnob (mixKnob,      "AD-LIB",   "MIX_ADLIB");
    configureKnob (delayKnob,    "DELAY",    "DELAY_MS");
    configureKnob (feedbackKnob, "TAIL",     "FEEDBACK");
    configureKnob (gateKnob,     "GATE",     "GATE_DB");
    configureKnob (colorKnob,    "B&N",      "BW_COLOR");
}

AleAdlibEngineAudioProcessorEditor::~AleAdlibEngineAudioProcessorEditor() = default;

void AleAdlibEngineAudioProcessorEditor::configureKnob (KnobSlot& slot,
                                                      const juce::String& text,
                                                      const juce::String& paramId)
{
    slot.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slot.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 20);
    slot.slider.setColour (juce::Slider::rotarySliderFillColourId, juce::Colours::black);
    slot.slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colours::white);
    slot.slider.setColour (juce::Slider::thumbColourId, juce::Colours::black);
    slot.slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::black);
    slot.slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::white);
    slot.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::black);
    addAndMakeVisible (slot.slider);

    slot.label.setText (text, juce::dontSendNotification);
    slot.label.setJustificationType (juce::Justification::centred);
    slot.label.setColour (juce::Label::textColourId, juce::Colours::black);
    slot.label.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    addAndMakeVisible (slot.label);

    slot.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, paramId, slot.slider);
}

void AleAdlibEngineAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::white);

    auto bounds = getLocalBounds().toFloat().reduced (10.0f);
    g.setColour (juce::Colours::black);
    g.drawRect (bounds, 2.0f);

    auto header = getLocalBounds().removeFromTop (52);
    g.fillRect (header.reduced (10, 10));

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (19.0f, juce::Font::bold));
    g.drawFittedText ("ALE ADLIB ENGINE", header, juce::Justification::centred, 1);
}

void AleAdlibEngineAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    area.removeFromTop (48);

    const int count = 5;
    const int colWidth = area.getWidth() / count;

    KnobSlot* slots[count] = { &mixKnob, &delayKnob, &feedbackKnob, &gateKnob, &colorKnob };

    for (int i = 0; i < count; ++i)
    {
        auto col = area.removeFromLeft (colWidth).reduced (4);
        slots[i]->label.setBounds (col.removeFromTop (24));
        slots[i]->slider.setBounds (col);
    }
}
