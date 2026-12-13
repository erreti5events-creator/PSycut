#include "PluginProcessor.h"

using namespace juce;

namespace
{
    constexpr int kPhraseBars[]   = { 1, 2, 4, 8 };
    constexpr int kFillLen[]      = { 2, 4, 8, 16 };
    constexpr float kHoldSlice[]  = { 4.0f, 2.0f, 1.0f, 0.5f, 0.25f };

    std::unique_ptr<AudioParameterFloat> pct (const char* id, const char* name, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                                                      NormalisableRange<float> (0.0f, 100.0f, 0.1f), def,
                                                      AudioParameterFloatAttributes().withLabel ("%"));
    }
}

PsyCutProcessor::PsyCutProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
}

AudioProcessorValueTreeState::ParameterLayout PsyCutProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "phrase", 1 }, "Phrase",
                                                   StringArray { "1 bar", "2 bars", "4 bars", "8 bars" }, 2));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "blockMin", 1 }, "Block Min (16ths)", 1, 16, 2));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "blockMax", 1 }, "Block Max (16ths)", 1, 16, 8));
    l.add (pct ("cut", "Cut Amount", 50.0f));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "repeats", 1 }, "Max Repeats", 2, 16, 8));
    l.add (pct ("shuffle", "Shuffle", 30.0f));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "reach", 1 }, "Reach (16ths back)", 1, 32, 8));
    l.add (pct ("reverse", "Reverse", 10.0f));
    l.add (pct ("fillProb", "Fill Probability", 60.0f));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "fillLen", 1 }, "Fill Length",
                                                   StringArray { "1/8", "1/4", "1/2", "1 bar" }, 2));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "seed", 1 }, "Seed", 0, 9999, 1));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "hold", 1 }, "Hold (manual stutter)", false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "holdRate", 1 }, "Hold Rate",
                                                   StringArray { "1/4", "1/8", "1/16", "1/32", "1/64" }, 2));
    l.add (pct ("mix", "Mix", 100.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "fade", 1 }, "Declick (ms)",
                                                  NormalisableRange<float> (0.2f, 10.0f, 0.1f), 2.0f));
    return l;
}

psycut::Params PsyCutProcessor::readParams() const
{
    psycut::Params p;
    p.phraseBars = kPhraseBars[jlimit (0, 3, (int) get ("phrase"))];
    p.blockMin   = (int) get ("blockMin");
    p.blockMax   = (int) get ("blockMax");
    p.cutAmount  = get ("cut") * 0.01f;
    p.maxRepeats = (int) get ("repeats");
    p.shuffle    = get ("shuffle") * 0.01f;
    p.reach      = (int) get ("reach");
    p.reverse    = get ("reverse") * 0.01f;
    p.fillProb   = get ("fillProb") * 0.01f;
    p.fillLen    = kFillLen[jlimit (0, 3, (int) get ("fillLen"))];
    p.seed       = (int) get ("seed");
    p.hold       = get ("hold") > 0.5f;
    p.holdSlice  = kHoldSlice[jlimit (0, 4, (int) get ("holdRate"))];
    p.mix        = get ("mix") * 0.01f;
    p.fadeMs     = get ("fade");
    return p;
}

void PsyCutProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate, jmax (1, getMainBusNumInputChannels()));
    freeRunPpq = 0.0;
}

bool PsyCutProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& in  = layouts.getMainInputChannelSet();
    const auto& out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
}

void PsyCutProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numCh = jmin (2, buffer.getNumChannels());
    if (numCh < 1 || numSamples < 1) return;

    psycut::Timing t;
    bool haveHostPos = false;

    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto ppq = pos->getPpqPosition())
            {
                haveHostPos = true;
                t.playing = pos->getIsPlaying();
                t.ppq = *ppq;
            }
            if (auto bpm = pos->getBpm())
                t.bpm = *bpm;
            if (auto ts = pos->getTimeSignature())
            {
                t.sigNum = ts->numerator;
                t.sigDen = ts->denominator;
            }
        }
    }

    if (! haveHostPos)
    {
        t.playing = true;
        t.ppq = freeRunPpq;
        freeRunPpq += (double) numSamples / getSampleRate() * t.bpm / 60.0;
    }

    engine.process (buffer.getArrayOfWritePointers(), numSamples, t, readParams());
}

AudioProcessorEditor* PsyCutProcessor::createEditor()
{
    return new GenericAudioProcessorEditor (*this);
}

void PsyCutProcessor::getStateInformation (MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void PsyCutProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PsyCutProcessor();
}
