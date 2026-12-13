#include "../Source/CutEngine.h"
#include <cstdio>
#include <cmath>
#include <vector>
using namespace psycut;

static std::vector<float> run (int blockSize, bool ramp, Params p, double bpm, int seconds, double sr, int sigNum = 4, int sigDen = 4)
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

int main()
{
    const double sr = 48000.0, bpm = 143.7;
    Params p; p.fadeMs = 2.0f; p.cutAmount = 0.7f; p.shuffle = 0.5f; p.reverse = 0.2f; p.fillProb = 1.0f;

    // 1. causality: output sample must come from the past (delay >= 0) when input is a ramp
    auto o = run (512, true, p, bpm, 40, sr);
    long bad = 0, dry = 0, cut = 0, runLen = 0, maxRun = 0; double maxDelay = 0;
    for (size_t n = 0; n < o.size(); ++n)
    {
        double src = o[n] / 1e-6;
        double d = (double) n - src;
        if (std::isnan (o[n])) { ++bad; continue; }
        if (d < -1.5) { ++bad; ++runLen; maxRun = std::max (maxRun, runLen); } else runLen = 0;   // 'future' samples = bug, except short crossfade blends
        if (std::fabs (d) < 0.5) ++dry; else ++cut;
        maxDelay = std::max (maxDelay, d);
    }
    printf ("causality: bad=%ld longest bad run=%ld (xfade=96) dry=%ld cut=%ld maxDelay=%.2fs\n", bad, maxRun, dry, cut, maxDelay / sr);

    // 2. block-size independence
    auto a = run (64, false, p, bpm, 30, sr);
    auto b = run (1000, false, p, bpm, 30, sr);
    auto c = run (333, false, p, bpm, 30, sr);
    double diff = 0, diff2 = 0;
    for (size_t n = 0; n < a.size(); ++n) { diff = std::max (diff, (double) std::fabs (a[n] - b[n])); diff2 = std::max (diff2, (double) std::fabs (a[n] - c[n])); }
    printf ("block independence: max diff 64 vs 1000 = %g, 64 vs 333 = %g\n", diff, diff2);

    // 3. click check on a sine: biggest sample-to-sample step vs the input's
    double inStep = 0, outStep = 0; long clicks = 0;
    auto s = run (256, false, p, bpm, 40, sr);
    inStep = 0.5 * 2 * M_PI * 220.0 / sr;
    for (size_t n = 1; n < s.size(); ++n)
    {
        double d = std::fabs (s[n] - s[n - 1]);
        outStep = std::max (outStep, d);
        if (d > 0.12) ++clicks;
    }
    printf ("click check: input max step %.4f, output max step %.4f, steps>0.12: %ld\n", inStep, outStep, clicks);

    // 4. hold
    Params h = p; h.hold = true; h.holdSlice = 1.0f;
    auto ho = run (512, true, h, bpm, 5, sr);
    long hb = 0; double hm = 0;
    for (size_t n = 0; n < ho.size(); ++n) { double d = (double) n - ho[n] / 1e-6; if (d < -1.5) ++hb; hm = std::max (hm, d); }
    printf ("hold: bad=%ld maxDelay=%.3fs\n", hb, hm / sr);

    // 5. odd time signatures + extreme params don't blow up
    Params x = p; x.phraseBars = 8; x.blockMin = 1; x.blockMax = 16; x.maxRepeats = 16; x.reach = 32; x.fillLen = 16;
    auto xo = run (480, true, x, 60.0, 120, sr, 7, 8);
    long xb = 0; double xm = 0;
    for (size_t n = 0; n < xo.size(); ++n) { double d = (double) n - xo[n] / 1e-6; if (std::isnan (xo[n]) || d < -1.5) ++xb; xm = std::max (xm, d); }
    printf ("extreme (60bpm 7/8, 8 bars): bad=%ld maxDelay=%.2fs (buffer 32s)\n", xb, xm / sr);
    return 0;
}
