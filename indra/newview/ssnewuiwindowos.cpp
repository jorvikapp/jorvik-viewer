// #703 Own window: the per-platform layer (ssnewuiwindowos.h). What SDL does the same everywhere, X11 and Wayland through
// SDL's hit test, and where a macOS port goes. Windows' own parts are in ssnewuiwindowoswin.cpp.
//
// macOS (not built yet; decision 36): adopt() keeps the system's close, minimize and zoom buttons at the header's left,
// drawn by the OS over the kit header (a transparent title bar with full-size content: NSWindow titlebarAppearsTransparent,
// NSWindowStyleMaskFullSizeContentView) and hides our × there, so zoom keeps its tiling menu and full screen; the header's
// free band moves the window (SDL's hit test answers DRAGGABLE). setIcon() does nothing (out windows have no Dock entry of
// their own; they show by title in the Dock's window list, Mission Control and the Window menu). flash() bounces the Dock
// icon once (SDL_FlashWindow BRIEFLY). setCorners() does nothing (the system rounds and squares them). Moves are followed
// as on X11 (SDL reports the window's position while it moves).
#include "llviewerprecompiledheaders.h"
#include "ssnewuiwindowos.h"

#include <SDL3/SDL.h>

#include <cstring>
#include <string_view>

namespace
{
bool onWayland()
{
    const char* driver = SDL_GetCurrentVideoDriver();
    return driver && std::string_view(driver) == "wayland";
}

#if !LL_WINDOWS
// SDL's hit test (X11, Wayland; macOS later): the window's header as its title bar. `area` is in window points.
SDL_HitTestResult SDLCALL hitTest(SDL_Window* window, const SDL_Point* area, void* data)
{
    const ssos::Frame* f = static_cast<const ssos::Frame*>(data);
    if (!f || !area)
        return SDL_HITTEST_NORMAL;
    const float d = SDL_GetWindowPixelDensity(window);
    switch (ssout::hitTest(f->layout, float(area->x) * d, float(area->y) * d, (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED) != 0))
    {
        case ssout::Zone::Caption: return SDL_HITTEST_DRAGGABLE;
        case ssout::Zone::Top: return SDL_HITTEST_RESIZE_TOP;
        case ssout::Zone::Bottom: return SDL_HITTEST_RESIZE_BOTTOM;
        case ssout::Zone::Left: return SDL_HITTEST_RESIZE_LEFT;
        case ssout::Zone::Right: return SDL_HITTEST_RESIZE_RIGHT;
        case ssout::Zone::TopLeft: return SDL_HITTEST_RESIZE_TOPLEFT;
        case ssout::Zone::TopRight: return SDL_HITTEST_RESIZE_TOPRIGHT;
        case ssout::Zone::BottomLeft: return SDL_HITTEST_RESIZE_BOTTOMLEFT;
        case ssout::Zone::BottomRight: return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
        case ssout::Zone::MaxButton: // (no maximize-button answer in SDL: the kit's button takes the press)
        case ssout::Zone::Client: break;
    }
    return SDL_HITTEST_NORMAL;
}

// X11: the see-through outline as a tooltip popup of the viewer's window (override-redirect: placed exactly, never focused,
// no taskbar entry), drawn into its software surface. No text: the viewer draws the hint (its frames go on during the drag).
SDL_Window* gOverlay       = nullptr;
SDL_Window* gOverlayParent = nullptr;
// what it shows (drawn again only when this changes; a drag only moves it)
int   gOverlayW = 0, gOverlayH = 0;
bool  gOverlayDashed = false;
float gOverlayK = 0.f, gOverlayR = 0.f;
#endif
} // namespace

bool ssos::adopt(SDL_Window* window, Frame* frame)
{
    if (!window || !frame)
        return false;
    frame->window = window;
#if LL_WINDOWS
    return win::adopt(window, frame);
#else
    return SDL_SetWindowHitTest(window, &hitTest, frame);
#endif
}

void ssos::forget(Frame* frame)
{
    if (!frame)
        return;
#if LL_WINDOWS
    win::forget(frame); // (by the frame: its OS window may be gone already, its subclass with it)
#else
    if (frame->window) // (null: its OS window is gone)
        SDL_SetWindowHitTest(frame->window, nullptr, nullptr);
#endif
    frame->window    = nullptr;
    frame->following = false;
}

