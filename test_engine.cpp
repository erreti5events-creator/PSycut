#include "../Source/CutEngine.h"
#include <cstdio>
#include <cmath>
#include <vector>
using namespace psycut;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static std::vector<float> run (int blockSize, bool ramp, const Params& p, double bpm, int seconds, double sr, int sigNum = 4, int sigDen = 4)
{
    CutEngine e; e.prepare (sr, 2);
    const long total = (long) (seconds * sr);
    std::vector<float> out ((size_t) total);
    std::vector<float> L (blockSize), R (blockSize);
    for (long n = 0; n < total; n += blockSize)
    {
        int bs = (int) std::min<long> (blockSize, total - n);
        for (int i = 0; i < bs; ++i)
        {
            float v = ramp ? (float) ((n + i) * 1e-6) : 0.5f * (float) std::sin (2 * M_PI * 220.0 * (n + i) / sr);
            L[i] = R[i] = v;
        }
        float* ch[2] = { L.data(), R.data() };
        Timing t; t.playing = true; t.ppq = (double) n / sr * bpm / 60.0; t.bpm = bpm; t.sigNum = sigNum; t.sigDen = sigDen;
        e.process (ch, bs, t, p);
        for (int i = 0; i < bs; ++i) out[(size_t) (n + i)] = L[i];
    }
    return out;
}

// returns longest run of samples that appear to come from the future (crossfade blends are <= xf length)
static long futureRun (const std::vector<float>& o, double& maxDelay, long& dryCount)
{
    long runLen = 0, maxRun = 0; maxDelay = 0; dryCount = 0;
    for (size_t n = 0; n < o.size(); ++n)
    {
        double d = (double) n - o[n] / 1e-6;
        if (std::isnan (o[n])) return 1000000;
        if (d < -1.5) { ++runLen; maxRun = std::max (maxRun, runLen); } else runLen = 0;
        if (std::fabs (d) < 0.5) ++dryCount;
        maxDelay = std::max (maxDelay, d);
    }
    return maxRun;
}

