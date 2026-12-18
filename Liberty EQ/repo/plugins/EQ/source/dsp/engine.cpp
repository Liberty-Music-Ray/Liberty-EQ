#include "engine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace liberty { namespace eq {

namespace {
constexpr int kDryRing = 1 << 15;
inline double dbToLin (double db) { return std::pow (10.0, db / 20.0); }
inline bool dynShape (int s) { return s == sBell || s == sLowShelf || s == sHighShelf; }

int taps (int mode, double fs)
{
    if (mode == pmLinearMedium) return fs <= 96000.0 ? 8192 : 16384;
    return fs <= 96000.0 ? 16384 : 32768;
}
} // namespace

EqEngine::EqEngine()
{
    for (auto& d : dynOffsetDb) d.store (0.0f);
    target = defaultSettings();
}

EqEngine::~EqEngine() = default;

int EqEngine::latencyForMode (int mode, double sampleRate)
{
    if (mode <= pmZeroLatency) return 0;
    const int t = taps (mode, sampleRate);
    return (t / 2 - 1) + LinearConvolver::B;
}

void EqEngine::prepare (double sampleRate)
{
    fs = sampleRate;
    conv[0].reset (new LinearConvolver());
    conv[1].reset (new LinearConvolver());
    conv[0]->prepare (taps (pmLinearMedium, fs));
    conv[1]->prepare (taps (pmLinearHigh, fs));
    dryBuf[0].assign (kDryRing, 0.0);
    dryBuf[1].assign (kDryRing, 0.0);
    curPhase = pmZeroLatency;
    reset();
}

void EqEngine::reset()
{
    for (int b = 0; b < kBands; ++b)
    {
        for (int s = 0; s < kMaxSections; ++s) { stA[b][s].reset(); stB[b][s].reset(); }
        real[b].active = false;
        key[b] = BandKey();
    }
    for (auto& d : dyn) { d.det.reset(); d.env = 0; d.offset = 0; d.detF = -1; }
    post = Post();
    post.bassDes = post.trebleDes = 1e9;
    post.monoDes = -1;
    if (conv[0]) conv[0]->reset();
    if (conv[1]) conv[1]->reset();
    for (auto& v : dryBuf) std::fill (v.begin(), v.end(), 0.0);
    dryPos = 0;
    dryDelay = latency();
    snap = true;
    subCount = 0;
    fadeSamples = 0;
    changedSincePublish = true;
}

void EqEngine::switchMode (int mode)
{
    curPhase = mode;
    for (int b = 0; b < kBands; ++b)
        for (int s = 0; s < kMaxSections; ++s) { stA[b][s].reset(); stB[b][s].reset(); }
    if (mode > pmZeroLatency && conv[mode - 1]) conv[mode - 1]->reset();
    for (auto& v : dryBuf) std::fill (v.begin(), v.end(), 0.0);
    dryDelay = latency();
    fadeSamples = (int) (fs * 0.03);
    changedSincePublish = true;
}

