#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
    constexpr int   kPhraseBars[] = { 1, 2, 4, 8 };
    constexpr int   kFillLen[]    = { 2, 4, 8, 16 };
    constexpr float kHoldSlice[]  = { 4.0f, 2.0f, 1.0f, 0.5f, 0.25f };
    constexpr float kStepLen[]    = { 0.5f, 1.0f, 2.0f, 4.0f };

    std::unique_ptr<AudioParameterFloat> pct (const String& id, const String& name, float def, bool bipolar = false)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                                                      NormalisableRange<float> (bipolar ? -100.0f : 0.0f, 100.0f, 0.1f), def,
                                                      AudioParameterFloatAttributes().withLabel ("%"));
    }
    std::unique_ptr<AudioParameterInt> ip (const String& id, const String& name, int lo, int hi, int def)
    {
        return std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def);
    }
    std::unique_ptr<AudioParameterChoice> ch (const String& id, const String& name, const StringArray& items, int def)
    {
        return std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def);
    }
}

PsyCutProcessor::PsyCutProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto& s : stepData) s.store (0);
    resetStepsToDefault();
}

AudioProcessorValueTreeState::ParameterLayout PsyCutProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;

    // structure
    l.add (ch ("phrase", "Phrase", StringArray { "1 bar", "2 bars", "4 bars", "8 bars" }, 2));
    l.add (ch ("algo", "Algorithm", StringArray { "Uniform", "Groove", "Euclidean", "Escalate", "Mirror" }, 0));
    l.add (ch ("seqMode", "Source", StringArray { "Random", "Steps", "Steps + Random" }, 0));
    l.add (ip ("seed", "Seed", 0, 9999, 1));
    l.add (ip ("euclidHits", "Euclid Hits", 1, 16, 5));
    l.add (ip ("euclidRot", "Euclid Rotate", 0, 15, 0));

    // cuts
    l.add (ip ("blockMin", "Block Min", 1, 16, 2));
    l.add (ip ("blockMax", "Block Max", 1, 16, 8));
    l.add (pct ("cut", "Cut Amount", 50.0f));
    l.add (ip ("repeats", "Max Repeats", 2, 16, 8));
    l.add (pct ("shuffle", "Shuffle", 30.0f));
    l.add (ip ("reach", "Reach", 1, 32, 8));
    l.add (pct ("reverse", "Reverse", 10.0f));

    // fill / hold / out
    l.add (pct ("fillProb", "Fill Prob", 60.0f));
    l.add (ch ("fillLen", "Fill Length", StringArray { "1/8", "1/4", "1/2", "1 bar" }, 2));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "hold", 1 }, "Hold", false));
    l.add (ch ("holdRate", "Hold Rate", StringArray { "1/4", "1/8", "1/16", "1/32", "1/64" }, 2));
    l.add (pct ("mix", "Mix", 100.0f));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "fade", 1 }, "Declick",
                                                  NormalisableRange<float> (0.2f, 10.0f, 0.1f), 2.0f,
                                                  AudioParameterFloatAttributes().withLabel ("ms")));

    // step sequencer settings
    l.add (ip ("stepCount", "Steps", 1, 32, 16));
    l.add (ch ("stepRes", "Step Size", StringArray { "1/32", "1/16", "1/8", "1/4" }, 1));

    // LFOs
    for (int i = 1; i <= psycut::kNumLfos; ++i)
    {
        const String n (i), pre = "lfo" + n;
        l.add (ch (pre + "dest", "LFO" + n + " Target",
                   StringArray { "Off", "Cut Amount", "Shuffle", "Reverse", "Max Repeats", "Block Size", "Fill Prob", "Mix", "Reach" }, 0));
        l.add (ch (pre + "shape", "LFO" + n + " Shape",
                   StringArray { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Sample & Hold", "Smooth Random", "Drift" }, 0));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { pre + "sync", 1 }, "LFO" + n + " Sync", true));
        l.add (ch (pre + "rate", "LFO" + n + " Rate",
                   StringArray { "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" }, 3));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { pre + "hz", 1 }, "LFO" + n + " Hz",
                                                      NormalisableRange<float> (0.05f, 20.0f, 0.01f, 0.4f), 1.0f,
                                                      AudioParameterFloatAttributes().withLabel ("Hz")));
        l.add (pct (pre + "phase", "LFO" + n + " Phase", 0.0f));
        l.add (pct (pre + "depth", "LFO" + n + " Depth", 0.0f, true));
    }
    return l;
}

