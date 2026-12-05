#include "PluginEditor.h"

AeroSphereAIMasterAudioProcessorEditor::AeroSphereAIMasterAudioProcessorEditor(AeroSphereAIMasterAudioProcessor& p)
    : AudioProcessorEditor(&p), audioProcessor(p)
{
    modelLabel.setText("5 AI MASTERING MODELS", juce::dontSendNotification);
    modelLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible(modelLabel);

    aiModelBox.addItemList(AeroSphereAIMasterAudioProcessor::getAiMasterModelNames(), 1);
    addAndMakeVisible(aiModelBox);

    formatLabel.setText("OUTPUT FORMAT (7.1 SDDS / SPATIAL)", juce::dontSendNotification);
    formatLabel.setColour(juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible(formatLabel);

    formatBox.addItemList(AeroSphereAIMasterAudioProcessor::getOutputFormatList(), 1);
    addAndMakeVisible(formatBox);

    aiListenButton.onClick = [this]() { audioProcessor.triggerAiListenAndMaster(); };
    addAndMakeVisible(aiListenButton);

    aiStatusLabel.setText("AI Listener: Listening to song...", juce::dontSendNotification);
    aiStatusLabel.setColour(juce::Label::textColourId, juce::Colour(0xff7ee8fa));
    addAndMakeVisible(aiStatusLabel);

    auto makeKnob = [this](juce::Slider& s, juce::Label& l, const juce::String& title, const juce::String& suffix)
    {
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 78, 20);
        s.setTextValueSuffix(suffix);
        addAndMakeVisible(s);

        l.setText(title, juce::dontSendNotification);
        l.setJustificationType(juce::Justification::centred);
        l.setColour(juce::Label::textColourId, juce::Colours::white);
        addAndMakeVisible(l);
    };

    makeKnob(upLiftSlider, upLiftLabel, "UP LIFT", "%");
    makeKnob(budFillSlider, budFillLabel, "2-BUDS FILL", "%");
    makeKnob(leftThickSlider, leftThickLabel, "L-VOCAL BODY", "%");
    makeKnob(volTrimSlider, volTrimLabel, "SAFE TRIM", " dB");

    aiModelAttach = std::make_unique<ComboAttachment>(audioProcessor.apvts, "ai_model", aiModelBox);
    formatAttach = std::make_unique<ComboAttachment>(audioProcessor.apvts, "out_format", formatBox);

    upLiftAttach = std::make_unique<SliderAttachment>(audioProcessor.apvts, "up_lift", upLiftSlider);
    budFillAttach = std::make_unique<SliderAttachment>(audioProcessor.apvts, "bud_fill", budFillSlider);
    leftThickAttach = std::make_unique<SliderAttachment>(audioProcessor.apvts, "left_vocal_thick", leftThickSlider);
    volTrimAttach = std::make_unique<SliderAttachment>(audioProcessor.apvts, "vol_trim_db", volTrimSlider);

    setSize(580, 320);
    startTimerHz(8);
}

void AeroSphereAIMasterAudioProcessorEditor::timerCallback()
{
    const float rms = audioProcessor.getDetectedRmsDb();
    const float crest = audioProcessor.getDetectedCrestDb();
    const float lBias = audioProcessor.getDetectedLeftBiasDb();
    const int scans = audioProcessor.getAiScanCount();

    aiStatusLabel.setText(
        "AI Heard -> RMS: " + juce::String(rms, 1) + " dB | Crest: " + juce::String(crest, 1)
        + " dB | L/R: " + juce::String(lBias, 1) + " dB | Scans: " + juce::String(scans),
        juce::dontSendNotification);
}

void AeroSphereAIMasterAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff0d131a));
    g.setColour(juce::Colour(0xff182430));
    g.fillRect(0, 0, getWidth(), 44);

    g.setColour(juce::Colours::white);
    g.setFont(juce::Font(16.5f, juce::Font::bold));
    g.drawText("AEROSPHERE AI MASTER  |  5 AI MODELS  |  NO VOL KHICHI", 14, 0, getWidth() - 28, 44,
               juce::Justification::centredLeft);
}

void AeroSphereAIMasterAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(12);
    area.removeFromTop(42);

    auto topRow = area.removeFromTop(62);
    auto leftBox = topRow.removeFromLeft(topRow.getWidth() / 2).reduced(4);
    modelLabel.setBounds(leftBox.removeFromTop(20));
    aiModelBox.setBounds(leftBox);

    auto rightBox = topRow.reduced(4);
    formatLabel.setBounds(rightBox.removeFromTop(20));
    formatBox.setBounds(rightBox);

    auto statusRow = area.removeFromTop(34);
    aiListenButton.setBounds(statusRow.removeFromRight(155).reduced(2));
    aiStatusLabel.setBounds(statusRow.reduced(2));

    area.removeFromTop(6);
    const int colW = area.getWidth() / 4;
    juce::Slider* sliders[] = { &upLiftSlider, &budFillSlider, &leftThickSlider, &volTrimSlider };
    juce::Label* labels[] = { &upLiftLabel, &budFillLabel, &leftThickLabel, &volTrimLabel };

    for (int i = 0; i < 4; ++i)
    {
        auto col = area.removeFromLeft(colW).reduced(4);
        labels[i]->setBounds(col.removeFromTop(20));
        sliders[i]->setBounds(col);
    }
}
