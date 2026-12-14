#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include "CutEngine.h"

class PsyCutProcessor : public juce::AudioProcessor
{
public:
    PsyCutProcessor();
    ~PsyCutProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "PsyCut"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- step sequencer pattern (thread safe, one atomic word per step) ----
    psycut::Step getStep (int index) const;
    void setStep (int index, const psycut::Step& s);
    void resetStepsToDefault();
    void clearSteps();
    void randomizeSteps();
    void rotateSteps (int direction);

    // ---- read by the editor for the playhead / LFO scopes ----
    std::atomic<bool>   uiPlaying { false };
    std::atomic<double> uiPos16 { 0.0 };        // absolute position in 16ths
    std::atomic<double> uiPhrasePos16 { 0.0 };  // position inside the phrase, in 16ths
    std::atomic<double> uiBpm { 120.0 };
    std::atomic<double> uiBar16 { 16.0 };

    juce::AudioProcessorValueTreeState apvts;

    static constexpr const char* kPhraseNames[] = { "1 bar", "2 bars", "4 bars", "8 bars" };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    psycut::Params readParams() const;
    float get (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void stepsChanged();

    static uint32_t packStep (const psycut::Step& s);
    static psycut::Step unpackStep (uint32_t w);

    std::array<std::atomic<uint32_t>, psycut::kMaxSteps> stepData;
    psycut::CutEngine engine;
    double freeRunPpq = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PsyCutProcessor)
};
