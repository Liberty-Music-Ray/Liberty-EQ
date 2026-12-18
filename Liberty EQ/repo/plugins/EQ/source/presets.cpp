#include "presets.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace liberty { namespace eq {

namespace {

struct Builder
{
    Preset p;
    Builder (const char* cat, const char* name) { p.category = cat; p.name = name; p.factory = true; }
    Builder& band (int b, int shape, double freq, double gain, double q, double amt = 0.2, int mode = smStereo, double pos = 0)
    {
        p.values.push_back ({ bandId (b, bpOn), 1 });
        p.values.push_back ({ bandId (b, bpShape), (double) shape });
        p.values.push_back ({ bandId (b, bpFreq), freq });
        p.values.push_back ({ bandId (b, bpGain), gain });
        p.values.push_back ({ bandId (b, bpQ), q });
        p.values.push_back ({ bandId (b, bpAmt), amt });
        p.values.push_back ({ bandId (b, bpMode), (double) mode });
        p.values.push_back ({ bandId (b, bpPos), pos });
        return *this;
    }
    Builder& cutSlope (int b, int order) { for (auto& v : p.values) if (v.first == bandId (b, bpAmt)) v.second = (order - 1) / 15.0; return *this; }
    Builder& dyn (int slot, int srcBand, double thr, double range, double att, double rel, int trig = 0)
    {
        p.values.push_back ({ dynId (slot, dpOn), 1 });
        p.values.push_back ({ dynId (slot, dpSrc), (double) (srcBand + 1) });
        p.values.push_back ({ dynId (slot, dpThr), thr });
        p.values.push_back ({ dynId (slot, dpRange), range });
        p.values.push_back ({ dynId (slot, dpAtt), att });
        p.values.push_back ({ dynId (slot, dpRel), rel });
        p.values.push_back ({ dynId (slot, dpTrig), (double) trig });
        return *this;
    }
    Builder& global (int g, double v) { p.values.push_back ({ globalId (g), v }); return *this; }
    Preset done() { return p; }
};

std::string sanitise (const std::string& s)
{
    std::string o;
    for (char c : s)
    {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_' || c == '.')
            o += c;
    }
    while (!o.empty() && (o.back() == ' ' || o.back() == '.')) o.pop_back();
    return o.empty() ? "Preset" : o;
}

std::string categoryFolder (const std::string& c)
{
    for (const auto& k : presetCategories()) if (k == c) return k;
    return "Custom";
}

} // namespace

const std::vector<std::string>& presetCategories()
{
    static const std::vector<std::string> v = { "Dubstep", "EDM", "Metal", "Vocal", "Custom" };
    return v;
}

