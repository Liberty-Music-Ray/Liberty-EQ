#pragma once
// Linear-phase processing by partitioned FFT convolution.
//
// The EQ curve (all bands, including their stereo placement) is turned into four
// zero-phase kernels (L->L, R->L, L->R, R->R). A background thread builds the kernels
// whenever the curve changes; the audio thread only does FFT work on fixed blocks and
// cross-fades from the old kernel to the new one. The audio thread never allocates or locks.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <thread>
#include <vector>

#include "fft.h"
#include "real.h"

namespace liberty { namespace eq {

class LinearConvolver
{
public:
    static constexpr int B = 512; // block size, FFT size is 2B

    LinearConvolver() = default;
    ~LinearConvolver() { stop(); }
    LinearConvolver (const LinearConvolver&) = delete;
    LinearConvolver& operator= (const LinearConvolver&) = delete;

    // Allocates everything. Not for the audio thread. taps must be a power of two >= 2048.
    void prepare (int taps)
    {
        stop();
        T = taps;
        K = T / 2 - 1;
        P = T / B;
        bins = B + 1;
        fftB.init (2 * B);
        fftT.init (T);
        trig.assign ((size_t) (T / 2 + 1) * 4, 0.0);
        for (int k = 0; k <= T / 2; ++k)
        {
            const double w = 2.0 * dsp::kPi * k / T;
            double* t = &trig[(size_t) k * 4];
            t[0] = std::cos (w); t[1] = std::sin (w); t[2] = std::cos (2 * w); t[3] = std::sin (2 * w);
        }
        for (auto& s : sets) s.assign ((size_t) 4 * P * bins, dsp::Cx());
        fdl.assign ((size_t) P * 2 * bins, dsp::Cx());
        zbuf.assign ((size_t) 2 * B, dsp::Cx());
        yl.assign ((size_t) bins, dsp::Cx());
        yr.assign ((size_t) bins, dsp::Cx());
        wl.assign ((size_t) B, 0.0);
        wr.assign ((size_t) B, 0.0);
        nl.assign ((size_t) B, 0.0);
        nr.assign ((size_t) B, 0.0);
        win.assign ((size_t) T, 0.0);
        for (int m = 0; m <= 2 * K; ++m)
        {
            const double x = (double) m / (2.0 * K);
            win[(size_t) m] = 0.42 - 0.5 * std::cos (2 * dsp::kPi * x) + 0.08 * std::cos (4 * dsp::kPi * x);
        }
        // Worker scratch.
        mat.assign ((size_t) 4 * (T / 2 + 1), 0.0);
        spec.assign ((size_t) T, dsp::Cx());
        part.assign ((size_t) 2 * B, dsp::Cx());
        kern.assign ((size_t) T, 0.0);

        Realization identity;
        buildSet (identity, sets[0]);
        buildSet (identity, sets[1]);
        activeIdx.store (0);
        ready.store (false);
        reqSeq.store (0);
        builtSeq = 0;
        reset();
        quit.store (false);
        worker = std::thread ([this] { workerLoop(); });
    }

    void stop()
    {
        quit.store (true);
        if (worker.joinable()) worker.join();
    }

    void reset()
    {
        std::fill (fdl.begin(), fdl.end(), dsp::Cx());
        std::fill (prevL.begin(), prevL.end(), 0.0);
        prevL.assign ((size_t) B, 0.0);
        prevR.assign ((size_t) B, 0.0);
        inL.assign ((size_t) B, 0.0);
        inR.assign ((size_t) B, 0.0);
        outL.assign ((size_t) B, 0.0);
        outR.assign ((size_t) B, 0.0);
        pos = 0;
        head = 0;
    }

    int latency() const { return K + B; }
    int taps() const { return T; }

    // Audio thread: hand over the current curve. Cheap (a copy).
    void publish (const Realization& r)
    {
        reqSeq.fetch_add (1);                  // odd: write in progress
        std::memcpy (&request, &r, sizeof (Realization));
        reqSeq.fetch_add (1);                  // even: done
    }

    // Audio thread: in place, output is the input delayed by latency() and filtered.
    void process (float* l, float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            inL[(size_t) pos] = l[i];
            inR[(size_t) pos] = r[i];
            l[i] = (float) outL[(size_t) pos];
            r[i] = (float) outR[(size_t) pos];
            if (++pos == B) { runBlock(); pos = 0; }
        }
    }

private:
    using Cx = dsp::Cx;
    std::vector<Cx> sets[2];
    std::atomic<int> activeIdx { 0 };
    std::atomic<bool> ready { false };
    std::atomic<uint32_t> reqSeq { 0 };
    Realization request;
    uint32_t builtSeq = 0;
    std::atomic<bool> quit { false };
    std::thread worker;

