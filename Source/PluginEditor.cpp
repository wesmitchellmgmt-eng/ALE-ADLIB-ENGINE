#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace
{
    juce::Font makeFont (float height, int styleFlags, float kerning = 0.08f)
    {
        juce::Font f (juce::FontOptions (height, styleFlags));
        f.setExtraKerningFactor (kerning);
        return f;
    }
}

void AleAdlibEngineAudioProcessorEditor::DigitalLookAndFeel::drawRotarySlider (
    juce::Graphics& g, int x, int y, int width, int height,
    float sliderPosProportional, float rotaryStartAngle,
    float rotaryEndAngle, juce::Slider&)
{
    auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (6.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto center = bounds.getCentre();
    const float toAngle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

    const int ticks = 17;
    for (int i = 0; i < ticks; ++i)
    {
        const float t = (float) i / (float) (ticks - 1);
        const float ang = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
        const bool active = t <= sliderPosProportional + 0.001f;
        const float innerR = radius * 0.86f;
        const float outerR = (i % 4 == 0) ? radius * 1.04f : radius * 0.96f;

        g.setColour (active ? juce::Colours::white : juce::Colour (0xff2b2b2b));
        g.drawLine (center.x + std::cos (ang - juce::MathConstants<float>::halfPi) * innerR,
                    center.y + std::sin (ang - juce::MathConstants<float>::halfPi) * innerR,
                    center.x + std::cos (ang - juce::MathConstants<float>::halfPi) * outerR,
                    center.y + std::sin (ang - juce::MathConstants<float>::halfPi) * outerR,
                    (i % 4 == 0) ? 1.6f : 1.0f);
    }

    const float ringR = radius * 0.70f;
    juce::Path baseArc;
    baseArc.addCentredArc (center.x, center.y, ringR, ringR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (juce::Colour (0xff262626));
    g.strokePath (baseArc, juce::PathStrokeType (2.2f));

    juce::Path activeArc;
    activeArc.addCentredArc (center.x, center.y, ringR, ringR, 0.0f, rotaryStartAngle, toAngle, true);
    g.setColour (juce::Colours::white);
    g.strokePath (activeArc, juce::PathStrokeType (3.2f));

    const float coreR = radius * 0.48f;
    g.setColour (juce::Colour (0xff0d0d0d));
    g.fillEllipse (center.x - coreR, center.y - coreR, coreR * 2.0f, coreR * 2.0f);
    g.setColour (juce::Colour (0xffd4d4d4));
    g.drawEllipse (center.x - coreR, center.y - coreR, coreR * 2.0f, coreR * 2.0f, 1.4f);

    juce::Path pointer;
    const float pointerLen = coreR * 0.85f;
    pointer.addRectangle (-1.4f, -pointerLen, 2.8f, pointerLen * 0.78f);
    pointer.applyTransform (juce::AffineTransform::rotation (toAngle).translated (center.x, center.y));
    g.setColour (juce::Colours::white);
    g.fillPath (pointer);
}

AleAdlibEngineAudioProcessorEditor::AleAdlibEngineAudioProcessorEditor (AleAdlibEngineAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setSize (820, 390);
    setLookAndFeel (&digitalLnF);

    auto setupTab = [&] (juce::TextButton& btn, int mode)
    {
        btn.setClickingTogglesState (false);
        btn.onClick = [this, mode] { setMode (mode); };
        addAndMakeVisible (btn);
    };

    setupTab (tabAdl, AleAdlibEngineAudioProcessor::modeAdlib);
    setupTab (tabBrv, AleAdlibEngineAudioProcessor::modeBackReverb);
    setupTab (tabStt, AleAdlibEngineAudioProcessor::modeStutter);

    recButton.onClick = [this]
    {
        audioProcessor.toggleRecording();
        repaint();
    };
    addAndMakeVisible (recButton);

    sendButton.onClick = [this]
    {
        if (! audioProcessor.hasRenderedTake())
            return;

        const auto file = audioProcessor.getLastExportFile();
        juce::SystemClipboard::copyTextToClipboard (file.getFullPathName());
        file.revealToUser();

        // Arrastre externo nativo para soltar directo en la Playlist de FL Studio
        juce::DragAndDropContainer::performExternalDragDropOfFiles (
            juce::StringArray { file.getFullPathName() }, false);
    };
    addAndMakeVisible (sendButton);

    configureKnob (adlMix,   "MIX",       "ADL_MIX");
    configureKnob (adlPitch, "PITCH",     "ADL_PITCH");
    configureKnob (adlGate,  "GATE",      "ADL_GATE");
    configureKnob (adlDuck,  "DUCK",      "ADL_DUCK");

    configureKnob (brvAmt,   "AMOUNT",    "BRV_AMT");
    configureKnob (brvLen,   "LENGTH MS", "BRV_LEN");
    configureKnob (brvTone,  "TONE",      "BRV_TONE");

    configureKnob (sttAmt,   "AMOUNT",    "STT_AMT");
    configureKnob (sttSlice, "SLICE MS",  "STT_SLICE");
    configureKnob (sttRep,   "REPEATS",   "STT_REP");

    updateModeVisibility();
    startTimerHz (20);
}

AleAdlibEngineAudioProcessorEditor::~AleAdlibEngineAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AleAdlibEngineAudioProcessorEditor::setMode (int modeIndex)
{
    if (auto* param = dynamic_cast<juce::AudioParameterInt*> (audioProcessor.apvts.getParameter ("MODE")))
        *param = juce::jlimit (0, 2, modeIndex);
    else if (auto* raw = audioProcessor.apvts.getRawParameterValue ("MODE"))
        raw->store (static_cast<float> (juce::jlimit (0, 2, modeIndex)));

    updateModeVisibility();
    repaint();
}

void AleAdlibEngineAudioProcessorEditor::updateModeVisibility()
{
    const int mode = static_cast<int> (audioProcessor.apvts.getRawParameterValue ("MODE")->load());

    const bool showAdl = (mode == AleAdlibEngineAudioProcessor::modeAdlib);
    const bool showBrv = (mode == AleAdlibEngineAudioProcessor::modeBackReverb);
    const bool showStt = (mode == AleAdlibEngineAudioProcessor::modeStutter);

    auto setSlotVisible = [] (KnobSlot& s, bool v)
    {
        s.slider.setVisible (v);
        s.label.setVisible (v);
    };

    setSlotVisible (adlMix, showAdl);
    setSlotVisible (adlPitch, showAdl);
    setSlotVisible (adlGate, showAdl);
    setSlotVisible (adlDuck, showAdl);

    setSlotVisible (brvAmt, showBrv);
    setSlotVisible (brvLen, showBrv);
    setSlotVisible (brvTone, showBrv);

    setSlotVisible (sttAmt, showStt);
    setSlotVisible (sttSlice, showStt);
    setSlotVisible (sttRep, showStt);

    auto styleTab = [] (juce::TextButton& b, bool active)
    {
        b.setColour (juce::TextButton::buttonColourId, active ? juce::Colours::white : juce::Colour (0xff101010));
        b.setColour (juce::TextButton::textColourOffId, active ? juce::Colours::black : juce::Colours::white);
    };

    styleTab (tabAdl, showAdl);
    styleTab (tabBrv, showBrv);
    styleTab (tabStt, showStt);

    sendButton.setEnabled (audioProcessor.hasRenderedTake());
}

void AleAdlibEngineAudioProcessorEditor::configureKnob (KnobSlot& slot,
                                                      const juce::String& title,
                                                      const juce::String& paramId)
{
    slot.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slot.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 20);
    slot.slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    slot.slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff090909));
    slot.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0xff6e6e6e));
    slot.slider.setLookAndFeel (&digitalLnF);
    addAndMakeVisible (slot.slider);

    slot.label.setText (title, juce::dontSendNotification);
    slot.label.setJustificationType (juce::Justification::centred);
    slot.label.setColour (juce::Label::textColourId, juce::Colour (0xffd8d8d8));
    slot.label.setFont (makeFont (11.5f, juce::Font::bold, 0.14f));
    addAndMakeVisible (slot.label);

    slot.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, paramId, slot.slider);
}

