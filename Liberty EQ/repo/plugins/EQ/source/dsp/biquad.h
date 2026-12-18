#pragma once
// Biquad design (RBJ cookbook formulas) and evaluation. Standard library only.
#include <cmath>

namespace liberty { namespace dsp {

constexpr double kPi = 3.14159265358979323846;

struct Coef
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; // a0 normalised to 1
};

struct BiquadState
{
    double z1 = 0, z2 = 0;
    inline double process (const Coef& c, double x)
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
    void flush()
    {
        if (std::fabs (z1) < 1e-25) z1 = 0;
        if (std::fabs (z2) < 1e-25) z2 = 0;
    }
    void reset() { z1 = z2 = 0; }
};

inline double clampd (double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

inline Coef normalise (double b0, double b1, double b2, double a0, double a1, double a2)
{
    Coef c;
    const double inv = 1.0 / a0;
    c.b0 = b0 * inv; c.b1 = b1 * inv; c.b2 = b2 * inv; c.a1 = a1 * inv; c.a2 = a2 * inv;
    return c;
}

struct Prep
{
    double cosw, sinw, alpha;
};
inline Prep prep (double fs, double f, double q)
{
    f = clampd (f, 4.0, fs * 0.49);
    q = clampd (q, 0.05, 100.0);
    const double w0 = 2.0 * kPi * f / fs;
    Prep p;
    p.cosw = std::cos (w0);
    p.sinw = std::sin (w0);
    p.alpha = p.sinw / (2.0 * q);
    return p;
}

inline Coef peaking (double fs, double f, double q, double gDb)
{
    const double A = std::pow (10.0, gDb / 40.0);
    const Prep p = prep (fs, f, q);
    return normalise (1 + p.alpha * A, -2 * p.cosw, 1 - p.alpha * A, 1 + p.alpha / A, -2 * p.cosw, 1 - p.alpha / A);
}

inline Coef lowShelf (double fs, double f, double q, double gDb)
{
    const double A = std::pow (10.0, gDb / 40.0);
    const Prep p = prep (fs, f, q);
    const double s = 2.0 * std::sqrt (A) * p.alpha, c = p.cosw;
    return normalise (A * ((A + 1) - (A - 1) * c + s), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - s),
                      (A + 1) + (A - 1) * c + s, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - s);
}

inline Coef highShelf (double fs, double f, double q, double gDb)
{
    const double A = std::pow (10.0, gDb / 40.0);
    const Prep p = prep (fs, f, q);
    const double s = 2.0 * std::sqrt (A) * p.alpha, c = p.cosw;
    return normalise (A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s),
                      (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s);
}

inline Coef notch (double fs, double f, double q)
{
    const Prep p = prep (fs, f, q);
    return normalise (1, -2 * p.cosw, 1, 1 + p.alpha, -2 * p.cosw, 1 - p.alpha);
}

inline Coef bandPass (double fs, double f, double q) // constant 0 dB peak gain
{
    const Prep p = prep (fs, f, q);
    return normalise (p.alpha, 0, -p.alpha, 1 + p.alpha, -2 * p.cosw, 1 - p.alpha);
}

inline Coef allPass (double fs, double f, double q)
{
    const Prep p = prep (fs, f, q);
    return normalise (1 - p.alpha, -2 * p.cosw, 1 + p.alpha, 1 + p.alpha, -2 * p.cosw, 1 - p.alpha);
}

inline Coef lowPass2 (double fs, double f, double q)
{
    const Prep p = prep (fs, f, q);
    return normalise ((1 - p.cosw) / 2, 1 - p.cosw, (1 - p.cosw) / 2, 1 + p.alpha, -2 * p.cosw, 1 - p.alpha);
}

inline Coef highPass2 (double fs, double f, double q)
{
    const Prep p = prep (fs, f, q);
    return normalise ((1 + p.cosw) / 2, -(1 + p.cosw), (1 + p.cosw) / 2, 1 + p.alpha, -2 * p.cosw, 1 - p.alpha);
}

// First order sections stored in a biquad (b2 = a2 = 0).
inline Coef lowPass1 (double fs, double f)
{
    const double K = std::tan (kPi * clampd (f, 4.0, fs * 0.49) / fs);
    Coef c;
    c.b0 = K / (1 + K); c.b1 = c.b0; c.a1 = (K - 1) / (1 + K);
    return c;
}
inline Coef highPass1 (double fs, double f)
{
    const double K = std::tan (kPi * clampd (f, 4.0, fs * 0.49) / fs);
    Coef c;
    c.b0 = 1 / (1 + K); c.b1 = -c.b0; c.a1 = (K - 1) / (1 + K);
    return c;
}

// Squared magnitude of a section at angular frequency w (radians per sample).
inline double mag2 (const Coef& c, double cw, double sw, double c2w, double s2w)
{
    const double nr = c.b0 + c.b1 * cw + c.b2 * c2w;
    const double ni = -(c.b1 * sw + c.b2 * s2w);
    const double dr = 1 + c.a1 * cw + c.a2 * c2w;
    const double di = -(c.a1 * sw + c.a2 * s2w);
    const double den = dr * dr + di * di;
    return den > 1e-300 ? (nr * nr + ni * ni) / den : 1e300;
}
inline double mag2 (const Coef& c, double w) { return mag2 (c, std::cos (w), std::sin (w), std::cos (2 * w), std::sin (2 * w)); }

}} // namespace liberty::dsp
