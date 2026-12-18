#pragma once
// Direct2D / DirectWrite implementation of ui::Canvas (Windows only; both ship with Windows).
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>

#include <map>
#include <string>
#include <vector>

#include "canvas.h"

namespace liberty { namespace ui {

template <class T> struct Com
{
    T* p = nullptr;
    Com() = default;
    Com (const Com&) = delete;
    Com& operator= (const Com&) = delete;
    ~Com() { reset(); }
    void reset() { if (p) { p->Release(); p = nullptr; } }
    T* operator->() const { return p; }
    T** put() { reset(); return &p; }
    explicit operator bool() const { return p != nullptr; }
};

class D2DCanvas : public Canvas
{
public:
    ~D2DCanvas() { for (auto& f : formats_) delete f.second; }
    bool init();                         // device-independent factories
    bool attach (HWND hwnd);             // (re)creates the render target if needed
    void release();                      // drop device resources (window closing)
    void resize (unsigned w, unsigned h);
    bool begin();                        // false if drawing is not possible right now
    void end();

    void setTransform (float scale, float ox, float oy) override;
    void clear (unsigned rgb) override;
    void fillRect (float x, float y, float w, float h, float radius, unsigned rgb, float a) override;
    void strokeRect (float x, float y, float w, float h, float radius, float width, unsigned rgb, float a) override;
    void line (float x0, float y0, float x1, float y1, float width, unsigned rgb, float a) override;
    void polyline (const Pt* p, int n, float width, unsigned rgb, float a) override;
    void fillPolygon (const Pt* p, int n, unsigned rgb, float a) override;
    void fillCircle (float cx, float cy, float r, unsigned rgb, float a) override;
    void strokeCircle (float cx, float cy, float r, float width, unsigned rgb, float a) override;
    void arc (float cx, float cy, float r, float a0, float a1, float width, unsigned rgb, float a) override;
    void text (const char* utf8, float x, float y, float w, float h, float size, bool bold, Align al, unsigned rgb, float a) override;
    void drawImage (const unsigned int* argb, int w, int h, float x, float y, float dw, float dh, float a) override;
    float textWidth (const char* utf8, float size, bool bold) override;
    void pushClip (float x, float y, float w, float h) override;
    void popClip() override;

private:
    void colour (unsigned rgb, float a);
    IDWriteTextFormat* format (float size, bool bold, Align al);

    Com<ID2D1Factory> d2d_;
    Com<IDWriteFactory> dw_;
    Com<ID2D1HwndRenderTarget> rt_;
    Com<ID2D1SolidColorBrush> brush_;
    Com<ID2D1StrokeStyle> roundStroke_;
    Com<ID2D1Bitmap> bitmap_;
    const unsigned int* bitmapKey_ = nullptr;
    std::map<unsigned, Com<IDWriteTextFormat>*> formats_;
    HWND hwnd_ = nullptr;
    int clipDepth_ = 0;
};

}} // namespace liberty::ui
