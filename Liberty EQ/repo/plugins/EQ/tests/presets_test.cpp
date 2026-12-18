// Every factory preset must use real parameter ids and produce finite audio in all phase modes.
#include <cmath>
#include <cstdio>
#include <random>
#include "../source/dsp/engine.h"
#include "../source/presets.h"
using namespace liberty;
int main()
{
    int fails = 0, n = 0;
    for (const auto& p : eq::factoryPresets())
    {
        bool idsOk = true;
        for (const auto& kv : p.values) if (!eq::findSpec (kv.first)) idsOk = false;
        eq::Settings st = eq::defaultSettings();
        for (const auto& kv : p.values) eq::applyPlain (st, kv.first, kv.second);
        bool finite = true;
        double peak = 0;
        for (int mode = 0; mode < 3; ++mode)
        {
            st.g.phase = mode;
            eq::EqEngine e; e.prepare (48000); e.setSettings (st);
            std::mt19937 rng (3); std::normal_distribution<float> nd (0, 0.1f);
            std::vector<float> l (512), r (512);
            for (int b = 0; b < 40; ++b)
            {
                for (int i = 0; i < 512; ++i) l[(size_t) i] = r[(size_t) i] = nd (rng);
                e.process (l.data(), r.data(), 512, nullptr, nullptr);
                for (int i = 0; i < 512; ++i) { if (!std::isfinite (l[(size_t) i]) || !std::isfinite (r[(size_t) i])) finite = false; peak = std::max (peak, (double) std::fabs (l[(size_t) i])); }
            }
        }
        const bool ok = idsOk && finite && peak < 4.0;
        std::printf ("%s  %-10s %-28s peak %.2f\n", ok ? "PASS" : "FAIL", p.category.c_str(), p.name.c_str(), peak);
        fails += !ok; ++n;
    }
    std::printf ("%d presets, %d failures\n", n, fails);
    return fails ? 1 : 0;
}