psycut::Params PsyCutProcessor::readParams() const
{
    psycut::Params p;
    p.phraseBars = kPhraseBars[jlimit (0, 3, (int) get ("phrase"))];
    p.algo       = (int) get ("algo");
    p.seqMode    = (int) get ("seqMode");
    p.seed       = (int) get ("seed");
    p.euclidHits = (int) get ("euclidHits");
    p.euclidRot  = (int) get ("euclidRot");
    p.blockMin   = (int) get ("blockMin");
    p.blockMax   = (int) get ("blockMax");
    p.cutAmount  = get ("cut") * 0.01f;
    p.maxRepeats = (int) get ("repeats");
    p.shuffle    = get ("shuffle") * 0.01f;
    p.reach      = (int) get ("reach");
    p.reverse    = get ("reverse") * 0.01f;
    p.fillProb   = get ("fillProb") * 0.01f;
    p.fillLen    = kFillLen[jlimit (0, 3, (int) get ("fillLen"))];
    p.hold       = get ("hold") > 0.5f;
    p.holdSlice  = kHoldSlice[jlimit (0, 4, (int) get ("holdRate"))];
    p.mix        = get ("mix") * 0.01f;
    p.fadeMs     = get ("fade");
    p.stepCount  = (int) get ("stepCount");
    p.stepLen16  = kStepLen[jlimit (0, 3, (int) get ("stepRes"))];

    for (int i = 0; i < psycut::kNumLfos; ++i)
    {
        const String pre = "lfo" + String (i + 1);
        auto& L = p.lfo[i];
        L.dest    = (int) get (pre + "dest");
        L.shape   = (int) get (pre + "shape");
        L.sync    = get (pre + "sync") > 0.5f;
        L.rateIdx = (int) get (pre + "rate");
        L.freqHz  = get (pre + "hz");
        L.phase   = get (pre + "phase") * 0.01f;
        L.depth   = get (pre + "depth") * 0.01f;
    }
    for (int i = 0; i < psycut::kMaxSteps; ++i)
        p.steps[i] = unpackStep (stepData[(size_t) i].load());
    return p;
}

// ---------------------------------------------------------------------------------
// step data
// ---------------------------------------------------------------------------------
uint32_t PsyCutProcessor::packStep (const psycut::Step& s)
{
    return ((uint32_t) s.type & 3u)
         | (((uint32_t) s.repeats & 31u) << 2)
         | (((uint32_t) s.back & 31u) << 7)
         | ((s.reverse ? 1u : 0u) << 12)
         | (((uint32_t) s.prob & 127u) << 13)
         | (((uint32_t) s.level & 127u) << 20);
}

psycut::Step PsyCutProcessor::unpackStep (uint32_t w)
{
    psycut::Step s;
    s.type    = (uint8_t) (w & 3u);
    s.repeats = (uint8_t) jlimit (1, 16, (int) ((w >> 2) & 31u));
    s.back    = (uint8_t) jlimit (0, 16, (int) ((w >> 7) & 31u));
    s.reverse = ((w >> 12) & 1u) != 0;
    s.prob    = (uint8_t) jlimit (0, 100, (int) ((w >> 13) & 127u));
    s.level   = (uint8_t) jlimit (0, 100, (int) ((w >> 20) & 127u));
    return s;
}

psycut::Step PsyCutProcessor::getStep (int index) const
{
    return unpackStep (stepData[(size_t) jlimit (0, psycut::kMaxSteps - 1, index)].load());
}

void PsyCutProcessor::setStep (int index, const psycut::Step& s)
{
    stepData[(size_t) jlimit (0, psycut::kMaxSteps - 1, index)].store (packStep (s));
    stepsChanged();
}

