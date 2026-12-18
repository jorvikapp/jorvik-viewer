// #703 Own window: the Windows part of the per-platform layer (ssnewuiwindowos.h; decision 36, board 44b).
//
// The out window was made borderless by SDL. Here it gets back the frame styles Windows needs for its own behaviors (drag
// to a screen edge to snap, double-click the title bar to maximize, Win+arrows, the shadow, Snap layouts) while its
// non-client area stays empty (WM_NCCALCSIZE: the whole window is the kit's), and a subclass of its window procedure
// answers WM_NCHITTEST from the header's layout (ssout::hitTest). SDL's own hit test has no maximize-button answer, and
// Windows shows Snap layouts only for HTMAXBUTTON: over the kit's Maximize this answers HTMAXBUTTON and hands the pointer's
// non-client messages to the window as client ones, so the press still goes to the kit (DefWindowProc never draws a
// legacy caption button over it). The modal move loop (WM_ENTERSIZEMOVE .. WM_EXITSIZEMOVE) holds the viewer's frames:
// the move is followed here (drag back), and the drop's preview is drawn by the outline window below with GDI.
#include "llviewerprecompiledheaders.h"

#if LL_WINDOWS
#include "ssnewuiwindowos.h"

#include "llwin32headers.h"

#include <SDL3/SDL.h>
#include <shellapi.h> // SHAppBarMessage: an auto-hide taskbar
#include <windowsx.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <utility>

namespace
{
constexpr UINT_PTR kFollowTimer = 0x5353; // (rests during a move: the spot lights after its dwell)

struct Sub
{
    HWND         hwnd  = nullptr;
    WNDPROC      prev  = nullptr;
    ssos::Frame* frame = nullptr;
    bool         moving = false, sizing = false, overMax = false, trackingNc = false;
};
std::array<Sub, 16> gSubs{};

Sub* subOf(HWND h)
{
    for (Sub& s : gSubs)
        if (h && s.hwnd == h)
            return &s;
    return nullptr;
}

// A free slot (subOf matches real handles only).
Sub* freeSlot()
{
    for (Sub& s : gSubs)
        if (!s.hwnd)
            return &s;
    return nullptr;
}

// The pointer in SDL's global coordinates: the space of SDL_GetWindowPosition, which the move's consumers compare it with
// (GetCursorPos is the screen's physical pixels). SDL reads the OS cursor directly, so it holds inside the move loop.
void cursor(float& gx, float& gy)
{
    gx = gy = 0.f;
    SDL_GetGlobalMouseState(&gx, &gy);
}

HWND hwndOf(SDL_Window* w)
{
    return w ? static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(w), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr)) : nullptr;
}

// dwmapi.dll, loaded once (the viewer does not link it)
template <typename F> F dwm(const char* name)
{
    static HMODULE lib = LoadLibraryW(L"dwmapi.dll");
    return lib ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(lib, name))) : nullptr;
}

POINT clientPoint(HWND h, LPARAM screen)
{
    POINT pt{ GET_X_LPARAM(screen), GET_Y_LPARAM(screen) };
    ScreenToClient(h, &pt);
    return pt;
}

LPARAM clientParam(HWND h, LPARAM screen)
{
    const POINT pt = clientPoint(h, screen);
    return MAKELPARAM(static_cast<WORD>(static_cast<SHORT>(pt.x)), static_cast<WORD>(static_cast<SHORT>(pt.y)));
}

LRESULT hitResult(ssout::Zone z)
{
    switch (z)
    {
        case ssout::Zone::Caption: return HTCAPTION;
        case ssout::Zone::MaxButton: return HTMAXBUTTON;
        case ssout::Zone::Left: return HTLEFT;
        case ssout::Zone::Right: return HTRIGHT;
        case ssout::Zone::Top: return HTTOP;
        case ssout::Zone::Bottom: return HTBOTTOM;
        case ssout::Zone::TopLeft: return HTTOPLEFT;
        case ssout::Zone::TopRight: return HTTOPRIGHT;
        case ssout::Zone::BottomLeft: return HTBOTTOMLEFT;
        case ssout::Zone::BottomRight: return HTBOTTOMRIGHT;
        case ssout::Zone::Client: break;
    }
    return HTCLIENT;
}

