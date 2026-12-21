#include "ui_win.h"

#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>

#include <algorithm>
#include <functional>
#include <memory>

#include "../controller.h"
#include "canvas_d2d.h"
#include "ui_core.h"

using namespace Steinberg;

namespace Liberty { namespace Eq {

namespace {
constexpr wchar_t kClassName[] = L"LibertyEqWindow";
constexpr UINT_PTR kTimerId = 1;
constexpr UINT kTimerMs = 33;
constexpr int kMinW = 590, kMinH = 350;
int gWindowCount = 0;

HINSTANCE thisModule()
{
    HMODULE mod = nullptr;
    GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR> (&thisModule), &mod);
    return mod;
}

// Connects the window logic to the plugin controller.
class ControllerHost : public liberty::ui::Host
{
public:
    explicit ControllerHost (EqController* c) : c_ (c) {}
    double get (int id) override { return c_->getParamNormalized ((Vst::ParamID) id); }
    void begin (int id) override { c_->uiBegin (id); }
    void set (int id, double n) override { c_->uiSet (id, n); }
    void end (int id) override { c_->uiEnd (id); }
    void commitUndo() override { c_->commitUndoPoint(); }
    void undo() override { c_->undo(); }
    void redo() override { c_->redo(); }
    bool canUndo() override { return c_->canUndo(); }
    bool canRedo() override { return c_->canRedo(); }
    int historySize() override { return c_->historySize(); }
    int historyPos() override { return c_->historyPos(); }
    void seekHistory (int i) override { c_->seekHistory (i); }
    int abSlot() override { return c_->activeSlot(); }
    void toggleAB() override { c_->toggleAB(); }
    liberty::eq::SharedState* shared() override { return c_->sharedState().get(); }
    void openUrl (const char* url) override
    {
        wchar_t wide[256];
        if (MultiByteToWideChar (CP_UTF8, 0, url, -1, wide, 256) > 0) ShellExecuteW (nullptr, L"open", wide, nullptr, nullptr, SW_SHOWNORMAL);
    }
    void applyPreset (const liberty::eq::Preset& p) override { c_->applyPreset (p); }
    liberty::eq::Preset currentPreset (const std::string& n, const std::string& c) override { return c_->currentAsPreset (n, c); }
    std::string presetName() override { return c_->presetName(); }
    void setPresetName (const std::string& n) override { c_->setPresetName (n); }
private:
    EqController* c_;
};
} // namespace

namespace {
// Some hosts (Ableton Live among them) keep keyboard focus in their own window, so typing never
// reaches a plugin window. While a text box is open we watch this thread's message queue instead,
// take the key presses ourselves and hide them from the host (so typing a name does not trigger
// host shortcuts).
void* gKeyOwner = nullptr;
std::function<void (WPARAM, LPARAM)> gKeyHandler;
HHOOK gKeyHook = nullptr;
LRESULT CALLBACK keyHookProc (int code, WPARAM wp, LPARAM lp);
} // namespace

struct EqView::Impl
{
    explicit Impl (EqController* c) : ctrl (c), host (c), ui (&host) {}

    EqController* ctrl;
    ControllerHost host;
    liberty::ui::EqUi ui;
    liberty::ui::D2DCanvas canvas;
    HWND hwnd = nullptr;
    bool tracking = false;

    void paint()
    {
        RECT rc;
        GetClientRect (hwnd, &rc);
        if (!canvas.attach (hwnd)) return;
        if (!canvas.begin()) return;
        ui.paint (canvas, (float) (rc.right - rc.left), (float) (rc.bottom - rc.top));
        canvas.end();
    }

    void handleKeyDown (WPARAM vk, LPARAM lp)
    {
        using liberty::ui::Key;
        if (ctrlDown()) return;
        if (vk == VK_RETURN) { ui.key (Key::Enter); return; }
        if (vk == VK_ESCAPE) { ui.key (Key::Escape); return; }
        if (vk == VK_BACK) { ui.key (Key::Backspace); return; }
        BYTE state[256];
        if (!GetKeyboardState (state)) return;
        wchar_t buf[8] = {};
        const int n = ToUnicode ((UINT) vk, (UINT) ((lp >> 16) & 0xFF), state, buf, 8, 0);
        for (int i = 0; i < n; ++i) if (buf[i] >= 32) ui.character ((unsigned) buf[i]);
    }