void EqEngine::updateSmoothing()
{
    const double a = 1.0 - std::exp (-(double) SUB / (fs * 0.012));
    const double ramp = (double) SUB / (fs * 0.010);
    for (int b = 0; b < kBands; ++b)
    {
        const BandSettings& t = target.band[b];
        BandSm& s = sm[b];
        const double lf = std::log (dsp::clampd (t.freq, 10.0, 30000.0));
        const double lq = std::log (dsp::clampd (t.q, 0.1, 40.0));
        const double on = t.on ? 1.0 : 0.0;
        if (snap) { s.logf = lf; s.gain = t.gain; s.q = lq; s.amt = t.amt; s.pos = t.pos; s.onMix = on; continue; }
        s.logf += (lf - s.logf) * a; if (std::fabs (lf - s.logf) < 1e-6) s.logf = lf;
        s.gain += (t.gain - s.gain) * a; if (std::fabs (t.gain - s.gain) < 1e-4) s.gain = t.gain;
        s.q += (lq - s.q) * a; if (std::fabs (lq - s.q) < 1e-6) s.q = lq;
        s.amt += (t.amt - s.amt) * a; if (std::fabs (t.amt - s.amt) < 1e-5) s.amt = t.amt;
        s.pos += (t.pos - s.pos) * a; if (std::fabs (t.pos - s.pos) < 1e-5) s.pos = t.pos;
        if (s.onMix < on) s.onMix = std::min (on, s.onMix + ramp);
        else if (s.onMix > on) s.onMix = std::max (on, s.onMix - ramp);
    }
    const GlobalSettings& g = target.g;
    const double lmf = std::log (dsp::clampd (g.monoFreq, 20.0, 300.0));
    if (snap)
    {
        post.bass = g.bass; post.treble = g.treble; post.width = g.width; post.pan = g.pan; post.outDb = g.out;
        post.monoLogF = lmf; post.monoMix = g.monoOn ? 1 : 0; post.bypassMix = g.bypass ? 1 : 0;
    }
    else
    {
        post.bass += (g.bass - post.bass) * a;
        post.treble += (g.treble - post.treble) * a;
        post.width += (g.width - post.width) * a;
        post.pan += (g.pan - post.pan) * a;
        post.outDb += (g.out - post.outDb) * a;
        post.monoLogF += (lmf - post.monoLogF) * a;
        const double mt = g.monoOn ? 1.0 : 0.0, bt = g.bypass ? 1.0 : 0.0;
        if (post.monoMix < mt) post.monoMix = std::min (mt, post.monoMix + ramp); else if (post.monoMix > mt) post.monoMix = std::max (mt, post.monoMix - ramp);
        if (post.bypassMix < bt) post.bypassMix = std::min (bt, post.bypassMix + ramp); else if (post.bypassMix > bt) post.bypassMix = std::max (bt, post.bypassMix - ramp);
    }
    snap = false;
}

void EqEngine::updateDynamics (int m, const double* mono, const double* sc, bool hasSc)
{
    for (int b = 0; b < kBands; ++b) dynBand[b] = 0;
    const int nd = kDynSlotCount[std::min (2, std::max (0, target.g.dynSlotsIndex))];
    for (int d = 0; d < kDynSlots; ++d)
    {
        const DynSettings& ds = target.dyn[d];
        DynState& st = dyn[d];
        const bool valid = ds.src >= 0 && ds.src < kBands;
        const bool act = ds.on && d < nd && valid && target.band[ds.src].on && dynShape (target.band[ds.src].shape);
        if (!act)
        {
            st.offset += (0.0 - st.offset) * 0.3;
            if (std::fabs (st.offset) < 1e-4) st.offset = 0;
            st.env = 0;
            if (valid) dynBand[ds.src] += st.offset;
            dynOffsetDb[d].store ((float) st.offset);
            continue;
        }
        const BandSettings& bs = target.band[ds.src];
        const double f = std::exp (sm[ds.src].logf), q = std::exp (sm[ds.src].q);
        if (st.detF != f || st.detQ != q || st.detShape != bs.shape)
        {
            if (bs.shape == sLowShelf) st.coef = dsp::lowPass2 (fs, f, 0.7071);
            else if (bs.shape == sHighShelf) st.coef = dsp::highPass2 (fs, f, 0.7071);
            else st.coef = dsp::bandPass (fs, f, dsp::clampd (q, 0.7, 10.0));
            st.detF = f; st.detQ = q; st.detShape = bs.shape;
        }
        const double ac = std::exp (-1.0 / (std::max (0.1, ds.att) * 0.001 * fs));
        const double rc = std::exp (-1.0 / (std::max (1.0, ds.rel) * 0.001 * fs));
        const double* src = (ds.det == 1 && hasSc) ? sc : mono;
        double env = st.env;
        for (int i = 0; i < m; ++i)
        {
            const double a = std::fabs (st.det.process (st.coef, src[i]));
            env = a > env ? ac * env + (1 - ac) * a : rc * env + (1 - rc) * a;
        }
        st.det.flush();
        st.env = env;
        const double level = 20.0 * std::log10 (std::max (env, 1e-6));
        const double over = ds.trig == 0 ? level - ds.thr : ds.thr - level;
        double c;
        if (over <= -3.0) c = 0;
        else if (over >= 3.0) c = over;
        else c = (over + 3.0) * (over + 3.0) / 12.0; // 6 dB soft knee
        const double x = dsp::clampd (c / 12.0, 0.0, 1.0);
        st.offset += (ds.range * x - st.offset) * 0.5;
        dynBand[ds.src] += st.offset;
        dynOffsetDb[d].store ((float) st.offset);
    }
}

