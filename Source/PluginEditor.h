#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class KnobLook : public juce::LookAndFeel_V4 {
public:
    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos,
                          float start, float end, juce::Slider&) override;
};

class EyesightAudioProcessorEditor : public juce::AudioProcessorEditor {
public:
    explicit EyesightAudioProcessorEditor(EyesightAudioProcessor&);
    ~EyesightAudioProcessorEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    struct Knob {
        juce::Slider slider; juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    EyesightAudioProcessor& proc;
    KnobLook look;
    std::vector<std::unique_ptr<Knob>> knobs;
    juce::ComboBox pickupBox, presetBox;
    juce::Label pickupLabel, presetLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> pickupAtt;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EyesightAudioProcessorEditor)
};
