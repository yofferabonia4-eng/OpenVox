#pragma once
#include "PluginProcessor.h"

class OpenVoxAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit OpenVoxAudioProcessorEditor (OpenVoxAudioProcessor&);
    ~OpenVoxAudioProcessorEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
    };
    struct Section
    {
        juce::String name;
        int row = 0;
        std::vector<std::unique_ptr<Knob>> knobs;
        juce::Rectangle<int> bounds;
    };

    OpenVoxAudioProcessor& proc;
    juce::LookAndFeel_V4 laf;
    std::vector<std::unique_ptr<Section>> sections;
    juce::ComboBox presetBox;
    juce::TextEditor promptBox;
    juce::TextButton buildButton { "Build" };
    juce::Label status;

    void runPrompt();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OpenVoxAudioProcessorEditor)
};