void AleAdlibEngineAudioProcessorEditor::timerCallback()
{
    audioProcessor.copyScopeSamples (scopeSamples, liveRms, isRecordingUi);

    recButton.setButtonText (isRecordingUi ? "STOP REC" : "REC");
    recButton.setColour (juce::TextButton::buttonColourId,
                         isRecordingUi ? juce::Colours::white : juce::Colour (0xff161616));
    recButton.setColour (juce::TextButton::textColourOffId,
                         isRecordingUi ? juce::Colours::black : juce::Colours::white);

    sendButton.setEnabled (audioProcessor.hasRenderedTake());
    updateModeVisibility();
    repaint();
}

void AleAdlibEngineAudioProcessorEditor::drawCornerBrackets (juce::Graphics& g,
                                                             juce::Rectangle<float> bounds,
                                                             float len,
                                                             float thickness) const
{
    g.setColour (juce::Colours::white);
    g.fillRect (bounds.getX(), bounds.getY(), len, thickness);
    g.fillRect (bounds.getX(), bounds.getY(), thickness, len);
    g.fillRect (bounds.getRight() - len, bounds.getY(), len, thickness);
    g.fillRect (bounds.getRight() - thickness, bounds.getY(), thickness, len);
    g.fillRect (bounds.getX(), bounds.getBottom() - thickness, len, thickness);
    g.fillRect (bounds.getX(), bounds.getBottom() - len, thickness, len);
    g.fillRect (bounds.getRight() - len, bounds.getBottom() - thickness, len, thickness);
    g.fillRect (bounds.getRight() - thickness, bounds.getBottom() - len, thickness, len);
}

void AleAdlibEngineAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);

    // Reticula sutil
    g.setColour (juce::Colour (0xff151515));
    for (int x = 0; x < getWidth(); x += 20)
        g.drawVerticalLine (x, 0.0f, (float) getHeight());
    for (int y = 0; y < getHeight(); y += 20)
        g.drawHorizontalLine (y, 0.0f, (float) getWidth());

    auto outer = getLocalBounds().toFloat().reduced (10.0f);
    g.setColour (juce::Colour (0xff484848));
    g.drawRect (outer, 1.2f);
    drawCornerBrackets (g, outer.expanded (2.0f), 14.0f, 2.5f);

    // Cabecera con titulo y monitor real
    auto header = juce::Rectangle<int> (22, 18, getWidth() - 44, 52);
    g.setColour (juce::Colour (0xff0c0c0c));
    g.fillRect (header);
    g.setColour (juce::Colour (0xff666666));
    g.drawRect (header.toFloat(), 1.0f);

    auto leftHead = header.removeFromLeft (410).reduced (14, 6);
    g.setColour (juce::Colours::white);
    g.setFont (makeFont (19.0f, juce::Font::bold, 0.16f));
    g.drawText ("ALE ADLIB ENGINE", leftHead.removeFromTop (22), juce::Justification::left);
    g.setColour (juce::Colour (0xff9c9c9c));
    g.setFont (makeFont (10.0f, juce::Font::plain, 0.12f));
    g.drawText (audioProcessor.getStatusText(), leftHead, juce::Justification::left);

    auto scope = header.reduced (8, 6);
    g.setColour (juce::Colour (0xff040404));
    g.fillRect (scope);
    g.setColour (juce::Colour (0xff8a8a8a));
    g.drawRect (scope.toFloat(), 1.0f);

    juce::Path trace;
    const float midY = (float) scope.getCentreY();
    const float amp = (float) (scope.getHeight() - 8) * 0.5f;
    for (size_t i = 0; i < scopeSamples.size(); ++i)
    {
        const float px = (float) scope.getX() + 4.0f + ((float) (scope.getWidth() - 8) * (float) i) / (float) (scopeSamples.size() - 1);
        const float py = midY - juce::jlimit (-1.0f, 1.0f, scopeSamples[i] * 2.5f) * amp;
        if (i == 0) trace.startNewSubPath (px, py);
        else trace.lineTo (px, py);
    }
    g.setColour (juce::Colours::white);
    g.strokePath (trace, juce::PathStrokeType (1.5f));

    // Panel activo de la seccion seleccionada
    const int mode = static_cast<int> (audioProcessor.apvts.getRawParameterValue ("MODE")->load());
    const char* title = mode == 0 ? "01 // AD-LIBS (AUTO-ANALYZE + DUCK)"
                      : (mode == 1 ? "02 // BACK REVERB (INVERSE TAIL)" : "03 // STUTTER (RHYTHMIC SLICES)");

    auto panel = juce::Rectangle<float> (22.0f, 124.0f, (float) getWidth() - 44.0f, (float) getHeight() - 146.0f);
    g.setColour (juce::Colour (0xff0a0a0a));
    g.fillRect (panel);
    g.setColour (juce::Colour (0xff4e4e4e));
    g.drawRect (panel, 1.2f);
    drawCornerBrackets (g, panel, 10.0f, 2.0f);

    auto bar = panel.removeFromTop (28.0f).toNearestInt();
    g.setColour (juce::Colours::white);
    g.fillRect (bar);
    g.setColour (juce::Colours::black);
    g.setFont (makeFont (12.0f, juce::Font::bold, 0.14f));
    g.drawText (title, bar.reduced (12, 0), juce::Justification::centredLeft);
}

void AleAdlibEngineAudioProcessorEditor::resized()
{
    // Fila superior: 3 casillas (ADL | BRV | STT) + REC + SEND FL
    const int topY = 80;
    const int h = 34;
    tabAdl.setBounds (22,  topY, 96, h);
    tabBrv.setBounds (126, topY, 96, h);
    tabStt.setBounds (230, topY, 96, h);

    recButton.setBounds  (getWidth() - 252, topY, 112, h);
    sendButton.setBounds (getWidth() - 132, topY, 110, h);

    auto layoutRow = [&] (std::initializer_list<KnobSlot*> slots)
    {
        auto area = juce::Rectangle<int> (36, 166, getWidth() - 72, getHeight() - 196);
        const int n = static_cast<int> (slots.size());
        const int colW = area.getWidth() / juce::jmax (1, n);
        int idx = 0;
        for (auto* s : slots)
        {
            juce::Rectangle<int> col (area.getX() + idx * colW + 10, area.getY(), colW - 20, area.getHeight());
            s->label.setBounds (col.removeFromTop (24));
            s->slider.setBounds (col);
            ++idx;
        }
    };

    layoutRow ({ &adlMix, &adlPitch, &adlGate, &adlDuck });
    layoutRow ({ &brvAmt, &brvLen, &brvTone });
    layoutRow ({ &sttAmt, &sttSlice, &sttRep });
}