    int T = 0, K = 0, P = 0, bins = 0;
    dsp::FFT fftB, fftT;
    std::vector<double> trig, win, mat, kern;
    std::vector<Cx> spec, part;
    std::vector<Cx> fdl, zbuf, yl, yr;
    std::vector<double> wl, wr, nl, nr, prevL, prevR, inL, inR, outL, outR;
    int pos = 0, head = 0;

    Cx* spectrum (std::vector<Cx>& s, int e, int p) { return &s[((size_t) e * P + (size_t) p) * bins]; }
    const Cx* spectrum (const std::vector<Cx>& s, int e, int p) const { return &s[((size_t) e * P + (size_t) p) * bins]; }

    // ---- worker thread -------------------------------------------------------------------

    void workerLoop()
    {
        Realization local;
        while (!quit.load())
        {
            const uint32_t seq = reqSeq.load();
            if (!ready.load() && seq != builtSeq && (seq & 1u) == 0)
            {
                std::memcpy (&local, &request, sizeof (Realization));
                if (reqSeq.load() == seq)
                {
                    buildSet (local, sets[1 - activeIdx.load()]);
                    builtSeq = seq;
                    ready.store (true);
                    continue;
                }
            }
            std::this_thread::sleep_for (std::chrono::milliseconds (3));
        }
    }

    void buildSet (const Realization& r, std::vector<Cx>& out)
    {
        const int nb = T / 2 + 1;
        double* m00 = &mat[0];
        double* m01 = &mat[(size_t) nb];
        double* m10 = &mat[(size_t) nb * 2];
        double* m11 = &mat[(size_t) nb * 3];
        for (int k = 0; k < nb; ++k) { m00[k] = 1; m01[k] = 0; m10[k] = 0; m11[k] = 1; }
        for (int b = 0; b < kBands; ++b)
        {
            const BandReal& br = r.band[b];
            if (!br.active || (br.nA == 0 && br.nB == 0)) continue;
            const bool same = br.mode == smStereo;
            for (int k = 0; k < nb; ++k)
            {
                const double* t = &trig[(size_t) k * 4];
                double pa = 1;
                for (int s = 0; s < br.nA; ++s) pa *= dsp::mag2 (br.a[s], t[0], t[1], t[2], t[3]);
                double pb = pa;
                if (!same)
                {
                    pb = 1;
                    for (int s = 0; s < br.nB; ++s) pb *= dsp::mag2 (br.b[s], t[0], t[1], t[2], t[3]);
                }
                const double eA = 1.0 + br.mixA * (std::sqrt (pa) - 1.0);
                const double eB = same ? eA : 1.0 + br.mixB * (std::sqrt (pb) - 1.0);
                double g00, g01, g10, g11;
                if (br.mode == smMidSide)
                {
                    g00 = g11 = 0.5 * (eA + eB);
                    g01 = g10 = 0.5 * (eA - eB);
                }
                else { g00 = eA; g11 = eB; g01 = g10 = 0; }
                const double a = g00 * m00[k] + g01 * m10[k];
                const double bb = g00 * m01[k] + g01 * m11[k];
                const double c = g10 * m00[k] + g11 * m10[k];
                const double d = g10 * m01[k] + g11 * m11[k];
                m00[k] = a; m01[k] = bb; m10[k] = c; m11[k] = d;
            }
        }
        // Kernel e: 0 = L->L, 1 = R->L, 2 = L->R, 3 = R->R  (matrix row = output, column = input)
        const double* src[4] = { m00, m01, m10, m11 };
        for (int e = 0; e < 4; ++e)
        {
            for (int k = 0; k < nb; ++k) { spec[(size_t) k].r = src[e][k]; spec[(size_t) k].i = 0; }
            for (int k = 1; k < T / 2; ++k) { spec[(size_t) (T - k)].r = src[e][k]; spec[(size_t) (T - k)].i = 0; }
            fftT.inverse (spec.data());
            std::fill (kern.begin(), kern.end(), 0.0);
            for (int m = 0; m <= 2 * K; ++m)
                kern[(size_t) m] = spec[(size_t) ((m - K + T) % T)].r * win[(size_t) m];
            for (int p = 0; p < P; ++p)
            {
                for (int j = 0; j < B; ++j) { part[(size_t) j].r = kern[(size_t) (p * B + j)]; part[(size_t) j].i = 0; }
                for (int j = B; j < 2 * B; ++j) { part[(size_t) j].r = 0; part[(size_t) j].i = 0; }
                fftB.forward (part.data());
                Cx* dst = spectrum (out, e, p);
                for (int k = 0; k < bins; ++k) dst[k] = part[(size_t) k];
            }
        }
    }

