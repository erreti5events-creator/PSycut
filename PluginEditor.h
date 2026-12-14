#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace theme
{
    inline const juce::Colour bg      { 0xff0b0d12 };
    inline const juce::Colour panel   { 0xff141822 };
    inline const juce::Colour panel2  { 0xff1c2230 };
    inline const juce::Colour line    { 0xff2b3347 };
    inline const juce::Colour text    { 0xffe8ebf4 };
    inline const juce::Colour dim     { 0xff8089a0 };
    inline const juce::Colour accent  { 0xff39ff9c };   // neon green
    inline const juce::Colour accent2 { 0xffb04dff };   // violet
    inline const juce::Colour warn    { 0xff4da6ff };   // blue
}

class PsyLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PsyLookAndFeel();
};

class PsyCutEditor : public juce::AudioProcessorEditor
{
public:
    explicit PsyCutEditor (PsyCutProcessor&);
    ~PsyCutEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void showPage (int index);

    PsyCutProcessor& proc;
    PsyLookAndFeel laf;           // must outlive the child components

    juce::TextButton tabMain { "CUT" }, tabMod { "MODULATION" }, tabSteps { "STEP SEQUENCER" };
    std::unique_ptr<juce::Component> pageMain, pageMod, pageSteps;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PsyCutEditor)
};