LRESULT CALLBACK subclassProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    Sub* s = subOf(h);
    if (!s || !s->prev)
        return DefWindowProcW(h, msg, wp, lp);
    const WNDPROC prev = s->prev;
    ssos::Frame*  f    = s->frame;
    switch (msg)
    {
        case WM_NCCALCSIZE:
            if (wp)
            {
                // no non-client area: the kit's header is the title bar; maximized, the work area (a maximized framed
                // window hangs past the monitor by its frame)
                if (IsZoomed(h))
                {
                    MONITORINFO mi{};
                    mi.cbSize = sizeof(mi);
                    if (GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi))
                    {
                        RECT work = mi.rcWork;
                        // an auto-hide taskbar leaves the work area the whole monitor: one pixel kept free on its edge, so
                        // pointing there still reveals it
                        static const UINT kEdges[] = { ABE_LEFT, ABE_TOP, ABE_RIGHT, ABE_BOTTOM };
                        for (UINT edge : kEdges)
                        {
                            APPBARDATA bar{};
                            bar.cbSize = sizeof(bar);
                            bar.uEdge  = edge;
                            bar.rc     = mi.rcMonitor;
                            if (SHAppBarMessage(ABM_GETAUTOHIDEBAREX, &bar))
                            {
                                if (edge == ABE_LEFT) work.left += 1;
                                else if (edge == ABE_TOP) work.top += 1;
                                else if (edge == ABE_RIGHT) work.right -= 1;
                                else work.bottom -= 1;
                            }
                        }
                        reinterpret_cast<NCCALCSIZE_PARAMS*>(lp)->rgrc[0] = work;
                    }
                }
                return 0;
            }
            break;
        case WM_NCACTIVATE:
            // (active / inactive: no caption to repaint; -1 keeps DefWindowProc from drawing one over the kit's header)
            return CallWindowProcW(prev, h, msg, wp, -1);
        case WM_NCHITTEST:
        {
            if (!f)
                break;
            const POINT pt = clientPoint(h, lp);
            return hitResult(ssout::hitTest(f->layout, float(pt.x), float(pt.y), IsZoomed(h) != FALSE));
        }
        case WM_NCMOUSEMOVE:
            if (wp == HTMAXBUTTON)
            {
                // the kit's Maximize hovers as a client control; the system sees HTMAXBUTTON (its Snap layouts flyout)
                if (!s->trackingNc)
                {
                    TRACKMOUSEEVENT t{};
                    t.cbSize    = sizeof(t);
                    t.dwFlags   = TME_LEAVE | TME_NONCLIENT;
                    t.hwndTrack = h;
                    s->trackingNc = TrackMouseEvent(&t) != FALSE;
                }
                s->overMax = true;
                CallWindowProcW(prev, h, WM_MOUSEMOVE, 0, clientParam(h, lp));
            }
            else if (std::exchange(s->overMax, false))
                CallWindowProcW(prev, h, WM_MOUSELEAVE, 0, 0); // (from Maximize into the title bar: its hover ends)
            break;
        case WM_NCMOUSELEAVE:
            s->trackingNc = false;
            if (std::exchange(s->overMax, false))
            {
                POINT c{};
                if (GetCursorPos(&c) && WindowFromPoint(c) != h)
                    CallWindowProcW(prev, h, WM_MOUSELEAVE, 0, 0); // (off the window from Maximize: the kit's hover ends)
            }
            break;
        case WM_MOUSELEAVE:
            if (s->overMax)
                return 0; // (into Maximize's non-client band: still over the window)
            break;
        case WM_NCLBUTTONDOWN:
        case WM_NCLBUTTONDBLCLK:
            if (wp == HTMAXBUTTON)
            {
                CallWindowProcW(prev, h, WM_LBUTTONDOWN, MK_LBUTTON, clientParam(h, lp)); // (the kit's button takes it)
                return 0;
            }
            break;
        case WM_NCLBUTTONUP:
            if (wp == HTMAXBUTTON)
            {
                CallWindowProcW(prev, h, WM_LBUTTONUP, 0, clientParam(h, lp));
                return 0;
            }
            break;
        case WM_ENTERSIZEMOVE:
            s->moving = true;
            s->sizing = false;
            if (f)
                f->moved = false;
            SetTimer(h, kFollowTimer, 100, nullptr);
            break;
        case WM_SIZING:
            s->sizing = true;
            break;
        case WM_MOVING:
            if (f && s->moving && !s->sizing && f->moving)
            {
                float gx = 0.f, gy = 0.f;
                cursor(gx, gy);
                f->moved = true;
                f->moving(gx, gy);
            }
            break;
        case WM_TIMER:
            if (wp == kFollowTimer)
            {
                if (f && s->moving && !s->sizing && f->moved && f->moving)
                {
                    float gx = 0.f, gy = 0.f;
                    cursor(gx, gy);
                    f->moving(gx, gy);
                }
                return 0;
            }
            break;
        case WM_EXITSIZEMOVE:
        {
            KillTimer(h, kFollowTimer);
            const bool dropped = s->moving && !s->sizing && f && f->moved;
            s->moving = s->sizing = false;
            if (f)
                f->moved = false;
            if (dropped && f->moveEnd)
            {
                float gx = 0.f, gy = 0.f;
                cursor(gx, gy);
                f->moveEnd(gx, gy);
            }
            break;
        }
        case WM_NCDESTROY:
            SetWindowLongPtrW(h, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(prev));
            *s = Sub();
            return CallWindowProcW(prev, h, msg, wp, lp);
        default:
            break;
    }
    return CallWindowProcW(prev, h, msg, wp, lp);
}