    // ---- audio thread --------------------------------------------------------------------

    void accumulate (const std::vector<Cx>& set)
    {
        for (int k = 0; k < bins; ++k) { yl[(size_t) k] = Cx(); yr[(size_t) k] = Cx(); }
        for (int p = 0; p < P; ++p)
        {
            const int slot = (head - p + P) % P;
            const Cx* xl = &fdl[((size_t) slot * 2 + 0) * bins];
            const Cx* xr = &fdl[((size_t) slot * 2 + 1) * bins];
            const Cx* hll = spectrum (set, 0, p);
            const Cx* hrl = spectrum (set, 1, p);
            const Cx* hlr = spectrum (set, 2, p);
            const Cx* hrr = spectrum (set, 3, p);
            for (int k = 0; k < bins; ++k)
            {
                Cx& a = yl[(size_t) k];
                Cx& b = yr[(size_t) k];
                a.r += hll[k].r * xl[k].r - hll[k].i * xl[k].i + hrl[k].r * xr[k].r - hrl[k].i * xr[k].i;
                a.i += hll[k].r * xl[k].i + hll[k].i * xl[k].r + hrl[k].r * xr[k].i + hrl[k].i * xr[k].r;
                b.r += hlr[k].r * xl[k].r - hlr[k].i * xl[k].i + hrr[k].r * xr[k].r - hrr[k].i * xr[k].i;
                b.i += hlr[k].r * xl[k].i + hlr[k].i * xl[k].r + hrr[k].r * xr[k].i + hrr[k].i * xr[k].r;
            }
        }
    }

    void synthesise (double* dstL, double* dstR)
    {
        Cx* z = zbuf.data();
        for (int k = 0; k <= B; ++k)
        {
            const Cx& a = yl[(size_t) k];
            const Cx& b = yr[(size_t) k];
            z[k].r = a.r - b.i;
            z[k].i = a.i + b.r;
            if (k > 0 && k < B)
            {
                z[2 * B - k].r = a.r + b.i;
                z[2 * B - k].i = -a.i + b.r;
            }
        }
        fftB.inverse (z);
        for (int j = 0; j < B; ++j) { dstL[j] = z[B + j].r; dstR[j] = z[B + j].i; }
    }

    void runBlock()
    {
        Cx* z = zbuf.data();
        for (int j = 0; j < B; ++j)
        {
            z[j].r = prevL[(size_t) j]; z[j].i = prevR[(size_t) j];
            z[B + j].r = inL[(size_t) j]; z[B + j].i = inR[(size_t) j];
        }
        for (int j = 0; j < B; ++j) { prevL[(size_t) j] = inL[(size_t) j]; prevR[(size_t) j] = inR[(size_t) j]; }
        fftB.forward (z);
        head = (head + 1) % P;
        Cx* xl = &fdl[((size_t) head * 2 + 0) * bins];
        Cx* xr = &fdl[((size_t) head * 2 + 1) * bins];
        for (int k = 0; k <= B; ++k)
        {
            const Cx& zk = z[k];
            const Cx& zm = z[(2 * B - k) % (2 * B)];
            xl[k].r = 0.5 * (zk.r + zm.r);
            xl[k].i = 0.5 * (zk.i - zm.i);
            xr[k].r = 0.5 * (zk.i + zm.i);
            xr[k].i = -0.5 * (zk.r - zm.r);
        }
        const int cur = activeIdx.load();
        accumulate (sets[cur]);
        synthesise (outL.data(), outR.data());
        if (ready.load())
        {
            const int nxt = 1 - cur;
            accumulate (sets[nxt]);
            synthesise (nl.data(), nr.data());
            for (int j = 0; j < B; ++j)
            {
                const double t = (j + 0.5) / B;
                outL[(size_t) j] = outL[(size_t) j] * (1 - t) + nl[(size_t) j] * t;
                outR[(size_t) j] = outR[(size_t) j] * (1 - t) + nr[(size_t) j] * t;
            }
            activeIdx.store (nxt);
            ready.store (false);
        }
    }
};

}} // namespace liberty::eq
