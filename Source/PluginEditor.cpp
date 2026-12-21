#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

namespace
{
    juce::Font makeFont (float height, int styleFlags, float extraKerning)
    {
        juce::Font font (juce::FontOptions (height, styleFlags));
        font.setExtraKerningFactor (extraKerning);
        return font;
    }
}

void AleAdlibEngineAudioProcessorEditor::DigitalLookAndFeel::drawRotarySlider (
    juce::Graphics& g, int x, int y, int width, int height,
    float sliderPosProportional, float rotaryStartAngle,
    float rotaryEndAngle, juce::Slider& slider)
{
    auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (6.0f);
    const float radius = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f;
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
    const float pointerLen = coreR * 0.92f;
    pointer.addRectangle (-1.4f, -pointerLen, 2.8f, pointerLen * 0.78f);
    pointer.applyTransform (juce::AffineTransform::rotation (toAngle).translated (center.x, center.y));
    g.setColour (slider.isMouseOverOrDragging() ? juce::Colours::white : juce::Colour (0xffe8e8e8));
    g.fillPath (pointer);
}

void AleAdlibEngineAudioProcessorEditor::DigitalLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& label)
{
    g.fillAll (label.findColour (juce::Label::backgroundColourId));

    if (! label.isBeingEdited())
    {
        auto area = label.getLocalBounds().toFloat();
        g.setColour (label.findColour (juce::Label::textColourId));
        g.setFont (label.getFont());
        g.drawFittedText (label.getText(), area.toNearestInt(), label.getJustificationType(), 1);
    }
}

AleAdlibEngineAudioProcessorEditor::AleAdlibEngineAudioProcessorEditor (AleAdlibEngineAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setSize (840, 390);
    setLookAndFeel (&digitalLnF);

    configureKnob (adlibAmt,   "MIX",     "ADLIB_AMT");
    configureKnob (adlibPitch, "PITCH",   "ADLIB_PITCH");
    configureKnob (sensDb,     "GATE",    "SENS_DB");
    configureKnob (duckAmt,    "DUCK",    "DUCK_AMT");

    configureKnob (backRev,    "AMOUNT",  "BACK_REV");
    configureKnob (revLenMs,   "LENGTH",  "REV_LEN_MS");

    configureKnob (stutterAmt, "AMOUNT",  "STUTTER_AMT");
    configureKnob (stutterMs,  "SLICE",   "STUTTER_MS");
    configureKnob (stutterRep, "REPEATS", "STUTTER_REP");

    scopeHistory.fill (0.0f);
    startTimerHz (30);
}

AleAdlibEngineAudioProcessorEditor::~AleAdlibEngineAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AleAdlibEngineAudioProcessorEditor::configureKnob (KnobSlot& slot,
                                                      const juce::String& title,
                                                      const juce::String& paramId)
{
    slot.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slot.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 68, 20);
    slot.slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
    slot.slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff090909));
    slot.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0xff6e6e6e));
    slot.slider.setLookAndFeel (&digitalLnF);
    addAndMakeVisible (slot.slider);

    slot.label.setText (title, juce::dontSendNotification);
    slot.label.setJustificationType (juce::Justification::centred);
    slot.label.setColour (juce::Label::textColourId, juce::Colour (0xffd8d8d8));
    slot.label.setFont (makeFont (11.0f, juce::Font::bold, 0.14f));
    addAndMakeVisible (slot.label);

    slot.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        audioProcessor.apvts, paramId, slot.slider);
}