// ---- the outline window: layered, see-through, click-through, never activated, over everything ----
HWND gOverlay = nullptr;
// what it shows now (drawn again only when this changes; otherwise moved)
struct Shown
{
    bool        visible = false;
    int         x = 0, y = 0, w = 0, h = 0;
    ssout::Box  shape, pill;
    std::string text;
    bool        dashed = false;
    float       k = 0.f, radius = 0.f;
};
Shown gShown;

HWND overlayWindow()
{
    if (gOverlay && IsWindow(gOverlay))
        return gOverlay;
    static const wchar_t* kClass = L"SlipstreamOwnWindowOutline";
    static bool           registered = false;
    HINSTANCE             inst       = GetModuleHandleW(nullptr);
    if (!registered)
    {
        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = DefWindowProcW;
        wc.hInstance     = inst;
        wc.lpszClassName = kClass;
        registered       = RegisterClassExW(&wc) != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
        if (!registered)
            return nullptr;
    }
    gOverlay = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, kClass, L"",
                               WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, inst, nullptr);
    return gOverlay;
}

std::wstring wide(const std::string& s)
{
    if (s.empty())
        return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n > 0 ? n : 0), L'\0');
    if (n > 0)
        MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

// The hint's words in `c` (premultiplied) inside `box`: GDI draws them white on black into a DIB of their own (grey
// antialiasing), whose coverage then tints the pill (GDI text leaves a 32-bit DIB's alpha at zero).
void drawText(ssout::Canvas& c, const ssout::Box& box, const std::string& text, float scale)
{
    const int w = int(box.w), h = int(box.h);
    if (text.empty() || w <= 0 || h <= 0)
        return;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize        = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth       = w;
    bi.bmiHeader.biHeight      = -h; // top down
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    HDC     dc   = CreateCompatibleDC(nullptr);
    void*   bits = nullptr;
    HBITMAP bmp  = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (!bmp || !bits)
    {
        if (dc)
            DeleteDC(dc);
        return;
    }
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    HFONT   font   = CreateFontW(-int(14.f * scale + 0.5f), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    HGDIOBJ oldFont = font ? SelectObject(dc, font) : nullptr;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    RECT         r{ 0, 0, w, h };
    std::wstring t = wide(text);
    DrawTextW(dc, t.c_str(), int(t.size()), &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    GdiFlush();
    const uint32_t* px = static_cast<const uint32_t*>(bits);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (const uint32_t cover = (px[size_t(y) * size_t(w) + size_t(x)] >> 8) & 0xFF) // (green: grey antialiasing)
                c.blend(int(box.x) + x, int(box.y) + y, 0xE8EAF0u, float(cover) / 255.f);
    if (oldFont)
        SelectObject(dc, oldFont);
    if (font)
        DeleteObject(font);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
}
} // namespace

bool ssos::win::adopt(SDL_Window* window, Frame* frame)
{
    HWND h = hwndOf(window);
    if (!h || subOf(h))
        return false;
    Sub* s = freeSlot();
    if (!s)
        return false;
    // the frame styles back (snapping, double-click to maximize, Win+arrows, the shadow, Snap layouts); the subclass keeps
    // the non-client area empty
    const LONG_PTR style = GetWindowLongPtrW(h, GWL_STYLE);
    SetWindowLongPtrW(h, GWL_STYLE, style | WS_THICKFRAME | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
    s->hwnd  = h;
    s->frame = frame;
    s->prev  = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(h, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&subclassProc)));
    if (!s->prev)
    {
        SetWindowLongPtrW(h, GWL_STYLE, style);
        *s = Sub();
        return false;
    }
    // the shadow (a frame of one pixel the content covers), then the frame recalculated through the subclass
    struct Margins
    {
        int l, r, t, b;
    };
    using Extend = HRESULT(WINAPI*)(HWND, const Margins*);
    if (Extend extend = dwm<Extend>("DwmExtendFrameIntoClientArea"))
    {
        const Margins m{ 0, 0, 1, 0 };
        extend(h, &m);
    }
    SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    setCorners(window, false);
    return true;
}

