#pragma once
// Liberty EQ sound engine. Standard library only: the plugin wrapper, the offline
// tests and the window all use the same code.
#include <atomic>
#include <memory>

#include "linear.h"
#include "real.h"
#include "bands.h"

namespace liberty { namespace eq {

class EqEngine
{
public:
    static constexpr int SUB = 32; // control-rate step in samples

    EqEngine();
    ~EqEngine();

    void prepare (double sampleRate);   // allocates; not for the audio thread
    void reset();                       // audio thread safe
    void setSettings (const Settings& s) { target = s; }

    static int latencyForMode (int mode, double sampleRate);
    int latency() const { return latencyForMode (curPhase, fs); }

    // In place. sl/sr is the sidechain input (may be null).
    void process (float* l, float* r, int n, const float* sl, const float* sr);

    // Read by the window (any thread; values are approximate).
    std::atomic<float> dynOffsetDb[kDynSlots];
    std::atomic<float> autoGainDb { 0.0f };

private:
    struct BandSm { double logf = 6.9, gain = 0, q = 1, amt = 0.2, pos = 0, onMix = 0; };
    struct BandKey { int shape = -1, mode = -1; double f = 0, g = 0, q = 0, amt = 0, pos = 0; bool gq = false; };
    struct DynState
    {
        dsp::BiquadState det;
        dsp::Coef coef;
        double env = 0, offset = 0;
        double detF = -1, detQ = -1;
        int detShape = -1;
    };

    void processSub (float* l, float* r, int m, const float* sl, const float* sr);
    void updateSmoothing();
    void updateDynamics (int m, const double* mono, const double* sc, bool hasSc);
    void updateBand (int b);
    void processBandsTime (double* l, double* r, int m);
    void computeAutoGain();
    void switchMode (int mode);
    void designPost();

    double fs = 48000;
    Settings target;
    int curPhase = pmZeroLatency;
    bool snap = true;
    int fadeSamples = 0;
    int subCount = 0;
    bool changedSincePublish = true;

    BandSm sm[kBands];
    BandKey key[kBands];
    BandReal real[kBands];
    dsp::BiquadState stA[kBands][kMaxSections], stB[kBands][kMaxSections];
    DynState dyn[kDynSlots];
    double dynBand[kBands] = {};

    std::unique_ptr<LinearConvolver> conv[2];
    Realization pubBuf;

    // Post chain
    struct Post
    {
        double bass = 0, treble = 0, width = 1, monoLogF = 4.6, pan = 0, outDb = 0, autoDb = 0;
        double monoMix = 0, bypassMix = 0;
        double bassDes = 1e9, trebleDes = 1e9, monoDes = -1;
        dsp::Coef bassC, trebleC, lpC, hpC;
        dsp::BiquadState bassS[2], trebleS[2], lpS[2][2], hpS[2][2];
    } post;

    std::vector<double> dryBuf[2];
    int dryPos = 0, dryDelay = 0;
};

}} // namespace liberty::eq
