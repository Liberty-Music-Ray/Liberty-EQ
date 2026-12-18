// Offline tests for the Liberty EQ sound engine. No audio hardware, no plugin host.
// Build: see plugins/EQ/tests/run_tests.sh
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "../source/dsp/engine.h"
#include "../source/dsp/response.h"

using namespace liberty::eq;
namespace dsp = liberty::dsp;

static int g_fail = 0, g_pass = 0;
static void check (bool ok, const char* what, double a = 0, double b = 0)
{
    if (ok) { ++g_pass; std::printf ("  PASS  %s\n", what); }
    else { ++g_fail; std::printf ("  FAIL  %s   (got %.4f, wanted %.4f)\n", what, a, b); }
}
static bool near (double a, double b, double tol) { return std::fabs (a - b) <= tol; }

static const double FS = 48000.0;

// Run a sine through the engine, return the output level in dB relative to the input (left channel).
static double measureGainDb (EqEngine& e, double freq, int settleMs = 300, int measureMs = 200, double amp = 0.25)
{
    const int total = (int) (FS * (settleMs + measureMs) / 1000.0);
    const int settle = (int) (FS * settleMs / 1000.0);
    std::vector<float> l ((size_t) total), r ((size_t) total);
    for (int i = 0; i < total; ++i) { l[(size_t) i] = r[(size_t) i] = (float) (amp * std::sin (2 * dsp::kPi * freq * i / FS)); }
    for (int pos = 0; pos < total; pos += 480)
        e.process (&l[(size_t) pos], &r[(size_t) pos], std::min (480, total - pos), nullptr, nullptr);
    double s = 0;
    for (int i = settle; i < total; ++i) s += (double) l[(size_t) i] * l[(size_t) i];
    const double rms = std::sqrt (s / (total - settle));
    return 20 * std::log10 (rms / (amp / std::sqrt (2.0)));
}

static EqEngine* makeEngine (const Settings& s)
{
    EqEngine* e = new EqEngine();
    e->prepare (FS);
    e->setSettings (s);
    return e;
}

static void testShapes()
{
    std::printf ("Filter shapes (engine output vs analytic response)\n");
    struct Case { const char* name; int shape; double f, g, q, amt; double probe; };
    const Case cases[] = {
        {"bell +9 dB at 1 kHz, probe 1 kHz", sBell, 1000, 9, 1, 0.2, 1000},
        {"bell -12 dB at 200 Hz Q 4, probe 200 Hz", sBell, 200, -12, 4, 0.2, 200},
        {"low shelf +6 dB at 150 Hz, probe 40 Hz", sLowShelf, 150, 6, 0.71, 0.2, 40},
        {"high shelf -8 dB at 4 kHz, probe 15 kHz", sHighShelf, 4000, -8, 0.71, 0.2, 15000},
        {"notch at 1 kHz Q 8, probe 1 kHz", sNotch, 1000, 0, 8, 0.2, 1000},
        {"low cut 24 dB/oct at 100 Hz, probe 50 Hz", sLowCut, 100, 0, 1, 0.2, 50},
        {"low cut 96 dB/oct at 100 Hz, probe 70 Hz", sLowCut, 100, 0, 1, 1.0, 70},
        {"high cut 12 dB/oct at 5 kHz, probe 10 kHz", sHighCut, 5000, 0, 1, 1.0 / 15.0, 10000},
        {"band pass at 2 kHz Q 2, probe 500 Hz", sBandPass, 2000, 0, 2, 0.2, 500},
        {"tilt +6 dB at 1 kHz, probe 8 kHz", sTilt, 1000, 6, 0.7, 0.2, 8000},
        {"step up +12 dB at 3 kHz, probe 10 kHz", sStepUp, 3000, 12, 1, 1.0, 10000},
        {"arch +6 dB at 500 Hz, probe 500 Hz", sArch, 500, 6, 1, 0.2, 500},
        {"wave +6 dB at 1 kHz, probe 1 kHz", sWave, 1000, 6, 1, 0.5, 1000},
    };
    for (const auto& c : cases)
    {
        Settings s = defaultSettings();
        s.band[0].on = true; s.band[0].shape = c.shape; s.band[0].freq = c.f; s.band[0].gain = c.g;
        s.band[0].q = c.q; s.band[0].amt = c.amt;
        EqEngine* e = makeEngine (s);
        const double measured = measureGainDb (*e, c.probe);
        double expect[1];
        const double fr[1] = { c.probe };
        curveDb (s, nullptr, FS, fr, 1, expect);
        char msg[160];
        std::snprintf (msg, sizeof msg, "%s: engine %.2f dB, analytic %.2f dB", c.name, measured, expect[0]);
        const bool deep = measured < -100 && expect[0] < -100; // a notch at its exact centre is limited by float precision
        check (deep || near (measured, expect[0], 0.25), msg, measured, expect[0]);
        delete e;
    }
    // Known values
    {
        Settings s = defaultSettings();
        s.band[0].on = true; s.band[0].shape = sBell; s.band[0].freq = 1000; s.band[0].gain = 9; s.band[0].q = 1;
        EqEngine* e = makeEngine (s);
        check (near (measureGainDb (*e, 1000), 9.0, 0.15), "bell centre gain equals the Gain setting (+9 dB)", measureGainDb (*e, 1000), 9.0);
        delete e;
    }
    {
        Settings s = defaultSettings();
        s.band[0].on = true; s.band[0].shape = sLowCut; s.band[0].freq = 1000; s.band[0].amt = 3.0 / 15.0; // order 4
        EqEngine* e = makeEngine (s);
        const double a = measureGainDb (*e, 500), b = measureGainDb (*e, 250);
        check (near (a - b, 24.0, 2.0), "low cut order 4: about 24 dB per octave below the corner", a - b, -24.0);
        check (near (measureGainDb (*e, 1000), -3.01, 0.3), "low cut corner is -3 dB", measureGainDb (*e, 1000), -3.01);
        delete e;
    }
}

