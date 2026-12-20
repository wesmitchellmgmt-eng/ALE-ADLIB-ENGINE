#include "PluginEditor.h"

ALEAudioProcessorEditor::ALEAudioProcessorEditor(ALEAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    configureKnob(mixKnob, "ADLIB MIX", "mix");
    configureKnob(delayKnob, "DELAY", "delay");
    configureKnob(pitchKnob, "PITCH", "pitch");
    configureKnob(stutterKnob, "STUTTER", "stutter");

    enableButton.setClickingTogglesState(true);
    enableButton.setColour(juce::TextButton::buttonColourId, juce::Colours::black);
    enableButton.setColour(juce::TextButton::buttonOnColourId, juce::Colours::white);
    enableButton.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    enableButton.setColour(juce::TextButton::textColourOnId, juce::Colours::black);
    addAndMakeVisible(enableButton);

    enableAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.params, "enable", enableButton);

    setSize(540, 290);
}

void ALEAudioProcessorEditor::configureKnob(KnobControl& knob,
                                            const juce::String& text,
                                            const juce::String& paramId)
{
    knob.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 76, 20);
    knob.slider.setColour(juce::Slider::rotarySliderFillColourId, juce::Colours::white);
    knob.slider.setColour(juce::Slider::rotarySliderOutlineColourId, juce::Colours::darkgrey);
    knob.slider.setColour(juce::Slider::thumbColourId, juce::Colours::white);
    knob.slider.setColour(juce::Slider::textBoxTextColourId, juce::Colours::white);
    knob.slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::white);
    addAndMakeVisible(knob.slider);

    knob.label.setText(text, juce::dontSendNotification);
    knob.label.setJustificationType(juce::Justification::centred);
    knob.label.setColour(juce::Label::textColourId, juce::Colours::white);
    knob.label.setFont(juce::Font(juce::FontOptions(12.0f).withStyle("Bold")));
    addAndMakeVisible(knob.label);

    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.params, paramId, knob.slider);
}

void ALEAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black);

    g.setColour(juce::Colours::white);
    g.drawRect(getLocalBounds().reduced(6), 2);

    g.setFont(juce::Font(juce::FontOptions(24.0f).withStyle("Bold")));
    g.drawText("ALE ADLIB ENGINE", 24, 18, getWidth() - 48, 30, juce::Justification::centredLeft);

    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    g.drawText("INTERNATIONAL RECORDS \xc2\xb7 VOCAL PROCESSING",
               24, 48, getWidth() - 48, 18, juce::Justification::centredLeft);

    g.drawHorizontalLine(76, 20.0f, static_cast<float>(getWidth() - 20));
}

void ALEAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(20);

    auto headerRow = area.removeFromTop(62);
    enableButton.setBounds(headerRow.removeFromRight(130).reduced(0, 12));

    area.removeFromTop(18);

    const int knobWidth = area.getWidth() / 4;
    KnobControl* knobs[4]{ &mixKnob, &delayKnob, &pitchKnob, &stutterKnob };

    for (int i = 0; i < 4; ++i)
    {
        auto slot = area.removeFromLeft(knobWidth).reduced(6);
        knobs[i]->label.setBounds(slot.removeFromTop(24));
        knobs[i]->slider.setBounds(slot);
    }
}