void PsyCutProcessor::stepsChanged()
{
    updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));
}

void PsyCutProcessor::resetStepsToDefault()
{
    // a classic psytrance-ish fill pattern on 16 steps of 1/16
    struct D { int idx, rep, back; bool rev; };
    const D defs[] = { { 2, 2, 0, false }, { 6, 4, 4, false }, { 10, 2, 0, true },
                       { 12, 4, 0, false }, { 13, 4, 0, false }, { 14, 8, 0, false }, { 15, 8, 0, false } };
    for (auto& a : stepData) a.store (packStep (psycut::Step()));
    for (auto& d : defs)
    {
        psycut::Step s;
        s.type = 1; s.repeats = (uint8_t) d.rep; s.back = (uint8_t) d.back; s.reverse = d.rev;
        stepData[(size_t) d.idx].store (packStep (s));
    }
    stepsChanged();
}

void PsyCutProcessor::clearSteps()
{
    for (auto& a : stepData) a.store (packStep (psycut::Step()));
    stepsChanged();
}

void PsyCutProcessor::randomizeSteps()
{
    Random rng;
    static const int reps[] = { 1, 2, 2, 3, 4, 4, 6, 8, 8, 16 };
    const int n = jlimit (1, psycut::kMaxSteps, (int) get ("stepCount"));
    for (int i = 0; i < psycut::kMaxSteps; ++i)
    {
        psycut::Step s;
        if (i < n)
        {
            const float r = rng.nextFloat();
            s.type = r < 0.38f ? 1 : (r < 0.46f ? 2 : 0);
            s.repeats = (uint8_t) reps[rng.nextInt (10)];
            s.back = rng.nextFloat() < 0.3f ? (uint8_t) (1 + rng.nextInt (8)) : 0;
            s.reverse = rng.nextFloat() < 0.12f;
            s.prob = rng.nextFloat() < 0.75f ? 100 : (uint8_t) (40 + rng.nextInt (50));
            s.level = 100;
        }
        stepData[(size_t) i].store (packStep (s));
    }
    stepsChanged();
}

void PsyCutProcessor::rotateSteps (int direction)
{
    const int n = jlimit (1, psycut::kMaxSteps, (int) get ("stepCount"));
    std::array<uint32_t, psycut::kMaxSteps> tmp {};
    for (int i = 0; i < psycut::kMaxSteps; ++i) tmp[(size_t) i] = stepData[(size_t) i].load();
    for (int i = 0; i < n; ++i)
    {
        const int src = ((i - direction) % n + n) % n;
        stepData[(size_t) i].store (tmp[(size_t) src]);
    }
    stepsChanged();
}

// ---------------------------------------------------------------------------------
// audio
// ---------------------------------------------------------------------------------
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

    const auto params = readParams();

    uiPlaying.store (t.playing);
    uiPos16.store (t.ppq * 4.0);
    uiPhrasePos16.store (psycut::phrasePosition16 (t, params));
    uiBpm.store (t.bpm);
    uiBar16.store (psycut::barLength16 (t.sigNum, t.sigDen));

    engine.process (buffer.getArrayOfWritePointers(), numSamples, t, params);
}

AudioProcessorEditor* PsyCutProcessor::createEditor()
{
    return new PsyCutEditor (*this);
}

void PsyCutProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    String steps;
    for (auto& a : stepData) steps << String ((int64) a.load()) << ",";
    state.setProperty ("steps", steps, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PsyCutProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (! xml->hasTagName (apvts.state.getType())) return;
        auto tree = ValueTree::fromXml (*xml);
        if (tree.hasProperty ("steps"))
        {
            StringArray tok;
            tok.addTokens (tree.getProperty ("steps").toString(), ",", "");
            tok.removeEmptyStrings();
            for (int i = 0; i < psycut::kMaxSteps && i < tok.size(); ++i)
                stepData[(size_t) i].store ((uint32_t) tok[i].getLargeIntValue());
        }
        apvts.replaceState (tree);
    }
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PsyCutProcessor();
}