static void testStereo()
{
    std::printf ("Stereo placement\n");
    auto run = [&] (int mode, double pos, bool sideOnly, double* outDbL, double* outDbR)
    {
        Settings s = defaultSettings();
        s.band[0].on = true; s.band[0].shape = sBell; s.band[0].freq = 1000; s.band[0].gain = -12; s.band[0].q = 1;
        s.band[0].mode = mode; s.band[0].pos = pos;
        EqEngine* e = makeEngine (s);
        const int total = (int) (FS * 0.5);
        std::vector<float> l ((size_t) total), r ((size_t) total);
        for (int i = 0; i < total; ++i)
        {
            const float x = (float) (0.25 * std::sin (2 * dsp::kPi * 1000.0 * i / FS));
            if (sideOnly) { l[(size_t) i] = x; r[(size_t) i] = -x; } else { l[(size_t) i] = x; r[(size_t) i] = x; }
        }
        for (int p = 0; p < total; p += 480) e->process (&l[(size_t) p], &r[(size_t) p], std::min (480, total - p), nullptr, nullptr);
        double sl = 0, sr = 0;
        for (int i = total / 2; i < total; ++i) { sl += (double) l[(size_t) i] * l[(size_t) i]; sr += (double) r[(size_t) i] * r[(size_t) i]; }
        const double ref = 0.25 / std::sqrt (2.0);
        *outDbL = 20 * std::log10 (std::sqrt (sl / (total / 2)) / ref);
        *outDbR = 20 * std::log10 (std::sqrt (sr / (total / 2)) / ref);
        delete e;
    };
    double a, b;
    run (smStereo, 0, false, &a, &b);
    check (near (a, -12, 0.3) && near (b, -12, 0.3), "stereo mode cuts both channels equally", a, -12);
    run (smLeftRight, 1.0, false, &a, &b);
    check (near (a, 0, 0.3) && near (b, -12, 0.3), "L/R, position +100%: left untouched, right gets the cut", a, 0);
    run (smLeftRight, -1.0, false, &a, &b);
    check (near (a, -12, 0.3) && near (b, 0, 0.3), "L/R, position -100%: right untouched, left gets the cut", b, 0);
    run (smMidSide, 0.0, false, &a, &b);
    check (near (a, -12, 0.3), "M/S, centred: mono signal is cut like stereo mode", a, -12);
    run (smMidSide, 1.0, false, &a, &b);
    check (near (a, 0, 0.3), "M/S, position +100%: mid is untouched (mono signal unchanged)", a, 0);
    run (smMidSide, 1.0, true, &a, &b);
    check (near (a, -12, 0.3), "M/S, position +100%: side is cut (side-only signal -12 dB)", a, -12);
    run (smMidSide, -1.0, true, &a, &b);
    check (near (a, 0, 0.3), "M/S, position -100%: side untouched", a, 0);
}

