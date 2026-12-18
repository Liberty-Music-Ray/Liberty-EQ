#include "canvas_d2d.h"

#include <cmath>

namespace liberty { namespace ui {

namespace {
D2D1_COLOR_F C (unsigned rgb, float a)
{
    return D2D1::ColorF (((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f, (rgb & 255) / 255.0f, a);
}
}

bool D2DCanvas::init()
{
    if (d2d_ && dw_) return true;
    if (FAILED (D2D1CreateFactory (D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof (ID2D1Factory), nullptr, reinterpret_cast<void**> (d2d_.put())))) return false;
    if (FAILED (DWriteCreateFactory (DWRITE_FACTORY_TYPE_SHARED, __uuidof (IDWriteFactory), reinterpret_cast<IUnknown**> (dw_.put())))) return false;
    D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties (D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
    d2d_->CreateStrokeStyle (sp, nullptr, 0, roundStroke_.put());
    return true;
}

bool D2DCanvas::attach (HWND hwnd)
{
    hwnd_ = hwnd;
    if (rt_) return true;
    if (!init()) return false;
    RECT rc;
    GetClientRect (hwnd, &rc);
    D2D1_SIZE_U size = D2D1::SizeU ((UINT32) (std::max<LONG>) (1, rc.right - rc.left), (UINT32) (std::max<LONG>) (1, rc.bottom - rc.top));
    if (FAILED (d2d_->CreateHwndRenderTarget (D2D1::RenderTargetProperties(), D2D1::HwndRenderTargetProperties (hwnd, size), rt_.put()))) return false;
    rt_->SetDpi (96.0f, 96.0f); // 1 unit = 1 pixel
    if (FAILED (rt_->CreateSolidColorBrush (C (0xFFFFFF, 1), brush_.put()))) { rt_.reset(); return false; }
    return true;
}

void D2DCanvas::release()
{
    bitmap_.reset();
    bitmapKey_ = nullptr;
    brush_.reset();
    rt_.reset();
}

void D2DCanvas::resize (unsigned w, unsigned h)
{
    if (rt_) rt_->Resize (D2D1::SizeU (w ? w : 1, h ? h : 1));
}

bool D2DCanvas::begin()
{
    if (!rt_ || !brush_) return false;
    rt_->BeginDraw();
    clipDepth_ = 0;
    return true;
}

void D2DCanvas::end()
{
    while (clipDepth_ > 0) popClip();
    rt_->SetTransform (D2D1::Matrix3x2F::Identity());
    if (rt_->EndDraw() == static_cast<HRESULT> (D2DERR_RECREATE_TARGET)) release();
}

void D2DCanvas::colour (unsigned rgb, float a) { brush_->SetColor (C (rgb, a)); }

void D2DCanvas::setTransform (float s, float ox, float oy)
{
    rt_->SetTransform (D2D1::Matrix3x2F::Scale (s, s) * D2D1::Matrix3x2F::Translation (ox, oy));
}

void D2DCanvas::clear (unsigned rgb) { rt_->Clear (C (rgb, 1)); }

void D2DCanvas::fillRect (float x, float y, float w, float h, float r, unsigned rgb, float a)
{
    colour (rgb, a);
    if (r <= 0) rt_->FillRectangle (D2D1::RectF (x, y, x + w, y + h), brush_.p);
    else rt_->FillRoundedRectangle (D2D1::RoundedRect (D2D1::RectF (x, y, x + w, y + h), r, r), brush_.p);
}

void D2DCanvas::strokeRect (float x, float y, float w, float h, float r, float lw, unsigned rgb, float a)
{
    colour (rgb, a);
    rt_->DrawRoundedRectangle (D2D1::RoundedRect (D2D1::RectF (x, y, x + w, y + h), r, r), brush_.p, lw);
}

void D2DCanvas::line (float x0, float y0, float x1, float y1, float w, unsigned rgb, float a)
{
    colour (rgb, a);
    rt_->DrawLine (D2D1::Point2F (x0, y0), D2D1::Point2F (x1, y1), brush_.p, w, roundStroke_.p);
}

void D2DCanvas::polyline (const Pt* p, int n, float w, unsigned rgb, float a)
{
    if (n < 2) return;
    Com<ID2D1PathGeometry> g;
    if (FAILED (d2d_->CreatePathGeometry (g.put()))) return;
    Com<ID2D1GeometrySink> sink;
    if (FAILED (g->Open (sink.put()))) return;
    sink->BeginFigure (D2D1::Point2F (p[0].x, p[0].y), D2D1_FIGURE_BEGIN_HOLLOW);
    for (int i = 1; i < n; ++i) sink->AddLine (D2D1::Point2F (p[i].x, p[i].y));
    sink->EndFigure (D2D1_FIGURE_END_OPEN);
    sink->Close();
    colour (rgb, a);
    rt_->DrawGeometry (g.p, brush_.p, w, roundStroke_.p);
}

void D2DCanvas::fillPolygon (const Pt* p, int n, unsigned rgb, float a)
{
    if (n < 3) return;
    Com<ID2D1PathGeometry> g;
    if (FAILED (d2d_->CreatePathGeometry (g.put()))) return;
    Com<ID2D1GeometrySink> sink;
    if (FAILED (g->Open (sink.put()))) return;
    sink->BeginFigure (D2D1::Point2F (p[0].x, p[0].y), D2D1_FIGURE_BEGIN_FILLED);
    for (int i = 1; i < n; ++i) sink->AddLine (D2D1::Point2F (p[i].x, p[i].y));
    sink->EndFigure (D2D1_FIGURE_END_CLOSED);
    sink->Close();
    colour (rgb, a);
    rt_->FillGeometry (g.p, brush_.p);
}

void D2DCanvas::fillCircle (float cx, float cy, float r, unsigned rgb, float a)
{
    colour (rgb, a);
    rt_->FillEllipse (D2D1::Ellipse (D2D1::Point2F (cx, cy), r, r), brush_.p);
}

void D2DCanvas::strokeCircle (float cx, float cy, float r, float w, unsigned rgb, float a)
{
    colour (rgb, a);
    rt_->DrawEllipse (D2D1::Ellipse (D2D1::Point2F (cx, cy), r, r), brush_.p, w);
}

void D2DCanvas::arc (float cx, float cy, float r, float a0, float a1, float w, unsigned rgb, float a)
{
    if (a1 - a0 < 0.01f) return;
    const float k = 3.14159265f / 180.0f;
    Com<ID2D1PathGeometry> g;
    if (FAILED (d2d_->CreatePathGeometry (g.put()))) return;
    Com<ID2D1GeometrySink> sink;
    if (FAILED (g->Open (sink.put()))) return;
    sink->BeginFigure (D2D1::Point2F (cx + r * std::cos (a0 * k), cy + r * std::sin (a0 * k)), D2D1_FIGURE_BEGIN_HOLLOW);
    // A single ArcSegment cannot describe 180 degrees or more unambiguously, so split it.
    const int parts = a1 - a0 > 170.0f ? 2 : 1;
    for (int i = 1; i <= parts; ++i)
    {
        const float ang = (a0 + (a1 - a0) * i / parts) * k;
        sink->AddArc (D2D1::ArcSegment (D2D1::Point2F (cx + r * std::cos (ang), cy + r * std::sin (ang)), D2D1::SizeF (r, r), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
    }
    sink->EndFigure (D2D1_FIGURE_END_OPEN);
    sink->Close();
    colour (rgb, a);
    rt_->DrawGeometry (g.p, brush_.p, w, roundStroke_.p);
}

IDWriteTextFormat* D2DCanvas::format (float size, bool bold, Align al)
{
    const unsigned key = (unsigned) std::lround (size * 4.0f) * 8u + (bold ? 4u : 0u) + (unsigned) al;
    auto it = formats_.find (key);
    if (it != formats_.end()) return it->second->p;
    auto* f = new Com<IDWriteTextFormat>();
    if (SUCCEEDED (dw_->CreateTextFormat (L"Segoe UI", nullptr, bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_REGULAR,
                                          DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", f->put())))
    {
        (*f)->SetTextAlignment (al == Align::Left ? DWRITE_TEXT_ALIGNMENT_LEADING : (al == Align::Center ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_TRAILING));
        (*f)->SetParagraphAlignment (DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        (*f)->SetWordWrapping (DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    formats_[key] = f;
    return f->p;
}

void D2DCanvas::text (const char* utf8, float x, float y, float w, float h, float size, bool bold, Align al, unsigned rgb, float a)
{
    IDWriteTextFormat* f = format (size, bold, al);
    if (!f || !utf8) return;
    wchar_t wide[256];
    const int n = MultiByteToWideChar (CP_UTF8, 0, utf8, -1, wide, 256);
    if (n <= 1) return;
    colour (rgb, a);
    rt_->DrawText (wide, (UINT32) (n - 1), f, D2D1::RectF (x, y, x + w, y + h), brush_.p, D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void D2DCanvas::drawImage (const unsigned int* argb, int w, int h, float x, float y, float dw, float dh, float a)
{
    if (!argb || !rt_) return;
    if (!bitmap_ || bitmapKey_ != argb)
    {
        bitmap_.reset();
        D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties (D2D1::PixelFormat (DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (FAILED (rt_->CreateBitmap (D2D1::SizeU ((UINT32) w, (UINT32) h), argb, (UINT32) w * 4, props, bitmap_.put()))) return;
        bitmapKey_ = argb;
    }
    rt_->DrawBitmap (bitmap_.p, D2D1::RectF (x, y, x + dw, y + dh), a, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
}

float D2DCanvas::textWidth (const char* utf8, float size, bool bold)
{
    IDWriteTextFormat* f = format (size, bold, Align::Left);
    wchar_t wide[256];
    const int n = utf8 ? MultiByteToWideChar (CP_UTF8, 0, utf8, -1, wide, 256) : 0;
    if (!f || n <= 1) return 0.0f;
    Com<IDWriteTextLayout> layout;
    if (FAILED (dw_->CreateTextLayout (wide, (UINT32) (n - 1), f, 2000.0f, 200.0f, layout.put()))) return 0.0f;
    DWRITE_TEXT_METRICS m = {};
    layout->GetMetrics (&m);
    return m.widthIncludingTrailingWhitespace;
}

void D2DCanvas::pushClip (float x, float y, float w, float h)
{
    rt_->PushAxisAlignedClip (D2D1::RectF (x, y, x + w, y + h), D2D1_ANTIALIAS_MODE_ALIASED);
    ++clipDepth_;
}

void D2DCanvas::popClip()
{
    if (clipDepth_ > 0) { rt_->PopAxisAlignedClip(); --clipDepth_; }
}

}} // namespace liberty::ui