void ssos::win::forget(Frame* frame)
{
    for (Sub& s : gSubs)
        if (frame && s.frame == frame)
        {
            if (s.hwnd && IsWindow(s.hwnd) && s.prev)
            {
                KillTimer(s.hwnd, kFollowTimer);
                // only while ours is the window's procedure: a later subclass is left in place (ours then forwards to
                // DefWindowProc, its slot gone)
                if (GetWindowLongPtrW(s.hwnd, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(&subclassProc))
                    SetWindowLongPtrW(s.hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(s.prev));
            }
            s = Sub();
        }
}

void ssos::win::setCorners(SDL_Window* window, bool square)
{
    // Windows 11 rounds a window's corners itself (DWMWA_WINDOW_CORNER_PREFERENCE 33: 1 square, 2 round); earlier
    // versions refuse the attribute and keep theirs square
    using SetAttr = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    HWND h        = hwndOf(window);
    if (SetAttr set = h ? dwm<SetAttr>("DwmSetWindowAttribute") : nullptr)
    {
        const DWORD pref = square ? 1u : 2u;
        set(h, 33, &pref, sizeof(pref));
    }
}

bool ssos::win::showOverlay(const Overlay& o)
{
    if (o.shape.w < 2.f || o.shape.h < 2.f)
        return false;
    HWND ov = overlayWindow();
    if (!ov)
        return false;
    // SDL's global coordinates -> the screen's physical pixels (UpdateLayeredWindow's), through the viewer's window
    float density = 1.f, sdlX = 0.f, sdlY = 0.f, physX = 0.f, physY = 0.f;
    if (HWND parent = hwndOf(o.parent))
    {
        int   x = 0, y = 0;
        POINT origin{ 0, 0 };
        if (SDL_GetWindowPosition(o.parent, &x, &y) && ClientToScreen(parent, &origin))
        {
            sdlX    = float(x);
            sdlY    = float(y);
            physX   = float(origin.x);
            physY   = float(origin.y);
            density = SDL_GetWindowPixelDensity(o.parent);
        }
    }
    auto snap = [](const ssout::Box& b) // (whole pixels: a move by a fraction is still a plain move)
    { return ssout::Box{ std::round(b.x), std::round(b.y), std::round(b.w), std::round(b.h) }; };
    const ssout::Box shapeAt = snap(ssout::toPhysical(o.shape, sdlX, sdlY, physX, physY, density));
    const bool       hint    = !o.text.empty() && o.hint.w > 0.f && o.hint.h > 0.f;
    const ssout::Box hintAt  = hint ? snap(ssout::toPhysical(o.hint, sdlX, sdlY, physX, physY, density)) : ssout::Box{};
    const float      k       = (o.scale > 0.f ? o.scale : 1.f) * (density > 0.f ? density : 1.f);
    // the drawing's bounds: the shape and its hint
    float x0 = shapeAt.x, y0 = shapeAt.y, x1 = shapeAt.x + shapeAt.w, y1 = shapeAt.y + shapeAt.h;
    if (hint)
    {
        x0 = std::min(x0, hintAt.x);
        y0 = std::min(y0, hintAt.y);
        x1 = std::max(x1, hintAt.x + hintAt.w);
        y1 = std::max(y1, hintAt.y + hintAt.h);
    }
    const int ox = int(x0), oy = int(y0);
    const int w = int(x1) - ox, h = int(y1) - oy;
    if (w <= 0 || h <= 0 || w > 16384 || h > 16384)
        return false;
    const ssout::Box shape{ shapeAt.x - float(ox) + 1.f, shapeAt.y - float(oy) + 1.f, shapeAt.w - 2.f, shapeAt.h - 2.f };
    const ssout::Box pill = hint ? ssout::Box{ hintAt.x - float(ox), hintAt.y - float(oy), hintAt.w, hintAt.h } : ssout::Box{};
    // the same drawing as shown (a drag moving it, the move loop's timer): moved, not drawn again
    auto same = [](const ssout::Box& a, const ssout::Box& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; };
    if (gShown.visible && gShown.w == w && gShown.h == h && same(gShown.shape, shape) && same(gShown.pill, pill) &&
        gShown.text == (hint ? o.text : std::string()) && gShown.dashed == o.dashed && gShown.k == k && gShown.radius == o.radius)
    {
        if (gShown.x != ox || gShown.y != oy)
            SetWindowPos(ov, HWND_TOPMOST, ox, oy, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        gShown.x = ox;
        gShown.y = oy;
        return true;
    }
    ssout::Canvas c(w, h);
    ssout::fillRound(c, shape, o.radius * k, 0x8B5CF6u, o.dashed ? 0.12f : 0.28f);
    ssout::strokeRound(c, shape, o.radius * k, 2.f * k, 0xA78BFAu, 1.f, o.dashed ? 7.f * k : 0.f, 5.f * k);
    if (hint)
    {
        ssout::fillRound(c, pill, 6.f * k, 0x161A23u, 0.96f);
        ssout::strokeRound(c, pill, 6.f * k, 1.5f * k, 0x8B5CF6u, 1.f, 0.f, 0.f);
        drawText(c, pill, o.text, k);
    }
    BITMAPINFO bi{};
    bi.bmiHeader.biSize        = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth       = w;
    bi.bmiHeader.biHeight      = -h;
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    HDC     screen = GetDC(nullptr);
    HDC     dc     = screen ? CreateCompatibleDC(screen) : nullptr;
    void*   bits   = nullptr;
    HBITMAP bmp    = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    bool    shown  = false;
    if (bmp && bits)
    {
        std::memcpy(bits, c.px.data(), c.px.size() * sizeof(uint32_t)); // (premultiplied BGRA, as ULW_ALPHA wants)
        HGDIOBJ       old = SelectObject(dc, bmp);
        POINT         dst{ ox, oy }, src{ 0, 0 };
        SIZE          size{ w, h };
        BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        shown = UpdateLayeredWindow(ov, screen, &dst, &size, dc, &src, 0, &bf, ULW_ALPHA) != FALSE;
        SelectObject(dc, old);
    }
    if (bmp)
        DeleteObject(bmp);
    if (dc)
        DeleteDC(dc);
    if (screen)
        ReleaseDC(nullptr, screen);
    if (shown)
    {
        SetWindowPos(ov, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        gShown = Shown{ true, ox, oy, w, h, shape, pill, hint ? o.text : std::string(), o.dashed, k, o.radius };
    }
    else
        gShown.visible = false;
    return shown;
}

void ssos::win::hideOverlay()
{
    gShown.visible = false;
    if (gOverlay && IsWindow(gOverlay))
        ShowWindow(gOverlay, SW_HIDE);
}
#endif // LL_WINDOWS