static void testDynamics()
{
    std::printf ("Dynamic slots\n");
    auto level = [&] (double ampDb, int trig, double thr, double range, int det, bool withSc, double scAmpDb)
    {
        Settings s = defaultSettings();
        s.band[0].on = true; s.band[0].shape = sBell; s.band[0].freq = 1000; s.band[0].gain = 0; s.band[0].q = 1;
        s.dyn[0].on = true; s.dyn[0].src = 0; s.dyn[0].thr = thr; s.dyn[0].range = range; s.dyn[0].trig = trig;
        s.dyn[0].att = 5; s.dyn[0].rel = 50; s.dyn[0].det = det;
        EqEngine* e = makeEngine (s);
        const int total = (int) (FS * 1.0);
        std::vector<float> l ((size_t) total), r ((size_t) total), sc ((size_t) total);
        const double a = std::pow (10.0, ampDb / 20), b = std::pow (10.0, scAmpDb / 20);
        for (int i = 0; i < total; ++i)
        {
            l[(size_t) i] = r[(size_t) i] = (float) (a * std::sin (2 * dsp::kPi * 1000.0 * i / FS));
            sc[(size_t) i] = (float) (b * std::sin (2 * dsp::kPi * 1000.0 * i / FS));
        }
        for (int p = 0; p < total; p += 480)
            e->process (&l[(size_t) p], &r[(size_t) p], std::min (480, total - p), withSc ? &sc[(size_t) p] : nullptr, withSc ? &sc[(size_t) p] : nullptr);
        double ss = 0;
        for (int i = total / 2; i < total; ++i) ss += (double) l[(size_t) i] * l[(size_t) i];
        const double out = std::sqrt (ss / (total / 2));
        delete e;
        return 20 * std::log10 (out / (a / std::sqrt (2.0)));
    };
    double v = level (-6, 0, -30, -12, 0, false, 0);
    check (near (v, -12, 1.0), "loud tone above threshold: full Range cut (-12 dB)", v, -12);
    v = level (-50, 0, -30, -12, 0, false, 0);
    check (near (v, 0, 0.3), "quiet tone below threshold: no change", v, 0);
    v = level (-50, 1, -30, 6, 0, false, 0);
    check (near (v, 6, 1.0), "trigger Below: quiet tone gets the +6 dB boost", v, 6);
    v = level (-6, 1, -30, 6, 0, false, 0);
    check (near (v, 0, 0.3), "trigger Below: loud tone is left alone", v, 0);
    v = level (-50, 0, -30, -12, 1, true, -6);
    check (near (v, -12, 1.0), "sidechain detection: loud sidechain ducks a quiet main signal", v, -12);
    v = level (-6, 0, -30, -12, 1, true, -60);
    check (near (v, 0, 0.3), "sidechain detection: quiet sidechain leaves a loud main signal alone", v, 0);
    {
        // Slot beyond the active count must do nothing.
        Settings s = defaultSettings();
        s.band[0].on = true; s.band[0].freq = 1000;
        s.dyn[7].on = true; s.dyn[7].src = 0; s.dyn[7].thr = -60; s.dyn[7].range = -20;
        s.g.dynSlotsIndex = 0; // 3 slots
        EqEngine* e = makeEngine (s);
        check (near (measureGainDb (*e, 1000), 0.0, 0.2), "slot 8 ignored when only 3 slots are active", 0, 0);
        delete e;
    }
}

