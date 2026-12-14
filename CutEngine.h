#pragma once
// PsyCut - CutEngine v0.2
// Tempo-synced live breakbeat cutter / stutter engine (idea of mdsp LiveCut / BBCut).
// Pure C++17, no JUCE dependency, so it can be unit tested.
//
//  * audio goes into a ring buffer; each phrase (1..8 bars) is split into blocks
//  * some blocks are "cut": a slice of the recent past is repeated (stutter),
//    optionally reversed or taken from earlier (shuffle)
//  * 5 random algorithms decide WHERE and HOW cuts happen
//  * 4 LFOs (tempo synced or free) modulate the main parameters
//  * a step sequencer can drive / override the cuts with exact per-step control
//  * everything is derived from (seed, phrase number, song position): fully reproducible

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace psycut
{

constexpr int kNumLfos  = 4;
constexpr int kMaxSteps = 32;
constexpr int kNumRates = 12;

enum Algo    { AlgoUniform = 0, AlgoGroove, AlgoEuclid, AlgoEscalate, AlgoMirror };
enum SeqMode { ModeRandom = 0, ModeSteps, ModeStepsRandom };
enum Dest    { DestOff = 0, DestCut, DestShuffle, DestReverse, DestRepeats, DestBlockSize,
               DestFill, DestMix, DestReach, kNumDests };
enum Shape   { ShapeSine = 0, ShapeTriangle, ShapeSawUp, ShapeSawDown, ShapeSquare,
               ShapeSampleHold, ShapeSmooth, ShapeDrift };

struct LfoParams
{
    int   shape   = 0;
    bool  sync    = true;
    int   rateIdx = 3;      // see cycleLen16()
    float freqHz  = 1.0f;   // used when sync == false
    float phase   = 0.0f;   // 0..1
    float depth   = 0.0f;   // -1..1
    int   dest    = 0;      // Dest
};

struct Step
{
    uint8_t type    = 0;    // 0 = off (random may play), 1 = cut, 2 = dry (forces clean audio)
    uint8_t repeats = 2;    // 1..16  slice = stepLength / repeats
    uint8_t back    = 0;    // 0..16  source offset in 16ths
    bool    reverse = false;
    uint8_t prob    = 100;  // 0..100 %
    uint8_t level   = 100;  // 0..100 % wet amount of this step
};

struct Params
{
    // structure
    int   phraseBars = 4;
    int   blockMin   = 2;
    int   blockMax   = 8;
    float cutAmount  = 0.5f;
    int   maxRepeats = 8;
    float shuffle    = 0.3f;
    int   reach      = 8;
    float reverse    = 0.1f;
    float fillProb   = 0.6f;
    int   fillLen    = 8;
    int   seed       = 1;
    // algorithm
    int   algo       = AlgoUniform;
    int   euclidHits = 5;
    int   euclidRot  = 0;
    // step sequencer
    int   seqMode    = ModeRandom;
    int   stepCount  = 16;
    float stepLen16  = 1.0f;     // length of one step in 16th notes
    Step  steps[kMaxSteps];
    // modulation
    LfoParams lfo[kNumLfos];
    // performance / output
    bool  hold       = false;
    float holdSlice  = 1.0f;
    float mix        = 1.0f;
    float fadeMs     = 2.0f;
};

struct Timing
{
    bool   playing = false;
    double ppq     = 0.0;
    double bpm     = 120.0;
    int    sigNum  = 4;
    int    sigDen  = 4;
};

// ---------------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------------
inline double clampd (double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline int    clampi (int v, int lo, int hi)          { return v < lo ? lo : (v > hi ? hi : v); }

inline uint64_t mix64 (uint64_t x)
{
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

inline double unit01 (uint64_t h) { return (double) (h >> 11) * (1.0 / 9007199254740992.0); }

struct Hasher
{
    uint64_t h = 0xCBF29CE484222325ULL;
    void u (uint64_t v) { h = mix64 (h ^ (v + 0x9E3779B97F4A7C15ULL)); }
    void f (float v)    { uint32_t b; std::memcpy (&b, &v, sizeof b); u (b); }
};

inline double barLength16 (int sigNum, int sigDen)
{
    return 16.0 * (double) std::max (1, sigNum) / (double) std::max (1, sigDen);
}

// position inside the current phrase, in 16ths (used by the GUI playhead)
inline double phrasePosition16 (const Timing& t, const Params& p)
{
    const double len = barLength16 (t.sigNum, t.sigDen) * (double) std::max (1, p.phraseBars);
    const double pos = t.ppq * 4.0;
    return pos - std::floor (pos / len) * len;
}

// ---------------------------------------------------------------------------------
// LFOs
// ---------------------------------------------------------------------------------
// length of one LFO cycle in 16th notes
inline double cycleLen16 (const LfoParams& L, double bar16, double bpm)
{
    if (L.sync)
    {
        static const double bars[4]  = { 8.0, 4.0, 2.0, 1.0 };
        static const double fixed[8] = { 8.0, 4.0, 8.0 / 3.0, 2.0, 4.0 / 3.0, 1.0, 2.0 / 3.0, 0.5 };
        const int i = clampi (L.rateIdx, 0, kNumRates - 1);
        return i < 4 ? bars[i] * bar16 : fixed[i - 4];
    }
    const double hz = std::max (0.01, (double) L.freqHz);
    return 4.0 * bpm / (60.0 * hz);
}

inline double noiseBi (int seed, int lfoIdx, int64_t n)
{
    const uint64_t h = mix64 ((uint64_t) (int64_t) seed * 0x9E3779B97F4A7C15ULL
                              ^ ((uint64_t) lfoIdx + 1) * 0xC2B2AE3D27D4EB4FULL
                              ^ (uint64_t) n * 0x165667B19E3779F9ULL);
    return unit01 (h) * 2.0 - 1.0;
}

inline double smoothNoise (int seed, int lfoIdx, double x)
{
    const double fl = std::floor (x);
    const double f = x - fl;
    const double s = f * f * (3.0 - 2.0 * f);
    const double a = noiseBi (seed, lfoIdx, (int64_t) fl);
    const double b = noiseBi (seed, lfoIdx, (int64_t) fl + 1);
    return a + (b - a) * s;
}

// bipolar value -1..1
inline double lfoValue (const LfoParams& L, int idx, int seed, double pos16, double bar16, double bpm)
{
    const double len = cycleLen16 (L, bar16, bpm);
    const double ph = pos16 / len + (double) L.phase;
    const double fl = std::floor (ph);
    const double f = ph - fl;
    switch (L.shape)
    {
        case ShapeSine:       return std::sin (6.283185307179586 * f);
        case ShapeTriangle:   return f < 0.5 ? -1.0 + 4.0 * f : 3.0 - 4.0 * f;
        case ShapeSawUp:      return 2.0 * f - 1.0;
        case ShapeSawDown:    return 1.0 - 2.0 * f;
        case ShapeSquare:     return f < 0.5 ? 1.0 : -1.0;
        case ShapeSampleHold: return noiseBi (seed, idx, (int64_t) fl);
        case ShapeSmooth:     return smoothNoise (seed, idx, ph);
        case ShapeDrift:      return clampd (0.7 * smoothNoise (seed, idx, ph * 0.5)
                                              + 0.3 * smoothNoise (seed, idx + 17, ph * 1.7 + 11.3), -1.0, 1.0);
        default:              return 0.0;
    }
}

struct Mod { double v[kNumDests] = {}; };

inline Mod computeMod (const Params& p, double pos16, double bar16, double bpm)
{
    Mod m;
    for (int i = 0; i < kNumLfos; ++i)
    {
        const auto& L = p.lfo[i];
        if (L.dest <= DestOff || L.dest >= kNumDests || L.depth == 0.0f) continue;
        m.v[L.dest] += (double) L.depth * lfoValue (L, i, p.seed, pos16, bar16, bpm);
    }
    return m;
}

inline double modFor (const Params& p, int dest, double pos16, double bar16, double bpm)
{
    double r = 0.0;
    for (int i = 0; i < kNumLfos; ++i)
    {
        const auto& L = p.lfo[i];
        if (L.dest == dest && L.depth != 0.0f)
            r += (double) L.depth * lfoValue (L, i, p.seed, pos16, bar16, bpm);
    }
    return r;
}

// ---------------------------------------------------------------------------------
// engine
// ---------------------------------------------------------------------------------
class CutEngine
{
public:
    void prepare (double sampleRate, int numChannels)
    {
        sr = sampleRate;
        nch = std::min (2, std::max (1, numChannels));
        int len = 1;
        const double need = sr * 32.0;
        while (len < need) len <<= 1;
        bufLen = len;
        mask = (int64_t) len - 1;
        for (auto& r : ring) r.assign ((size_t) bufLen, 0.0f);
        reset();
    }

    void reset()
    {
        for (auto& r : ring) std::fill (r.begin(), r.end(), 0.0f);
        writePos = 0;
        haveHistory = false;
        xfRemaining = 0;
        layoutPhrase = INT64_MIN;
        seqKeyStep = INT64_MIN;
        layoutHashStored = seqHashStored = 0;
        holdWasOn = false;
        gainCur = 1.0;
    }

    // In-place processing. channels[0..nch-1] point to the audio.
    void process (float* const* channels, int numSamples, const Timing& t, const Params& p)
    {
        const double bpm = (t.bpm > 20.0 && t.bpm < 999.0) ? t.bpm : 120.0;
        const double samples16 = (60.0 / bpm / 4.0) * sr;
        const double step16 = 1.0 / samples16;
        const double bar16 = barLength16 (t.sigNum, t.sigDen);
        const double phraseLen16 = bar16 * (double) std::max (1, p.phraseBars);
        const int fadeSamples = std::max (8, (int) (p.fadeMs * 0.001 * sr));
        const double maxDelay = (double) (bufLen - 8);
        const double gainCoef = 1.0 - std::exp (-1.0 / (0.001 * sr));

        // cache invalidation
        {
            const uint64_t lh = layoutHash (p, phraseLen16, bar16, bpm);
            if (lh != layoutHashStored) { layoutHashStored = lh; layoutPhrase = INT64_MIN; seqKeyStep = INT64_MIN; }
            const uint64_t sh = seqHash (p);
            if (sh != seqHashStored) { seqHashStored = sh; seqKeyStep = INT64_MIN; }
        }

        bool mixMod = false;
        for (auto& L : p.lfo) if (L.dest == DestMix && L.depth != 0.0f) mixMod = true;

        double pos16 = t.ppq * 4.0;

        if (! t.playing)
        {
            // pass-through, keep recording so material is available when play starts
            for (int i = 0; i < numSamples; ++i)
                for (int c = 0; c < nch; ++c)
                    ring[c][(size_t) ((writePos + i) & mask)] = channels[c][i];
            writePos += numSamples;
            haveHistory = false;
            holdWasOn = false;
            gainCur = 1.0;
            return;
        }

        for (int i = 0; i < numSamples; ++i, pos16 += step16)
        {
            // 1. record input
            float dry[2] = { 0.0f, 0.0f };
            for (int c = 0; c < nch; ++c)
            {
                dry[c] = channels[c][i];
                ring[c][(size_t) (writePos & mask)] = dry[c];
            }
            const double newest = (double) writePos;
            ++writePos;

            // 2. decide delay (in 16ths), direction and wet gain for this sample
            double delay16 = 0.0;
            int dir = 1;
            double gainTarget = 1.0;

            if (p.hold)
            {
                const double slice = std::max (0.25, (double) p.holdSlice);
                if (! holdWasOn)
                {
                    holdWasOn = true;
                    holdStart16 = std::floor (pos16 / slice) * slice;
                }
                const double rel = pos16 - holdStart16;
                if (rel > 0.0)
                    delay16 = std::floor (rel / slice) * slice;
            }
            else
            {
                holdWasOn = false;
                const auto phraseIdx = (int64_t) std::floor (pos16 / phraseLen16);
                if (phraseIdx != layoutPhrase)
                    buildLayout (phraseIdx, phraseLen16, bar16, p, bpm);

                const double inPhrase = pos16 - (double) phraseIdx * phraseLen16;

                Event tmp;
                const Event* ev = nullptr;
                bool forceDry = false;

                if (p.seqMode != ModeRandom)
                {
                    const SeqResult& sr2 = resolveSeq (p, phraseIdx, inPhrase);
                    if (sr2.forceDry) forceDry = true;
                    else if (sr2.fired) { tmp = sr2.ev; ev = &tmp; }
                }
                if (ev == nullptr && ! forceDry && p.seqMode != ModeSteps)
                    ev = findEvent (inPhrase);

                if (ev != nullptr)
                {
                    const double inBlock = inPhrase - ev->start;
                    const double sliceT = std::fmod (inBlock, ev->slice);
                    if (! ev->reverse)
                        delay16 = ev->offset + (inBlock - sliceT);
                    else
                    {
                        delay16 = inBlock + ev->offset - ev->slice + sliceT;
                        dir = -1;
                    }
                    gainTarget = ev->gain;
                }
            }

            const double target = newest - clampd (delay16 * samples16, 0.0, maxDelay);

            // 3. continuity check -> crossfade on jumps
            if (! haveHistory)
            {
                haveHistory = true;
                xfRemaining = 0;
            }
            else
            {
                const double expected = prevTarget + (double) prevDir;
                if (std::fabs (target - expected) > 2.5)
                {
                    oldPos = clampPos (expected, newest);
                    oldDir = prevDir;
                    xfTotal = fadeSamples;
                    xfRemaining = fadeSamples;
                }
            }
            prevTarget = target;
            prevDir = dir;

            // 4. render
            gainCur += (gainTarget - gainCur) * gainCoef;
            double mixEff = p.mix;
            if (mixMod)
                mixEff = clampd (mixEff + modFor (p, DestMix, pos16, bar16, bpm), 0.0, 1.0);
            const float amount = (float) (mixEff * gainCur);

            for (int c = 0; c < nch; ++c)
            {
                float wet = readInterp (c, clampPos (target, newest));
                if (xfRemaining > 0)
                {
                    const float g = 1.0f - (float) xfRemaining / (float) xfTotal;
                    const float old = readInterp (c, oldPos);
                    wet = old * std::sqrt (1.0f - g) + wet * std::sqrt (g);
                }
                channels[c][i] = dry[c] + (wet - dry[c]) * amount;
            }
            if (xfRemaining > 0)
            {
                oldPos = clampPos (oldPos + (double) oldDir, newest);
                --xfRemaining;
            }
        }
    }

private:
    struct Event
    {
        double start = 0, len = 0, slice = 1, offset = 0, gain = 1;
        bool   reverse = false;
    };

    struct SeqResult
    {
        bool fired = false, forceDry = false;
        Event ev;
    };

    // --- deterministic RNG ----------------------------------------------------------
    struct Rng
    {
        uint64_t s;
        explicit Rng (uint64_t seed) : s (mix64 (seed)) {}
        double next() { s = mix64 (s); return unit01 (s); }
    };

    struct Rolls { double len, cut, rep, shuf, back, rev, jit; };

    static uint64_t layoutHash (const Params& p, double phraseLen16, double bar16, double bpm)
    {
        Hasher H;
        H.u ((uint64_t) p.phraseBars); H.u ((uint64_t) p.blockMin); H.u ((uint64_t) p.blockMax);
        H.f (p.cutAmount); H.u ((uint64_t) p.maxRepeats); H.f (p.shuffle); H.u ((uint64_t) p.reach);
        H.f (p.reverse); H.f (p.fillProb); H.u ((uint64_t) p.fillLen); H.u ((uint64_t) (int64_t) p.seed);
        H.u ((uint64_t) p.algo); H.u ((uint64_t) p.euclidHits); H.u ((uint64_t) p.euclidRot);
        H.u ((uint64_t) p.seqMode);
        bool freeLfo = false;
        for (auto& L : p.lfo)
        {
            H.u ((uint64_t) L.shape); H.u (L.sync ? 1u : 0u); H.u ((uint64_t) L.rateIdx);
            H.f (L.freqHz); H.f (L.phase); H.f (L.depth); H.u ((uint64_t) L.dest);
            if (! L.sync && L.dest != DestOff && L.depth != 0.0f) freeLfo = true;
        }
        H.u ((uint64_t) std::llround (phraseLen16 * 1000.0));
        H.u ((uint64_t) std::llround (bar16 * 1000.0));
        if (freeLfo) H.u ((uint64_t) std::llround (bpm * 10.0));
        return H.h;
    }

    static uint64_t seqHash (const Params& p)
    {
        Hasher H;
        H.u ((uint64_t) p.seqMode); H.u ((uint64_t) p.stepCount); H.f (p.stepLen16);
        H.u ((uint64_t) (int64_t) p.seed);
        for (int i = 0; i < kMaxSteps; ++i)
        {
            const Step& s = p.steps[i];
            H.u ((uint64_t) s.type | ((uint64_t) s.repeats << 8) | ((uint64_t) s.back << 16)
                 | ((uint64_t) (s.reverse ? 1 : 0) << 24) | ((uint64_t) s.prob << 32) | ((uint64_t) s.level << 40));
        }
        return H.h;
    }

    // --- layout generation ---------------------------------------------------------
    void buildLayout (int64_t phraseIdx, double phraseLen16, double bar16, const Params& p, double bpm)
    {
        layoutPhrase = phraseIdx;
        seqKeyStep = INT64_MIN;
        events.clear();
        if (p.seqMode == ModeSteps) return;       // the sequencer has full control

        const double phraseStartAbs = (double) phraseIdx * phraseLen16;
        Rng r ((uint64_t) (int64_t) p.seed * 0x2545F4914F6CDD1DULL ^ (uint64_t) phraseIdx * 0x9E3779B1ULL);

        // ---- fill decision
        const double fillMax = std::min ((double) p.fillLen, phraseLen16 * 0.5);
        double fill = 0.0;
        {
            const Mod m = computeMod (p, phraseStartAbs + phraseLen16 - fillMax, bar16, bpm);
            const double fp = clampd ((double) p.fillProb + m.v[DestFill], 0.0, 1.0);
            if (r.next() < fp) fill = fillMax;
        }
        const double bodyEnd = phraseLen16 - fill;

        static const int repList[7] = { 2, 3, 4, 6, 8, 12, 16 };

        auto draw = [&]() { Rolls x; x.len = r.next(); x.cut = r.next(); x.rep = r.next(); x.shuf = r.next();
                            x.back = r.next(); x.rev = r.next(); x.jit = r.next(); return x; };

        auto emitCut = [&] (double t, double len, const Rolls& rl, const Mod& m, int forcedRepIdx)
        {
            const int maxRep = (int) std::lround (clampd ((double) p.maxRepeats + m.v[DestRepeats] * 14.0, 2.0, 16.0));
            int reps[7]; int nr = 0;
            for (int v : repList) if (v <= maxRep) reps[nr++] = v;
            if (nr < 1) { reps[0] = 2; nr = 1; }
            const int idx = forcedRepIdx >= 0 ? std::min (forcedRepIdx, nr - 1)
                                              : std::min (nr - 1, (int) std::floor (rl.rep * nr));
            Event e;
            e.start = t; e.len = len;
            e.slice = std::min (len, std::max (0.25, len / (double) reps[idx]));
            const double shufP = clampd ((double) p.shuffle + m.v[DestShuffle], 0.0, 1.0);
            const int reach = (int) std::lround (clampd ((double) p.reach + m.v[DestReach] * 31.0, 1.0, 32.0));
            e.offset = rl.shuf < shufP ? (double) (1 + (int) std::floor (rl.back * reach)) : 0.0;
            const double revP = clampd ((double) p.reverse + m.v[DestReverse], 0.0, 1.0);
            e.reverse = rl.rev < revP;
            if (e.reverse) e.offset = std::max (e.offset, std::ceil (e.slice));
            e.gain = 1.0;
            events.push_back (e);
        };

        // sequential generators: uniform (0), groove (1), escalate (2)
        auto sequential = [&] (double from, double to, int kind)
        {
            double t = from; int run = 0;
            const int lo0 = std::min (p.blockMin, p.blockMax), hi0 = std::max (p.blockMin, p.blockMax);
            while (t < to - 1e-9)
            {
                const Rolls rl = draw();
                const Mod m = computeMod (p, phraseStartAbs + t, bar16, bpm);
                const int hi = clampi ((int) std::lround ((double) hi0 + m.v[DestBlockSize] * 15.0), 1, 16);
                const int lo = clampi (std::min (lo0, hi), 1, 16);
                double len;
                if (kind == 1)
                {
                    static const int musical[5] = { 2, 3, 4, 6, 8 };
                    int cand[5]; int nc = 0;
                    for (int v : musical) if (v >= lo && v <= hi) cand[nc++] = v;
                    len = nc > 0 ? (double) cand[std::min (nc - 1, (int) std::floor (rl.len * nc))]
                                 : (double) (lo + (int) std::floor (rl.len * (hi - lo + 1)));
                }
                else
                    len = (double) (lo + (int) std::floor (rl.len * (hi - lo + 1)));
                len = std::min (len, to - t);

                double cutP = clampd ((double) p.cutAmount + m.v[DestCut], 0.0, 1.0);
                if (kind == 1)
                {
                    const double inBar = std::fmod (t, bar16);
                    double w = std::fmod (inBar, 4.0) < 1e-6 ? 0.55 : 1.0;
                    if (inBar >= bar16 - 4.0 - 1e-9) w *= 1.3;
                    cutP = clampd (cutP * w, 0.0, 1.0);
                }
                if (rl.cut < cutP)
                {
                    emitCut (t, len, rl, m, kind == 2 ? std::min (run + (rl.jit < 0.35 ? 1 : 0), 6) : -1);
                    ++run;
                }
                else run = 0;
                t += len;
            }
        };

        auto euclid = [&] (double from, double to)
        {
            const int slots = std::max (1, (int) std::lround (bar16));
            const int hits = clampi (p.euclidHits, 1, slots);
            const int rot = ((p.euclidRot % slots) + slots) % slots;
            std::vector<int> hs;
            for (int i = 0; i < slots; ++i)
                if ((((i + rot) * hits) % slots) < hits) hs.push_back (i);
            for (double barStart = from; barStart < to - 1e-9; barStart += (double) slots)
            {
                for (size_t k = 0; k < hs.size(); ++k)
                {
                    const double start = barStart + (double) hs[k];
                    if (start >= to - 1e-9) break;
                    const int endSlot = (k + 1 < hs.size()) ? hs[k + 1] : slots;
                    const double len = std::min ((double) (endSlot - hs[k]), to - start);
                    const Rolls rl = draw();
                    const Mod m = computeMod (p, phraseStartAbs + start, bar16, bpm);
                    const double cutP = clampd ((double) p.cutAmount + m.v[DestCut], 0.0, 1.0);
                    if (rl.cut < cutP) emitCut (start, len, rl, m, -1);
                }
            }
        };

        switch (p.algo)
        {
            case AlgoGroove:   sequential (0.0, bodyEnd, 1); break;
            case AlgoEscalate: sequential (0.0, bodyEnd, 2); break;
            case AlgoEuclid:   euclid (0.0, bodyEnd); break;
            case AlgoMirror:
            {
                const double half = (p.phraseBars >= 2) ? phraseLen16 * 0.5 : bar16 * 0.5;
                sequential (0.0, std::min (half, bodyEnd), 0);
                const size_t n = events.size();
                for (size_t i = 0; i < n; ++i)
                {
                    Event e = events[i];
                    e.start += half;
                    if (e.start >= bodyEnd - 1e-9) continue;
                    e.len = std::min (e.len, bodyEnd - e.start);
                    e.slice = std::min (e.slice, e.len);
                    events.push_back (e);
                }
                break;
            }
            default:           sequential (0.0, bodyEnd, 0); break;
        }

        // ---- accelerating fill: four segments with 2, 4, 8, 16 repeats
        if (fill > 0.0)
        {
            const double seg = fill / 4.0;
            for (int j = 0; j < 4; ++j)
            {
                Event e;
                e.start = bodyEnd + seg * j;
                e.len = seg;
                e.slice = std::max (0.25, seg / (double) (1 << (j + 1)));
                events.push_back (e);
            }
        }
    }

    const Event* findEvent (double inPhrase) const
    {
        size_t lo = 0, hi = events.size();
        while (lo < hi)
        {
            const size_t mid = (lo + hi) / 2;
            if (events[mid].start <= inPhrase) lo = mid + 1; else hi = mid;
        }
        if (lo == 0) return nullptr;
        const Event& e = events[lo - 1];
        return (inPhrase < e.start + e.len) ? &e : nullptr;
    }

    // --- step sequencer ---------------------------------------------------------------
    const SeqResult& resolveSeq (const Params& p, int64_t phraseIdx, double inPhrase)
    {
        const double stepLen = std::max (0.25, (double) p.stepLen16);
        const auto absStep = (int64_t) std::floor (inPhrase / stepLen);
        if (phraseIdx == seqKeyPhrase && absStep == seqKeyStep) return seqRes;

        seqKeyPhrase = phraseIdx;
        seqKeyStep = absStep;
        seqRes = SeqResult();

        const int n = clampi (p.stepCount, 1, kMaxSteps);
        const int idx = (int) (((absStep % n) + n) % n);
        const Step& s = p.steps[idx];

        if (s.type == 2) { seqRes.forceDry = true; return seqRes; }
        if (s.type == 1)
        {
            bool fire = s.prob >= 100;
            if (! fire)
            {
                const uint64_t h = mix64 ((uint64_t) (int64_t) p.seed * 0xA24BAED4963EE407ULL
                                          ^ (uint64_t) phraseIdx * 0x9FB21C651E98DF25ULL
                                          ^ (uint64_t) absStep * 0xD6E8FEB86659FD93ULL);
                fire = unit01 (h) < (double) s.prob / 100.0;
            }
            if (fire)
            {
                Event e;
                e.start = (double) absStep * stepLen;
                e.len = stepLen;
                e.slice = std::min (stepLen, std::max (0.25, stepLen / (double) std::max (1, (int) s.repeats)));
                e.offset = (double) s.back;
                e.reverse = s.reverse;
                if (e.reverse) e.offset = std::max (e.offset, std::ceil (e.slice));
                e.gain = (double) s.level / 100.0;
                seqRes.fired = true;
                seqRes.ev = e;
            }
        }
        return seqRes;
    }

    double clampPos (double pos, double newest) const
    {
        return std::max (newest - (double) (bufLen - 4), std::min (newest, pos));
    }

    float readInterp (int ch, double pos) const
    {
        const double fl = std::floor (pos);
        const float frac = (float) (pos - fl);
        const auto i0 = (int64_t) fl;
        const float a = ring[ch][(size_t) (i0 & mask)];
        const float b = ring[ch][(size_t) ((i0 + 1) & mask)];
        return a + (b - a) * frac;
    }

    double sr = 44100.0;
    int nch = 2;
    int bufLen = 0;
    int64_t mask = 0;
    std::vector<float> ring[2];
    int64_t writePos = 0;

    bool   haveHistory = false;
    double prevTarget = 0.0;
    int    prevDir = 1;
    double oldPos = 0.0;
    int    oldDir = 1;
    int    xfRemaining = 0, xfTotal = 1;
    double gainCur = 1.0;

    std::vector<Event> events;
    int64_t  layoutPhrase = INT64_MIN;
    uint64_t layoutHashStored = 0, seqHashStored = 0;

    SeqResult seqRes;
    int64_t   seqKeyPhrase = INT64_MIN, seqKeyStep = INT64_MIN;

    bool   holdWasOn = false;
    double holdStart16 = 0.0;
};

} // namespace psycut
