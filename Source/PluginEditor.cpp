#include "PluginEditor.h"

#include "Parameters.h"

using namespace ecliptic;

namespace
{
    constexpr int kWidth      = 820;
    constexpr int kMargin     = 16;
    constexpr int kRowHeight  = 28;
    constexpr int kReadoutH   = 330;
    constexpr int kLabelWidth = 220;
}

EclipticAudioProcessorEditor::EclipticAudioProcessorEditor (EclipticAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    presetLabel.setText ("Preset", juce::dontSendNotification);
    addAndMakeVisible (presetLabel);

    for (int i = 0; i < processor.getNumPrograms(); ++i)
        presetBox.addItem (processor.getProgramName (i), i + 1);

    presetBox.setSelectedId (processor.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { processor.setCurrentProgram (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    readout.setMultiLine (true);
    readout.setReadOnly (true);
    readout.setCaretVisible (false);
    readout.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain));
    addAndMakeVisible (readout);

    addChoice (param::bodyA);
    addChoice (param::sourceA);
    addChoice (param::bodyB);
    addChoice (param::sourceB);
    addChoice (param::moonWeights);
    addChoice (param::periodSource);
    addChoice (param::pitchMode);
    addToggle (param::keyTranspose);
    addChoice (param::keysPlay);
    addSlider (param::octaveOffset);
    addToggle (param::inclination);
    addSlider (param::masterTune);
    addChoice (param::waveformA);
    addSlider (param::levelA);
    addChoice (param::waveformB);
    addSlider (param::levelB);
    addSlider (param::stereoSpread);
    addSlider (param::keplerDepth);
    addSlider (param::keplerTime);
    addChoice (param::keplerTarget);
    addToggle (param::atmosphereOn);
    addChoice (param::airOf);
    addSlider (param::distance);
    addChoice (param::levelMode);

    const auto height = kMargin * 3 + kRowHeight + kReadoutH + static_cast<int> (rows.size()) * kRowHeight + kMargin;
    setSize (kWidth, height);

    timerCallback();
    startTimerHz (10);
}

EclipticAudioProcessorEditor::~EclipticAudioProcessorEditor()
{
    stopTimer();
}

void EclipticAudioProcessorEditor::addChoice (const char* paramId)
{
    auto* param = dynamic_cast<juce::AudioParameterChoice*> (processor.getState().getParameter (paramId));
    jassert (param != nullptr);

    auto label = std::make_unique<juce::Label>();
    label->setText (param->getName (64), juce::dontSendNotification);

    auto box = std::make_unique<juce::ComboBox>();
    box->addItemList (param->choices, 1);   // items must exist before the attachment

    comboAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        processor.getState(), paramId, *box));

    addAndMakeVisible (*label);
    addAndMakeVisible (*box);
    rows.push_back ({ std::move (label), std::move (box) });
}

void EclipticAudioProcessorEditor::addToggle (const char* paramId)
{
    auto* param = processor.getState().getParameter (paramId);
    jassert (param != nullptr);

    auto label = std::make_unique<juce::Label>();
    label->setText (param->getName (64), juce::dontSendNotification);

    auto button = std::make_unique<juce::ToggleButton>();
    buttonAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.getState(), paramId, *button));

    addAndMakeVisible (*label);
    addAndMakeVisible (*button);
    rows.push_back ({ std::move (label), std::move (button) });
}

void EclipticAudioProcessorEditor::addSlider (const char* paramId)
{
    auto* param = processor.getState().getParameter (paramId);
    jassert (param != nullptr);

    auto label = std::make_unique<juce::Label>();
    label->setText (param->getName (64), juce::dontSendNotification);

    auto slider = std::make_unique<juce::Slider> (juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight);
    sliderAttachments.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        processor.getState(), paramId, *slider));

    addAndMakeVisible (*label);
    addAndMakeVisible (*slider);
    rows.push_back ({ std::move (label), std::move (slider) });
}

void EclipticAudioProcessorEditor::timerCallback()
{
    const auto text = processor.describeMapping();
    if (text != readout.getText())
        readout.setText (text, false);

    const auto selected = processor.getCurrentProgram() + 1;
    if (presetBox.getSelectedId() != selected)
        presetBox.setSelectedId (selected, juce::dontSendNotification);
}

void EclipticAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void EclipticAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (kMargin);

    auto presetRow = area.removeFromTop (kRowHeight);
    presetLabel.setBounds (presetRow.removeFromLeft (kLabelWidth));
    presetBox.setBounds (presetRow);

    area.removeFromTop (kMargin);
    readout.setBounds (area.removeFromTop (kReadoutH));
    area.removeFromTop (kMargin);

    for (auto& row : rows)
    {
        auto r = area.removeFromTop (kRowHeight);
        row.label->setBounds (r.removeFromLeft (kLabelWidth));
        row.control->setBounds (r.reduced (0, 2));
    }
}
