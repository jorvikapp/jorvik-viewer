// #703 Own window (decision 36, boards 44 to 44c): the per-platform layer of a window out in an operating-system window
// of its own. Everything the out window asks of its platform goes through here and nowhere else: the kit header as the
// title bar (hit test, Snap layouts), minimize / maximize, square corners, the taskbar icon, the flash, following an OS
// move of it (drag back), and the see-through outline window (drag out). ssnewuiwindowout.cpp holds the windows; the rules
// are in ssnewuiwindowoutrules.h.
//
// - ssnewuiwindowos.cpp: what SDL does on every platform; X11 and Wayland (SDL's hit test, the WM's move); the macOS notes.
// - ssnewuiwindowoswin.cpp: Windows (a subclass of the OS window's procedure: WM_NCHITTEST, the modal move loop, DWM).
// A macOS port fills in the stubs marked in ssnewuiwindowos.cpp (decision 36: the system's traffic lights over the header).
#pragma once

#include "ssnewuiwindowoutrules.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct SDL_Window;
union SDL_Event;

namespace ssos
{
// One out window's link to the layer. Owned by the window (ssnewuiwindowout.cpp), never moved while adopted.
struct Frame
{
    ssout::Layout layout; // its header as laid out (framebuffer pixels), kept current by the window; the hit test reads it
    // An OS move of the window (its header dragged): the pointer in global (SDL) coordinates while it moves, and where
    // it was let go. Not called on Wayland (no global positions).
    std::function<void(float gx, float gy)> moving;
    std::function<void(float gx, float gy)> moveEnd;
    // Maximized, restored or snapped: its corners and its Maximize icon follow.
    std::function<void()> changed;

    // ---- the layer's own ----
    SDL_Window* window    = nullptr;
    bool        following = false; // an OS move is followed (X11: until the button is let go)
    bool        moved     = false;
    bool        flashing  = false;
    double      pressAt   = -1.0; // X11 / Wayland: the last press on the header (the double click)
    float       pressX = 0.f, pressY = 0.f;
};

// The window's own header becomes its title bar (it was made borderless): the hit test, and on Windows the subclass.
// False: the platform cannot (it keeps working as a plain borderless window, moved from its ⋯ row only).
bool adopt(SDL_Window* window, Frame* frame);
void forget(Frame* frame);
// Its SDL events (before the pop-out host's): presses on the header seen as hit-test events, moves, focus.
void event(Frame* frame, const SDL_Event& e);
// Once per pop-out update while frame->following (X11: has the button been let go?).
void poll(Frame* frame);

void minimize(SDL_Window* window);
void toggleMaximize(SDL_Window* window);
bool maximized(SDL_Window* window);
// Maximized or snapped now (ssout::squareCorners against its display's work area).
bool squareNow(SDL_Window* window);
// The OS's own rounding of the window (Windows 11), square or round.
void setCorners(SDL_Window* window, bool square);

// The taskbar / Alt+Tab icon: RGBA top down, straight alpha, `size` square; `small` the same at half size (or empty).
void setIcon(SDL_Window* window, const std::vector<uint8_t>& rgba, int size, const std::vector<uint8_t>& small);
// Its entry flashes until it comes to the front (Windows: the taskbar; X11: urgency; Wayland: an activation request).
void flash(Frame* frame);
// See-through while over the viewer (an OS move back).
void seeThrough(SDL_Window* window, bool on);

// What the platform allows: placing a window at a point (not Wayland: drag out's outline and spot), following an OS move
// with global positions (Windows, X11: drag back), and whether an OS move holds the viewer's frames (Windows' modal move
// loop: the outline window draws the drop's preview, the viewer cannot).
bool placesWindows();
bool followsMoves();
bool viewerHeldWhileMoving();

// The see-through, click-through outline window over everything (global SDL coordinates): a dashed outline (drag out) or a
// lit spot (drag back on Windows), with a hint pill under it where the viewer cannot draw one (`text`; Windows only).
struct Overlay
{
    SDL_Window* parent = nullptr; // the viewer's window (X11 places the outline as its popup)
    ssout::Box  shape;            // global
    float       radius = 10.f;
    bool        dashed = true;
    ssout::Box  hint;             // global; empty: none
    std::string text;
    float       scale = 1.f;      // pixels per dp
};
void showOverlay(const Overlay& o);
void hideOverlay();

#if LL_WINDOWS
namespace win
{
bool adopt(SDL_Window* window, Frame* frame);
void forget(Frame* frame);
void setCorners(SDL_Window* window, bool square);
bool showOverlay(const Overlay& o);
void hideOverlay();
} // namespace win
#endif
} // namespace ssos