void EqEngine::updateBand (int b)
{
    const BandSettings& t = target.band[b];
    BandSm& s = sm[b];
    BandReal& r = real[b];
    const bool was = r.active;
    r.active = s.onMix > 1e-4;
    if (!r.active)
    {
        if (was)
        {
            for (int k = 0; k < kMaxSections; ++k) { stA[b][k].reset(); stB[b][k].reset(); }
            changedSincePublish = true;
        }
        s.onMix = 0;
        key[b] = BandKey();
        return;
    }
    const double dynOff = dynShape (t.shape) ? dynBand[b] : 0.0;
    const int effMode = (t.mode != smStereo && std::fabs (s.pos) > 1e-4) ? t.mode : smStereo;
    BandKey k;
    k.shape = t.shape; k.mode = effMode; k.f = std::exp (s.logf); k.g = s.gain + dynOff; k.q = std::exp (s.q);
    k.amt = s.amt; k.pos = s.pos; k.gq = target.g.gainQ;
    const bool same = key[b].shape == k.shape && key[b].mode == k.mode && key[b].f == k.f && key[b].g == k.g && key[b].q == k.q
                      && key[b].amt == k.amt && key[b].pos == k.pos && key[b].gq == k.gq;
    const double fA = effMode == smStereo ? 1.0 : 1.0 - std::max (s.pos, 0.0);
    const double fB = effMode == smStereo ? 1.0 : 1.0 - std::max (-s.pos, 0.0);
    double mixA, mixB;
    if (shapeHasGain (t.shape)) { mixA = mixB = s.onMix; }
    else { mixA = s.onMix * fA; mixB = s.onMix * fB; }
    if (!same || !was || mixA != r.mixA || mixB != r.mixB || effMode != r.mode) changedSincePublish = true;
    r.mode = effMode; r.mixA = mixA; r.mixB = mixB;
    if (same && was) return;
    key[b] = k;
    BandDesignInput in;
    in.shape = k.shape; in.freq = k.f; in.q = k.q; in.amt = k.amt; in.gainQ = k.gq;
    if (shapeHasGain (t.shape))
    {
        in.gain = k.g * fA;
        r.nA = designBand (in, fs, r.a);
        if (effMode == smStereo || fA == fB) { r.nB = r.nA; for (int i = 0; i < r.nA; ++i) r.b[i] = r.a[i]; }
        else { in.gain = k.g * fB; r.nB = designBand (in, fs, r.b); }
    }
    else
    {
        in.gain = 0;
        r.nA = designBand (in, fs, r.a);
        r.nB = r.nA;
        for (int i = 0; i < r.nA; ++i) r.b[i] = r.a[i];
    }
}

void EqEngine::processBandsTime (double* l, double* r, int m)
{
    for (int b = 0; b < kBands; ++b)
    {
        const BandReal& br = real[b];
        if (!br.active) continue;
        const bool ms = br.mode == smMidSide;
        const bool sep = br.mode != smStereo;
        const dsp::Coef* cb = sep ? br.b : br.a;
        const int nb = sep ? br.nB : br.nA;
        for (int i = 0; i < m; ++i)
        {
            double x0 = l[i], x1 = r[i];
            if (ms) { const double M = 0.5 * (x0 + x1), S = 0.5 * (x0 - x1); x0 = M; x1 = S; }
            double y0 = x0, y1 = x1;
            for (int s = 0; s < br.nA; ++s) y0 = stA[b][s].process (br.a[s], y0);
            for (int s = 0; s < nb; ++s) y1 = stB[b][s].process (cb[s], y1);
            if (br.mixA < 1.0) y0 = x0 + br.mixA * (y0 - x0);
            if (br.mixB < 1.0) y1 = x1 + br.mixB * (y1 - x1);
            if (ms) { l[i] = y0 + y1; r[i] = y0 - y1; }
            else { l[i] = y0; r[i] = y1; }
        }
        for (int s = 0; s < kMaxSections; ++s) { stA[b][s].flush(); stB[b][s].flush(); }
    }
}

