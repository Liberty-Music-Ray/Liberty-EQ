#pragma once
// Liberty EQ parameter definitions. Framework-free (standard library only), so the
// sound engine, the window, the plugin wrapper and the offline tests all share them.
//
// Automation rule from the Live 12 tests: never more than 128 automatable parameters.
// Switches, selectors and settings that can conflict with other controls are NOT
// automatable. They still save with the project and with presets.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace liberty { namespace eq {

constexpr int kBands = 12;
constexpr int kDynSlots = 12;
constexpr int kMaxSections = 8; // biquads per band (a 96 dB/oct cut needs 8)

enum Shape
{
    sBell, sLowShelf, sHighShelf, sNotch, sLowCut, sHighCut, sBandPass, sTilt, sAllPass,
    sStepDown, sStepUp, sArch, sWave, kNumShapes
};
enum StereoMode { smStereo, smLeftRight, smMidSide, kNumStereoModes };
enum PhaseMode { pmZeroLatency, pmLinearMedium, pmLinearHigh, kNumPhaseModes };

enum BandParam { bpOn, bpShape, bpFreq, bpGain, bpQ, bpAmt, bpMode, bpPos, kBandParams };
enum DynParam { dpOn, dpSrc, dpThr, dpRange, dpAtt, dpRel, dpTrig, dpDet, kDynParams };
enum GlobalParam
{
    gpOut, gpBass, gpTreble, gpWidth, gpMonoFreq, gpPan, gpMonoOn, gpAutoGain, gpGainQ,
    gpPhase, gpBypass, gpDynSlots, gpDispRange, gpAnaRange, gpAnaSlope, gpAnaFft, gpAnaSpeed,
    kGlobalParams
};

// Permanent parameter IDs. They must never change after release.
constexpr int bandId (int band, int p) { return 100 + band * 10 + p; }  // 100 .. 227
constexpr int dynId (int slot, int p) { return 300 + slot * 10 + p; }   // 300 .. 427
constexpr int globalId (int g) { return 900 + g; }                      // 900 .. 916
constexpr int kIdSpace = 1000;

constexpr int kNumParams = kBands * kBandParams + kDynSlots * kDynParams + kGlobalParams; // 209
constexpr int kAutomatablePerBand = 5;  // Freq, Gain, Q, Amt, Pos
constexpr int kAutomatablePerDyn = 4;   // Thr, Range, Att, Rel
constexpr int kAutomatableGlobals = 7;  // Out, Bass, Treble, Width, Mono Freq, Pan, Bypass
constexpr int kNumAutomatable = kBands * kAutomatablePerBand + kDynSlots * kAutomatablePerDyn + kAutomatableGlobals; // 115
static_assert (kNumAutomatable <= 128, "Live 12 corrupts automation above 128 automatable parameters");

enum class Kind { Toggle, List, Linear, Log, Int };
enum class Fmt { None, Hz, Db, Percent, SignedPercent, Ms, Ratio, Index, DbPerOct };

struct ParamSpec
{
    int id = 0;
    std::string name;   // short, prefixed ("B1 Freq")
    std::string title;  // long ("Band 1 Frequency")
    Kind kind = Kind::Linear;
    Fmt fmt = Fmt::None;
    double lo = 0, hi = 1, def = 0;
    int steps = 0;      // number of entries for Toggle/List/Int
    bool automatable = false;
    const char* const* labels = nullptr;
};

inline const char* const kShapeNames[kNumShapes] = {"Bell", "Low Shelf", "High Shelf", "Notch", "Low Cut", "High Cut",
                                                    "Band Pass", "Tilt Shelf", "All Pass", "Step Down", "Step Up", "Arch", "Wave"};
inline const char* const kModeNames[kNumStereoModes] = {"Stereo", "L/R", "M/S"};
inline const char* const kTrigNames[2] = {"Above", "Below"};
inline const char* const kDetNames[2] = {"Internal", "Sidechain"};
inline const char* const kOnOff[2] = {"Off", "On"};
inline const char* const kPhaseNames[kNumPhaseModes] = {"Zero Latency", "Linear Medium", "Linear High"};
inline const char* const kDynSlotNames[3] = {"3", "6", "12"};
inline const char* const kDispRangeNames[4] = {"3 dB", "6 dB", "12 dB", "30 dB"};
inline const char* const kAnaRangeNames[3] = {"60 dB", "90 dB", "120 dB"};
inline const char* const kAnaSlopeNames[4] = {"0 dB/oct", "3 dB/oct", "4.5 dB/oct", "6 dB/oct"};
inline const char* const kAnaFftNames[3] = {"4096", "8192", "16384"};
inline const char* const kAnaSpeedNames[3] = {"Slow", "Medium", "Fast"};

