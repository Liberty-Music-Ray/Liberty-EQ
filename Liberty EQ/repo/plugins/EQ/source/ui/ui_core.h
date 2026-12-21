#pragma once
// Liberty EQ window logic and drawing. Independent of the operating system and of the
// VST3 SDK: it draws through ui::Canvas and talks to the plugin through ui::Host.
#include <memory>
#include <string>
#include <vector>

#include "../dsp/fft.h"
#include "../eq_params.h"
#include "../presets.h"
#include "../shared_state.h"
#include "canvas.h"

namespace liberty { namespace ui {

// What the window needs from the plugin. Parameter values are normalised (0..1).
class Host
{
public:
    virtual ~Host() = default;
    virtual double get (int id) = 0;
    virtual void begin (int id) = 0;
    virtual void set (int id, double norm) = 0;   // sets and sends to the host
    virtual void end (int id) = 0;
    virtual void commitUndo() = 0;
    virtual void undo() = 0;
    virtual void redo() = 0;
    virtual bool canUndo() = 0;
    virtual bool canRedo() = 0;
    virtual int historySize() = 0;               // saved steps, oldest first
    virtual int historyPos() = 0;                // which step is showing
    virtual void seekHistory (int index) = 0;    // jump to a saved step
    virtual int abSlot() = 0;
    virtual void toggleAB() = 0;
    virtual eq::SharedState* shared() = 0;
    virtual void openUrl (const char* url) = 0;   // opens the page in the default browser
    virtual void applyPreset (const eq::Preset& p) = 0;
    virtual eq::Preset currentPreset (const std::string& name, const std::string& category) = 0;
    virtual std::string presetName() = 0;
    virtual void setPresetName (const std::string& n) = 0;
};

enum class Key { Enter, Escape, Backspace, Delete, Left, Right, Up, Down, Undo, Redo };

class EqUi
{
public:
    static constexpr float kW = 1180.0f, kH = 712.0f;

    explicit EqUi (Host* host);

    // Window size in pixels. Drawing is scaled to fit and centred.
    void paint (Canvas& c, float widthPx, float heightPx);
    void tick();   // ~30 times a second: updates the analyzer

    // Coordinates in window pixels.
    void mouseDown (float x, float y, bool right, bool dbl, bool shift);
    void mouseMove (float x, float y, bool shift);
    void mouseUp (float x, float y);
    void wheel (float x, float y, float notches, bool shift);
    void character (unsigned codepoint);
    void key (Key k);
    bool textEntryOpen() const { return entry_.open; }

    // Test hooks.
    void selectBand (int b) { sel_ = b; }
    int selectedBand() const { return sel_; }

private:
    struct Rect { float x = 0, y = 0, w = 0, h = 0; bool has (float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; } };
    enum Kind { kKnob, kCycle, kAction, kHandle, kGraph, kMenuItem, kMeterReset, kSet, kHistory };
    struct Hit { Rect r; Kind kind; int a; int b; };
    struct MenuItem { std::string label; int action; int arg; bool header; };
    struct Menu { bool open = false; Rect r; std::vector<MenuItem> items; int scroll = 0; float rowH = 22; };
    struct Entry { bool open = false; int kind = 0; std::string text, title, hint, category, error; int paramId = 0; bool overwriteArmed = false; };
    struct Drag { int kind = 0; int id = 0; float y0 = 0, x0 = 0; double n0 = 0; int band = -1; bool moved = false; };

    // drawing
    void drawHeader (Canvas& c);
    void drawGraph (Canvas& c);
    void drawBandPanel (Canvas& c);
    void drawDynPanel (Canvas& c);
    void drawGlobalPanel (Canvas& c);
    void drawMeters (Canvas& c);
    void drawOverlays (Canvas& c);
    void drawLogo (Canvas& c);
    void drawHistory (Canvas& c);
    void seekFromX (float x);
    void gradientText (Canvas& c, const char* text, float x, float y, float h, float size, float t0, float t1);
    void drawFooter (Canvas& c);
    void panel (Canvas& c, const Rect& r, const char* title);
    void knob (Canvas& c, float cx, float cy, int id, const char* label, bool dim = false, unsigned colour = 0x19F0FF);
    void chip (Canvas& c, const Rect& r, const char* label, bool on, unsigned colour, Kind kind, int a, int b = 0, bool bold = true);
    void segmented (Canvas& c, const Rect& r, int id, unsigned colour0, unsigned colour1);
    void cycleChip (Canvas& c, const Rect& r, int id, const char* prefix = nullptr, unsigned colour = 0x19F0FF);
    void addHit (const Rect& r, Kind k, int a, int b = 0) { hits_.push_back ({ r, k, a, b }); }

    // state helpers
    double plain (int id);
    int plainInt (int id) { return (int) std::floor (plain (id) + 0.5); }
    void setPlain (int id, double v);
    void refreshSettings();
    int activeSlots() const { return st_.g.dynSlotsIndex == 0 ? 3 : (st_.g.dynSlotsIndex == 1 ? 6 : 12); }
    int slotForBand (int band) const;
    void perform (int action, int arg, bool right);
    void openMenu (float x, float y, std::vector<MenuItem> items);
    void openPresetBrowser();
    void openBandMenu (int band, float x, float y);
    void openEntry (int kind, const std::string& title, const std::string& text, int paramId);
    void commitEntry();
    void makeDynamic (int band);
    void removeDynamic (int band);
    void cycleParam (int id, int dir);
    void stepPreset (int dir);
    void rebuildPresetList();
    int hitTest (float x, float y) const;
    Pt toLogical (float x, float y) const { return { (x - ox_) / scale_, (y - oy_) / scale_ }; }

    // graph mapping
    float xOfFreq (double f) const;
    double freqOfX (float x) const;
    float yOfDb (double db) const;
    double dbOfY (float y) const;
    void updateAnalyzer();
    void analyze (const eq::SampleRing& ring, std::vector<float>& out, bool& fresh);

    Host* host_;
    eq::Settings st_;
    std::vector<Hit> hits_;
    Menu menu_;
    Entry entry_;
    Drag drag_;
    int sel_ = 0, hover_ = -1, hoverHit_ = -1;
    float scale_ = 1, ox_ = 0, oy_ = 0;
    float mx_ = 0, my_ = 0;
    Rect plot_;
    std::vector<eq::Preset> presets_;
    int presetIndex_ = -1;
    bool presetsLoaded_ = false;
    std::string flash_;
    int flashTicks_ = 0;

    // analyzer
    static constexpr int kPts = 480;
    std::vector<float> anaIn_, anaOut_;
    std::vector<double> win_;
    dsp::FFT fft_;
    int fftSize_ = 0;
    uint64_t lastIn_ = 0, lastOut_ = 0;
    std::vector<dsp::Cx> buf_;
    std::vector<float> tmp_;
    float meterIn_ = 0, meterOut_ = 0, corr_ = 0;
    float peakHoldIn_ = 0, peakHoldOut_ = 0;
};

}} // namespace liberty::ui