static void testLinearPhase()
{
    std::printf ("Linear phase\n");
    for (int mode = pmLinearMedium; mode <= pmLinearHigh; ++mode)
    {
        Settings s = defaultSettings();
        s.band[0].on = true; s.band[0].shape = sBell; s.band[0].freq = 1000; s.band[0].gain = 12; s.band[0].q = 2;
        s.band[1].on = true; s.band[1].shape = sLowCut; s.band[1].freq = 40; s.band[1].amt = 3.0 / 15.0;
        s.band[2].on = true; s.band[2].shape = sHighShelf; s.band[2].freq = 6000; s.band[2].gain = -6; s.band[2].q = 0.7;
        s.g.phase = mode;
        EqEngine e;
        e.prepare (FS);
        e.setSettings (s);
        const int lat = e.latencyForMode (mode, FS);
        const int total = lat * 2 + 8192;
        std::vector<float> l ((size_t) total, 0.0f), r ((size_t) total, 0.0f);
        // The first block triggers the mode switch (which resets). Prime with silence, then send the impulse.
        for (int p = 0; p < 2048; p += 512) e.process (&l[(size_t) p], &r[(size_t) p], 512, nullptr, nullptr);
        // Give the worker thread time to build the kernel, feeding silence.
        for (int rounds = 0; rounds < 40; ++rounds)
        {
            std::vector<float> a (512, 0.0f), b (512, 0.0f);
            e.process (a.data(), b.data(), 512, nullptr, nullptr);
            std::this_thread::sleep_for (std::chrono::milliseconds (10));
        }
        // Flush the cross-fade
        for (int rounds = 0; rounds < 8; ++rounds) { std::vector<float> a (512, 0.0f), b (512, 0.0f); e.process (a.data(), b.data(), 512, nullptr, nullptr); }
        // Wait for fade-in (30 ms) already done by now. Send impulse.
        std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f);
        l[0] = 1.0f; r[0] = 1.0f;
        for (int p = 0; p < total; p += 512) e.process (&l[(size_t) p], &r[(size_t) p], std::min (512, total - p), nullptr, nullptr);
        int peak = 0; float pv = 0;
        for (int i = 0; i < total; ++i) if (std::fabs (l[(size_t) i]) > pv) { pv = std::fabs (l[(size_t) i]); peak = i; }
        char msg[200];
        std::snprintf (msg, sizeof msg, "mode %d: impulse peak at %d, latency %d (peak %.3f)", mode, peak, lat, pv);
        check (std::abs (peak - (lat - LinearConvolver::B)) <= 2 || std::abs (peak - lat) <= 2, msg, peak, lat);
        // Symmetry about the peak
        double asym = 0, tot = 0;
        for (int k = 1; k < 2000; ++k)
        {
            const double a = l[(size_t) (peak + k)], b = l[(size_t) (peak - k)];
            asym += (a - b) * (a - b); tot += a * a + b * b;
        }
        std::snprintf (msg, sizeof msg, "mode %d: impulse response is symmetric (asymmetry %.2e of energy)", mode, asym / (tot + 1e-30));
        check (asym / (tot + 1e-30) < 1e-3, msg, asym / tot, 0);
        // Magnitude vs analytic
        liberty::dsp::FFT fft (16384);
        std::vector<liberty::dsp::Cx> z (16384);
        for (int i = 0; i < 16384; ++i) { z[(size_t) i].r = (peak - 8192 + i >= 0 && peak - 8192 + i < total) ? l[(size_t) (peak - 8192 + i)] : 0; z[(size_t) i].i = 0; }
        fft.forward (z.data());
        double worst = 0;
        for (double f : { 60.0, 100.0, 300.0, 700.0, 1000.0, 1500.0, 4000.0, 8000.0, 12000.0 })
        {
            const int k = (int) std::lround (f / FS * 16384);
            const double m = 20 * std::log10 (std::hypot (z[(size_t) k].r, z[(size_t) k].i));
            const double fr[1] = { (double) k * FS / 16384 };
            double want[1];
            curveDb (s, nullptr, FS, fr, 1, want);
            worst = std::max (worst, std::fabs (m - want[0]));
        }
        std::snprintf (msg, sizeof msg, "mode %d: kernel magnitude within %.2f dB of the analytic curve at 9 test frequencies", mode, worst);
        check (worst < 1.0, msg, worst, 0);
    }
}