inline const double kDispRangeDb[4] = {3, 6, 12, 30};
inline const double kAnaRangeDb[3] = {60, 90, 120};
inline const double kAnaSlopeDb[4] = {0, 3, 4.5, 6};
inline const int kAnaFftSize[3] = {4096, 8192, 16384};
inline const int kDynSlotCount[3] = {3, 6, 12};

inline double defaultBandFreq (int band) { return 40.0 * std::pow (300.0, band / 11.0); } // 40 Hz .. 12 kHz

inline const std::vector<ParamSpec>& allSpecs()
{
    static const std::vector<ParamSpec> specs = []
    {
        std::vector<ParamSpec> v;
        char a[48], b[64];
        auto add = [&] (int id, const std::string& n, const std::string& t, Kind k, Fmt f, double lo, double hi, double def,
                        int steps, bool autom, const char* const* labels = nullptr)
        {
            ParamSpec s;
            s.id = id; s.name = n; s.title = t; s.kind = k; s.fmt = f; s.lo = lo; s.hi = hi; s.def = def;
            s.steps = steps; s.automatable = autom; s.labels = labels;
            v.push_back (s);
        };
        for (int i = 0; i < kBands; ++i)
        {
            int n = i + 1;
            auto nm = [&] (const char* s1, const char* s2, std::string& n1, std::string& t1)
            { std::snprintf (a, sizeof a, "B%d %s", n, s1); std::snprintf (b, sizeof b, "Band %d %s", n, s2); n1 = a; t1 = b; };
            std::string n1, t1;
            nm ("On", "Enable", n1, t1);         add (bandId (i, bpOn), n1, t1, Kind::Toggle, Fmt::None, 0, 1, 0, 2, false, kOnOff);
            nm ("Shape", "Shape", n1, t1);       add (bandId (i, bpShape), n1, t1, Kind::List, Fmt::None, 0, kNumShapes - 1, 0, kNumShapes, false, kShapeNames);
            nm ("Freq", "Frequency", n1, t1);    add (bandId (i, bpFreq), n1, t1, Kind::Log, Fmt::Hz, 10, 30000, defaultBandFreq (i), 0, true);
            nm ("Gain", "Gain", n1, t1);         add (bandId (i, bpGain), n1, t1, Kind::Linear, Fmt::Db, -30, 30, 0, 0, true);
            nm ("Q", "Q", n1, t1);               add (bandId (i, bpQ), n1, t1, Kind::Log, Fmt::Ratio, 0.1, 40, 1.0, 0, true);
            nm ("Amt", "Shape Amount", n1, t1);  add (bandId (i, bpAmt), n1, t1, Kind::Linear, Fmt::Percent, 0, 1, 0.2, 0, true);
            nm ("Mode", "Stereo Mode", n1, t1);  add (bandId (i, bpMode), n1, t1, Kind::List, Fmt::None, 0, 2, 0, kNumStereoModes, false, kModeNames);
            nm ("Pos", "Position", n1, t1);      add (bandId (i, bpPos), n1, t1, Kind::Linear, Fmt::SignedPercent, -1, 1, 0, 0, true);
        }
        for (int i = 0; i < kDynSlots; ++i)
        {
            int n = i + 1;
            auto nm = [&] (const char* s1, const char* s2, std::string& n1, std::string& t1)
            { std::snprintf (a, sizeof a, "D%d %s", n, s1); std::snprintf (b, sizeof b, "Dynamic %d %s", n, s2); n1 = a; t1 = b; };
            std::string n1, t1;
            nm ("On", "Enable", n1, t1);      add (dynId (i, dpOn), n1, t1, Kind::Toggle, Fmt::None, 0, 1, 0, 2, false, kOnOff);
            nm ("Src", "Source Band", n1, t1); add (dynId (i, dpSrc), n1, t1, Kind::Int, Fmt::Index, 1, kBands, i + 1, kBands, false);
            nm ("Thr", "Threshold", n1, t1);  add (dynId (i, dpThr), n1, t1, Kind::Linear, Fmt::Db, -60, 0, -24, 0, true);
            nm ("Range", "Range", n1, t1);    add (dynId (i, dpRange), n1, t1, Kind::Linear, Fmt::Db, -30, 30, -6, 0, true);
            nm ("Att", "Attack", n1, t1);     add (dynId (i, dpAtt), n1, t1, Kind::Log, Fmt::Ms, 0.5, 200, 10, 0, true);
            nm ("Rel", "Release", n1, t1);    add (dynId (i, dpRel), n1, t1, Kind::Log, Fmt::Ms, 5, 1000, 100, 0, true);
            nm ("Trig", "Trigger", n1, t1);   add (dynId (i, dpTrig), n1, t1, Kind::List, Fmt::None, 0, 1, 0, 2, false, kTrigNames);
            nm ("Det", "Detection", n1, t1);  add (dynId (i, dpDet), n1, t1, Kind::List, Fmt::None, 0, 1, 0, 2, false, kDetNames);
        }
        add (globalId (gpOut), "Out Gain", "Output Gain", Kind::Linear, Fmt::Db, -24, 24, 0, 0, true);
        add (globalId (gpBass), "Bass", "Bass", Kind::Linear, Fmt::Db, -12, 12, 0, 0, true);
        add (globalId (gpTreble), "Treble", "Treble", Kind::Linear, Fmt::Db, -12, 12, 0, 0, true);
        add (globalId (gpWidth), "Width", "Stereo Width", Kind::Linear, Fmt::Percent, 0, 2, 1, 0, true);
        add (globalId (gpMonoFreq), "Mono Freq", "Mono-Below Frequency", Kind::Log, Fmt::Hz, 20, 300, 100, 0, true);
        add (globalId (gpPan), "Pan", "Panning", Kind::Linear, Fmt::SignedPercent, -1, 1, 0, 0, true);
        add (globalId (gpMonoOn), "Mono On", "Mono-Below On", Kind::Toggle, Fmt::None, 0, 1, 0, 2, false, kOnOff);
        add (globalId (gpAutoGain), "Auto Gain", "Auto Gain", Kind::Toggle, Fmt::None, 0, 1, 0, 2, false, kOnOff);
        add (globalId (gpGainQ), "Gain-Q", "Gain-Q Interaction", Kind::Toggle, Fmt::None, 0, 1, 0, 2, false, kOnOff);
        add (globalId (gpPhase), "Phase", "Phase Mode", Kind::List, Fmt::None, 0, 2, 0, kNumPhaseModes, false, kPhaseNames);
        add (globalId (gpBypass), "Bypass", "Bypass", Kind::Toggle, Fmt::None, 0, 1, 0, 2, true, kOnOff);
        add (globalId (gpDynSlots), "Dyn Slots", "Dynamic Slots", Kind::List, Fmt::None, 0, 2, 1, 3, false, kDynSlotNames);
        add (globalId (gpDispRange), "Disp Range", "Display Range", Kind::List, Fmt::None, 0, 3, 2, 4, false, kDispRangeNames);
        add (globalId (gpAnaRange), "Ana Range", "Analyzer Range", Kind::List, Fmt::None, 0, 2, 1, 3, false, kAnaRangeNames);
        add (globalId (gpAnaSlope), "Ana Slope", "Analyzer Slope", Kind::List, Fmt::None, 0, 3, 2, 4, false, kAnaSlopeNames);
        add (globalId (gpAnaFft), "Ana FFT", "Analyzer Resolution", Kind::List, Fmt::None, 0, 2, 1, 3, false, kAnaFftNames);
        add (globalId (gpAnaSpeed), "Ana Speed", "Analyzer Speed", Kind::List, Fmt::None, 0, 2, 1, 3, false, kAnaSpeedNames);
        return v;
    }();
    return specs;
}

