#pragma once
// Frequency response helpers shared by the window (curve drawing) and the offline tests.
#include <vector>

#include "bands.h"

namespace liberty { namespace eq {

// Magnitude in dB of one band at the given frequencies (mono view: the A coefficient set).
inline void bandResponseDb (const BandSettings& b, double extraGainDb, bool gainQ, double fs, const double* freqs, int n, double* outDb)
{
    BandDesignInput in;
    in.shape = b.shape; in.freq = b.freq; in.gain = b.gain + extraGainDb; in.q = b.q; in.amt = b.amt; in.gainQ = gainQ;
    dsp::Coef c[kMaxSections];
    const int ns = designBand (in, fs, c);
    for (int i = 0; i < n; ++i)
    {
        const double w = 2.0 * dsp::kPi * freqs[i] / fs;
        const double cw = std::cos (w), sw = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
        double m = 1.0;
        for (int s = 0; s < ns; ++s) m *= dsp::mag2 (c[s], cw, sw, c2, s2);
        outDb[i] = 10.0 * std::log10 (m < 1e-30 ? 1e-30 : m);
    }
}

// Whole curve (sum of the enabled bands) in dB. dynOffsets may be null (12 values, dB).
inline void curveDb (const Settings& st, const float* dynOffsetsPerSlot, double fs, const double* freqs, int n, double* outDb)
{
    std::vector<double> tmp ((size_t) n);
    for (int i = 0; i < n; ++i) outDb[i] = 0.0;
    double bandDyn[kBands] = {};
    if (dynOffsetsPerSlot)
        for (int d = 0; d < kDynSlots; ++d)
            if (st.dyn[d].src >= 0 && st.dyn[d].src < kBands) bandDyn[st.dyn[d].src] += dynOffsetsPerSlot[d];
    for (int b = 0; b < kBands; ++b)
    {
        if (!st.band[b].on) continue;
        const bool dynOk = st.band[b].shape == sBell || st.band[b].shape == sLowShelf || st.band[b].shape == sHighShelf;
        bandResponseDb (st.band[b], dynOk ? bandDyn[b] : 0.0, st.g.gainQ, fs, freqs, n, tmp.data());
        for (int i = 0; i < n; ++i) outDb[i] += tmp[(size_t) i];
    }
}

}} // namespace liberty::eq