int main()
{
    const double sr = 48000.0, bpm = 143.7;
    Params base; base.fadeMs = 2.0f; base.cutAmount = 0.7f; base.shuffle = 0.5f; base.reverse = 0.2f; base.fillProb = 1.0f;

    // 1. every algorithm: causal, finite, bounded, and actually cutting
    const char* names[] = { "uniform", "groove", "euclid", "escalate", "mirror" };
    for (int a = 0; a < 5; ++a)
    {
        Params p = base; p.algo = a; p.phraseBars = (a == 4 ? 2 : 4);
        auto o = run (512, true, p, bpm, 40, sr);
        double md; long dry; long fr = futureRun (o, md, dry);
        printf ("algo %-8s: longest future run=%ld (xfade 96), maxDelay=%.2fs, dry share=%.0f%%\n", names[a], fr, md / sr, 100.0 * dry / o.size());
        CHECK (fr <= 100, "algo %s reads from the future", names[a]);
        CHECK (md / sr < 30.0, "algo %s delay too long", names[a]);
        CHECK (dry < (long) (o.size() * 95 / 100), "algo %s never cuts", names[a]);
    }

    // 2. euclidean pattern: with cut 100% the number of cut starts per bar == hits
    {
        Params p = base; p.algo = AlgoEuclid; p.cutAmount = 1.0f; p.euclidHits = 5; p.fillProb = 0.0f; p.shuffle = 0; p.reverse = 0; p.maxRepeats = 2;
        auto o = run (512, true, p, bpm, 10, sr);
        // count how many times delay jumps from ~0 to > 0 within one bar region
        const double s16 = 60.0 / bpm / 4.0 * sr;
        int starts = 0; bool prevCut = false;
        for (long n = (long) (16 * s16); n < (long) (32 * s16); ++n)    // bar 2
        {
            double d = n - o[n] / 1e-6; bool cutNow = d > 0.5 * s16;
            if (cutNow && ! prevCut) ++starts; prevCut = cutNow;
        }
        printf ("euclid: slice repeats seen in bar 2 = %d (hits 5, each block repeats once at R=2)\n", starts);
        CHECK (starts >= 4 && starts <= 6, "euclid hit count off: %d", starts);
    }

    // 3. LFO: bounded, tempo synced period correct, mix modulation audible
    {
        LfoParams L; L.shape = ShapeSine; L.sync = true; L.rateIdx = 3; // 1 bar
        const double bar16 = 16.0;
        double mn = 9, mx = -9;
        for (double x = 0; x < 64; x += 0.01) { double v = lfoValue (L, 0, 1, x, bar16, 120); mn = std::min (mn, v); mx = std::max (mx, v); }
        CHECK (mn >= -1.0001 && mx <= 1.0001, "sine LFO out of range");
        CHECK (std::fabs (lfoValue (L, 0, 1, 0.0, bar16, 120) - lfoValue (L, 0, 1, 16.0, bar16, 120)) < 1e-9, "LFO period != 1 bar");
        for (int s = 0; s < 8; ++s)
        {
            L.shape = s; double lo = 9, hi = -9;
            for (double x = 0; x < 640; x += 0.37) { double v = lfoValue (L, 2, 7, x, bar16, 120); lo = std::min (lo, v); hi = std::max (hi, v); CHECK (! std::isnan (v), "nan"); }
            CHECK (lo >= -1.0001 && hi <= 1.0001, "shape %d out of range (%.3f..%.3f)", s, lo, hi);
        }
        // free-running 2 Hz: period in 16ths at 120 bpm = 4*120/(60*2) = 4
        LfoParams F; F.sync = false; F.freqHz = 2.0f;
        CHECK (std::fabs (cycleLen16 (F, 16, 120) - 4.0) < 1e-9, "free LFO period wrong");

        // mix modulation: square LFO at depth -1, mix 1 -> alternates wet/dry; with cuts everywhere output differs from dry only half of the time
        Params p = base; p.cutAmount = 1.0f; p.fillProb = 0; p.mix = 0.5f;
        p.lfo[0].dest = DestMix; p.lfo[0].shape = ShapeSquare; p.lfo[0].depth = 0.5f; p.lfo[0].rateIdx = 3;
        auto o = run (512, true, p, bpm, 12, sr);
        double md; long dry; futureRun (o, md, dry);
        printf ("mix LFO: dry share %.0f%%\n", 100.0 * dry / o.size());
        CHECK (dry > 0, "mix LFO has no effect");

        // LFO on cut amount changes the layout versus no LFO
        Params q = base; q.lfo[1].dest = DestCut; q.lfo[1].shape = ShapeSquare; q.lfo[1].depth = -1.0f; q.lfo[1].rateIdx = 1;
        auto a = run (512, true, base, bpm, 20, sr), b = run (512, true, q, bpm, 20, sr);
        double dif = 0; for (size_t n = 0; n < a.size(); ++n) dif = std::max (dif, (double) std::fabs (a[n] - b[n]));
        CHECK (dif > 1e-3, "cut LFO changes nothing");
    }

    // 4. step sequencer: exact delays
    {
        Params p; p.fadeMs = 2.0f; p.seqMode = ModeSteps; p.phraseBars = 1; p.stepCount = 4; p.stepLen16 = 4.0f; p.mix = 1.0f;
        for (auto& s : p.steps) s = Step(); // all off
        p.steps[1].type = 1; p.steps[1].repeats = 4; p.steps[1].back = 0;       // 16ths 4..8 : slices of 1 -> delays 0,1,2,3
        p.steps[2].type = 1; p.steps[2].repeats = 1; p.steps[2].back = 4;       // 16ths 8..12 : plays audio 4 16ths ago
        p.steps[3].type = 1; p.steps[3].repeats = 2; p.steps[3].reverse = true; // reversed
        auto o = run (333, true, p, bpm, 20, sr);
        const double s16 = 60.0 / bpm / 4.0 * sr;
        const long bar = 5 * 16;   // check bar index 5
        auto delayAt = [&] (double x16) { long n = (long) ((bar + x16) * s16); return ((double) n - o[(size_t) n] / 1e-6) / s16; };
        for (int k = 0; k < 4; ++k)
        {
            double d = delayAt (4 + k + 0.5);
            CHECK (std::fabs (d - k) < 0.01, "step1 slice %d expected delay %d, got %.3f", k, k, d);
        }
        CHECK (std::fabs (delayAt (0.5)) < 0.01, "step0 should be dry, got %.3f", delayAt (0.5));
        CHECK (std::fabs (delayAt (8.5) - 4.0) < 0.01, "step2 expected delay 4, got %.3f", delayAt (8.5));
        // reversed step (16ths 12..16, 2 repeats => slice 2): at inBlock=1 (x=13): source=blockStart - s + (slice - 1) ... delay = inBlock + s - slice + sliceT
        double d13 = delayAt (13.0 + 0.01), d15 = delayAt (15.0 + 0.01);
        printf ("reverse step delays (16ths): at 13.0 -> %.3f, at 15.0 -> %.3f\n", d13, d15);
        CHECK (d13 > 0 && d15 > 0, "reverse delays must be positive");
        // reversed playback: output value should DEcrease over time inside a slice (ramp input)
        long n0 = (long) ((bar + 12.3) * s16);
        CHECK (o[(size_t) n0 + 400] < o[(size_t) n0], "reversed step does not play backwards");

        // forced dry + random beneath
        Params q = base; q.seqMode = ModeStepsRandom; q.stepCount = 16; q.stepLen16 = 1.0f; q.cutAmount = 1.0f; q.fillProb = 0;
        for (auto& s : q.steps) s = Step();
        for (int i = 0; i < 16; ++i) q.steps[i].type = (i % 2) ? 2 : 0;   // odd steps forced dry
        auto o2 = run (512, true, q, bpm, 20, sr);
        long bad = 0, tot = 0;
        for (long n = (long) (16 * 4 * s16 * 0 + 4 * 16 * s16); n < (long) (8 * 16 * s16); ++n)
        {
            double x16 = std::fmod ((double) n / s16, 16.0);
            if (((int) std::floor (x16)) % 2 == 1)
            {
                // away from step edges (crossfade)
                double fr = x16 - std::floor (x16); if (fr < 0.1 || fr > 0.9) continue;
                ++tot; if (std::fabs ((double) n - o2[(size_t) n] / 1e-6) > 1.0) ++bad;
            }
        }
        CHECK (bad == 0 && tot > 0, "forced-dry steps were not dry (bad=%ld of %ld)", bad, tot);
        printf ("sequencer exact-delay and forced-dry checks done\n");

        // probability 0 never fires
        Params z; z.seqMode = ModeSteps; z.stepCount = 4; z.stepLen16 = 4; z.phraseBars = 1;
        for (int i = 0; i < 4; ++i) { z.steps[i].type = 1; z.steps[i].prob = 0; z.steps[i].repeats = 4; }
        auto o3 = run (512, true, z, bpm, 10, sr);
        double md; long dry; futureRun (o3, md, dry);
        CHECK (dry == (long) o3.size(), "prob 0 steps still cut");
    }

    // 5. determinism across block sizes, clicks, hold, odd meters
    {
        Params p = base; p.algo = AlgoGroove;
        p.lfo[0].dest = DestCut; p.lfo[0].shape = ShapeSmooth; p.lfo[0].depth = 0.5f;
        auto a = run (64, false, p, bpm, 30, sr), b = run (1000, false, p, bpm, 30, sr);
        double diff = 0; for (size_t n = 0; n < a.size(); ++n) diff = std::max (diff, (double) std::fabs (a[n] - b[n]));
        printf ("block independence: max diff = %g\n", diff);
        CHECK (diff < 1e-3, "block size changes the result");

        auto s = run (256, false, base, bpm, 40, sr);
        double outStep = 0; for (size_t n = 1; n < s.size(); ++n) outStep = std::max (outStep, (double) std::fabs (s[n] - s[n - 1]));
        printf ("click check: max step %.4f (input sine max %.4f)\n", outStep, 0.5 * 2 * M_PI * 220.0 / sr);
        CHECK (outStep < 0.12, "clicks detected");

        Params h = base; h.hold = true; h.holdSlice = 1.0f;
        auto ho = run (512, true, h, bpm, 5, sr);
        double md; long dry; long fr = futureRun (ho, md, dry);
        CHECK (fr <= 100, "hold reads future");

        Params x = base; x.phraseBars = 8; x.blockMin = 1; x.blockMax = 16; x.maxRepeats = 16; x.reach = 32; x.fillLen = 16; x.algo = AlgoEscalate;
        x.lfo[2].dest = DestBlockSize; x.lfo[2].depth = 1.0f; x.lfo[2].shape = ShapeDrift;
        auto xo = run (480, true, x, 60.0, 120, sr, 7, 8);
        fr = futureRun (xo, md, dry);
        printf ("extreme 60bpm 7/8: longest future run=%ld, maxDelay=%.2fs\n", fr, md / sr);
        CHECK (fr <= 100 && md / sr < 31.0, "extreme settings misbehave");
    }

    printf (failures ? "\n%d CHECK(S) FAILED\n" : "\nALL CHECKS PASSED\n", failures);
    return failures ? 1 : 0;
}