    void syncKeyHook()
    {
        const bool want = ui.textEntryOpen();
        if (want && !gKeyHook)
        {
            gKeyOwner = this;
            gKeyHandler = [this] (WPARAM vk, LPARAM lp) { handleKeyDown (vk, lp); };
            gKeyHook = SetWindowsHookExW (WH_GETMESSAGE, keyHookProc, nullptr, GetCurrentThreadId());
        }
        else if (!want && gKeyHook && gKeyOwner == this) dropKeyHook();
    }

    void dropKeyHook()
    {
        if (gKeyHook) { UnhookWindowsHookEx (gKeyHook); gKeyHook = nullptr; }
        if (gKeyOwner == this) { gKeyOwner = nullptr; gKeyHandler = nullptr; }
    }

    static bool shiftDown() { return (GetKeyState (VK_SHIFT) & 0x8000) != 0; }
    static bool ctrlDown() { return (GetKeyState (VK_CONTROL) & 0x8000) != 0; }

    static LRESULT CALLBACK wndProc (HWND h, UINT msg, WPARAM wp, LPARAM lp)
    {
        auto* self = reinterpret_cast<Impl*> (GetWindowLongPtrW (h, GWLP_USERDATA));
        if (!self) return DefWindowProcW (h, msg, wp, lp);
        const float x = (float) GET_X_LPARAM (lp), y = (float) GET_Y_LPARAM (lp);
        switch (msg)
        {
            case WM_PAINT:
            {
                PAINTSTRUCT ps;
                BeginPaint (h, &ps);
                self->paint();
                EndPaint (h, &ps);
                return 0;
            }
            case WM_ERASEBKGND: return 1;
            case WM_SIZE: self->canvas.resize (LOWORD (lp), HIWORD (lp)); InvalidateRect (h, nullptr, FALSE); return 0;
            case WM_TIMER:
                if (wp == kTimerId) { self->ui.tick(); self->syncKeyHook(); InvalidateRect (h, nullptr, FALSE); }
                return 0;
            case WM_GETDLGCODE: return DLGC_WANTALLKEYS | DLGC_WANTCHARS;
            case WM_LBUTTONDOWN: SetFocus (h); SetCapture (h); self->ui.mouseDown (x, y, false, false, shiftDown()); self->syncKeyHook(); return 0;
            case WM_LBUTTONDBLCLK: SetFocus (h); SetCapture (h); self->ui.mouseDown (x, y, false, true, shiftDown()); return 0;
            case WM_RBUTTONDOWN: SetFocus (h); self->ui.mouseDown (x, y, true, false, shiftDown()); self->syncKeyHook(); return 0;
            case WM_MOUSEMOVE: self->ui.mouseMove (x, y, shiftDown()); return 0;
            case WM_LBUTTONUP: if (GetCapture() == h) ReleaseCapture(); self->ui.mouseUp (x, y); return 0;
            case WM_CAPTURECHANGED: self->ui.mouseUp (0, 0); return 0;
            case WM_MOUSEWHEEL:
            {
                POINT pt = { GET_X_LPARAM (lp), GET_Y_LPARAM (lp) };
                ScreenToClient (h, &pt);
                self->ui.wheel ((float) pt.x, (float) pt.y, (float) GET_WHEEL_DELTA_WPARAM (wp) / 120.0f, shiftDown());
                return 0;
            }
            case WM_CHAR:
                if (wp >= 32 && !ctrlDown()) self->ui.character ((unsigned) wp);
                return 0;
            case WM_KEYDOWN:
            {
                using liberty::ui::Key;
                if (ctrlDown() && wp == 'Z') { self->ui.key (shiftDown() ? Key::Redo : Key::Undo); return 0; }
                if (ctrlDown() && wp == 'Y') { self->ui.key (Key::Redo); return 0; }
                switch (wp)
                {
                    case VK_RETURN: self->ui.key (Key::Enter); break;
                    case VK_ESCAPE: self->ui.key (Key::Escape); break;
                    case VK_BACK: self->ui.key (Key::Backspace); break;
                    case VK_DELETE: self->ui.key (Key::Delete); break;
                    case VK_LEFT: self->ui.key (Key::Left); break;
                    case VK_RIGHT: self->ui.key (Key::Right); break;
                    default: break;
                }
                return 0;
            }
            default: break;
        }
        return DefWindowProcW (h, msg, wp, lp);
    }
};

namespace {
LRESULT CALLBACK keyHookProc (int code, WPARAM wp, LPARAM lp)
{
    if (code == HC_ACTION && wp == PM_REMOVE && gKeyOwner && gKeyHandler)
    {
        MSG* m = reinterpret_cast<MSG*> (lp);
        if (m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN)
        {
            gKeyHandler (m->wParam, m->lParam);
            m->message = WM_NULL;
        }
        else if (m->message == WM_KEYUP || m->message == WM_SYSKEYUP || m->message == WM_CHAR || m->message == WM_SYSCHAR || m->message == WM_DEADCHAR)
            m->message = WM_NULL;
    }
    return CallNextHookEx (gKeyHook, code, wp, lp);
}
} // namespace

EqView::EqView (EqController* controller) : CPluginView (nullptr)
{
    ViewRect r (0, 0, controller->windowWidth(), controller->windowHeight());
    setRect (r);
    impl = new Impl (controller);
}

EqView::~EqView() { delete impl; }

tresult PLUGIN_API EqView::isPlatformTypeSupported (FIDString type)
{
    return FIDStringsEqual (type, kPlatformTypeHWND) ? kResultTrue : kResultFalse;
}

tresult PLUGIN_API EqView::checkSizeConstraint (ViewRect* rect)
{
    if (!rect) return kInvalidArgument;
    // Keep the shape of the design (1180 x 700).
    int w = (std::max) (kMinW, static_cast<int> (rect->right - rect->left));
    int h = (int) (w * (liberty::ui::EqUi::kH / liberty::ui::EqUi::kW) + 0.5f);
    rect->right = rect->left + w;
    rect->bottom = rect->top + h;
    return kResultTrue;
}

tresult PLUGIN_API EqView::onSize (ViewRect* newSize)
{
    if (!newSize) return kInvalidArgument;
    CPluginView::onSize (newSize);
    const int w = newSize->right - newSize->left, h = newSize->bottom - newSize->top;
    if (impl->hwnd) SetWindowPos (impl->hwnd, nullptr, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    impl->ctrl->setWindowSize (w, h);
    return kResultTrue;
}

void EqView::attachedToParent()
{
    HINSTANCE inst = thisModule();
    if (gWindowCount == 0)
    {
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof (wc);
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = &Impl::wndProc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW (nullptr, MAKEINTRESOURCEW (32512)); // IDC_ARROW
        wc.lpszClassName = kClassName;
        RegisterClassExW (&wc);
    }
    const int w = rect.right - rect.left, h = rect.bottom - rect.top;
    impl->hwnd = CreateWindowExW (0, kClassName, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, w, h, static_cast<HWND> (systemWindow), nullptr, inst, nullptr);
    if (!impl->hwnd) return;
    ++gWindowCount;
    SetWindowLongPtrW (impl->hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR> (impl));
    SetTimer (impl->hwnd, kTimerId, kTimerMs, nullptr);
}

void EqView::removedFromParent()
{
    if (!impl->hwnd) return;
    KillTimer (impl->hwnd, kTimerId);
    impl->dropKeyHook();
    impl->ui.mouseUp (0, 0); // finish any gesture that is still open
    SetWindowLongPtrW (impl->hwnd, GWLP_USERDATA, 0);
    DestroyWindow (impl->hwnd);
    impl->hwnd = nullptr;
    impl->canvas.release();
    if (--gWindowCount == 0) UnregisterClassW (kClassName, thisModule());
}

}} // namespace Liberty::Eq