const std::vector<Preset>& factoryPresets()
{
    static const std::vector<Preset> v = []
    {
        std::vector<Preset> r;
        r.push_back (Builder ("Custom", "Init").done());
        // Dubstep
        // Dubstep: sub and wub
        r.push_back (Builder ("Dubstep", "Sub Weight")
                         .band (0, sLowCut, 24, 0, 0.71).cutSlope (0, 6)
                         .band (1, sBell, 45, 3.0, 1.0)
                         .band (2, sBell, 85, 2.0, 0.8)
                         .band (3, sBell, 260, -2.5, 1.2)
                         .global (gpMonoOn, 1).global (gpMonoFreq, 130).done());
        r.push_back (Builder ("Dubstep", "808 Sub Tight")
                         .band (0, sLowCut, 28, 0, 0.71).cutSlope (0, 8)
                         .band (1, sBell, 55, 4.0, 1.5)
                         .band (2, sBell, 190, -3.5, 1.4)
                         .band (3, sHighCut, 9000, 0, 0.71).cutSlope (3, 2)
                         .global (gpMonoOn, 1).global (gpMonoFreq, 150).done());
        r.push_back (Builder ("Dubstep", "Wub Body")
                         .band (0, sLowCut, 30, 0, 0.71).cutSlope (0, 4)
                         .band (1, sBell, 95, 3.0, 1.0)
                         .band (2, sBell, 380, -4.0, 1.2)
                         .band (3, sBell, 1500, 3.0, 1.5)
                         .band (4, sHighCut, 14000, 0, 0.71).cutSlope (4, 2).done());
        r.push_back (Builder ("Dubstep", "Wub Lock (Mono Low End)")
                         .band (0, sLowCut, 26, 0, 0.71).cutSlope (0, 4)
                         .band (1, sBell, 70, 2.0, 0.9)
                         .band (2, sHighShelf, 7000, 2.0, 0.71)
                         .global (gpMonoOn, 1).global (gpMonoFreq, 200).global (gpWidth, 1.2).done());
        r.push_back (Builder ("Dubstep", "Riddim Grit")
                         .band (0, sLowCut, 35, 0, 0.71).cutSlope (0, 4)
                         .band (1, sBell, 160, -3.0, 1.3)
                         .band (2, sBell, 1000, 4.0, 2.0)
                         .band (3, sBell, 3000, 3.0, 1.6).done());
        // Dubstep: metallic
        r.push_back (Builder ("Dubstep", "Metallic Screech")
                         .band (0, sLowCut, 120, 0, 0.71).cutSlope (0, 4)
                         .band (1, sBell, 3200, 5.0, 6.0)
                         .band (2, sBell, 6100, 4.0, 6.0)
                         .band (3, sHighShelf, 8500, 3.0, 0.71).done());
        r.push_back (Builder ("Dubstep", "Metallic Growl")
                         .band (0, sLowCut, 60, 0, 0.71).cutSlope (0, 4)
                         .band (1, sBell, 2200, 5.0, 3.0)
                         .band (2, sBell, 4500, 3.0, 4.0)
                         .band (3, sNotch, 700, 0, 5.0).done());
        r.push_back (Builder ("Dubstep", "Metallic Formant")
                         .band (0, sLowCut, 80, 0, 0.71).cutSlope (0, 3)
                         .band (1, sWave, 1200, 4.0, 1.5, 0.5)
                         .band (2, sBell, 2800, 4.0, 4.0).done());
        r.push_back (Builder ("Dubstep", "Metal Clang")
                         .band (0, sLowCut, 150, 0, 0.71).cutSlope (0, 4)
                         .band (1, sWave, 1500, 5.0, 2.0, 1.0)
                         .band (2, sHighShelf, 9000, 3.0, 0.71).done());
        r.push_back (Builder ("Dubstep", "Sub Clean")
                         .band (0, sLowCut, 28, 0, 0.71).cutSlope (0, 8)
                         .band (1, sBell, 52, 2.5, 1.2)
                         .band (2, sBell, 240, -3.5, 1.6)
                         .band (3, sHighCut, 18000, 0, 0.71).cutSlope (3, 2)
                         .global (gpMonoOn, 1).global (gpMonoFreq, 120).done());
        r.push_back (Builder ("Dubstep", "Growl Mid Focus")
                         .band (0, sLowCut, 32, 0, 0.71).cutSlope (0, 4)
                         .band (1, sBell, 180, -3, 1.2)
                         .band (2, sBell, 820, 4, 2.0)
                         .band (3, sBell, 2400, 3, 1.5)
                         .band (4, sNotch, 5200, 0, 6)
                         .band (5, sHighCut, 16000, 0, 0.71).cutSlope (5, 2).done());
        r.push_back (Builder ("Dubstep", "Wobble Tamer")
                         .band (0, sLowCut, 30, 0, 0.71).cutSlope (0, 4)
                         .band (1, sBell, 300, -2, 1.0)
                         .band (2, sBell, 1200, 0, 3.0)
                         .dyn (0, 2, -24, -7, 6, 90)
                         .band (3, sBell, 3000, 0, 2.5)
                         .dyn (1, 3, -26, -5, 4, 70).done());
        r.push_back (Builder ("Dubstep", "Wide Highs, Mono Sub")
                         .band (0, sLowCut, 25, 0, 0.71).cutSlope (0, 4)
                         .band (1, sHighShelf, 9000, 2.5, 0.71)
                         .global (gpMonoOn, 1).global (gpMonoFreq, 150).global (gpWidth, 1.35).done());
        r.push_back (Builder ("Dubstep", "Low Mid Duck")
                         .band (0, sBell, 120, 0, 0.9)
                         .dyn (0, 0, -40, -9, 1, 120).done());
        // EDM
        r.push_back (Builder ("EDM", "Air Lift")
                         .band (0, sLowCut, 30, 0, 0.71).cutSlope (0, 2)
                         .band (1, sBell, 3200, 1.5, 0.9)
                         .band (2, sHighShelf, 10500, 3, 0.71).done());
        r.push_back (Builder ("EDM", "Kick Punch")
                         .band (0, sBell, 58, 3.5, 1.1)
                         .band (1, sBell, 340, -4, 1.4)
                         .band (2, sBell, 4200, 2, 1.3).done());
        r.push_back (Builder ("EDM", "Vocal Presence")
                         .band (0, sLowCut, 90, 0, 0.71).cutSlope (0, 3)
                         .band (1, sBell, 250, -2, 1.2)
                         .band (2, sBell, 3500, 3, 1.1)
                         .band (3, sHighShelf, 12000, 2, 0.71).done());
        // EDM: lo-fi
        r.push_back (Builder ("EDM", "Lo-Fi Warm")
                         .band (0, sLowCut, 60, 0, 0.71).cutSlope (0, 2)
                         .band (1, sBell, 200, 2.0, 0.9)
                         .band (2, sBell, 3000, -2.0, 1.0)
                         .band (3, sHighCut, 7000, 0, 0.71).cutSlope (3, 3).done());
        r.push_back (Builder ("EDM", "Lo-Fi Tape")
                         .band (0, sLowShelf, 100, 2.0, 0.71)
                         .band (1, sBell, 4000, -3.0, 0.9)
                         .band (2, sHighCut, 9000, 0, 0.71).cutSlope (2, 2).done());
        r.push_back (Builder ("EDM", "Lo-Fi Dusty Vinyl")
                         .band (0, sLowCut, 40, 0, 0.71).cutSlope (0, 2)
                         .band (1, sBell, 1000, 2.0, 0.8)
                         .band (2, sHighShelf, 5000, -3.0, 0.71)
                         .band (3, sHighCut, 10000, 0, 0.71).cutSlope (3, 2).done());
        r.push_back (Builder ("EDM", "Lo-Fi Muffle")
                         .band (0, sLowCut, 50, 0, 0.71).cutSlope (0, 2)
                         .band (1, sHighCut, 3500, 0, 0.71).cutSlope (1, 4)
                         .band (2, sBell, 250, 2.0, 0.8).done());
        // Metal
        r.push_back (Builder ("Metal", "Scooped Guitar")
                         .band (0, sLowCut, 80, 0, 0.71).cutSlope (0, 4)
                         .band (1, sBell, 520, -4, 0.8)
                         .band (2, sBell, 3000, 2.5, 1.0)
                         .band (3, sHighCut, 12000, 0, 0.71).cutSlope (3, 4).done());
        r.push_back (Builder ("Metal", "Tight Low End")
                         .band (0, sLowCut, 40, 0, 0.71).cutSlope (0, 4)
                         .band (1, sBell, 100, 2, 1.2)
                         .band (2, sBell, 260, -3, 2.0).done());
        // Metal: drums
        r.push_back (Builder ("Metal", "Drums: Kick Punch and Click")
                         .band (0, sLowCut, 35, 0, 0.71).cutSlope (0, 4)
                         .band (1, sBell, 60, 4.0, 1.2)
                         .band (2, sBell, 350, -5.0, 1.5)
                         .band (3, sBell, 3500, 5.0, 1.2).done());
        r.push_back (Builder ("Metal", "Drums: Snare Crack")
                         .band (0, sLowCut, 100, 0, 0.71).cutSlope (0, 3)
                         .band (1, sBell, 200, 3.0, 1.0)
                         .band (2, sBell, 500, -3.0, 2.0)
                         .band (3, sBell, 5000, 4.0, 1.0)
                         .band (4, sHighShelf, 10000, 2.0, 0.71).done());
        r.push_back (Builder ("Metal", "Drums: Tom Thump")
                         .band (0, sLowCut, 60, 0, 0.71).cutSlope (0, 3)
                         .band (1, sBell, 100, 3.0, 1.0)
                         .band (2, sBell, 400, -4.0, 1.5)
                         .band (3, sBell, 4000, 3.0, 1.2).done());
        r.push_back (Builder ("Metal", "Drums: Overheads Air")
                         .band (0, sLowCut, 250, 0, 0.71).cutSlope (0, 4)
                         .band (1, sBell, 500, -2.0, 1.0)
                         .band (2, sHighShelf, 10000, 3.0, 0.71).done());
        r.push_back (Builder ("Metal", "Drums: Cymbal Tamer")
                         .band (0, sLowCut, 200, 0, 0.71).cutSlope (0, 3)
                         .band (1, sBell, 6000, 0, 2.0)
                         .dyn (0, 1, -30, -6, 2, 120).done());
        r.push_back (Builder ("Metal", "Drums: Bus Tighten")
                         .band (0, sBell, 60, 2.0, 1.0)
                         .band (1, sBell, 400, -2.5, 1.2)
                         .band (2, sHighShelf, 8000, 2.0, 0.71).done());
        // Vocal
        r.push_back (Builder ("Vocal", "Radio")
                         .band (0, sLowCut, 350, 0, 0.71).cutSlope (0, 4)
                         .band (1, sHighCut, 3500, 0, 0.71).cutSlope (1, 4)
                         .band (2, sBell, 1200, 3.0, 1.0).done());
        r.push_back (Builder ("Vocal", "Dull TV")
                         .band (0, sLowCut, 120, 0, 0.71).cutSlope (0, 2)
                         .band (1, sBell, 700, 2.0, 0.8)
                         .band (2, sBell, 3000, -4.0, 1.0)
                         .band (3, sHighCut, 2500, 0, 0.71).cutSlope (3, 4).done());
        r.push_back (Builder ("Vocal", "Telephone")
                         .band (0, sLowCut, 400, 0, 0.71).cutSlope (0, 5)
                         .band (1, sHighCut, 3000, 0, 0.71).cutSlope (1, 5)
                         .band (2, sBell, 1500, 4.0, 1.2).done());
        r.push_back (Builder ("Vocal", "Vocal Clean Up")
                         .band (0, sLowCut, 90, 0, 0.71).cutSlope (0, 3)
                         .band (1, sBell, 300, -2.5, 1.2)
                         .band (2, sBell, 3500, 2.0, 1.0)
                         .band (3, sHighShelf, 11000, 1.5, 0.71).done());
        r.push_back (Builder ("Vocal", "Vocal Air")
                         .band (0, sLowCut, 100, 0, 0.71).cutSlope (0, 3)
                         .band (1, sHighShelf, 10000, 4.0, 0.71)
                         .band (2, sBell, 5500, -2.0, 2.0).done());
        return r;
    }();
    return v;
}