void ssos::event(Frame* frame, const SDL_Event& e)
{
    if (!frame || !frame->window)
        return;
    switch (e.type)
    {
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            if (frame->flashing && !onWayland())
                SDL_FlashWindow(frame->window, SDL_FLASH_CANCEL); // (Wayland: CANCEL is another activation request)
            frame->flashing = false;
            break;
        case SDL_EVENT_WINDOW_MAXIMIZED:
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_RESIZED:
            if (frame->changed)
                frame->changed();
            break;
#if !LL_WINDOWS
        case SDL_EVENT_WINDOW_HIT_TEST:
        {
            // a press the window system took (a move or a resize starts): on the header, a second quick one maximizes
            // (the window manager does not), and the move is followed until the button is let go (drag back)
            float x = 0.f, y = 0.f;
            SDL_GetMouseState(&x, &y);
            const float d   = SDL_GetWindowPixelDensity(frame->window);
            const bool  max = (SDL_GetWindowFlags(frame->window) & SDL_WINDOW_MAXIMIZED) != 0;
            if (ssout::hitTest(frame->layout, x * d, y * d, max) != ssout::Zone::Caption)
                break;
            const double now = double(SDL_GetTicksNS()) / 1e9;
            if (ssout::doubleClick(frame->pressAt, frame->pressX, frame->pressY, now, x, y))
            {
                frame->pressAt   = -1.0;
                frame->following = false;
                toggleMaximize(frame->window);
                break;
            }
            frame->pressAt = now;
            frame->pressX  = x;
            frame->pressY  = y;
            if (followsMoves())
            {
                frame->following = true;
                frame->moved     = false;
            }
            break;
        }
#endif
        case SDL_EVENT_WINDOW_MOVED:
#if !LL_WINDOWS
            if (frame->following && frame->moving)
            {
                float gx = 0.f, gy = 0.f;
                SDL_GetGlobalMouseState(&gx, &gy);
                frame->moved = true;
                frame->moving(gx, gy);
            }
#endif
            if (frame->changed)
                frame->changed(); // (snapped by the desktop: its corners)
            break;
        default:
            break;
    }
}

void ssos::poll(Frame* frame)
{
#if !LL_WINDOWS
    // X11: the window manager moves the window under a pointer grab, so the release never reaches the viewer; the
    // button's state ends the followed move (only while one is followed: armed by the press, at the pop-out update)
    if (!frame || !frame->window || !frame->following)
        return;
    float                     gx = 0.f, gy = 0.f;
    const SDL_MouseButtonFlags buttons = SDL_GetGlobalMouseState(&gx, &gy);
    if (buttons & SDL_BUTTON_LMASK)
    {
        if (frame->moved && frame->moving)
            frame->moving(gx, gy); // (the pointer resting: the spot lights after its rest)
        return;
    }
    frame->following = false;
    if (frame->moved && frame->moveEnd)
        frame->moveEnd(gx, gy);
    frame->moved = false;
#else
    (void)frame; // (Windows: WM_EXITSIZEMOVE ends the move, ssnewuiwindowoswin.cpp)
#endif
}

void ssos::minimize(SDL_Window* window)
{
    if (window)
        SDL_MinimizeWindow(window);
}

void ssos::toggleMaximize(SDL_Window* window)
{
    if (!window)
        return;
    if (maximized(window))
        SDL_RestoreWindow(window);
    else
        SDL_MaximizeWindow(window);
}

bool ssos::maximized(SDL_Window* window) { return window && (SDL_GetWindowFlags(window) & SDL_WINDOW_MAXIMIZED); }

bool ssos::squareNow(SDL_Window* window)
{
    if (!window)
        return false;
    if (maximized(window) || onWayland())
        return maximized(window);
    SDL_Rect area{};
    if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &area))
        return false;
    int x = 0, y = 0, w = 0, h = 0;
    SDL_GetWindowPosition(window, &x, &y);
    SDL_GetWindowSize(window, &w, &h);
    return ssout::squareCorners(false, { float(x), float(y), float(w), float(h) },
                                { float(area.x), float(area.y), float(area.w), float(area.h) });
}

void ssos::setCorners(SDL_Window* window, bool square)
{
#if LL_WINDOWS
    win::setCorners(window, square);
#else
    (void)window; // (X11 / Wayland: a borderless window is square; the compositor rounds nothing)
    (void)square;
#endif
}