void EqEngine::computeAutoGain()
{
    constexpr int N = 48;
    double sum = 0;
    for (int i = 0; i < N; ++i)
    {
        const double f = 20.0 * std::pow (1000.0, (double) i / (N - 1));
        const double w = 2.0 * dsp::kPi * f / fs;
        const double cw = std::cos (w), sw = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
        double db = 0;
        for (int b = 0; b < kBands; ++b)
        {
            const BandReal& br = real[b];
            if (!br.active) continue;
            double m2 = 1;
            for (int s = 0; s < br.nA; ++s) m2 *= dsp::mag2 (br.a[s], cw, sw, c2, s2);
            const double e = 1.0 + br.mixA * (std::sqrt (m2) - 1.0);
            db += 20.0 * std::log10 (std::max (e, 1e-6));
        }
        sum += db;
    }
    const double tgt = target.g.autoGain ? dsp::clampd (-sum / N, -24.0, 24.0) : 0.0;
    const double a = 1.0 - std::exp (-(double) (SUB * 8) / (fs * 0.15));
    post.autoDb += (tgt - post.autoDb) * a;
    if (std::fabs (tgt - post.autoDb) < 1e-3) post.autoDb = tgt;
    autoGainDb.store ((float) post.autoDb);
}

void EqEngine::process (float* l, float* r, int n, const float* sl, const float* sr)
{
    int pos = 0;
    while (pos < n)
    {
        const int m = std::min (SUB, n - pos);
        processSub (l + pos, r + pos, m, sl ? sl + pos : nullptr, sr ? sr + pos : (sl ? sl + pos : nullptr));
        pos += m;
    }
}

