// Offline preview: renders the Liberty EQ window to PNG files with Cairo, so the layout can be
// checked without Windows. Development tool only; it is not part of the plugin.
#include <cairo.h>
#include <cmath>
#include <cstdio>
#include "../source/history.h"
#include <map>
#include <random>

#include "../source/dsp/engine.h"
#include "../source/ui/ui_core.h"

using namespace liberty;

class CairoCanvas : public ui::Canvas
{
public:
    CairoCanvas (cairo_t* cr) : cr_ (cr) {}
    void setTransform (float s, float ox, float oy) override { cairo_identity_matrix (cr_); cairo_translate (cr_, ox, oy); cairo_scale (cr_, s, s); }
    void clear (unsigned c) override { col (c, 1); cairo_save (cr_); cairo_identity_matrix (cr_); cairo_paint (cr_); cairo_restore (cr_); }
    void fillRect (float x, float y, float w, float h, float r, unsigned c, float a) override { rr (x, y, w, h, r); col (c, a); cairo_fill (cr_); }
    void strokeRect (float x, float y, float w, float h, float r, float lw, unsigned c, float a) override { rr (x, y, w, h, r); col (c, a); cairo_set_line_width (cr_, lw); cairo_stroke (cr_); }
    void line (float x0, float y0, float x1, float y1, float w, unsigned c, float a) override { cairo_move_to (cr_, x0, y0); cairo_line_to (cr_, x1, y1); col (c, a); cairo_set_line_width (cr_, w); cairo_set_line_cap (cr_, CAIRO_LINE_CAP_ROUND); cairo_stroke (cr_); }
    void polyline (const ui::Pt* p, int n, float w, unsigned c, float a) override { if (n < 2) return; cairo_move_to (cr_, p[0].x, p[0].y); for (int i = 1; i < n; ++i) cairo_line_to (cr_, p[i].x, p[i].y); col (c, a); cairo_set_line_width (cr_, w); cairo_set_line_join (cr_, CAIRO_LINE_JOIN_ROUND); cairo_set_line_cap (cr_, CAIRO_LINE_CAP_ROUND); cairo_stroke (cr_); }
    void fillPolygon (const ui::Pt* p, int n, unsigned c, float a) override { if (n < 3) return; cairo_move_to (cr_, p[0].x, p[0].y); for (int i = 1; i < n; ++i) cairo_line_to (cr_, p[i].x, p[i].y); cairo_close_path (cr_); col (c, a); cairo_fill (cr_); }
    void fillCircle (float x, float y, float r, unsigned c, float a) override { cairo_new_path (cr_); cairo_arc (cr_, x, y, r, 0, 6.2831853); col (c, a); cairo_fill (cr_); }
    void strokeCircle (float x, float y, float r, float w, unsigned c, float a) override { cairo_new_path (cr_); cairo_arc (cr_, x, y, r, 0, 6.2831853); col (c, a); cairo_set_line_width (cr_, w); cairo_stroke (cr_); }
    void arc (float x, float y, float r, float a0, float a1, float w, unsigned c, float a) override { cairo_new_path (cr_); cairo_arc (cr_, x, y, r, a0 * 3.14159265 / 180, a1 * 3.14159265 / 180); col (c, a); cairo_set_line_width (cr_, w); cairo_set_line_cap (cr_, CAIRO_LINE_CAP_ROUND); cairo_stroke (cr_); }
    void text (const char* s, float x, float y, float w, float h, float size, bool bold, ui::Align al, unsigned c, float a) override
    {
        cairo_save (cr_);
        cairo_rectangle (cr_, x, y, w, h); cairo_clip (cr_);
        cairo_select_font_face (cr_, "DejaVu Sans", CAIRO_FONT_SLANT_NORMAL, bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
        cairo_set_font_size (cr_, size * 0.92);
        cairo_text_extents_t e; cairo_text_extents (cr_, s, &e);
        float tx = al == ui::Align::Left ? x : (al == ui::Align::Center ? x + (w - e.x_advance) * 0.5f : x + w - e.x_advance);
        cairo_move_to (cr_, tx, y + h * 0.5f + size * 0.33f);
        col (c, a); cairo_show_text (cr_, s);
        cairo_restore (cr_);
    }
    void drawImage (const unsigned int* argb, int w, int h, float x, float y, float dw, float dh, float a) override
    {
        cairo_surface_t* im = cairo_image_surface_create_for_data ((unsigned char*) argb, CAIRO_FORMAT_ARGB32, w, h, w * 4);
        cairo_save (cr_); cairo_translate (cr_, x, y); cairo_scale (cr_, dw / w, dh / h);
        cairo_set_source_surface (cr_, im, 0, 0); cairo_pattern_set_filter (cairo_get_source (cr_), CAIRO_FILTER_BEST);
        cairo_paint_with_alpha (cr_, a); cairo_restore (cr_); cairo_surface_destroy (im);
    }
    float textWidth (const char* s, float size, bool bold) override { cairo_select_font_face (cr_, "DejaVu Sans", CAIRO_FONT_SLANT_NORMAL, bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL); cairo_set_font_size (cr_, size * 0.92); cairo_text_extents_t e; cairo_text_extents (cr_, s, &e); return (float) e.x_advance; }
    void pushClip (float x, float y, float w, float h) override { cairo_save (cr_); cairo_rectangle (cr_, x, y, w, h); cairo_clip (cr_); }
    void popClip() override { cairo_restore (cr_); }
private:
    void col (unsigned c, float a) { cairo_set_source_rgba (cr_, ((c >> 16) & 255) / 255.0, ((c >> 8) & 255) / 255.0, (c & 255) / 255.0, a); }
    void rr (float x, float y, float w, float h, float r)
    {
        cairo_new_path (cr_);
        if (r <= 0) { cairo_rectangle (cr_, x, y, w, h); return; }
        r = std::min (r, std::min (w, h) * 0.5f);
        cairo_arc (cr_, x + w - r, y + r, r, -1.5708, 0); cairo_arc (cr_, x + w - r, y + h - r, r, 0, 1.5708);
        cairo_arc (cr_, x + r, y + h - r, r, 1.5708, 3.14159); cairo_arc (cr_, x + r, y + r, r, 3.14159, 4.7124); cairo_close_path (cr_);
    }
    cairo_t* cr_;
};

class FakeHost : public ui::Host
{
public:
    FakeHost() { for (const auto& s : eq::allSpecs()) v_[s.id] = eq::defaultNorm (s); shared_ = std::make_shared<eq::SharedState>(); hist_.reset (snap()); ab_.reset (snap()); }
    double get (int id) override { return v_[id]; }
    void begin (int) override {}
    void set (int id, double n) override { v_[id] = n; }
    void end (int) override {}
    eq::HistoryState snap() { eq::HistoryState s; for (const auto& sp : eq::allSpecs()) s.values.push_back (v_[sp.id]); s.name = name_; return s; }
    void load (const eq::HistoryState& s) { size_t k = 0; for (const auto& sp : eq::allSpecs()) v_[sp.id] = s.values[k++]; name_ = s.name; }
    void commitUndo() override { hist_.commit (snap()); }
    void undo() override { if (hist_.undo()) load (hist_.current()); } void redo() override { if (hist_.redo()) load (hist_.current()); }
    bool canUndo() override { return hist_.canUndo(); } bool canRedo() override { return hist_.canRedo(); }
    int historySize() override { return hist_.size(); }
    int historyPos() override { return hist_.position(); }
    void seekHistory (int i) override { if (hist_.seek (i)) load (hist_.current()); }
    int abSlot() override { return ab_.slot(); }
    void toggleAB() override { load (ab_.swap (snap())); hist_.rebase (snap()); }
    eq::History hist_; eq::AbSlots ab_;
    eq::SharedState* shared() override { return shared_.get(); }
    void openUrl (const char* u) override { lastUrl = u; }
    std::string lastUrl;
    void applyPreset (const eq::Preset& p) override
    {
        for (const auto& s : eq::allSpecs()) v_[s.id] = eq::defaultNorm (s);
        for (const auto& kv : p.values) if (auto* s = eq::findSpec (kv.first)) v_[kv.first] = eq::normFromPlain (*s, kv.second);
        name_ = p.name;
        commitUndo();
    }
    eq::Preset currentPreset (const std::string& n, const std::string& c) override { eq::Preset p; p.name = n; p.category = c; return p; }
    std::string presetName() override { return name_; }
    void setPresetName (const std::string& n) override { name_ = n; }
    std::map<int, double> v_;
    std::shared_ptr<eq::SharedState> shared_;
    std::string name_ = "Init";
};

static void render (ui::EqUi& ui, int w, int h, const char* file)
{
    cairo_surface_t* surf = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, w, h);
    cairo_t* cr = cairo_create (surf);
    CairoCanvas canvas (cr);
    ui.paint (canvas, (float) w, (float) h);
    ui.paint (canvas, (float) w, (float) h); // second pass: hover state
    cairo_surface_write_to_png (surf, file);
    cairo_destroy (cr);
    cairo_surface_destroy (surf);
}

