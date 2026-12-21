#include "ui_core.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "../dsp/response.h"
#include "logo_image.h"

namespace liberty { namespace ui {

namespace {

// Palette (the logo colours).
constexpr unsigned BG = 0x0C0A12, PANEL = 0x15121B, EDGE = 0x2B2237, TRACK = 0x2C2638, BODY = 0x0F0C14;
constexpr unsigned TEXT = 0xDEDAE6, MUTED = 0x7B7488;
constexpr unsigned CYAN = 0x19F0FF, GREEN = 0x39FF6A, MAGENTA = 0xE81FC0, VIOLET = 0x8C6BFF, ORANGE = 0xFF5A2E, YELLOW = 0xFFEA1A;
constexpr unsigned kBandColours[6] = { CYAN, GREEN, MAGENTA, VIOLET, ORANGE, YELLOW };
constexpr float kPi = 3.14159265f;

unsigned lerpColour (unsigned a, unsigned b, float t)
{
    auto ch = [&] (int sh) { return (unsigned) std::lround (((a >> sh) & 255) * (1 - t) + ((b >> sh) & 255) * t) & 255u; };
    return (ch (16) << 16) | (ch (8) << 8) | ch (0);
}

// Logo gradient: magenta, then green at the heart of the word, then cyan, then yellow at the end.
unsigned logoColour (float t)
{
    static const struct { float at; unsigned col; } stops[4] = { { 0.0f, MAGENTA }, { 0.30f, GREEN }, { 0.56f, CYAN }, { 0.90f, YELLOW } };
    if (t <= stops[0].at) return stops[0].col;
    for (int i = 1; i < 4; ++i)
        if (t <= stops[i].at) return lerpColour (stops[i - 1].col, stops[i].col, (t - stops[i - 1].at) / (stops[i].at - stops[i - 1].at));
    return stops[3].col;
}

constexpr const char* kLinkUrl = "https://hyperfollow.com/LibertyMusicRay";

unsigned bandColour (int b) { return kBandColours[b % 6]; }

enum Action
{
    aPresetPrev = 1, aPresetNext, aPresetOpen, aSave, aAB, aUndo, aRedo, aSelectBand, aShapeMenu, aSetShape,
    aMakeDyn, aRemoveDyn, aDeleteBand, aLoadPreset, aEntryCategory, aEntryOk, aEntryCancel, aMenuNone, aLink
};

const char* noteName (double freq, int& cents)
{
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static char buf[16];
    const double midiF = 69.0 + 12.0 * std::log2 (freq / 440.0);
    const int midi = (int) std::floor (midiF + 0.5);
    cents = (int) std::floor ((midiF - midi) * 100.0 + 0.5);
    const int oct = (int) std::floor (midi / 12.0) - 1;
    std::snprintf (buf, sizeof buf, "%s%d", names[((midi % 12) + 12) % 12], oct);
    return buf;
}

std::string fmtFreq (double f) { return eq::formatPlain (*eq::findSpec (eq::bandId (0, eq::bpFreq)), f); }

} // namespace

EqUi::EqUi (Host* host) : host_ (host)
{
    st_ = eq::defaultSettings();
    anaIn_.assign (kPts, -200.0f);
    anaOut_.assign (kPts, -200.0f);
}

// ---------------------------------------------------------------------------------------------
// state helpers

double EqUi::plain (int id)
{
    const eq::ParamSpec* s = eq::findSpec (id);
    return s ? eq::plainFromNorm (*s, host_->get (id)) : 0.0;
}

void EqUi::setPlain (int id, double v)
{
    const eq::ParamSpec* s = eq::findSpec (id);
    if (s) host_->set (id, eq::normFromPlain (*s, v));
}

void EqUi::refreshSettings()
{
    for (const auto& s : eq::allSpecs()) eq::applyNormalized (st_, s.id, host_->get (s.id));
}

int EqUi::slotForBand (int band) const
{
    const int n = activeSlots();
    for (int s = 0; s < n; ++s)
        if (st_.dyn[s].on && st_.dyn[s].src == band) return s;
    return -1;
}

void EqUi::cycleParam (int id, int dir)
{
    const eq::ParamSpec* s = eq::findSpec (id);
    if (!s) return;
    const int n = s->kind == eq::Kind::Toggle ? 2 : (s->kind == eq::Kind::Int ? s->steps : s->steps);
    int v = (int) std::floor (plain (id) + 0.5);
    if (s->kind == eq::Kind::Int) v -= (int) s->lo;
    v = ((v + dir) % n + n) % n;
    if (s->kind == eq::Kind::Int) v += (int) s->lo;
    host_->begin (id);
    setPlain (id, v);
    host_->end (id);
    host_->commitUndo();
}

void EqUi::makeDynamic (int band)
{
    refreshSettings();
    if (slotForBand (band) >= 0) return;
    const int n = activeSlots();
    for (int s = 0; s < n; ++s)
    {
        if (st_.dyn[s].on) continue;
        host_->begin (eq::dynId (s, eq::dpSrc)); setPlain (eq::dynId (s, eq::dpSrc), band + 1); host_->end (eq::dynId (s, eq::dpSrc));
        host_->begin (eq::dynId (s, eq::dpOn)); setPlain (eq::dynId (s, eq::dpOn), 1); host_->end (eq::dynId (s, eq::dpOn));
        host_->commitUndo();
        return;
    }
    flash_ = "All dynamic slots are in use. Raise the slot count in Global.";
    flashTicks_ = 90;
}

void EqUi::removeDynamic (int band)
{
    refreshSettings();
    const int s = slotForBand (band);
    if (s < 0) return;
    const int id = eq::dynId (s, eq::dpOn);
    host_->begin (id); setPlain (id, 0); host_->end (id);
    host_->commitUndo();
}

// ---------------------------------------------------------------------------------------------
// presets

void EqUi::rebuildPresetList()
{
    presets_ = eq::factoryPresets();
    for (auto& p : eq::loadUserPresets()) presets_.push_back (std::move (p));
    const auto& cats = eq::presetCategories();
    auto catIdx = [&] (const std::string& c) { for (size_t i = 0; i < cats.size(); ++i) if (cats[i] == c) return (int) i; return 99; };
    std::stable_sort (presets_.begin(), presets_.end(), [&] (const eq::Preset& a, const eq::Preset& b) { return catIdx (a.category) < catIdx (b.category); });
    presetsLoaded_ = true;
}

void EqUi::stepPreset (int dir)
{
    if (!presetsLoaded_) rebuildPresetList();
    if (presets_.empty()) return;
    const std::string cur = host_->presetName();
    int idx = -1;
    for (size_t i = 0; i < presets_.size(); ++i) if (presets_[i].name == cur) { idx = (int) i; break; }
    idx = idx < 0 ? (dir > 0 ? 0 : (int) presets_.size() - 1) : ((idx + dir) % (int) presets_.size() + (int) presets_.size()) % (int) presets_.size();
    host_->applyPreset (presets_[(size_t) idx]);
}

void EqUi::openPresetBrowser()
{
    rebuildPresetList();
    std::vector<MenuItem> items;
    for (const auto& cat : eq::presetCategories())
    {
        bool header = false;
        for (size_t i = 0; i < presets_.size(); ++i)
        {
            if (presets_[i].category != cat) continue;
            if (!header) { items.push_back ({ cat, aMenuNone, 0, true }); header = true; }
            items.push_back ({ presets_[i].name, aLoadPreset, (int) i, false });
        }
    }
    openMenu (330, 48, std::move (items));
}

void EqUi::openBandMenu (int band, float x, float y)
{
    std::vector<MenuItem> items;
    items.push_back ({ "Shape", aMenuNone, 0, true });
    for (int s = 0; s < eq::kNumShapes; ++s) items.push_back ({ eq::kShapeNames[s], aSetShape, s, false });
    items.push_back ({ "Band", aMenuNone, 0, true });
    items.push_back ({ slotForBand (band) >= 0 ? "Remove Dynamics" : "Make Dynamic", slotForBand (band) >= 0 ? aRemoveDyn : aMakeDyn, band, false });
    items.push_back ({ "Delete Band", aDeleteBand, band, false });
    sel_ = band;
    openMenu (x, y, std::move (items));
}

void EqUi::openMenu (float x, float y, std::vector<MenuItem> items)
{
    menu_.items = std::move (items);
    menu_.scroll = 0;
    const float w = 190;
    const int maxRows = 20;
    const int rows = std::min<int> ((int) menu_.items.size(), maxRows);
    const float h = rows * menu_.rowH + 8;
    menu_.r = { std::min (x, kW - w - 8), std::min (y, kH - h - 8), w, h };
    menu_.open = true;
}

void EqUi::openEntry (int kind, const std::string& title, const std::string& text, int paramId)
{
    entry_ = Entry();
    entry_.open = true;
    entry_.kind = kind;
    entry_.title = title;
    entry_.text = text;
    entry_.paramId = paramId;
    entry_.category = "Custom";
    entry_.hint = kind == 0 ? "Type a name and press Enter" : "Type a value and press Enter";
}

void EqUi::commitEntry()
{
    if (!entry_.open) return;
    if (entry_.kind == 0)
    {
        std::string name = entry_.text;
        while (!name.empty() && name.back() == ' ') name.pop_back();
        if (name.empty()) { entry_.error = "Enter a name first"; return; }
        if (eq::userPresetExists (entry_.category, name) && !entry_.overwriteArmed)
        {
            entry_.overwriteArmed = true;
            entry_.error = "That name exists. Press Enter again to overwrite.";
            return;
        }
        std::string err;
        if (!eq::saveUserPreset (host_->currentPreset (name, entry_.category), true, &err))
        {
            entry_.error = "Could not save: " + err;
            return;
        }
        host_->setPresetName (name);
        rebuildPresetList();
        flash_ = "Saved preset \"" + name + "\"";
        flashTicks_ = 75;
        entry_.open = false;
    }
    else
    {
        const eq::ParamSpec* s = eq::findSpec (entry_.paramId);
        double v = 0;
        if (s && eq::parsePlain (*s, entry_.text.c_str(), v))
        {
            host_->begin (entry_.paramId); setPlain (entry_.paramId, v); host_->end (entry_.paramId);
            host_->commitUndo();
            entry_.open = false;
        }
        else entry_.error = "Could not read that value";
    }
}

// ---------------------------------------------------------------------------------------------
// actions

void EqUi::perform (int action, int arg, bool right)
{
    switch (action)
    {
        case aPresetPrev: stepPreset (-1); break;
        case aPresetNext: stepPreset (1); break;
        case aPresetOpen: openPresetBrowser(); break;
        case aSave: openEntry (0, "Save preset", host_->presetName() == "Init" ? "" : host_->presetName(), 0); break;
        case aAB: host_->toggleAB(); break;
        case aUndo: host_->undo(); break;
        case aRedo: host_->redo(); break;
        case aSelectBand:
            sel_ = arg;
            if (right) { refreshSettings(); }
            else
            {
                refreshSettings();
                if (!st_.band[arg].on) { const int id = eq::bandId (arg, eq::bpOn); host_->begin (id); setPlain (id, 1); host_->end (id); host_->commitUndo(); }
            }
            break;
        case aShapeMenu: openBandMenu (sel_, 120, 520); break;
        case aSetShape:
        {
            const int id = eq::bandId (sel_, eq::bpShape);
            host_->begin (id); setPlain (id, arg); host_->end (id);
            const int on = eq::bandId (sel_, eq::bpOn);
            host_->begin (on); setPlain (on, 1); host_->end (on);
            host_->commitUndo();
            break;
        }
        case aMakeDyn: makeDynamic (arg); break;
        case aRemoveDyn: removeDynamic (arg); break;
        case aDeleteBand:
        {
            const int id = eq::bandId (arg, eq::bpOn);
            host_->begin (id); setPlain (id, 0); host_->end (id);
            removeDynamic (arg);
            host_->commitUndo();
            break;
        }
        case aLoadPreset:
            if (arg >= 0 && arg < (int) presets_.size()) host_->applyPreset (presets_[(size_t) arg]);
            break;
        case aEntryCategory:
            entry_.category = eq::presetCategories()[(size_t) arg];
            entry_.overwriteArmed = false;
            entry_.error.clear();
            break;
        case aEntryOk: commitEntry(); break;
        case aEntryCancel: entry_.open = false; break;
        case aLink: host_->openUrl (kLinkUrl); break;
        default: break;
    }
}

// ---------------------------------------------------------------------------------------------
// mapping

float EqUi::xOfFreq (double f) const { return plot_.x + (float) (std::log (f / 20.0) / std::log (1000.0)) * plot_.w; }
double EqUi::freqOfX (float x) const { return 20.0 * std::pow (1000.0, (double) (x - plot_.x) / plot_.w); }
float EqUi::yOfDb (double db) const
{
    const double range = eq::kDispRangeDb[std::min (3, std::max (0, st_.g.dispRange))];
    return plot_.y + plot_.h * 0.5f - (float) (db / range) * plot_.h * 0.5f;
}
double EqUi::dbOfY (float y) const
{
    const double range = eq::kDispRangeDb[std::min (3, std::max (0, st_.g.dispRange))];
    return -(double) (y - plot_.y - plot_.h * 0.5f) / (plot_.h * 0.5f) * range;
}

// ---------------------------------------------------------------------------------------------
// analyzer (runs on the window thread)

void EqUi::analyze (const eq::SampleRing& ring, std::vector<float>& out, bool& fresh)
{
    const int n = fftSize_;
    fresh = false;
    const uint64_t w = ring.written();
    if (!ring.latest (tmp_.data(), n)) return;
    (void) w;
    fresh = true;
    for (int i = 0; i < n; ++i) { buf_[(size_t) i].r = tmp_[(size_t) i] * win_[(size_t) i]; buf_[(size_t) i].i = 0; }
    fft_.forward (buf_.data());
    double fs = host_->shared() ? host_->shared()->sampleRate.load() : 48000.0;
    double wsum = 0;
    for (double v : win_) wsum += v;
    const double norm = 2.0 / wsum;
    const double binHz = fs / n;
    static const double slopes[4] = { 0, 3, 4.5, 6 };
    const double slope = slopes[std::min (3, std::max (0, st_.g.anaSlope))];
    static const float up[3] = { 0.5f, 0.7f, 0.9f }, down[3] = { 0.05f, 0.12f, 0.25f };
    const int sp = std::min (2, std::max (0, st_.g.anaSpeed));
    const double step = std::pow (1000.0, 1.0 / (kPts - 1));
    auto binDb = [&] (int b)
    {
        b = std::max (1, std::min (n / 2 - 1, b));
        const double m = std::sqrt (buf_[(size_t) b].r * buf_[(size_t) b].r + buf_[(size_t) b].i * buf_[(size_t) b].i) * norm;
        return 20.0 * std::log10 (m + 1e-9);
    };
    for (int i = 0; i < kPts; ++i)
    {
        const double f = 20.0 * std::pow (1000.0, (double) i / (kPts - 1));
        if (f >= fs * 0.5) { out[(size_t) i] = std::max (-200.0f, out[(size_t) i] - 3.0f); continue; }
        const double lo = f / std::sqrt (step), hi = f * std::sqrt (step);
        const int b0 = (int) std::floor (lo / binHz), b1 = (int) std::ceil (hi / binHz);
        double db;
        if (b1 - b0 < 2)
        {
            const double pos = f / binHz;
            const int b = (int) std::floor (pos);
            const double t = pos - b;
            db = binDb (b) * (1 - t) + binDb (b + 1) * t;
        }
        else
        {
            double p = 0;
            int cnt = 0;
            for (int b = b0; b <= b1; ++b) { const double d = binDb (b); p += std::pow (10.0, d / 10.0); ++cnt; }
            db = 10.0 * std::log10 (p / cnt + 1e-20);
        }
        db += slope * std::log2 (f / 1000.0);
        float& o = out[(size_t) i];
        if (o < -150.0f) o = (float) db;
        else o += ((float) db - o) * ((float) db > o ? up[sp] : down[sp]);
    }
}

void EqUi::updateAnalyzer()
{
    eq::SharedState* sh = host_->shared();
    if (!sh) return;
    const int want = 4096 << std::min (2, std::max (0, st_.g.anaFft));
    if (want != fftSize_)
    {
        fftSize_ = want;
        fft_.init (want);
        win_.resize ((size_t) want);
        for (int i = 0; i < want; ++i) win_[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979 * i / want);
        buf_.assign ((size_t) want, dsp::Cx());
        tmp_.assign ((size_t) want, 0.0f);
    }
    const uint64_t wi = sh->inRing.written(), wo = sh->outRing.written();
    bool f1 = false, f2 = false;
    if (wi != lastIn_) analyze (sh->inRing, anaIn_, f1);
    if (wo != lastOut_) analyze (sh->outRing, anaOut_, f2);
    lastIn_ = wi; lastOut_ = wo;
    if (wi == lastIn_ && !f1) { /* nothing new */ }
    // Nothing arriving (stopped transport): let the traces fall away.
    static uint64_t stillIn = 0;
    (void) stillIn;
}

void EqUi::tick()
{
    refreshSettings();
    eq::SharedState* sh = host_->shared();
    if (!sh) return;
    const uint64_t wi = sh->inRing.written();
    if (wi == lastIn_)
    {
        for (auto& v : anaIn_) v = v < -150.0f ? -200.0f : v - 1.5f;
        for (auto& v : anaOut_) v = v < -150.0f ? -200.0f : v - 1.5f;
    }
    else updateAnalyzer();
    auto toDb = [] (float lin) { return lin > 1e-6f ? 20.0f * std::log10 (lin) : -120.0f; };
    const float a = toDb (sh->inPeak.load()), b = toDb (sh->outPeak.load());
    meterIn_ = a > meterIn_ ? a : meterIn_ - 1.2f;
    meterOut_ = b > meterOut_ ? b : meterOut_ - 1.2f;
    peakHoldIn_ = std::max (peakHoldIn_ - 0.15f, meterIn_);
    peakHoldOut_ = std::max (peakHoldOut_ - 0.15f, meterOut_);
    corr_ += (sh->correlation.load() - corr_) * 0.3f;
    if (flashTicks_ > 0) --flashTicks_;
}

// ---------------------------------------------------------------------------------------------
// drawing helpers

void EqUi::panel (Canvas& c, const Rect& r, const char* title)
{
    c.fillRect (r.x, r.y, r.w, r.h, 10, PANEL);
    c.strokeRect (r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1, 10, 1, EDGE);
    c.text (title, r.x + 14, r.y + 6, 200, 22, 11.5f, true, Align::Left, MUTED);
}

void EqUi::chip (Canvas& c, const Rect& r, const char* label, bool on, unsigned colour, Kind kind, int a, int b, bool bold)
{
    const bool hot = hoverHit_ >= 0 && hoverHit_ < (int) hits_.size() && hits_[(size_t) hoverHit_].kind == kind && hits_[(size_t) hoverHit_].a == a && hits_[(size_t) hoverHit_].b == b && hits_[(size_t) hoverHit_].r.x == r.x;
    c.fillRect (r.x, r.y, r.w, r.h, 7, on ? colour : BODY, on ? 0.22f : (hot ? 1.0f : 1.0f));
    c.strokeRect (r.x + 0.5f, r.y + 0.5f, r.w - 1, r.h - 1, 7, 1, on ? colour : (hot ? 0x4A3F5E : EDGE), on ? 0.9f : 1.0f);
    c.text (label, r.x, r.y, r.w, r.h, 12, bold, Align::Center, on ? 0xFFFFFF : (hot ? TEXT : 0xB8B2C6));
    addHit (r, kind, a, b);
}

// Two-way selector: both options always visible, the active one lit.
void EqUi::segmented (Canvas& c, const Rect& r, int id, unsigned colour0, unsigned colour1)
{
    const eq::ParamSpec* s = eq::findSpec (id);
    if (!s || s->steps != 2 || !s->labels) return;
    const int cur = plainInt (id);
    c.fillRect (r.x, r.y, r.w, r.h, 8, BODY);
    c.strokeRect (r.x + .5f, r.y + .5f, r.w - 1, r.h - 1, 8, 1, EDGE);
    const float hw = r.w * 0.5f;
    for (int i = 0; i < 2; ++i)
    {
        const Rect seg { r.x + 2 + i * (hw - 1), r.y + 2, hw - 3, r.h - 4 };
        const unsigned col = i == 0 ? colour0 : colour1;
        const bool on = cur == i;
        if (on)
        {
            c.fillRect (seg.x, seg.y, seg.w, seg.h, 6, col, 0.9f);
            c.fillCircle (seg.x + 11, seg.y + seg.h * 0.5f, 3, 0x000000, 0.8f);
        }
        c.text (s->labels[i], seg.x + (on ? 8 : 0), seg.y, seg.w - (on ? 8 : 0), seg.h, 12, on, Align::Center, on ? 0x0C0A12 : 0x8F89A0);
        addHit (seg, kSet, id, i);
    }
}

void EqUi::cycleChip (Canvas& c, const Rect& r, int id, const char* prefix, unsigned colour)
{
    const eq::ParamSpec* s = eq::findSpec (id);
    if (!s) return;
    const double p = plain (id);
    std::string label = prefix ? std::string (prefix) : std::string();
    label += eq::formatPlain (*s, p);
    const bool on = s->kind == eq::Kind::Toggle && p > 0.5;
    chip (c, r, label.c_str(), on, colour, kCycle, id);
}

void EqUi::knob (Canvas& c, float cx, float cy, int id, const char* label, bool dim, unsigned colour)
{
    const eq::ParamSpec* s = eq::findSpec (id);
    if (!s) return;
    const float r = cx > 0 ? 22.0f : 22.0f;
    const double n = host_->get (id);
    const double p = eq::plainFromNorm (*s, n);
    const float alpha = dim ? 0.4f : 1.0f;
    c.text (label, cx - 36, cy - r - 22, 72, 16, 11, true, Align::Center, MUTED, alpha + 0.0f);
    c.fillCircle (cx, cy, r - 5, BODY);
    c.strokeCircle (cx, cy, r - 5, 1, EDGE);
    const float a0 = 135.0f, sweep = 270.0f;
    c.arc (cx, cy, r, a0, a0 + sweep, 4, TRACK);
    const bool bipolar = s->lo < 0 && s->hi > 0 && std::fabs (s->lo + s->hi) < 1e-9;
    const float aMid = a0 + sweep * 0.5f, aVal = a0 + sweep * (float) n;
    if (bipolar)
    {
        if (std::fabs (aVal - aMid) > 0.6f) c.arc (cx, cy, r, std::min (aMid, aVal), std::max (aMid, aVal), 4, colour, alpha);
    }
    else if (aVal - a0 > 0.6f) c.arc (cx, cy, r, a0, aVal, 4, colour, alpha);
    const float ang = aVal * kPi / 180.0f;
    c.line (cx + std::cos (ang) * (r - 14), cy + std::sin (ang) * (r - 14), cx + std::cos (ang) * (r - 6), cy + std::sin (ang) * (r - 6), 2.5f, 0xFFFFFF, alpha);
    c.text (eq::formatPlain (*s, p).c_str(), cx - 40, cy + r + 2, 80, 16, 11.5f, false, Align::Center, dim ? MUTED : TEXT);
    addHit ({ cx - 34, cy - r - 22, 68, r * 2 + 42 }, kKnob, id);
}

// ---------------------------------------------------------------------------------------------
// the big pieces

void EqUi::gradientText (Canvas& c, const char* text, float x, float y, float h, float size, float t0, float t1)
{
    // Draws one letter at a time, each in its own colour along the logo gradient.
    const int n = (int) std::strlen (text);
    std::vector<float> w ((size_t) n);
    float total = 0;
    for (int i = 0; i < n; ++i)
    {
        char s1[2] = { text[i], 0 };
        w[(size_t) i] = c.textWidth (s1, size, true) + (text[i] == ' ' ? 0.0f : size * 0.04f);
        total += w[(size_t) i];
    }
    float cx = x;
    for (int i = 0; i < n; ++i)
    {
        const float mid = (cx - x + w[(size_t) i] * 0.5f) / (total > 0 ? total : 1.0f);
        char s1[2] = { text[i], 0 };
        if (text[i] != ' ') c.text (s1, cx, y, w[(size_t) i] + 6, h, size, true, Align::Left, logoColour (t0 + (t1 - t0) * mid));
        cx += w[(size_t) i];
    }
}

void EqUi::drawLogo (Canvas& c)
{
    // "LIBERTY EQ" as one gradient: magenta, green at the centre, cyan, yellow on the EQ.
    const float size = 26;
    const float wl = c.textWidth ("LIBERTY", size, true) + 7 * size * 0.04f, ws = c.textWidth (" ", size, true), we = c.textWidth ("EQ", size, true) + 2 * size * 0.04f;
    const float total = wl + ws + we;
    const float a = wl / total;
    const float b = (wl + ws) / total;
    gradientText (c, "LIBERTY", 16, 8, 36, size, 0.0f, a);
    gradientText (c, "EQ", 16 + wl + ws, 8, 36, size, b, 1.0f);
}

void EqUi::drawFooter (Canvas& c)
{
    c.text ("Liberty Music Ray  |  Liberty EQ 1.0.1  |  VST is a registered trademark of Steinberg Media Technologies GmbH", 16, 690, 900, 16, 9.5f, false, Align::Left, 0x5A5368);
    // small logo button: opens the HyperFollow page
    const Rect b { 984, 688, 180, 20 };
    const bool hot = hoverHit_ >= 0 && hoverHit_ < (int) hits_.size() && hits_[(size_t) hoverHit_].a == aLink && hits_[(size_t) hoverHit_].kind == kAction;
    c.fillRect (b.x, b.y, b.w, b.h, 10, hot ? 0x241C30 : BODY);
    c.strokeRect (b.x + .5f, b.y + .5f, b.w - 1, b.h - 1, 10, 1, hot ? GREEN : EDGE);
    c.drawImage (kLogoPixels, kLogoW, kLogoH, b.x + 5, b.y + 2, 16, 16, 1.0f);
    c.text ("Music, presets, repos", b.x + 28, b.y, b.w - 34, b.h, 10.5f, true, Align::Left, hot ? 0xFFFFFF : 0xB8B2C6);
    addHit (b, kAction, aLink);
}

void EqUi::drawHeader (Canvas& c)
{
    drawLogo (c);

    const Rect prev { 300, 12, 28, 28 }, name { 334, 12, 262, 28 }, next { 602, 12, 28, 28 };
    c.fillRect (prev.x, prev.y, prev.w, prev.h, 7, BODY); c.strokeRect (prev.x + .5f, prev.y + .5f, prev.w - 1, prev.h - 1, 7, 1, EDGE);
    c.fillRect (next.x, next.y, next.w, next.h, 7, BODY); c.strokeRect (next.x + .5f, next.y + .5f, next.w - 1, next.h - 1, 7, 1, EDGE);
    Pt l[3] = { { prev.x + 17, prev.y + 8 }, { prev.x + 17, prev.y + 20 }, { prev.x + 9, prev.y + 14 } };
    Pt rr[3] = { { next.x + 11, next.y + 8 }, { next.x + 11, next.y + 20 }, { next.x + 19, next.y + 14 } };
    c.fillPolygon (l, 3, TEXT); c.fillPolygon (rr, 3, TEXT);
    addHit (prev, kAction, aPresetPrev); addHit (next, kAction, aPresetNext);
    c.fillRect (name.x, name.y, name.w, name.h, 7, BODY); c.strokeRect (name.x + .5f, name.y + .5f, name.w - 1, name.h - 1, 7, 1, EDGE);
    c.text (host_->presetName().c_str(), name.x + 12, name.y, name.w - 36, name.h, 13, true, Align::Left, TEXT);
    Pt dn[3] = { { name.x + name.w - 22, name.y + 11 }, { name.x + name.w - 10, name.y + 11 }, { name.x + name.w - 16, name.y + 18 } };
    c.fillPolygon (dn, 3, MUTED);
    addHit (name, kAction, aPresetOpen);

    chip (c, { 638, 12, 58, 28 }, "Save", false, CYAN, kAction, aSave);
    chip (c, { 712, 12, 56, 28 }, host_->abSlot() == 0 ? "A  B" : "A  B", host_->abSlot() == 1, VIOLET, kAction, aAB);
    // mark which of A/B is active
    c.text (host_->abSlot() == 0 ? "A" : "B", 712, 12, 56, 28, 12, true, Align::Center, 0x000000, 0.0f);
    chip (c, { 776, 12, 50, 28 }, "Undo", false, CYAN, kAction, aUndo);
    chip (c, { 832, 12, 50, 28 }, "Redo", false, CYAN, kAction, aRedo);
    drawHistory (c);
    cycleChip (c, { 920, 12, 150, 28 }, eq::globalId (eq::gpPhase), nullptr, GREEN);
    cycleChip (c, { 1084, 12, 80, 28 }, eq::globalId (eq::gpBypass), "Bypass ", ORANGE);
    // A/B label drawn over the chip text
    c.fillRect (714, 14, 52, 24, 5, host_->abSlot() == 1 ? 0x2A2150 : BODY);
    c.text (host_->abSlot() == 0 ? "A" : "B", 714, 14, 22, 24, 13, true, Align::Center, host_->abSlot() == 0 ? CYAN : 0xFFFFFF);
    c.text (host_->abSlot() == 0 ? "B" : "A", 738, 14, 26, 24, 12, false, Align::Center, MUTED);
    (void) 0;
}

// History slider: one stop for every saved step (each knob move, preset or band change).
// Drag left to go back, right to go forward. Handy after clicking a preset by accident.
static constexpr float kHistX = 712.0f, kHistW = 170.0f;

void EqUi::seekFromX (float x)
{
    const int n = host_->historySize();
    if (n < 2) return;
    const float t = std::max (0.0f, std::min (1.0f, (toLogical (x, 0).x - kHistX) / kHistW));
    host_->seekHistory ((int) std::floor (t * (float) (n - 1) + 0.5f));
}

void EqUi::drawHistory (Canvas& c)
{
    const int n = host_->historySize(), pos = host_->historyPos();
    char label[32];
    std::snprintf (label, sizeof label, "History %d/%d", pos + 1, n);
    c.text (label, 636, 43, 74, 18, 9.5f, false, Align::Left, n > 1 ? 0xB8B2C6 : MUTED);
    const float ty = 52.0f;
    c.fillRect (kHistX, ty - 2, kHistW, 4, 2, EDGE);
    const float t = n > 1 ? (float) pos / (float) (n - 1) : 0.0f;
    if (n > 1) c.fillRect (kHistX, ty - 2, std::max (4.0f, kHistW * t), 4, 2, CYAN, 0.8f);
    c.fillCircle (kHistX + kHistW * t, ty, 5, n > 1 ? 0xFFFFFF : MUTED);
    addHit ({ kHistX - 6, 42, kHistW + 12, 20 }, kHistory, 0);
}

void EqUi::drawGraph (Canvas& c)
{
    const Rect g { 16, 64, 1068, 344 };
    c.fillRect (g.x, g.y, g.w, g.h, 10, BODY);
    c.strokeRect (g.x + .5f, g.y + .5f, g.w - 1, g.h - 1, 10, 1, EDGE);
    plot_ = { g.x + 46, g.y + 34, g.w - 46 - 40, g.h - 34 - 26 };
    addHit (g, kGraph, 0);

    // chips row
    float cx = plot_.x;
    const int ids[5] = { eq::globalId (eq::gpDispRange), eq::globalId (eq::gpAnaRange), eq::globalId (eq::gpAnaSlope), eq::globalId (eq::gpAnaFft), eq::globalId (eq::gpAnaSpeed) };
    const char* pre[5] = { "EQ range ", "Analyzer ", "Slope ", "FFT ", "Speed " };
    const float wd[5] = { 120, 130, 150, 100, 124 };
    for (int i = 0; i < 5; ++i)
    {
        Rect r { cx, g.y + 6, wd[i], 24 };
        const eq::ParamSpec* s = eq::findSpec (ids[i]);
        std::string label = std::string (pre[i]) + eq::formatPlain (*s, plain (ids[i]));
        c.fillRect (r.x, r.y, r.w, r.h, 7, PANEL);
        c.strokeRect (r.x + .5f, r.y + .5f, r.w - 1, r.h - 1, 7, 1, EDGE);
        c.text (label.c_str(), r.x, r.y, r.w, r.h, 11, false, Align::Center, 0xB8B2C6);
        addHit (r, kCycle, ids[i]);
        cx += wd[i] + 6;
    }
    // legend
    c.fillCircle (g.x + g.w - 196, g.y + 18, 5, MAGENTA);
    c.text ("Original", g.x + g.w - 186, g.y + 6, 70, 24, 11.5f, false, Align::Left, TEXT);
    c.fillCircle (g.x + g.w - 108, g.y + 18, 5, CYAN);
    c.text ("Changed", g.x + g.w - 98, g.y + 6, 70, 24, 11.5f, false, Align::Left, TEXT);

    c.pushClip (g.x + 1, g.y + 1, g.w - 2, g.h - 2);
    // grid: frequency
    static const double fl[] = { 20, 30, 40, 50, 60, 70, 80, 90, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000, 10000, 20000 };
    for (double f : fl)
    {
        const float x = xOfFreq (f);
        const bool major = f == 20 || f == 100 || f == 1000 || f == 10000 || f == 20000;
        c.line (x, plot_.y, x, plot_.y + plot_.h, 1, major ? 0x2B2237 : 0x1B1626);
    }
    static const struct { double f; const char* t; } fLabels[] = { { 20, "20" }, { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" }, { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" }, { 20000, "20k" } };
    for (const auto& fl2 : fLabels) c.text (fl2.t, xOfFreq (fl2.f) - 20, plot_.y + plot_.h + 4, 40, 16, 10.5f, false, Align::Center, MUTED);
    // grid: EQ dB
    const double range = eq::kDispRangeDb[std::min (3, std::max (0, st_.g.dispRange))];
    const double stepDb = range <= 3 ? 1 : (range <= 6 ? 3 : (range <= 12 ? 6 : 10));
    for (double d = -range; d <= range + 1e-6; d += stepDb)
    {
        const float y = yOfDb (d);
        c.line (plot_.x, y, plot_.x + plot_.w, y, 1, d == 0 ? 0x3A3050 : 0x1B1626);
        char t[16]; std::snprintf (t, sizeof t, "%+.0f", d);
        c.text (d == 0 ? "0" : t, g.x + 4, y - 8, 36, 16, 10.5f, false, Align::Right, MUTED);
    }
    // analyzer scale (right side)
    const double aRange = eq::kAnaRangeDb[std::min (2, std::max (0, st_.g.anaRange))];
    for (double d = 0; d >= -aRange + 1; d -= 20)
    {
        const float y = plot_.y + (float) (-d / aRange) * plot_.h;
        char t[16]; std::snprintf (t, sizeof t, "%.0f", d);
        c.text (t, plot_.x + plot_.w + 4, y - 8, 32, 16, 10, false, Align::Left, 0x6A3A66);
    }

    // analyzer traces. Original behind (magenta), changed in front (cyan).
    auto trace = [&] (const std::vector<float>& d, unsigned col)
    {
        std::vector<Pt> pts;
        pts.reserve (kPts + 2);
        bool any = false;
        for (int i = 0; i < kPts; ++i)
        {
            const float db = d[(size_t) i];
            if (db > -150.0f) any = true;
            const float y = plot_.y + std::min (1.0f, std::max (0.0f, (float) (-db / aRange))) * plot_.h;
            pts.push_back ({ plot_.x + plot_.w * (float) i / (kPts - 1), y });
        }
        if (!any) return;
        std::vector<Pt> poly = pts;
        poly.push_back ({ plot_.x + plot_.w, plot_.y + plot_.h });
        poly.push_back ({ plot_.x, plot_.y + plot_.h });
        c.fillPolygon (poly.data(), (int) poly.size(), col, 0.16f);
        c.polyline (pts.data(), (int) pts.size(), 1.6f, col, 0.95f);
    };
    trace (anaIn_, MAGENTA);
    trace (anaOut_, CYAN);

    // selected band's own curve, filled
    const int nC = 300;
    std::vector<double> fr ((size_t) nC), db ((size_t) nC);
    for (int i = 0; i < nC; ++i) fr[(size_t) i] = 20.0 * std::pow (1000.0, (double) i / (nC - 1));
    const double fs = host_->shared() ? host_->shared()->sampleRate.load() : 48000.0;
    float offsets[eq::kDynSlots];
    for (int s = 0; s < eq::kDynSlots; ++s) offsets[s] = host_->shared() ? host_->shared()->dynOffsetDb[s].load() : 0.0f;
    if (st_.band[sel_].on)
    {
        const int s = slotForBand (sel_);
        eq::bandResponseDb (st_.band[sel_], s >= 0 ? offsets[s] : 0.0, st_.g.gainQ, fs, fr.data(), nC, db.data());
        std::vector<Pt> poly;
        for (int i = 0; i < nC; ++i) poly.push_back ({ xOfFreq (fr[(size_t) i]), yOfDb (std::max (-range * 1.5, std::min (range * 1.5, db[(size_t) i]))) });
        const float y0 = yOfDb (0);
        std::vector<Pt> fill = poly;
        fill.push_back ({ poly.back().x, y0 }); fill.push_back ({ poly.front().x, y0 });
        c.fillPolygon (fill.data(), (int) fill.size(), bandColour (sel_), 0.18f);
    }
    // total EQ curve
    eq::curveDb (st_, offsets, fs, fr.data(), nC, db.data());
    {
        std::vector<Pt> poly;
        for (int i = 0; i < nC; ++i) poly.push_back ({ xOfFreq (fr[(size_t) i]), yOfDb (std::max (-range * 1.5, std::min (range * 1.5, db[(size_t) i]))) });
        c.polyline (poly.data(), nC, 5.0f, YELLOW, 0.10f);
        c.polyline (poly.data(), nC, 2.2f, YELLOW, 1.0f);
    }

    // band handles
    for (int b = 0; b < eq::kBands; ++b)
    {
        if (!st_.band[b].on) continue;
        const auto& bs = st_.band[b];
        const double gdb = eq::shapeHasGain (bs.shape) ? std::max (-range, std::min (range, bs.gain)) : 0.0;
        const float x = xOfFreq (std::max (20.0, std::min (20000.0, bs.freq))), y = yOfDb (gdb);
        const bool selected = b == sel_;
        const bool hot = b == hover_ || (drag_.kind == 3 && drag_.band == b);
        const float r = selected ? 8.5f : 7.0f;
        if (slotForBand (b) >= 0) c.strokeCircle (x, y, r + 5, 1.5f, bandColour (b), 0.7f);
        if (hot || selected) c.fillCircle (x, y, r + 6, bandColour (b), 0.14f);
        c.fillCircle (x, y, r, bandColour (b));
        c.fillCircle (x, y, r - 3.5f, BODY);
        char t[16]; std::snprintf (t, sizeof t, "%d", b + 1);
        c.text (t, x - 10, y - 8, 20, 16, 9.5f, true, Align::Center, 0xFFFFFF);
        addHit ({ x - 11, y - 11, 22, 22 }, kHandle, b);
    }

    // tooltip for the hovered or dragged band
    int tb = drag_.kind == 3 ? drag_.band : hover_;
    if (tb >= 0 && tb < eq::kBands && st_.band[tb].on)
    {
        const auto& bs = st_.band[tb];
        const double gdb = eq::shapeHasGain (bs.shape) ? std::max (-range, std::min (range, bs.gain)) : 0.0;
        const float x = xOfFreq (std::max (20.0, std::min (20000.0, bs.freq))), y = yOfDb (gdb);
        int cents = 0;
        const char* note = noteName (bs.freq, cents);
        char line1[96], line2[96];
        std::snprintf (line1, sizeof line1, "%s   %s %+dc", fmtFreq (bs.freq).c_str(), note, cents);
        if (eq::shapeHasGain (bs.shape)) std::snprintf (line2, sizeof line2, "%+.1f dB   Q %.2f", bs.gain, bs.q);
        else std::snprintf (line2, sizeof line2, "%s   Q %.2f", eq::kShapeNames[bs.shape], bs.q);
        const float w = 176, h = 44;
        float bx = x + 16, by = y - h - 12;
        if (bx + w > g.x + g.w - 6) bx = x - w - 16;
        if (by < g.y + 36) by = y + 16;
        c.fillRect (bx, by, w, h, 8, 0x1E1829, 0.96f);
        c.strokeRect (bx + .5f, by + .5f, w - 1, h - 1, 8, 1, bandColour (tb));
        c.text (line1, bx + 10, by + 3, w - 16, 20, 12, true, Align::Left, TEXT);
        c.text (line2, bx + 10, by + 21, w - 16, 20, 11.5f, false, Align::Left, 0xB8B2C6);
    }
    c.popClip();
}

void EqUi::drawBandPanel (Canvas& c)
{
    const Rect r { 16, 420, 520, 264 };
    panel (c, r, "BAND");
    const auto& bs = st_.band[sel_];
    // band selector
    for (int b = 0; b < eq::kBands; ++b)
    {
        Rect cr { r.x + 10 + b * 42.0f, r.y + 32, 38, 26 };
        const bool on = st_.band[b].on, selected = b == sel_;
        c.fillRect (cr.x, cr.y, cr.w, cr.h, 7, on ? bandColour (b) : BODY, on ? 0.25f : 1.0f);
        c.strokeRect (cr.x + .5f, cr.y + .5f, cr.w - 1, cr.h - 1, 7, selected ? 2.0f : 1.0f, selected ? 0xFFFFFF : (on ? bandColour (b) : EDGE), selected ? 0.95f : (on ? 0.8f : 1.0f));
        char t[16]; std::snprintf (t, sizeof t, "%d", b + 1);
        c.text (t, cr.x, cr.y, cr.w, cr.h, 12, true, Align::Center, on ? 0xFFFFFF : MUTED);
        addHit (cr, kAction, aSelectBand, b);
    }
    // shape / on / stereo mode
    const unsigned col = bandColour (sel_);
    Rect sr { r.x + 10, r.y + 70, 168, 28 };
    c.fillRect (sr.x, sr.y, sr.w, sr.h, 7, BODY); c.strokeRect (sr.x + .5f, sr.y + .5f, sr.w - 1, sr.h - 1, 7, 1, col, 0.7f);
    c.text (eq::kShapeNames[bs.shape], sr.x + 12, sr.y, sr.w - 34, sr.h, 13, true, Align::Left, TEXT);
    Pt dn[3] = { { sr.x + sr.w - 24, sr.y + 11 }, { sr.x + sr.w - 12, sr.y + 11 }, { sr.x + sr.w - 18, sr.y + 18 } };
    c.fillPolygon (dn, 3, MUTED);
    addHit (sr, kAction, aShapeMenu);
    cycleChip (c, { r.x + 188, r.y + 70, 74, 28 }, eq::bandId (sel_, eq::bpOn), "Band ", col);
    cycleChip (c, { r.x + 272, r.y + 70, 110, 28 }, eq::bandId (sel_, eq::bpMode), nullptr, VIOLET);
    c.text ("Stereo placement", r.x + 392, r.y + 70, 120, 28, 11, false, Align::Left, MUTED);

    const float cy = r.y + 178;
    const bool off = !bs.on;
    const float x0 = r.x + 52, dx = 104;
    knob (c, x0 + 0 * dx, cy, eq::bandId (sel_, eq::bpFreq), "Freq", off, col);
    knob (c, x0 + 1 * dx, cy, eq::bandId (sel_, eq::bpGain), "Gain", off || !eq::shapeHasGain (bs.shape), col);
    knob (c, x0 + 2 * dx, cy, eq::bandId (sel_, eq::bpQ), "Q", off, col);
    const bool cut = bs.shape == eq::sLowCut || bs.shape == eq::sHighCut;
    const char* amtLabel = cut ? "Slope" : (bs.shape == eq::sStepDown || bs.shape == eq::sStepUp ? "Steps" : (bs.shape == eq::sWave ? "Bells" : "Amount"));
    const bool amtUsed = cut || bs.shape == eq::sStepDown || bs.shape == eq::sStepUp || bs.shape == eq::sWave;
    {
        // custom value text for the Amount knob
        const int id = eq::bandId (sel_, eq::bpAmt);
        knob (c, x0 + 3 * dx, cy, id, amtLabel, off || !amtUsed, col);
        char t[24] = "";
        if (cut) std::snprintf (t, sizeof t, "%d dB/oct", eq::cutOrder (bs.amt) * 6);
        else if (bs.shape == eq::sStepDown || bs.shape == eq::sStepUp) std::snprintf (t, sizeof t, "%d", eq::stepCount (bs.amt));
        else if (bs.shape == eq::sWave) std::snprintf (t, sizeof t, "%d", eq::waveBells (bs.amt));
        if (t[0])
        {
            c.fillRect (x0 + 3 * dx - 42, cy + 24, 84, 20, 4, PANEL);
            c.text (t, x0 + 3 * dx - 42, cy + 24, 84, 20, 11.5f, false, Align::Center, off ? MUTED : TEXT);
        }
    }
    knob (c, x0 + 4 * dx, cy, eq::bandId (sel_, eq::bpPos), "Position", off || bs.mode == eq::smStereo, col);
    c.text ("Click empty space in the graph to add a band. Right-click a band for more.", r.x + 12, r.y + r.h - 30, r.w - 24, 22, 11, false, Align::Left, MUTED);
}

void EqUi::drawDynPanel (Canvas& c)
{
    const Rect r { 548, 420, 270, 264 };
    panel (c, r, "DYNAMIC");
    const int s = slotForBand (sel_);
    char t[64];
    std::snprintf (t, sizeof t, "Band %d", sel_ + 1);
    c.text (t, r.x + r.w - 110, r.y + 6, 96, 22, 11.5f, true, Align::Right, bandColour (sel_));
    if (s < 0)
    {
        c.text ("This band is static.", r.x + 14, r.y + 60, r.w - 28, 22, 13, true, Align::Left, TEXT);
        c.text ("Make it dynamic and it reacts to the", r.x + 14, r.y + 84, r.w - 28, 18, 11.5f, false, Align::Left, MUTED);
        c.text ("level of the signal in its own range.", r.x + 14, r.y + 102, r.w - 28, 18, 11.5f, false, Align::Left, MUTED);
        chip (c, { r.x + 14, r.y + 150, 150, 32 }, "Make Dynamic", false, bandColour (sel_), kAction, aMakeDyn, sel_);
        std::snprintf (t, sizeof t, "%d of %d slots in use", [&] { int n = 0; for (int i = 0; i < activeSlots(); ++i) n += st_.dyn[i].on; return n; }(), activeSlots());
        c.text (t, r.x + 14, r.y + 190, r.w - 28, 20, 11, false, Align::Left, MUTED);
        return;
    }
    std::snprintf (t, sizeof t, "Slot %d", s + 1);
    c.text (t, r.x + 90, r.y + 6, 80, 22, 11, false, Align::Left, MUTED);
    c.text ("LISTEN TO", r.x + 14, r.y + 26, 120, 14, 9.5f, true, Align::Left, MUTED);
    segmented (c, { r.x + 12, r.y + 40, r.w - 24, 30 }, eq::dynId (s, eq::dpDet), VIOLET, GREEN);
    c.text ("REACT WHEN", r.x + 14, r.y + 76, 120, 14, 9.5f, true, Align::Left, MUTED);
    segmented (c, { r.x + 12, r.y + 90, 150, 28 }, eq::dynId (s, eq::dpTrig), CYAN, ORANGE);
    chip (c, { r.x + r.w - 96, r.y + 90, 84, 28 }, "Remove", false, ORANGE, kAction, aRemoveDyn, sel_);
    const float cy = r.y + 170, x0 = r.x + 36, dx = 66;
    knob (c, x0 + 0 * dx, cy, eq::dynId (s, eq::dpThr), "Thresh", false, bandColour (sel_));
    knob (c, x0 + 1 * dx, cy, eq::dynId (s, eq::dpRange), "Range", false, bandColour (sel_));
    knob (c, x0 + 2 * dx, cy, eq::dynId (s, eq::dpAtt), "Attack", false, bandColour (sel_));
    knob (c, x0 + 3 * dx, cy, eq::dynId (s, eq::dpRel), "Release", false, bandColour (sel_));
    // live gain change
    const float off = host_->shared() ? host_->shared()->dynOffsetDb[s].load() : 0.0f;
    const Rect bar { r.x + 14, r.y + 222, r.w - 28, 12 };
    c.fillRect (bar.x, bar.y, bar.w, bar.h, 6, TRACK);
    const float mid = bar.x + bar.w * 0.5f, len = std::min (1.0f, std::fabs (off) / 30.0f) * bar.w * 0.5f;
    if (len > 0.5f) c.fillRect (off < 0 ? mid - len : mid, bar.y, len, bar.h, 6, bandColour (sel_));
    std::snprintf (t, sizeof t, "Now %+.1f dB   |   %s", off, st_.dyn[s].det == 1 ? "listening to sidechain" : "listening to this track");
    c.text (t, r.x + 14, r.y + 236, r.w - 28, 20, 11.5f, false, Align::Center, st_.dyn[s].det == 1 ? GREEN : MUTED);
}

void EqUi::drawGlobalPanel (Canvas& c)
{
    const Rect r { 830, 420, 334, 264 };
    panel (c, r, "GLOBAL");
    const float cy = r.y + 100, x0 = r.x + 31, dx = 54;
    knob (c, x0 + 0 * dx, cy, eq::globalId (eq::gpOut), "Out", false, CYAN);
    knob (c, x0 + 1 * dx, cy, eq::globalId (eq::gpBass), "Bass", false, CYAN);
    knob (c, x0 + 2 * dx, cy, eq::globalId (eq::gpTreble), "Treble", false, CYAN);
    knob (c, x0 + 3 * dx, cy, eq::globalId (eq::gpWidth), "Width", false, CYAN);
    knob (c, x0 + 4 * dx, cy, eq::globalId (eq::gpPan), "Pan", false, CYAN);
    knob (c, x0 + 5 * dx, cy, eq::globalId (eq::gpMonoFreq), "Mono Hz", !st_.g.monoOn, CYAN);
    cycleChip (c, { r.x + 12, r.y + 160, 100, 26 }, eq::globalId (eq::gpMonoOn), "Mono ", GREEN);
    cycleChip (c, { r.x + 118, r.y + 160, 100, 26 }, eq::globalId (eq::gpAutoGain), "Auto Gain ", GREEN);
    cycleChip (c, { r.x + 224, r.y + 160, 98, 26 }, eq::globalId (eq::gpGainQ), "Gain-Q ", GREEN);
    cycleChip (c, { r.x + 12, r.y + 196, 150, 26 }, eq::globalId (eq::gpDynSlots), "Dynamic slots ", VIOLET);
    c.text ("Mono Hz: everything below is made mono", r.x + 12, r.y + 228, r.w - 24, 18, 10.5f, false, Align::Left, MUTED);
    if (host_->shared() && st_.g.autoGain)
    {
        char t[32]; std::snprintf (t, sizeof t, "Auto %+.1f dB", host_->shared()->autoGainDb.load());
        c.text (t, r.x + 170, r.y + 196, 150, 26, 11.5f, false, Align::Right, MUTED);
    }
}

void EqUi::drawMeters (Canvas& c)
{
    const Rect r { 1096, 64, 68, 344 };
    c.fillRect (r.x, r.y, r.w, r.h, 10, BODY);
    c.strokeRect (r.x + .5f, r.y + .5f, r.w - 1, r.h - 1, 10, 1, EDGE);
    const float top = r.y + 26, bot = r.y + 268;
    auto yOf = [&] (float db) { return bot - (std::max (-60.0f, std::min (6.0f, db)) + 60.0f) / 66.0f * (bot - top); };
    auto bar = [&] (float x, float db, float hold, const char* label)
    {
        c.fillRect (x, top, 14, bot - top, 4, TRACK);
        const float y = yOf (db);
        for (float yy = bot; yy > y; yy -= 3)
        {
            const float lvl = (bot - yy) / (bot - top) * 66.0f - 60.0f;
            const unsigned col = lvl > 0 ? ORANGE : (lvl > -12 ? YELLOW : GREEN);
            c.fillRect (x, yy - 2.2f, 14, 2.2f, 0, col);
        }
        c.line (x, yOf (hold), x + 14, yOf (hold), 2, 0xFFFFFF, 0.9f);
        c.text (label, x - 12, bot + 4, 38, 16, 10.5f, true, Align::Center, MUTED);
    };
    bar (r.x + 10, meterIn_, peakHoldIn_, "IN");
    bar (r.x + 44, meterOut_, peakHoldOut_, "OUT");
    for (float d : { 0.0f, -12.0f, -24.0f, -48.0f })
    {
        char t[16]; std::snprintf (t, sizeof t, "%.0f", d);
        c.text (t, r.x + 24, yOf (d) - 8, 20, 16, 9, false, Align::Center, MUTED, 0.9f);
    }
    // phase correlation
    c.text ("PHASE", r.x, r.y + 296, r.w, 14, 9.5f, true, Align::Center, MUTED);
    const Rect cr { r.x + 8, r.y + 318, r.w - 16, 10 };
    c.fillRect (cr.x, cr.y, cr.w, cr.h, 5, TRACK);
    c.line (cr.x + cr.w * 0.5f, cr.y - 2, cr.x + cr.w * 0.5f, cr.y + cr.h + 2, 1, MUTED);
    const float v = std::max (-1.0f, std::min (1.0f, corr_));
    const float px = cr.x + cr.w * (v * 0.5f + 0.5f);
    c.fillCircle (px, cr.y + cr.h * 0.5f, 5, v < 0 ? ORANGE : GREEN);
    c.text ("-1", cr.x - 4, cr.y + 10, 20, 12, 8.5f, false, Align::Left, MUTED);
    c.text ("+1", cr.x + cr.w - 18, cr.y + 10, 22, 12, 8.5f, false, Align::Right, MUTED);
}

void EqUi::drawOverlays (Canvas& c)
{
    if (flashTicks_ > 0 && !flash_.empty())
    {
        const float a = std::min (1.0f, flashTicks_ / 20.0f);
        c.fillRect (330, 372, 520, 28, 8, 0x1E1829, 0.95f * a);
        c.strokeRect (330.5f, 372.5f, 519, 27, 8, 1, YELLOW, a);
        c.text (flash_.c_str(), 330, 372, 520, 28, 12, true, Align::Center, TEXT, a);
    }
    if (menu_.open)
    {
        c.fillRect (menu_.r.x + 3, menu_.r.y + 4, menu_.r.w, menu_.r.h, 10, 0x000000, 0.35f);
        c.fillRect (menu_.r.x, menu_.r.y, menu_.r.w, menu_.r.h, 10, 0x1B1625);
        c.strokeRect (menu_.r.x + .5f, menu_.r.y + .5f, menu_.r.w - 1, menu_.r.h - 1, 10, 1, 0x4A3F5E);
        const int rows = (int) ((menu_.r.h - 8) / menu_.rowH);
        c.pushClip (menu_.r.x, menu_.r.y + 4, menu_.r.w, menu_.r.h - 8);
        for (int i = 0; i < rows; ++i)
        {
            const int idx = i + menu_.scroll;
            if (idx >= (int) menu_.items.size()) break;
            const auto& it = menu_.items[(size_t) idx];
            const Rect row { menu_.r.x + 4, menu_.r.y + 4 + i * menu_.rowH, menu_.r.w - 8, menu_.rowH };
            if (it.header) { c.text (it.label.c_str(), row.x + 8, row.y, row.w - 8, row.h, 10.5f, true, Align::Left, MUTED); continue; }
            const bool hot = row.has ((mx_ - ox_) / scale_, (my_ - oy_) / scale_);
            if (hot) c.fillRect (row.x, row.y + 1, row.w, row.h - 2, 6, CYAN, 0.18f);
            c.text (it.label.c_str(), row.x + 14, row.y, row.w - 14, row.h, 12.5f, false, Align::Left, hot ? 0xFFFFFF : TEXT);
            addHit (row, kMenuItem, idx);
        }
        c.popClip();
    }
    if (entry_.open)
    {
        c.fillRect (0, 0, kW, kH, 0, 0x000000, 0.55f);
        const Rect b { kW * 0.5f - 230, 230, 460, entry_.kind == 0 ? 210.0f : 170.0f };
        c.fillRect (b.x, b.y, b.w, b.h, 12, 0x1B1625);
        c.strokeRect (b.x + .5f, b.y + .5f, b.w - 1, b.h - 1, 12, 1.5f, CYAN, 0.8f);
        c.text (entry_.title.c_str(), b.x + 20, b.y + 12, b.w - 40, 26, 15, true, Align::Left, TEXT);
        c.fillRect (b.x + 20, b.y + 48, b.w - 40, 36, 8, BODY);
        c.strokeRect (b.x + 20.5f, b.y + 48.5f, b.w - 41, 35, 8, 1, CYAN, 0.6f);
        c.text ((entry_.text + "|").c_str(), b.x + 32, b.y + 48, b.w - 64, 36, 14, false, Align::Left, TEXT);
        float y = b.y + 96;
        if (entry_.kind == 0)
        {
            const auto& cats = eq::presetCategories();
            for (size_t i = 0; i < cats.size(); ++i)
            {
                Rect cr { b.x + 20 + (float) i * 84, y, 78, 26 };
                const bool on = cats[i] == entry_.category;
                c.fillRect (cr.x, cr.y, cr.w, cr.h, 7, on ? CYAN : BODY, on ? 0.25f : 1.0f);
                c.strokeRect (cr.x + .5f, cr.y + .5f, cr.w - 1, cr.h - 1, 7, 1, on ? CYAN : EDGE);
                c.text (cats[i].c_str(), cr.x, cr.y, cr.w, cr.h, 12, true, Align::Center, on ? 0xFFFFFF : 0xB8B2C6);
                addHit (cr, kAction, aEntryCategory, (int) i);
            }
            y += 38;
        }
        c.text (entry_.error.empty() ? entry_.hint.c_str() : entry_.error.c_str(), b.x + 20, y, b.w - 40, 20, 11.5f, false, Align::Left, entry_.error.empty() ? MUTED : ORANGE);
        chip (c, { b.x + b.w - 190, b.y + b.h - 44, 80, 30 }, "Cancel", false, ORANGE, kAction, aEntryCancel);
        chip (c, { b.x + b.w - 100, b.y + b.h - 44, 80, 30 }, "OK", true, CYAN, kAction, aEntryOk);
    }
}

// ---------------------------------------------------------------------------------------------

void EqUi::paint (Canvas& c, float wpx, float hpx)
{
    scale_ = std::min (wpx / kW, hpx / kH);
    ox_ = (wpx - kW * scale_) * 0.5f;
    oy_ = (hpx - kH * scale_) * 0.5f;
    refreshSettings();
    if (sel_ < 0 || sel_ >= eq::kBands) sel_ = 0;
    hits_.clear();
    c.clear (BG);
    c.setTransform (scale_, ox_, oy_);
    c.fillRect (0, 0, kW, kH, 0, BG);
    drawHeader (c);
    drawGraph (c);
    drawMeters (c);
    drawBandPanel (c);
    drawDynPanel (c);
    drawGlobalPanel (c);
    drawOverlays (c);
    drawFooter (c);
    // hover refresh for next frame
    hoverHit_ = hitTest (mx_, my_);
}

// ---------------------------------------------------------------------------------------------
// input

int EqUi::hitTest (float x, float y) const
{
    const Pt p = toLogical (x, y);
    for (int i = (int) hits_.size() - 1; i >= 0; --i)
    {
        const Hit& h = hits_[(size_t) i];
        if (!h.r.has (p.x, p.y)) continue;
        if (entry_.open && h.kind != kAction) continue;
        if (entry_.open && h.a != aEntryCategory && h.a != aEntryOk && h.a != aEntryCancel) continue;
        if (menu_.open && h.kind != kMenuItem) continue;
        return i;
    }
    return -1;
}

void EqUi::mouseDown (float x, float y, bool right, bool dbl, bool shift)
{
    mx_ = x; my_ = y;
    const Pt p = toLogical (x, y);
    if (menu_.open)
    {
        const int i = hitTest (x, y);
        const bool inside = menu_.r.has (p.x, p.y);
        if (i >= 0 && hits_[(size_t) i].kind == kMenuItem && !right)
        {
            const MenuItem it = menu_.items[(size_t) hits_[(size_t) i].a];
            menu_.open = false;
            perform (it.action, it.arg, false);
        }
        else if (!inside) menu_.open = false;
        return;
    }
    const int i = hitTest (x, y);
    if (entry_.open)
    {
        if (i >= 0) { const Hit h = hits_[(size_t) i]; perform (h.a, h.b, false); }
        return;
    }
    if (i < 0) return;
    const Hit h = hits_[(size_t) i];
    switch (h.kind)
    {
        case kKnob:
        {
            if (right) { const eq::ParamSpec* s = eq::findSpec (h.a); if (s) { openEntry (1, std::string ("Enter ") + s->title, eq::formatPlain (*s, plain (h.a)), h.a); } return; }
            if (dbl)
            {
                const eq::ParamSpec* s = eq::findSpec (h.a);
                host_->begin (h.a); host_->set (h.a, eq::defaultNorm (*s)); host_->end (h.a);
                host_->commitUndo();
                return;
            }
            host_->begin (h.a);
            drag_ = Drag { 1, h.a, y, x, host_->get (h.a), -1, false };
            break;
        }
        case kCycle: cycleParam (h.a, right ? -1 : 1); break;
        case kHistory:
            if (right) return;
            drag_ = Drag { 4, 0, y, x, 0, -1, false };
            seekFromX (x);
            break;
        case kSet: host_->begin (h.a); setPlain (h.a, h.b); host_->end (h.a); host_->commitUndo(); break;
        case kAction:
            if (h.a == aSelectBand && right) { sel_ = h.b; openBandMenu (h.b, p.x, p.y); }
            else perform (h.a, h.b, right);
            break;
        case kHandle:
            sel_ = h.a;
            if (right) { openBandMenu (h.a, p.x, p.y); return; }
            if (dbl) { perform (aDeleteBand, h.a, false); return; }
            host_->begin (eq::bandId (h.a, eq::bpFreq));
            host_->begin (eq::bandId (h.a, eq::bpGain));
            drag_ = Drag { 3, 0, y, x, 0, h.a, false };
            break;
        case kGraph:
        {
            if (right || dbl) return;
            if (!plot_.has (p.x, p.y)) return;
            int free = -1;
            for (int b = 0; b < eq::kBands; ++b) if (!st_.band[b].on) { free = b; break; }
            if (free < 0) { flash_ = "All 12 bands are in use. Right-click a band to delete one."; flashTicks_ = 90; return; }
            const double f = std::max (20.0, std::min (20000.0, freqOfX (p.x)));
            const double range = eq::kDispRangeDb[std::min (3, std::max (0, st_.g.dispRange))];
            const double g = std::max (-range, std::min (range, dbOfY (p.y)));
            sel_ = free;
            const int idOn = eq::bandId (free, eq::bpOn), idShape = eq::bandId (free, eq::bpShape), idF = eq::bandId (free, eq::bpFreq), idG = eq::bandId (free, eq::bpGain), idQ = eq::bandId (free, eq::bpQ);
            host_->begin (idShape); setPlain (idShape, eq::sBell); host_->end (idShape);
            host_->begin (idQ); setPlain (idQ, 1.0); host_->end (idQ);
            host_->begin (idOn); setPlain (idOn, 1); host_->end (idOn);
            host_->begin (idF); host_->begin (idG);
            setPlain (idF, f); setPlain (idG, g);
            drag_ = Drag { 3, 0, y, x, 0, free, true };
            break;
        }
        default: break;
    }
    (void) shift;
}

void EqUi::mouseMove (float x, float y, bool shift)
{
    mx_ = x; my_ = y;
    const int i = hitTest (x, y);
    hover_ = (i >= 0 && hits_[(size_t) i].kind == kHandle) ? hits_[(size_t) i].a : -1;
    if (drag_.kind == 1)
    {
        const float dy = (drag_.y0 - y) / scale_, dx = (x - drag_.x0) / scale_;
        const double sens = shift ? 900.0 : 180.0;
        const double n = std::max (0.0, std::min (1.0, drag_.n0 + (dy + dx * 0.0) / sens));
        host_->set (drag_.id, n);
        drag_.moved = true;
    }
    else if (drag_.kind == 4) seekFromX (x);
    else if (drag_.kind == 3)
    {
        const Pt p = toLogical (x, y);
        const int b = drag_.band;
        const double f = std::max (10.0, std::min (30000.0, freqOfX (std::max (plot_.x, std::min (plot_.x + plot_.w, p.x)))));
        setPlain (eq::bandId (b, eq::bpFreq), f);
        if (eq::shapeHasGain (st_.band[b].shape))
        {
            const double range = 30.0;
            setPlain (eq::bandId (b, eq::bpGain), std::max (-range, std::min (range, dbOfY (p.y))));
        }
        drag_.moved = true;
    }
}

void EqUi::mouseUp (float x, float y)
{
    (void) x; (void) y;
    if (drag_.kind == 1)
    {
        host_->end (drag_.id);
        host_->commitUndo();
    }
    else if (drag_.kind == 3)
    {
        host_->end (eq::bandId (drag_.band, eq::bpFreq));
        host_->end (eq::bandId (drag_.band, eq::bpGain));
        host_->commitUndo();
    }
    drag_ = Drag();
}

void EqUi::wheel (float x, float y, float notches, bool shift)
{
    mx_ = x; my_ = y;
    if (menu_.open)
    {
        const int rows = (int) ((menu_.r.h - 8) / menu_.rowH);
        const int maxScroll = std::max (0, (int) menu_.items.size() - rows);
        menu_.scroll = std::max (0, std::min (maxScroll, menu_.scroll - (int) std::lround (notches * 3)));
        return;
    }
    if (entry_.open) return;
    const int i = hitTest (x, y);
    if (i < 0) return;
    const Hit h = hits_[(size_t) i];
    if (h.kind == kKnob)
    {
        const eq::ParamSpec* s = eq::findSpec (h.a);
        if (!s) return;
        const double n = std::max (0.0, std::min (1.0, host_->get (h.a) + notches * (shift ? 0.004 : 0.02)));
        host_->begin (h.a); host_->set (h.a, n); host_->end (h.a);
        host_->commitUndo();
    }
    else if (h.kind == kHandle || h.kind == kGraph)
    {
        int b = h.kind == kHandle ? h.a : -1;
        if (b < 0) return;
        sel_ = b;
        const int id = eq::bandId (b, eq::bpQ);
        const double q = std::max (0.1, std::min (40.0, plain (id) * std::pow (shift ? 1.03 : 1.12, notches)));
        host_->begin (id); setPlain (id, q); host_->end (id);
        host_->commitUndo();
    }
    else if (h.kind == kCycle)
    {
        cycleParam (h.a, notches > 0 ? 1 : -1);
    }
}

void EqUi::character (unsigned cp)
{
    if (!entry_.open) return;
    if (cp < 32 || cp > 126) return;
    if (entry_.text.size() >= 40) return;
    const char ch = (char) cp;
    if (entry_.kind == 0 && !((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == ' ' || ch == '-' || ch == '_' || ch == '.')) return;
    entry_.text += ch;
    entry_.overwriteArmed = false;
    entry_.error.clear();
}

void EqUi::key (Key k)
{
    if (entry_.open)
    {
        if (k == Key::Enter) commitEntry();
        else if (k == Key::Escape) entry_.open = false;
        else if (k == Key::Backspace && !entry_.text.empty()) { entry_.text.pop_back(); entry_.overwriteArmed = false; entry_.error.clear(); }
        return;
    }
    if (menu_.open) { if (k == Key::Escape) menu_.open = false; return; }
    switch (k)
    {
        case Key::Undo: host_->undo(); break;
        case Key::Redo: host_->redo(); break;
        case Key::Delete: case Key::Backspace: perform (aDeleteBand, sel_, false); break;
        case Key::Left: stepPreset (-1); break;
        case Key::Right: stepPreset (1); break;
        default: break;
    }
}

}} // namespace liberty::ui