void EqEngine::processSub (float* l, float* r, int m, const float* sl, const float* sr)
{
    if (target.g.phase != curPhase) switchMode (std::min (std::max (target.g.phase, 0), kNumPhaseModes - 1));
    updateSmoothing();

    double mono[SUB], sc[SUB], L[SUB], R[SUB], dryL[SUB], dryR[SUB];
    const bool hasSc = sl != nullptr;
    for (int i = 0; i < m; ++i)
    {
        mono[i] = 0.5 * ((double) l[i] + (double) r[i]);
        sc[i] = hasSc ? 0.5 * ((double) sl[i] + (double) sr[i]) : 0.0;
    }
    updateDynamics (m, mono, sc, hasSc);
    for (int b = 0; b < kBands; ++b) updateBand (b);

    // Dry copy (delayed to match the EQ path) for bypass.
    for (int i = 0; i < m; ++i)
    {
        dryBuf[0][(size_t) dryPos] = l[i];
        dryBuf[1][(size_t) dryPos] = r[i];
        const int rd = (dryPos - dryDelay + kDryRing) & (kDryRing - 1);
        dryL[i] = dryBuf[0][(size_t) rd];
        dryR[i] = dryBuf[1][(size_t) rd];
        dryPos = (dryPos + 1) & (kDryRing - 1);
    }

    if (curPhase == pmZeroLatency)
    {
        for (int i = 0; i < m; ++i) { L[i] = l[i]; R[i] = r[i]; }
        processBandsTime (L, R, m);
    }
    else
    {
        LinearConvolver& c = *conv[curPhase - 1];
        if (changedSincePublish)
        {
            Realization* pub = &pubBuf;
            std::memcpy (pub->band, real, sizeof (real));
            c.publish (*pub);
            changedSincePublish = false;
        }
        c.process (l, r, m);
        for (int i = 0; i < m; ++i) { L[i] = l[i]; R[i] = r[i]; }
    }

    if ((subCount++ & 7) == 0) computeAutoGain();

    // ---- post chain -------------------------------------------------------------------
    if (std::fabs (post.bass - post.bassDes) > 1e-4) { post.bassC = dsp::lowShelf (fs, 100.0, 0.7071, post.bass); post.bassDes = post.bass; }
    if (std::fabs (post.treble - post.trebleDes) > 1e-4) { post.trebleC = dsp::highShelf (fs, 10000.0, 0.7071, post.treble); post.trebleDes = post.treble; }
    const double monoF = std::exp (post.monoLogF);
    if (std::fabs (monoF - post.monoDes) > 1e-3)
    {
        post.lpC = dsp::lowPass2 (fs, monoF, 0.7071);
        post.hpC = dsp::highPass2 (fs, monoF, 0.7071);
        post.monoDes = monoF;
    }
    const bool bassOn = std::fabs (post.bass) > 0.005 || std::fabs (post.bassDes) > 0.005;
    const bool trebleOn = std::fabs (post.treble) > 0.005 || std::fabs (post.trebleDes) > 0.005;
    const double theta = (dsp::clampd (post.pan, -1.0, 1.0) + 1.0) * dsp::kPi * 0.25;
    const double gL = std::sqrt (2.0) * std::cos (theta), gR = std::sqrt (2.0) * std::sin (theta);
    const double gain = dbToLin (post.outDb + post.autoDb);
    const double width = post.width;
    const double mix = post.monoMix;
    const bool needWidth = std::fabs (width - 1.0) > 1e-4 || mix > 1e-4;

    for (int i = 0; i < m; ++i)
    {
        double x = L[i], y = R[i];
        if (bassOn) { x = post.bassS[0].process (post.bassC, x); y = post.bassS[1].process (post.bassC, y); }
        if (trebleOn) { x = post.trebleS[0].process (post.trebleC, x); y = post.trebleS[1].process (post.trebleC, y); }
        if (needWidth)
        {
            const double M = 0.5 * (x + y), S = 0.5 * (x - y) * width;
            double pL = M + S, pR = M - S;
            if (mix > 1e-4)
            {
                double lo0 = post.lpS[0][1].process (post.lpC, post.lpS[0][0].process (post.lpC, x));
                double lo1 = post.lpS[1][1].process (post.lpC, post.lpS[1][0].process (post.lpC, y));
                double hi0 = post.hpS[0][1].process (post.hpC, post.hpS[0][0].process (post.hpC, x));
                double hi1 = post.hpS[1][1].process (post.hpC, post.hpS[1][0].process (post.hpC, y));
                const double lowMono = 0.5 * (lo0 + lo1);
                const double hM = 0.5 * (hi0 + hi1), hS = 0.5 * (hi0 - hi1) * width;
                pL += (lowMono + hM + hS - pL) * mix;
                pR += (lowMono + hM - hS - pR) * mix;
            }
            x = pL; y = pR;
        }
        x *= gL * gain; y *= gR * gain;
        L[i] = x; R[i] = y;
    }
    for (int c = 0; c < 2; ++c)
    {
        post.bassS[c].flush(); post.trebleS[c].flush();
        for (int k = 0; k < 2; ++k) { post.lpS[c][k].flush(); post.hpS[c][k].flush(); }
    }

    // Fade in after a mode switch, bypass blend, write out.
    const double bp = post.bypassMix;
    for (int i = 0; i < m; ++i)
    {
        double x = L[i], y = R[i];
        if (fadeSamples > 0)
        {
            const double total = fs * 0.03;
            const double f = 1.0 - (double) fadeSamples / total;
            x *= f; y *= f;
            --fadeSamples;
        }
        if (bp > 1e-4) { x += (dryL[i] - x) * bp; y += (dryR[i] - y) * bp; }
        l[i] = (float) x;
        r[i] = (float) y;
    }
}

}} // namespace liberty::eq