static void testClicks()
{
    std::printf ("Clicks: biggest sample-to-sample step while controls change (a 1 kHz tone at 0.25 steps by at most 0.033 on its own)\n");
    struct Ev { const char* name; int when; void (*apply)(Settings&); };
    const Ev events[] = {
        {"enable a +12 dB band", 20, [] (Settings& s) { s.band[0].on = true; s.band[0].gain = 12; s.band[0].freq = 1000; }},
        {"sweep a band's frequency", 20, [] (Settings& s) { s.band[0].on = true; s.band[0].gain = 12; s.band[0].freq = 2500; }},
        {"toggle bypass", 20, [] (Settings& s) { s.band[0].on = true; s.band[0].gain = 12; s.g.bypass = true; }},
        {"turn mono-below on", 20, [] (Settings& s) { s.g.monoOn = true; s.g.monoFreq = 300; }},
        {"change output gain by 12 dB", 20, [] (Settings& s) { s.g.out = 12; }},
        {"switch to linear phase and back", 20, [] (Settings& s) { s.g.phase = pmLinearMedium; }},
    };
    for (const auto& ev : events)
    {
        Settings s0 = defaultSettings();
        s0.band[0].on = true; s0.band[0].freq = 1000; s0.band[0].gain = 0;
        EqEngine e;
        e.prepare (FS);
        e.setSettings (s0);
        std::vector<float> all;
        double ph = 0;
        float prev = 0;
        double worst = 0;
        for (int blk = 0; blk < 120; ++blk)
        {
            if (blk == ev.when)
            {
                Settings s1 = s0; ev.apply (s1); e.setSettings (s1);
            }
            if (blk == ev.when + 60 && s0.g.phase == pmZeroLatency && std::string (ev.name).find ("back") != std::string::npos)
                e.setSettings (s0);
            std::vector<float> l (480), r (480);
            for (int i = 0; i < 480; ++i) { l[(size_t) i] = r[(size_t) i] = (float) (0.25 * std::sin (ph)); ph += 2 * dsp::kPi * 1000.0 / FS; }
            e.process (l.data(), r.data(), 480, nullptr, nullptr);
            // skip the very first block (start-up) and the linear-phase warm-up
            for (int i = 0; i < 480; ++i)
            {
                if (blk > 2 && !(ev.when <= blk && blk < ev.when + 14 && std::string (ev.name).find ("linear") != std::string::npos))
                    worst = std::max (worst, (double) std::fabs (l[(size_t) i] - prev));
                prev = l[(size_t) i];
            }
        }
        char msg[160];
        std::snprintf (msg, sizeof msg, "%s: largest step %.3f", ev.name, worst);
        check (worst < 0.2, msg, worst, 0.2);
    }
}

