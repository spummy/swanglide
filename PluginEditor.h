#pragma once
#include "PluginProcessor.h"

class GlideChordEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GlideChordEditor (GlideChordProcessor&);
    ~GlideChordEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool) override;
    void mouseDown (const juce::MouseEvent&) override { grabKeyboardFocus(); }

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob { juce::Slider s; juce::Label l; std::unique_ptr<SA> a; };

    void timerCallback() override;
    void setQuality (int idx);

    GlideChordProcessor& proc;
    juce::TextButton rootBtns[12], qualBtns[gc::kNumChords], releaseBtn { "Release" };
    juce::Label chordLabel;
    std::array<Knob, 8> knobs;
    juce::ComboBox waveBox;
    juce::Label waveLabel;
    std::unique_ptr<CA> waveA;
    juce::ToggleButton latchBtn { "Latch" };
    std::unique_ptr<BA> latchA;
    int heldKey = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlideChordEditor)
};
