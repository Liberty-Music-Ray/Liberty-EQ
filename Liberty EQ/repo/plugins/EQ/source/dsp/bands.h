#pragma once
#include <cstdlib>
// Turns one band's settings into a list of biquad sections.
#include "biquad.h"
#include "../eq_params.h"

namespace liberty { namespace eq {

inline bool shapeHasGain (int s)
{
    return s == sBell || s == sLowShelf || s == sHighShelf || s == sTilt || s == sStepDown || s == sStepUp || s == sArch || s == sWave;
}

// Order of a cut filter from the Shape Amount control: 1..16 (6 to 96 dB per octave).
inline int cutOrder (double amt) { return 1 + (int) std::floor (clamp01 (amt) * 15.0 + 0.5); }
inline int stepCount (double amt) { return 1 + (int) std::floor (clamp01 (amt) * 3.0 + 0.5); }   // 1..4 cascaded shelves
inline int waveBells (double amt) { return 3 + (int) std::floor (clamp01 (amt) * 2.0 + 0.5); }   // 3..5 bells

struct BandDesignInput
{
    int shape = sBell;
    double freq = 1000, gain = 0, q = 1, amt = 0.2;
    bool gainQ = false;
};

// Writes up to kMaxSections sections. Returns the number written (0 means "no filtering").
inline int designBand (const BandDesignInput& in, double fs, dsp::Coef* out)
{
    using namespace dsp;
    const double f = clampd (in.freq, 10.0, 30000.0);
    const double q = clampd (in.q, 0.1, 40.0);
    const double g = clampd (in.gain, -60.0, 60.0);
    switch (in.shape)
    {
        case sBell:
        {
            double qe = q;
            if (in.gainQ) qe = q * (1.0 + std::fabs (g) / 18.0);
            out[0] = peaking (fs, f, qe, g);
            return 1;
        }
        case sLowShelf: out[0] = lowShelf (fs, f, q, g); return 1;
        case sHighShelf: out[0] = highShelf (fs, f, q, g); return 1;
        case sNotch: out[0] = notch (fs, f, q); return 1;
        case sBandPass: out[0] = bandPass (fs, f, q); return 1;
        case sAllPass: out[0] = allPass (fs, f, q); return 1;
        case sTilt:
        {
            const double qs = clampd (q, 0.3, 1.2);
            out[0] = lowShelf (fs, f, qs, -g * 0.5);
            out[1] = highShelf (fs, f, qs, g * 0.5);
            return 2;
        }
        case sLowCut:
        case sHighCut:
        {
            const int order = cutOrder (in.amt);
            const bool hp = in.shape == sLowCut;
            int n = 0;
            if (order & 1) out[n++] = hp ? highPass1 (fs, f) : lowPass1 (fs, f);
            for (int k = 1; k <= order / 2; ++k)
            {
                const double theta = kPi * (2 * k - 1) / (2.0 * order);
                const double qk = 1.0 / (2.0 * std::sin (theta));
                out[n++] = hp ? highPass2 (fs, f, qk) : lowPass2 (fs, f, qk);
            }
            return n;
        }
        case sStepDown:
        case sStepUp:
        {
            const int k = stepCount (in.amt);
            for (int i = 0; i < k; ++i)
                out[i] = in.shape == sStepUp ? highShelf (fs, f, 0.8, g / k) : lowShelf (fs, f, 0.8, g / k);
            return k;
        }
        case sArch:
            out[0] = peaking (fs, f, clampd (0.35 * q, 0.1, 1.0), g);
            return 1;
        case sWave:
        {
            const int n = waveBells (in.amt);
            const double sp = clampd (0.5 / std::sqrt (q), 0.1, 1.0); // octaves between bells
            const double bq = 1.8 / sp;
            for (int i = 0; i < n; ++i)
            {
                const double fc = f * std::pow (2.0, (i - (n - 1) * 0.5) * sp);
                // Odd count: the middle bell boosts and its neighbours cut. Even count: alternate from the first.
                const bool plus = (n & 1) ? (std::abs (i - (n - 1) / 2) % 2 == 0) : (i % 2 == 0);
                out[i] = peaking (fs, fc, bq, plus ? g : -g);
            }
            return n;
        }
    }
    return 0;
}

}} // namespace liberty::eq
