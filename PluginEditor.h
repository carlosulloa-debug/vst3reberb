#pragma once
#include "PluginProcessor.h"
#include "VelvetLookAndFeel.h"

class VerbEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VerbEditor (VerbProcessor&);
    ~VerbEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };

    void addKnob (int index, const juce::String& paramId, const juce::String& name,
                  std::function<juce::String (double)> format);
    void timerCallback() override;

    void drawInset (juce::Graphics&, juce::Rectangle<float>, float radius = 14.f) const;
    void drawDecay (juce::Graphics&, juce::Rectangle<float>) const;
    void drawSat (juce::Graphics&, juce::Rectangle<float>) const;

    VerbProcessor& proc;
    VelvetLookAndFeel laf;
    std::array<Knob, 12> knobs;

    const juce::Rectangle<float> decayCard { 24.f, 24.f, 520.f, 170.f };
    const juce::Rectangle<float> satCard   { 564.f, 24.f, 212.f, 170.f };
    float level = 0.f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VerbEditor)
};