void ssos::setIcon(SDL_Window* window, const std::vector<uint8_t>& rgba, int size, const std::vector<uint8_t>& small)
{
    if (!window || size <= 0 || rgba.size() != size_t(size) * size_t(size) * 4u)
        return;
    SDL_Surface* icon = SDL_CreateSurfaceFrom(size, size, SDL_PIXELFORMAT_RGBA32, const_cast<uint8_t*>(rgba.data()), size * 4);
    if (!icon)
        return;
    const int    half = size / 2;
    SDL_Surface* alt  = small.size() == size_t(half) * size_t(half) * 4u
                            ? SDL_CreateSurfaceFrom(half, half, SDL_PIXELFORMAT_RGBA32, const_cast<uint8_t*>(small.data()), half * 4)
                            : nullptr;
    if (alt)
        SDL_AddSurfaceAlternateImage(icon, alt); // (the small taskbar / title size drawn at its own size, not scaled down)
    SDL_SetWindowIcon(window, icon);
    if (alt)
        SDL_DestroySurface(alt);
    SDL_DestroySurface(icon);
}

void ssos::flash(Frame* frame)
{
    if (!frame || !frame->window || SDL_GetKeyboardFocus() == frame->window)
        return; // (in front: nothing to ask for; X11's urgency hint would linger until the next focus, #540)
    if (SDL_FlashWindow(frame->window, SDL_FLASH_UNTIL_FOCUSED))
        frame->flashing = true;
}

void ssos::seeThrough(SDL_Window* window, bool on)
{
    if (window)
        SDL_SetWindowOpacity(window, on ? 0.55f : 1.f);
}

bool ssos::placesWindows() { return !onWayland(); }
bool ssos::followsMoves() { return !onWayland(); }

bool ssos::viewerHeldWhileMoving()
{
#if LL_WINDOWS
    return true;
#else
    return false;
#endif
}

void ssos::showOverlay(const Overlay& o)
{
#if LL_WINDOWS
    win::showOverlay(o);
#else
    if (onWayland() || !o.parent || o.shape.w < 2.f || o.shape.h < 2.f)
        return;
    if (gOverlay && gOverlayParent != o.parent)
        hideOverlay();
    int px = 0, py = 0;
    SDL_GetWindowPosition(o.parent, &px, &py);
    const int w = int(o.shape.w + 0.5f), h = int(o.shape.h + 0.5f);
    const int x = int(o.shape.x + 0.5f) - px, y = int(o.shape.y + 0.5f) - py; // (a popup is placed from its parent)
    const float k = o.scale > 0.f ? o.scale : 1.f;
    if (gOverlay && gOverlayW == w && gOverlayH == h && gOverlayDashed == o.dashed && gOverlayK == k && gOverlayR == o.radius)
    {
        SDL_SetWindowPosition(gOverlay, x, y); // (the same drawing: moved only)
        return;
    }
    if (!gOverlay)
    {
        gOverlay = SDL_CreatePopupWindow(o.parent, x, y, w, h, SDL_WINDOW_TOOLTIP | SDL_WINDOW_TRANSPARENT | SDL_WINDOW_HIDDEN);
        gOverlayParent = gOverlay ? o.parent : nullptr;
        if (!gOverlay)
            return;
    }
    else
    {
        SDL_SetWindowPosition(gOverlay, x, y);
        SDL_SetWindowSize(gOverlay, w, h);
    }
    gOverlayW      = w;
    gOverlayH      = h;
    gOverlayDashed = o.dashed;
    gOverlayK      = k;
    gOverlayR      = o.radius;
    SDL_Surface* s = SDL_GetWindowSurface(gOverlay);
    if (!s || s->w <= 0 || s->h <= 0)
        return;
    ssout::Canvas c(s->w, s->h);
    const ssout::Box b{ 1.f, 1.f, float(s->w) - 2.f, float(s->h) - 2.f };
    ssout::fillRound(c, b, o.radius * k, 0x8B5CF6u, o.dashed ? 0.12f : 0.28f);
    ssout::strokeRound(c, b, o.radius * k, 2.f * k, 0xA78BFAu, 1.f, o.dashed ? 7.f * k : 0.f, 5.f * k);
    SDL_ConvertPixels(c.w, c.h, SDL_PIXELFORMAT_ARGB8888, c.px.data(), c.w * 4, s->format, s->pixels, s->pitch);
    SDL_UpdateWindowSurface(gOverlay);
    SDL_ShowWindow(gOverlay);
#endif
}

void ssos::hideOverlay()
{
#if LL_WINDOWS
    win::hideOverlay();
#else
    if (gOverlay)
        SDL_DestroyWindow(gOverlay); // (made again for the next drag: it is shown a few times a session)
    gOverlay       = nullptr;
    gOverlayParent = nullptr;
    gOverlayW = gOverlayH = 0;
#endif
}
