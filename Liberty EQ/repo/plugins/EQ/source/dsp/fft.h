#pragma once
// Small radix-2 complex FFT (double precision). Standard library only.
#include <cmath>
#include <vector>

namespace liberty { namespace dsp {

struct Cx { double r = 0, i = 0; };

class FFT
{
public:
    FFT() = default;
    explicit FFT (int n) { init (n); }

    void init (int n)
    {
        size_ = n;
        int bits = 0;
        while ((1 << bits) < n) ++bits;
        rev_.assign ((size_t) n, 0);
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev_[(size_t) i] = r;
        }
        cosT_.assign ((size_t) n / 2, 0.0);
        sinT_.assign ((size_t) n / 2, 0.0);
        for (int i = 0; i < n / 2; ++i)
        {
            double a = -2.0 * 3.14159265358979323846 * i / n;
            cosT_[(size_t) i] = std::cos (a);
            sinT_[(size_t) i] = std::sin (a);
        }
    }

    int size() const { return size_; }

    // In place. Forward has no scaling; inverse divides by n.
    void forward (Cx* d) const { run (d, false); }
    void inverse (Cx* d) const
    {
        run (d, true);
        const double s = 1.0 / size_;
        for (int i = 0; i < size_; ++i) { d[i].r *= s; d[i].i *= s; }
    }

private:
    void run (Cx* d, bool inv) const
    {
        const int n = size_;
        for (int i = 0; i < n; ++i)
        {
            int j = rev_[(size_t) i];
            if (j > i) { Cx t = d[i]; d[i] = d[j]; d[j] = t; }
        }
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len >> 1, step = n / len;
            for (int i = 0; i < n; i += len)
            {
                for (int k = 0; k < half; ++k)
                {
                    const double wr = cosT_[(size_t) (k * step)];
                    const double wi = inv ? -sinT_[(size_t) (k * step)] : sinT_[(size_t) (k * step)];
                    Cx& a = d[i + k];
                    Cx& b = d[i + k + half];
                    const double tr = b.r * wr - b.i * wi;
                    const double ti = b.r * wi + b.i * wr;
                    b.r = a.r - tr; b.i = a.i - ti;
                    a.r += tr; a.i += ti;
                }
            }
        }
    }

    int size_ = 0;
    std::vector<int> rev_;
    std::vector<double> cosT_, sinT_;
};

}} // namespace liberty::dsp