std::string userPresetFolder()
{
    fs::path base;
#if defined(_WIN32)
    const char* a = std::getenv ("APPDATA");
    base = a ? fs::path (a) : fs::temp_directory_path();
    base /= "Liberty/EQ/Presets";
#else
    const char* h = std::getenv ("HOME");
    base = h ? fs::path (h) : fs::temp_directory_path();
    base /= ".config/Liberty/EQ/Presets";
#endif
    std::error_code ec;
    fs::create_directories (base, ec);
    return base.string();
}

static fs::path presetPath (const std::string& category, const std::string& name)
{
    return fs::path (userPresetFolder()) / categoryFolder (category) / (sanitise (name) + ".lpreset");
}

bool userPresetExists (const std::string& category, const std::string& name)
{
    std::error_code ec;
    return fs::exists (presetPath (category, name), ec);
}

bool saveUserPreset (const Preset& p, bool overwrite, std::string* error)
{
    std::error_code ec;
    const fs::path path = presetPath (p.category, p.name);
    if (fs::exists (path, ec) && !overwrite) { if (error) *error = "exists"; return false; }
    fs::create_directories (path.parent_path(), ec);
    std::ofstream f (path, std::ios::trunc);
    if (!f) { if (error) *error = "could not write the file"; return false; }
    f << "LibertyEQ-Preset 1\n";
    f << "name=" << p.name << "\n";
    f << "category=" << categoryFolder (p.category) << "\n";
    f.precision (10);
    for (const auto& v : p.values) f << v.first << "=" << v.second << "\n";
    return (bool) f;
}