// id -> index into allSpecs(), or -1.
inline int indexOfId (int id)
{
    static const std::vector<int> table = []
    {
        std::vector<int> t (kIdSpace, -1);
        const auto& s = allSpecs();
        for (size_t i = 0; i < s.size(); ++i) t[(size_t) s[i].id] = (int) i;
        return t;
    }();
    return (id >= 0 && id < kIdSpace) ? table[(size_t) id] : -1;
}

inline const ParamSpec* findSpec (int id)
{
    int i = indexOfId (id);
    return i < 0 ? nullptr : &allSpecs()[(size_t) i];
}

inline double clamp01 (double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

inline double plainFromNorm (const ParamSpec& s, double n)
{
    n = clamp01 (n);
    switch (s.kind)
    {
        case Kind::Linear: return s.lo + n * (s.hi - s.lo);
        case Kind::Log: return s.lo * std::pow (s.hi / s.lo, n);
        case Kind::Toggle:
        case Kind::List:
        case Kind::Int:
        {
            int count = s.steps < 2 ? 2 : s.steps;
            return s.lo + std::floor (n * (count - 1) + 0.5) * ((s.hi - s.lo) / (count - 1));
        }
    }
    return s.lo;
}

inline double normFromPlain (const ParamSpec& s, double p)
{
    switch (s.kind)
    {
        case Kind::Linear: return clamp01 ((p - s.lo) / (s.hi - s.lo));
        case Kind::Log: return clamp01 (std::log (p / s.lo) / std::log (s.hi / s.lo));
        default: return clamp01 ((p - s.lo) / (s.hi - s.lo));
    }
}

inline double defaultNorm (const ParamSpec& s) { return normFromPlain (s, s.def); }

inline std::string formatPlain (const ParamSpec& s, double p)
{
    char buf[48];
    switch (s.kind)
    {
        case Kind::Toggle:
        case Kind::List:
        {
            int i = (int) (p + 0.5);
            if (s.labels && i >= 0 && i < s.steps) return s.labels[i];
            std::snprintf (buf, sizeof buf, "%d", i);
            return buf;
        }
        case Kind::Int:
            std::snprintf (buf, sizeof buf, "%d", (int) (p + 0.5));
            return buf;
        default: break;
    }
    switch (s.fmt)
    {
        case Fmt::Hz:
            if (p >= 1000) std::snprintf (buf, sizeof buf, "%.2f kHz", p / 1000);
            else if (p >= 100) std::snprintf (buf, sizeof buf, "%.0f Hz", p);
            else std::snprintf (buf, sizeof buf, "%.1f Hz", p);
            break;
        case Fmt::Db: std::snprintf (buf, sizeof buf, "%+.1f dB", p); break;
        case Fmt::Percent: std::snprintf (buf, sizeof buf, "%.0f%%", p * 100); break;
        case Fmt::SignedPercent:
            if (std::fabs (p) < 0.005) std::snprintf (buf, sizeof buf, "C");
            else std::snprintf (buf, sizeof buf, "%c%.0f", p < 0 ? 'L' : 'R', std::fabs (p) * 100);
            break;
        case Fmt::Ms:
            if (p >= 100) std::snprintf (buf, sizeof buf, "%.0f ms", p);
            else std::snprintf (buf, sizeof buf, "%.1f ms", p);
            break;
        case Fmt::Ratio: std::snprintf (buf, sizeof buf, "%.2f", p); break;
        default: std::snprintf (buf, sizeof buf, "%.2f", p); break;
    }
    return buf;
}

inline bool parsePlain (const ParamSpec& s, const char* text, double& plain)
{
    if (!text) return false;
    if ((s.kind == Kind::Toggle || s.kind == Kind::List) && s.labels)
        for (int i = 0; i < s.steps; ++i)
            if (std::strcmp (text, s.labels[i]) == 0) { plain = i; return true; }
    char* end = nullptr;
    double v = std::strtod (text, &end);
    if (end == text) return false;
    if (s.fmt == Fmt::Hz && (std::strstr (text, "k") || std::strstr (text, "K"))) v *= 1000;
    if (s.fmt == Fmt::Percent) v /= 100;
    if (s.fmt == Fmt::SignedPercent)
    {
        v /= 100;
        if (std::strchr (text, 'L') || std::strchr (text, 'l')) v = -std::fabs (v);
    }
    if (s.kind == Kind::Int || s.kind == Kind::List || s.kind == Kind::Toggle) v = std::floor (v + 0.5);
    plain = v < s.lo ? s.lo : (v > s.hi ? s.hi : v);
    return true;
}

// ---- Plain-valued settings the sound engine reads --------------------------------------

struct BandSettings
{
    bool on = false;
    int shape = sBell;
    double freq = 1000, gain = 0, q = 1, amt = 0.2, pos = 0;
    int mode = smStereo;
};

struct DynSettings
{
    bool on = false;
    int src = 0;
    double thr = -24, range = -6, att = 10, rel = 100;
    int trig = 0, det = 0;
};

struct GlobalSettings
{
    double out = 0, bass = 0, treble = 0, width = 1, monoFreq = 100, pan = 0;
    bool monoOn = false, autoGain = false, gainQ = false, bypass = false;
    int phase = pmZeroLatency, dynSlotsIndex = 1;
    int dispRange = 2, anaRange = 1, anaSlope = 2, anaFft = 1, anaSpeed = 1;
};

struct Settings
{
    BandSettings band[kBands];
    DynSettings dyn[kDynSlots];
    GlobalSettings g;
};

inline void applyPlain (Settings& st, int id, double p)
{
    if (id >= 100 && id < 100 + kBands * 10)
    {
        int b = (id - 100) / 10, k = (id - 100) % 10;
        BandSettings& s = st.band[b];
        switch (k)
        {
            case bpOn: s.on = p > 0.5; break;
            case bpShape: s.shape = (int) (p + 0.5); break;
            case bpFreq: s.freq = p; break;
            case bpGain: s.gain = p; break;
            case bpQ: s.q = p; break;
            case bpAmt: s.amt = p; break;
            case bpMode: s.mode = (int) (p + 0.5); break;
            case bpPos: s.pos = p; break;
        }
    }
    else if (id >= 300 && id < 300 + kDynSlots * 10)
    {
        int d = (id - 300) / 10, k = (id - 300) % 10;
        DynSettings& s = st.dyn[d];
        switch (k)
        {
            case dpOn: s.on = p > 0.5; break;
            case dpSrc: s.src = (int) (p + 0.5) - 1; break;
            case dpThr: s.thr = p; break;
            case dpRange: s.range = p; break;
            case dpAtt: s.att = p; break;
            case dpRel: s.rel = p; break;
            case dpTrig: s.trig = (int) (p + 0.5); break;
            case dpDet: s.det = (int) (p + 0.5); break;
        }
    }
    else if (id >= 900 && id < 900 + kGlobalParams)
    {
        GlobalSettings& g = st.g;
        switch (id - 900)
        {
            case gpOut: g.out = p; break;
            case gpBass: g.bass = p; break;
            case gpTreble: g.treble = p; break;
            case gpWidth: g.width = p; break;
            case gpMonoFreq: g.monoFreq = p; break;
            case gpPan: g.pan = p; break;
            case gpMonoOn: g.monoOn = p > 0.5; break;
            case gpAutoGain: g.autoGain = p > 0.5; break;
            case gpGainQ: g.gainQ = p > 0.5; break;
            case gpPhase: g.phase = (int) (p + 0.5); break;
            case gpBypass: g.bypass = p > 0.5; break;
            case gpDynSlots: g.dynSlotsIndex = (int) (p + 0.5); break;
            case gpDispRange: g.dispRange = (int) (p + 0.5); break;
            case gpAnaRange: g.anaRange = (int) (p + 0.5); break;
            case gpAnaSlope: g.anaSlope = (int) (p + 0.5); break;
            case gpAnaFft: g.anaFft = (int) (p + 0.5); break;
            case gpAnaSpeed: g.anaSpeed = (int) (p + 0.5); break;
        }
    }
}

inline void applyNormalized (Settings& st, int id, double n)
{
    if (const ParamSpec* s = findSpec (id)) applyPlain (st, id, plainFromNorm (*s, n));
}

inline Settings defaultSettings()
{
    Settings st;
    for (const auto& s : allSpecs()) applyPlain (st, s.id, s.def);
    return st;
}

}} // namespace liberty::eq
