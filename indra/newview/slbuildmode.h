// #703 Build mode, asked of one place (decision 29): is Edit open, entering and leaving it, and what opening and closing
// it does to the tools, the selection and the camera. Classic Edit (LLFloaterTools) and the new interface's Edit window
// are two views of it; code that asks "is Edit open" asks here, never the classic floater's visibility.
#pragma once

#include <string>

class SLBuildMode
{
public:
    // Edit is open: the classic floater shows, or the new interface's Edit window is open.
    static bool isOpen();
    // Edit is open and not minimized (classic's isShown).
    static bool isShown();
    static bool isMinimized();
    // A native build window is open: the new interface's Edit window or its Land window.
    static bool nativeOpen();

    // LLToolMgr's enter / leave / toggle: opens the Edit window the routing table picks (classic or native).
    static void enter(bool verifyCanEdit);
    static void leave();
    static void toggle(bool verifyCanEdit);
    // Shows Edit's window while a build tool is in use (classic: the per-frame show in LLViewerWindow); false when the
    // native window is not the one to show. While a land tool is the current one it is the Land window that shows
    // (decision 30), and Edit's that shows for every other.
    static bool showNative();
    // Closes whichever Edit window is open (classic hideInstance("build")), which ends build mode.
    static void closeView();

    // What opening and closing Edit does beyond its view (classic LLFloaterTools::onOpen / onClose): the selections
    // held while open; on close the camera, the selection promoted to its root, Edit linked off, the cursor, the tool
    // back to the pie, the helper floaters hidden and the camera's focus on the avatar given back.
    static void begin();
    static void end();

    // The native Edit window tells build mode it opened or closed.
    static void setNativeOpen(bool open);
    // ... and the Land window (ssnewuilandtools.cpp): the land tools (select land, terraform) are one more build tool, its
    // window the other half of the workbench; the two swap when the tool changes, build mode goes on, and closing
    // either ends it. Registered as Edit's way in is.
    static void setLandOpen(bool open);
    static bool landOpen();

    // The native Edit window's way in, registered by the new interface (ssnewuiedit.cpp): whether every way into Edit opens
    // it now (the routing table), opening it on a classic tab name ("" its last), and closing it.
    struct NativeView
    {
        bool (*routes)() = nullptr;
        void (*open)(const std::string& tab) = nullptr;
        void (*close)() = nullptr;
    };
    static void setNativeView(const NativeView& view);
    // The Land window's way in, as Edit's (ssnewuilandtools.cpp), and whether the land tools open it now.
    static void setLandView(const NativeView& view);
    static bool landRoutes();
    static bool nativeRoutes();
};