bool deleteUserPreset (const Preset& p)
{
    std::error_code ec;
    return fs::remove (presetPath (p.category, p.name), ec);
}

std::vector<Preset> loadUserPresets()
{
    std::vector<Preset> out;
    std::error_code ec;
    const fs::path root (userPresetFolder());
    for (auto it = fs::recursive_directory_iterator (root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment (ec))
    {
        if (!it->is_regular_file() || it->path().extension() != ".lpreset") continue;
        std::ifstream f (it->path());
        std::string line;
        if (!std::getline (f, line) || line.rfind ("LibertyEQ-Preset", 0) != 0) continue;
        Preset p;
        p.factory = false;
        p.category = "Custom";
        p.name = it->path().stem().string();
        while (std::getline (f, line))
        {
            const auto eq = line.find ('=');
            if (eq == std::string::npos) continue;
            const std::string k = line.substr (0, eq), v = line.substr (eq + 1);
            if (k == "name") p.name = v;
            else if (k == "category") p.category = categoryFolder (v);
            else
            {
                char* end = nullptr;
                const long id = std::strtol (k.c_str(), &end, 10);
                if (end != k.c_str() && findSpec ((int) id)) p.values.push_back ({ (int) id, std::strtod (v.c_str(), nullptr) });
            }
        }
        out.push_back (std::move (p));
    }
    std::sort (out.begin(), out.end(), [] (const Preset& a, const Preset& b) { return a.category == b.category ? a.name < b.name : a.category < b.category; });
    return out;
}

}} // namespace liberty::eq