void AleAdlibEngineAudioProcessorEditor::timerCallback()
{
    pulsePhase += 0.14f;

    const float mixVal  = audioProcessor.apvts.getRawParameterValue ("ADLIB_AMT")->load();
    const float revVal  = audioProcessor.apvts.getRawParameterValue ("BACK_REV")->load();
    const float stutVal = audioProcessor.apvts.getRawParameterValue ("STUTTER_AMT")->load();
    const float energy  = std::clamp (mixVal * 0.45f + revVal * 0.35f + stutVal * 0.45f, 0.0f, 1.0f);

    const float wave = std::sin (pulsePhase) * 0.55f
                     + std::sin (pulsePhase * 2.7f + revVal * 3.0f) * 0.30f
                     + std::cos (pulsePhase * 6.0f) * stutVal * 0.25f;

    std::rotate (scopeHistory.begin(), scopeHistory.begin() + 1, scopeHistory.end());
    scopeHistory.back() = std::clamp (wave * energy, -1.0f, 1.0f);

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

void AleAdlibEngineAudioProcessorEditor::drawGridBackground (juce::Graphics& g, juce::Rectangle<int> area) const
{
    g.setColour (juce::Colour (0xff161616));
    const int step = 20;
    for (int x = area.getX(); x < area.getRight(); x += step)
        g.drawVerticalLine (x, (float) area.getY(), (float) area.getBottom());

    for (int y = area.getY(); y < area.getBottom(); y += step)
        g.drawHorizontalLine (y, (float) area.getX(), (float) area.getRight());
}

void AleAdlibEngineAudioProcessorEditor::drawScopeMonitor (juce::Graphics& g, juce::Rectangle<int> area) const
{
    g.setColour (juce::Colour (0xff050505));
    g.fillRect (area);

    g.setColour (juce::Colour (0xff2b2b2b));
    g.drawHorizontalLine (area.getCentreY(), (float) area.getX() + 6, (float) area.getRight() - 6);

    juce::Path trace;
    const float w = (float) (area.getWidth() - 16);
    const float h = (float) (area.getHeight() - 14) * 0.5f;
    const float baseX = (float) area.getX() + 8.0f;
    const float midY = (float) area.getCentreY();

    for (size_t i = 0; i < scopeHistory.size(); ++i)
    {
        const float px = baseX + (w * (float) i) / (float) (scopeHistory.size() - 1);
        const float py = midY - scopeHistory[i] * h;
        if (i == 0)
            trace.startNewSubPath (px, py);
        else
            trace.lineTo (px, py);
    }

    g.setColour (juce::Colours::white);
    g.strokePath (trace, juce::PathStrokeType (1.6f));
}

void AleAdlibEngineAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);
    drawGridBackground (g, getLocalBounds());

    auto outer = getLocalBounds().toFloat().reduced (10.0f);
    g.setColour (juce::Colour (0xff4a4a4a));
    g.drawRect (outer, 1.2f);
    drawCornerBrackets (g, outer.expanded (2.0f), 14.0f, 2.5f);

    auto header = juce::Rectangle<int> (22, 20, getWidth() - 44, 58);
    g.setColour (juce::Colour (0xff0c0c0c));
    g.fillRect (header);
    g.setColour (juce::Colour (0xff6e6e6e));
    g.drawRect (header.toFloat(), 1.0f);

    auto titleArea = header.removeFromLeft (430).reduced (16, 8);
    g.setColour (juce::Colours::white);
    g.setFont (makeFont (20.0f, juce::Font::bold, 0.18f));
    g.drawText ("ALE ADLIB ENGINE", titleArea.removeFromTop (24), juce::Justification::left);

    g.setColour (juce::Colour (0xff8e8e8e));
    g.setFont (makeFont (10.5f, juce::Font::plain, 0.16f));
    g.drawText ("VOCAL LISTEN // REVERSE TAIL // STUTTER MATRIX", titleArea, juce::Justification::left);

    auto scopeArea = header.reduced (8, 8);
    g.setColour (juce::Colour (0xff9e9e9e));
    g.drawRect (scopeArea.toFloat(), 1.0f);
    drawScopeMonitor (g, scopeArea.reduced (2));

    const int topY = 94;
    const int boxH = getHeight() - topY - 24;

    auto drawModule = [&] (int x, int w, const juce::String& code, const juce::String& title)
    {
        auto r = juce::Rectangle<float> ((float) x, (float) topY, (float) w, (float) boxH);
        g.setColour (juce::Colour (0xff090909));
        g.fillRect (r);
        g.setColour (juce::Colour (0xff484848));
        g.drawRect (r, 1.2f);
        drawCornerBrackets (g, r, 9.0f, 2.0f);

        auto bar = juce::Rectangle<int> (x, topY, w, 28);
        g.setColour (juce::Colours::white);
        g.fillRect (bar);

        g.setColour (juce::Colours::black);
        g.setFont (makeFont (11.5f, juce::Font::bold, 0.14f));
        g.drawText (code + "  " + title, bar.reduced (12, 0), juce::Justification::centredLeft);
    };

    drawModule (22,  364, "01", "AD-LIB");
    drawModule (398, 196, "02", "BACK REVERB");
    drawModule (606, 212, "03", "STUTTER");
}

void AleAdlibEngineAudioProcessorEditor::resized()
{
    const int topY = 128;
    const int boxH = getHeight() - topY - 32;

    auto layoutGroup = [&] (int x, int w, std::initializer_list<KnobSlot*> knobs)
    {
        const int n = static_cast<int> (knobs.size());
        const int colW = w / n;
        int idx = 0;
        for (auto* k : knobs)
        {
            juce::Rectangle<int> col (x + idx * colW + 6, topY + 8, colW - 12, boxH - 12);
            k->label.setBounds (col.removeFromTop (22));
            k->slider.setBounds (col);
            ++idx;
        }
    };

    layoutGroup (22,  364, { &adlibAmt, &adlibPitch, &sensDb, &duckAmt });
    layoutGroup (398, 196, { &backRev, &revLenMs });
    layoutGroup (606, 212, { &stutterAmt, &stutterMs, &stutterRep });
}
