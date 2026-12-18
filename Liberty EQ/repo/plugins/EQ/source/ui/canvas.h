#pragma once
// Tiny drawing interface the Liberty EQ window is written against.
// Two backends implement it: Direct2D/DirectWrite (the real window, Windows) and Cairo
// (offline PNG previews used during development). Colours are 0xRRGGBB.

namespace liberty { namespace ui {

struct Pt { float x, y; };
enum class Align { Left, Center, Right };

class Canvas
{
public:
    virtual ~Canvas() = default;
    // Everything after this is drawn scaled by `scale` and shifted by (ox, oy) pixels.
    virtual void setTransform (float scale, float ox, float oy) = 0;
    virtual void clear (unsigned rgb) = 0;
    virtual void fillRect (float x, float y, float w, float h, float radius, unsigned rgb, float a = 1) = 0;
    virtual void strokeRect (float x, float y, float w, float h, float radius, float width, unsigned rgb, float a = 1) = 0;
    virtual void line (float x0, float y0, float x1, float y1, float width, unsigned rgb, float a = 1) = 0;
    virtual void polyline (const Pt* p, int n, float width, unsigned rgb, float a = 1) = 0;
    virtual void fillPolygon (const Pt* p, int n, unsigned rgb, float a = 1) = 0;
    virtual void fillCircle (float cx, float cy, float r, unsigned rgb, float a = 1) = 0;
    virtual void strokeCircle (float cx, float cy, float r, float width, unsigned rgb, float a = 1) = 0;
    // Clockwise from a0 to a1 (degrees, 0 = three o'clock, y down), round caps.
    virtual void arc (float cx, float cy, float r, float a0, float a1, float width, unsigned rgb, float a = 1) = 0;
    virtual void text (const char* utf8, float x, float y, float w, float h, float size, bool bold, Align al, unsigned rgb, float a = 1) = 0;
    // Pixels are 0xAARRGGBB, w * h of them, drawn into the given rectangle.
    virtual void drawImage (const unsigned int* argb, int w, int h, float x, float y, float dw, float dh, float a = 1) = 0;
    virtual float textWidth (const char* utf8, float size, bool bold) = 0;
    virtual void pushClip (float x, float y, float w, float h) = 0;
    virtual void popClip() = 0;
};

}} // namespace liberty::ui
