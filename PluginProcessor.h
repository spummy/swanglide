#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

class GlideChordProcessor : public juce::AudioProcessor
{
public:
    GlideChordProcessor();
    ~GlideChordProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Glide Chords"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // type 0 = play chord on root, 1 = release, 2 = quality changed (re-voice if playing)
    void pushCommand (int type, int root);

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<int> curRoot { -1 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void handle (int type, int root);

    struct Cmd { int type = 0, root = 0; };
    juce::AbstractFifo fifo { 64 };
    Cmd cmds[64];

    gc::Engine engine;
    int lastRoot = -1, lastQuality = -1, held = 0;
    bool active = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlideChordProcessor)
};
