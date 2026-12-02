#pragma once

#include "PluginProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <memory>
#include <vector>

// v1 editor: plain controls plus a live "mapping" readout that shows which
// periods drive the pitch, how they were scaled, and what is measured versus
// designed. The orbit-view UI replaces this layout later; the readout stays.
class EclipticAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                           private juce::Timer
{
public:
    explicit EclipticAudioProcessorEditor (EclipticAudioProcessor&);
    ~EclipticAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    void addChoice (const char* paramId);
    void addToggle (const char* paramId);
    void addSlider (const char* paramId);

    struct Row
    {
        std::unique_ptr<juce::Label> label;
        std::unique_ptr<juce::Component> control;
    };

    EclipticAudioProcessor& processor;
    juce::ComboBox presetBox;
    juce::Label presetLabel;
    juce::TextEditor readout;

    std::vector<Row> rows;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAttachments;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAttachments;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EclipticAudioProcessorEditor)
};