static void testFuzz()
{
    std::printf ("Stress: random settings change every block, both phase modes, no NaN or runaway levels\n");
    std::mt19937 rng (7);
    auto u = [&] (double lo, double hi) { return std::uniform_real_distribution<double> (lo, hi) (rng); };
    for (int phase = 0; phase < 3; ++phase)
    {
        EqEngine e;
        e.prepare (FS);
        std::vector<float> l (480), r (480), sc (480);
        double worstPeak = 0;
        bool bad = false;
        for (int blk = 0; blk < 800 && !bad; ++blk)
        {
            Settings s = defaultSettings();
            for (int b = 0; b < kBands; ++b)
            {
                s.band[b].on = u (0, 1) < 0.7;
                s.band[b].shape = (int) u (0, kNumShapes - 0.01);
                s.band[b].freq = std::exp (u (std::log (10.0), std::log (30000.0)));
                s.band[b].gain = u (-30, 30); s.band[b].q = std::exp (u (std::log (0.1), std::log (40.0)));
                s.band[b].amt = u (0, 1); s.band[b].mode = (int) u (0, 2.99); s.band[b].pos = u (-1, 1);
            }
            for (int d = 0; d < kDynSlots; ++d)
            {
                s.dyn[d].on = u (0, 1) < 0.5; s.dyn[d].src = (int) u (0, 11.99); s.dyn[d].thr = u (-60, 0);
                s.dyn[d].range = u (-30, 30); s.dyn[d].att = u (0.5, 200); s.dyn[d].rel = u (5, 1000);
                s.dyn[d].trig = (int) u (0, 1.99); s.dyn[d].det = (int) u (0, 1.99);
            }
            s.g.out = u (-24, 24); s.g.bass = u (-12, 12); s.g.treble = u (-12, 12); s.g.width = u (0, 2); s.g.pan = u (-1, 1);
            s.g.monoOn = u (0, 1) < 0.5; s.g.monoFreq = u (20, 300); s.g.autoGain = u (0, 1) < 0.5; s.g.gainQ = u (0, 1) < 0.5;
            s.g.phase = phase; s.g.dynSlotsIndex = (int) u (0, 2.99); s.g.bypass = u (0, 1) < 0.1;
            e.setSettings (s);
            for (int i = 0; i < 480; ++i)
            {
                l[(size_t) i] = (float) u (-0.5, 0.5); r[(size_t) i] = (float) u (-0.5, 0.5); sc[(size_t) i] = (float) u (-0.5, 0.5);
            }
            e.process (l.data(), r.data(), 480, blk % 2 ? sc.data() : nullptr, blk % 2 ? sc.data() : nullptr);
            for (int i = 0; i < 480; ++i)
            {
                if (!std::isfinite (l[(size_t) i]) || !std::isfinite (r[(size_t) i])) bad = true;
                worstPeak = std::max (worstPeak, (double) std::max (std::fabs (l[(size_t) i]), std::fabs (r[(size_t) i])));
            }
        }
        char msg[160];
        std::snprintf (msg, sizeof msg, "phase mode %d: all samples finite (largest peak %.1f)", phase, worstPeak);
        check (!bad && worstPeak < 1e5, msg);
    }
}

static void testSpeed()
{
    std::printf ("CPU use (48 kHz stereo, all 12 bands on, 6 dynamic slots, 2 channels)\n");
    for (int phase = 0; phase < 3; ++phase)
    {
        Settings s = defaultSettings();
        for (int b = 0; b < kBands; ++b)
        {
            s.band[b].on = true; s.band[b].freq = 80 * std::pow (1.55, b); s.band[b].gain = (b % 2 ? 4 : -4);
            s.band[b].shape = (b == 0) ? sLowCut : (b == 11 ? sHighCut : sBell);
            s.band[b].amt = (b == 0 || b == 11) ? 0.5 : 0.2;
        }
        for (int d = 0; d < 6; ++d) { s.dyn[d].on = true; s.dyn[d].src = d + 1; }
        s.g.phase = phase; s.g.autoGain = true; s.g.monoOn = true; s.g.bass = 2; s.g.treble = -2;
        EqEngine e;
        e.prepare (FS);
        e.setSettings (s);
        std::vector<float> l (512), r (512);
        std::mt19937 rng (3);
        std::uniform_real_distribution<float> d (-0.3f, 0.3f);
        const int blocks = (int) (FS * 10 / 512);
        double worst = 0, sum = 0;
        for (int blk = 0; blk < blocks; ++blk)
        {
            for (int i = 0; i < 512; ++i) { l[(size_t) i] = d (rng); r[(size_t) i] = d (rng); }
            const auto t0 = std::chrono::steady_clock::now();
            e.process (l.data(), r.data(), 512, nullptr, nullptr);
            const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
            sum += ms; worst = std::max (worst, ms);
        }
        const double budget = 512.0 / FS * 1000.0;
        std::printf ("  phase mode %d: average %.3f ms per 512-sample block (%.1f%% of real time), worst block %.2f ms (budget %.1f ms)\n",
                     phase, sum / blocks, 100.0 * (sum / blocks) / budget, worst, budget);
        check (sum / blocks < budget * 0.5, "average load under 50% of one core's real-time budget");
    }
}

int main()
{
    testShapes();
    testStereo();
    testDynamics();
    testLinearPhase();
    testClicks();
    testFuzz();
    testSpeed();
    std::printf ("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
