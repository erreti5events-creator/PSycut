#pragma once
// PsyCut - CutEngine
// Tempo-synced "live breakbeat cutter" / stutter engine, inspired by the idea of
// mdsp's LiveCut (BBCut). Pure C++17, no JUCE dependency, so it can be unit tested.
//
// Idea: all audio is written into a ring buffer. Each phrase (1..8 bars) is split
// into blocks. Some blocks are "cut": instead of the live signal we play back a
// slice of the recent past, repeated several times (stutter), optionally reversed
// or taken from earlier in the phrase (shuffle). At the end of a phrase an
// accelerating stutter "fill" can be added. Every random choice is derived from
// (seed, phrase number), so the result is 100% reproducible when you replay or
// bounce the project.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace psycut
{

struct Params
{
    int   phraseBars = 4;      // 1, 2, 4, 8
    int   blockMin   = 2;      // block size range, in 16th notes
    int   blockMax   = 8;
    float cutAmount  = 0.5f;   // 0..1  probability that a block is cut
    int   maxRepeats = 8;      // 2..16
    float shuffle    = 0.3f;   // 0..1  probability that a cut takes audio from earlier
    int   reach      = 8;      // how far back (in 16ths) a shuffled cut may reach
    float reverse    = 0.1f;   // 0..1
    float fillProb   = 0.6f;   // 0..1  probability of a fill at the end of the phrase
    int   fillLen    = 8;      // length of the fill, in 16ths
    int   seed       = 1;
    bool  hold       = false;  // manual stutter while true
    float holdSlice  = 1.0f;   // slice length while holding, in 16ths (0.25 .. 4)
    float mix        = 1.0f;   // 0..1
    float fadeMs     = 2.0f;   // declick crossfade time
};

struct Timing
{
    bool   playing  = false;
    double ppq      = 0.0;    // quarter-note position at start of block
    double bpm      = 120.0;
    int    sigNum   = 4;
    int    sigDen   = 4;
};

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
        holdWasOn = false;
    }

    // In-place processing. channels[0..nch-1] point to the audio.
    void process (float* const* channels, int numSamples, const Timing& t, const Params& p)
    {
        const double bpm = (t.bpm > 20.0 && t.bpm < 999.0) ? t.bpm : 120.0;
        const double samples16 = (60.0 / bpm / 4.0) * sr;
        const double step16 = 1.0 / samples16;
        const double bar16 = 16.0 * (double) std::max (1, t.sigNum) / (double) std::max (1, t.sigDen);
        const double phraseLen16 = bar16 * (double) std::max (1, p.phraseBars);
        const int fadeSamples = std::max (8, (int) (p.fadeMs * 0.001 * sr));
        const double maxDelay = (double) (bufLen - 8);

        double pos16 = t.ppq * 4.0;

        if (layoutKeyChanged (p, phraseLen16))
            layoutPhrase = INT64_MIN; // force rebuild

        if (! t.playing)
        {
            // pass-through, keep recording so we have material when play starts
            for (int i = 0; i < numSamples; ++i)
                for (int c = 0; c < nch; ++c)
                    ring[c][(size_t) ((writePos + i) & mask)] = channels[c][i];
            writePos += numSamples;
            haveHistory = false;
            holdWasOn = false;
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

            // 2. decide delay (in 16ths) and direction for this sample
            double delay16 = 0.0;
            int dir = 1;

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
                    buildLayout (phraseIdx, phraseLen16, p);

                const double inPhrase = pos16 - (double) phraseIdx * phraseLen16;
                if (const Event* e = findEvent (inPhrase))
                {
                    const double inBlock = inPhrase - e->start;
                    const double sliceT = std::fmod (inBlock, e->slice);
                    if (! e->reverse)
                        delay16 = e->offset + (inBlock - sliceT);
                    else
                    {
                        delay16 = inBlock + e->offset - e->slice + sliceT;
                        dir = -1;
                    }
                }
            }

            double target = newest - std::max (0.0, std::min (maxDelay, delay16 * samples16));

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
            for (int c = 0; c < nch; ++c)
            {
                float wet = readInterp (c, clampPos (target, newest));
                if (xfRemaining > 0)
                {
                    const float g = 1.0f - (float) xfRemaining / (float) xfTotal; // 0 -> 1
                    const float old = readInterp (c, oldPos);
                    wet = old * std::sqrt (1.0f - g) + wet * std::sqrt (g);
                }
                channels[c][i] = dry[c] + (wet - dry[c]) * p.mix;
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
        double start;   // in 16ths from phrase start
        double len;
        double slice;   // length of the repeated slice, in 16ths
        double offset;  // how far back the source starts, in 16ths
        bool   reverse;
    };

    // --- tiny deterministic RNG -------------------------------------------------
    static uint64_t mix64 (uint64_t x)
    {
        x += 0x9e3779b97f4a7c15ULL;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
        return x ^ (x >> 31);
    }
    struct Rng
    {
        uint64_t s;
        explicit Rng (uint64_t seed) : s (mix64 (seed)) {}
        double next() { s = mix64 (s); return (double) (s >> 11) * (1.0 / 9007199254740992.0); }
        int range (int lo, int hi) { if (hi <= lo) return lo; return lo + (int) std::floor (next() * (double) (hi - lo + 1)); }
    };

    struct LayoutKey
    {
        int phraseBars = -1, blockMin = -1, blockMax = -1, maxRepeats = -1, reach = -1, fillLen = -1, seed = -1;
        float cut = -1, shuffle = -1, reverse = -1, fillProb = -1;
        double phraseLen16 = -1;
        bool operator== (const LayoutKey& o) const
        {
            return phraseBars == o.phraseBars && blockMin == o.blockMin && blockMax == o.blockMax
                && maxRepeats == o.maxRepeats && reach == o.reach && fillLen == o.fillLen && seed == o.seed
                && cut == o.cut && shuffle == o.shuffle && reverse == o.reverse && fillProb == o.fillProb
                && phraseLen16 == o.phraseLen16;
        }
    };

    bool layoutKeyChanged (const Params& p, double phraseLen16)
    {
        LayoutKey k;
        k.phraseBars = p.phraseBars; k.blockMin = p.blockMin; k.blockMax = p.blockMax;
        k.maxRepeats = p.maxRepeats; k.reach = p.reach; k.fillLen = p.fillLen; k.seed = p.seed;
        k.cut = p.cutAmount; k.shuffle = p.shuffle; k.reverse = p.reverse; k.fillProb = p.fillProb;
        k.phraseLen16 = phraseLen16;
        if (k == layoutKey) return false;
        layoutKey = k;
        return true;
    }

    void buildLayout (int64_t phraseIdx, double phraseLen16, const Params& p)
    {
        layoutPhrase = phraseIdx;
        events.clear();

        Rng r ((uint64_t) (int64_t) p.seed * 0x2545F4914F6CDD1DULL ^ (uint64_t) phraseIdx * 0x9E3779B1ULL);

        const int bMin = std::max (1, std::min (p.blockMin, p.blockMax));
        const int bMax = std::max (bMin, p.blockMax);

        double fill = 0.0;
        if (r.next() < (double) p.fillProb)
            fill = std::min ((double) p.fillLen, phraseLen16 * 0.5);

        static const int repList[] = { 2, 3, 4, 6, 8, 12, 16 };
        std::vector<int> reps;
        for (int v : repList) if (v <= std::max (2, p.maxRepeats)) reps.push_back (v);

        const double bodyEnd = phraseLen16 - fill;
        double t = 0.0;
        while (t < bodyEnd - 1e-9)
        {
            double len = (double) r.range (bMin, bMax);
            len = std::min (len, bodyEnd - t);
            const bool cut = r.next() < (double) p.cutAmount;
            // always consume the same number of random values so edits to one
            // parameter do not reshuffle everything
            const int    repIdx  = r.range (0, (int) reps.size() - 1);
            const bool   doShuf  = r.next() < (double) p.shuffle;
            const int    back    = r.range (1, std::max (1, p.reach));
            const bool   doRev   = r.next() < (double) p.reverse;

            if (cut)
            {
                Event e;
                e.start = t;
                e.len = len;
                const double R = (double) reps[(size_t) repIdx];
                e.slice = std::max (0.25, len / R);
                e.slice = std::min (e.slice, len);
                e.offset = doShuf ? (double) back : 0.0;
                e.reverse = doRev;
                if (e.reverse) e.offset = std::max (e.offset, std::ceil (e.slice));
                events.push_back (e);
            }
            t += len;
        }

        if (fill > 0.0)
        {
            // four segments, each repeating its start with 2, 4, 8, 16 slices
            const double seg = fill / 4.0;
            for (int j = 0; j < 4; ++j)
            {
                Event e;
                e.start = bodyEnd + seg * j;
                e.len = seg;
                e.slice = std::max (0.25, seg / (double) (1 << (j + 1)));
                e.offset = 0.0;
                e.reverse = false;
                events.push_back (e);
            }
        }
    }

    const Event* findEvent (double inPhrase) const
    {
        // events are sorted by start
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

    // continuity / crossfade state
    bool   haveHistory = false;
    double prevTarget = 0.0;
    int    prevDir = 1;
    double oldPos = 0.0;
    int    oldDir = 1;
    int    xfRemaining = 0, xfTotal = 1;

    // layout cache
    std::vector<Event> events;
    int64_t   layoutPhrase = INT64_MIN;
    LayoutKey layoutKey;

    // hold
    bool   holdWasOn = false;
    double holdStart16 = 0.0;
};

} // namespace psycut