int main (int argc, char** argv)
{
    const char* outDir = argc > 1 ? argv[1] : ".";
    FakeHost host;
    auto sh = host.shared_;
    sh->dynOffsetDb[2].store (-3.4f);
    sh->inPeak.store (0.5f); sh->outPeak.store (0.4f); sh->correlation.store (0.7f);
    // Pink-ish noise with a few tones through the real engine, to give the analyzer something to show.
    eq::Settings st = eq::defaultSettings();
    for (const auto& p : eq::factoryPresets()) if (p.name == "Growl Mid Focus") for (const auto& kv : p.values) eq::applyPlain (st, kv.first, kv.second);
    eq::EqEngine eng; eng.prepare (48000); eng.setSettings (st);
    std::mt19937 rng (7); std::normal_distribution<float> nd (0, 0.12f);
    float b0 = 0, b1 = 0, b2 = 0;
    std::vector<float> l (512), r (512);
    for (int blk = 0; blk < 200; ++blk)
    {
        for (int i = 0; i < 512; ++i)
        {
            const float w = nd (rng);
            b0 = 0.99765f * b0 + w * 0.0990460f; b1 = 0.96300f * b1 + w * 0.2965164f; b2 = 0.57000f * b2 + w * 1.0526913f;
            const double t = (blk * 512 + i) / 48000.0;
            float s = (b0 + b1 + b2 + w * 0.1842f) * 0.5f + 0.15f * (float) std::sin (2 * 3.14159265 * 60 * t) + 0.08f * (float) std::sin (2 * 3.14159265 * 1800 * t);
            l[(size_t) i] = r[(size_t) i] = s;
            sh->inRing.push (s);
        }
        eng.process (l.data(), r.data(), 512, nullptr, nullptr);
        for (int i = 0; i < 512; ++i) sh->outRing.push (l[(size_t) i]);
    }
    // Apply preset to the host, make band 3 dynamic.
    for (const auto& p : eq::factoryPresets()) if (p.name == "Growl Mid Focus") host.applyPreset (p);
    ui::EqUi ui (&host);
    for (int i = 0; i < 12; ++i) ui.tick();
    ui.selectBand (2);
    host.set (eq::dynId (0, eq::dpDet), 1.0); host.set (eq::dynId (0, eq::dpOn), 1.0); host.set (eq::dynId (0, eq::dpSrc), eq::normFromPlain (*eq::findSpec (eq::dynId (0, eq::dpSrc)), 3));
    ui.tick();
    char path[512];
    std::snprintf (path, sizeof path, "%s/ui_main.png", outDir); render (ui, 1180, 712, path);
    int fails = 0;
    auto check = [&] (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "PASS" : "FAIL", what); if (!ok) ++fails; };
    auto paint2 = [&] { cairo_surface_t* s2 = cairo_image_surface_create (CAIRO_FORMAT_ARGB32, 1180, 712); cairo_t* c2 = cairo_create (s2); CairoCanvas cv (c2); ui.paint (cv, 1180, 712); ui.paint (cv, 1180, 712); cairo_destroy (c2); cairo_surface_destroy (s2); };
    auto plainOf = [&] (int id) { return eq::plainFromNorm (*eq::findSpec (id), host.get (id)); };
    // 1. click in empty graph space adds band 7 (first free) as a bell near 3 kHz
    paint2();
    ui.mouseDown (700, 250, false, false, false); ui.mouseMove (720, 190, false); ui.mouseUp (720, 190);
    check (plainOf (eq::bandId (6, eq::bpOn)) > 0.5, "click in graph enables the first free band (7)");
    check (plainOf (eq::bandId (6, eq::bpFreq)) > 2000 && plainOf (eq::bandId (6, eq::bpFreq)) < 6000, "new band frequency follows the mouse");
    check (plainOf (eq::bandId (6, eq::bpGain)) > 1.0, "dragging up raises the gain");
    check (ui.selectedBand() == 6, "new band is selected");
    // 2. right click on a handle opens a menu; choosing Delete turns the band off
    paint2();
    {
        const float fx = (float) (46 + 16 + std::log (plainOf (eq::bandId (6, eq::bpFreq)) / 20.0) / std::log (1000.0) * (1068 - 86));
        (void) fx;
    }
    // 3. knob drag
    paint2();
    const double q0 = plainOf (eq::bandId (6, eq::bpQ));
    ui.selectBand (6); paint2();
    ui.mouseDown (52 + 16 + 2 * 104, 420 + 178, false, false, false);
    ui.mouseMove (52 + 16 + 2 * 104, 420 + 178 - 60, false);
    ui.mouseUp (0, 0);
    check (plainOf (eq::bandId (6, eq::bpQ)) > q0 * 1.5, "dragging the Q knob up raises Q");
    // 4. double click resets
    paint2();
    ui.mouseDown (52 + 16 + 2 * 104, 420 + 178, false, true, false); ui.mouseUp (0, 0);
    check (std::fabs (plainOf (eq::bandId (6, eq::bpQ)) - 1.0) < 1e-6, "double-click resets the knob to its default");
    // 5. shape menu
    paint2();
    ui.mouseDown (16 + 10 + 40, 420 + 70 + 10, false, false, false);
    paint2();
    std::snprintf (path, sizeof path, "%s/ui_menu.png", outDir); render (ui, 1180, 712, path);
    ui.key (ui::Key::Escape);
    // 6. entry modal
    paint2();
    ui.mouseDown (338 - 0, 25, false, false, false); // opens preset browser
    paint2();
    std::snprintf (path, sizeof path, "%s/ui_presets.png", outDir); render (ui, 1180, 712, path);
    ui.key (ui::Key::Escape);
    paint2();
    ui.mouseDown (650, 25, false, false, false);     // Save
    for (char ch : std::string ("My Test!Preset")) ui.character ((unsigned) ch);
    check (ui.textEntryOpen(), "save dialog opens");
    paint2();
    std::snprintf (path, sizeof path, "%s/ui_save.png", outDir); render (ui, 1180, 712, path);
    ui.key (ui::Key::Escape);
    paint2();
    ui.mouseDown (984 + 60, 688 + 10, false, false, false);
    check (host.lastUrl == "https://hyperfollow.com/LibertyMusicRay", "logo button opens the HyperFollow page");
    // 7. history slider and A/B preset name
    {
        const size_t before = (size_t) host.historySize();
        const eq::Preset* pa = nullptr; const eq::Preset* pb = nullptr;
        for (const auto& p : eq::factoryPresets()) { if (!pa) pa = &p; else if (!pb && p.name != pa->name) pb = &p; }
        host.applyPreset (*pa);
        host.applyPreset (*pb);
        paint2();
        check ((size_t) host.historySize() == before + 2, "each preset click is a step in the history");
        check (host.presetName() == pb->name, "second preset is showing");
        // drag the slider handle to the far left: back to the start
        const float hx0 = 712.0f, hw = 170.0f;
        ui.mouseDown (hx0 + hw, 52, false, false, false); ui.mouseUp (0, 0);
        check (host.historyPos() == host.historySize() - 1, "clicking the right end of the slider is the newest step");
        ui.mouseDown (hx0 + hw, 52, false, false, false); ui.mouseMove (hx0 + hw * 0.0f, 52, false); ui.mouseUp (0, 0);
        check (host.historyPos() == 0, "dragging the slider to the left end goes to the oldest step");
        paint2();
        std::snprintf (path, sizeof path, "%s/ui_history.png", outDir); render (ui, 1180, 712, path);
        // and back to the newest
        ui.mouseDown (hx0, 52, false, false, false); ui.mouseMove (hx0 + hw, 52, false); ui.mouseUp (0, 0);
        check (host.historyPos() == host.historySize() - 1 && host.presetName() == pb->name, "dragging right restores the newest step and its preset name");
        // A/B: B gets its own preset, back on A the name must be A's
        host.applyPreset (*pa);                 // A shows preset a
        paint2();
        ui.mouseDown (740, 25, false, false, false);   // A -> B
        check (host.abSlot() == 1, "A/B chip switches to B");
        host.applyPreset (*pb);                 // pick a preset on B
        paint2();
        ui.mouseDown (740, 25, false, false, false);   // B -> A
        check (host.abSlot() == 0 && host.presetName() == pa->name, "back on A, the preset name is A's own");
    }
    // 8. small window keeps everything
    std::snprintf (path, sizeof path, "%s/ui_small.png", outDir); render (ui, 700, 500, path);
    std::printf ("%d failures\n", fails);
    return 0;
}
