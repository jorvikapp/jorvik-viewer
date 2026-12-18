// #703 Own window, step 1: the window framework's part of the new interface's input, against one RmlUi context.
//
// The input view (ssnewui.cpp's InputView) feeds the shared context through it; a window out in an operating-system
// window of its own (rule 2.3) will feed that window's context (ssRmlUiAuxContext) through the same calls. Each call
// is exactly the framework or RmlUi call it names, so callers keep their own order and early returns; the few that do
// more say so. Pointer positions for the framework are UI units from the bottom left (LLView's); for RmlUi, pixels of
// the context from its top left.
#pragma once

#include "ssnewuiwindow.h"
#include "ssnewuiwindowinputrules.h"
#include "lltooltip.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Input.h>

class SSNewUIWindowInput
{
public:
    SSNewUIWindowInput(SSNewUIWindows& windows, Rml::Context* context) : mWindows(windows), mContext(context) {}

    SSNewUIWindows& windows() const { return mWindows; }
    Rml::Context*   context() const { return mContext; }

    // ---- which window, which one is active ----
    bool           ownsDocument(const Rml::ElementDocument* doc) const { return mWindows.ownsDocument(doc); }
    SSNewUIWindow* windowOf(const Rml::Element* e) const { return mWindows.windowOf(e); }
    SSNewUIWindow* activeWindow() const { return mWindows.activeWindow(); }
    void           deactivate() { mWindows.deactivate(); }
    void           focus(Rml::Element* hover) { mWindows.focus(hover); } // raise / activate only: never a move or a drag
    // The active window's context menu closes (a right press off it).
    void closeActiveMenu()
    {
        if (SSNewUIWindow* a = mWindows.activeWindow())
            a->closeMenu();
    }

    // ---- a frame's drag (move, resize, an item dragged out) ----
    bool dragging() const { return mWindows.dragging(); }
    void dragMove(S32 x, S32 y) { mWindows.mouseMove(x, y); }
    // The left release: the drag running ends there. True when one ran.
    bool dragEnd(S32 x, S32 y)
    {
        const bool dragged = mWindows.dragging();
        if (dragged)
            mWindows.mouseUp(x, y);
        return dragged;
    }
    bool cancelDrag() { return mWindows.cancelDrag(); }
    // The mouse capture lost: a move or resize goes back where it was; an item dragged out ends where the pointer was
    // last (the drag tool took the mouse).
    void captureLost(S32 lastX, S32 lastY)
    {
        if (mWindows.dragging() && !mWindows.cancelDrag())
            mWindows.mouseUp(lastX, lastY);
    }
    bool takeDoubleClick() { return mWindows.takeDoubleClick(); }
    // A left press over `hover`: true when it is a window's and its frame took it (move, resize, ⋯, ✕); then RmlUi
    // never gets the press.
    bool framePress(Rml::Element* hover, S32 x, S32 y, MASK mask, bool doubleClick)
    {
        return mWindows.windowOf(hover) && mWindows.mouseDown(hover, x, y, mask, doubleClick);
    }

    // ---- RmlUi, this context ----
    static int modifiers(MASK mask)
    {
        int m = 0;
        if (mask & MASK_CONTROL)
            m |= Rml::Input::KM_CTRL;
        if (mask & MASK_SHIFT)
            m |= Rml::Input::KM_SHIFT;
        if (mask & MASK_ALT)
            m |= Rml::Input::KM_ALT;
        return m;
    }
    Rml::Element* hover() const { return mContext->GetHoverElement(); }
    void pointerMove(int px, int py, MASK mask) { mContext->ProcessMouseMove(px, py, modifiers(mask)); }
    void button(int button, bool down, MASK mask)
    {
        if (down)
            mContext->ProcessMouseButtonDown(button, modifiers(mask));
        else
            mContext->ProcessMouseButtonUp(button, modifiers(mask));
    }
    void wheel(float clicks) { mContext->ProcessMouseWheel(clicks, 0); }
    void keyDown(Rml::Input::KeyIdentifier key, MASK mask) { mContext->ProcessKeyDown(key, modifiers(mask)); }
    void text(Rml::Character c) { mContext->ProcessTextInput(c); }
    void text(char c) { mContext->ProcessTextInput(c); } // (a line break typed by the view: Shift+Enter)

    // ---- what rests on, drops on or types into a window ----
    // The tooltip for `hover`: a window's own (the script editor's words), else the nearest title attribute. True
    // when one shows.
    bool toolTip(Rml::Element* hover, MASK mask)
    {
        if (mWindows.overlayToolTip(hover, mask))
            return true;
        for (Rml::Element* e = hover; e; e = e->GetParentNode())
        {
            if (!e->GetAttribute<Rml::String>("tipw", "").empty())
                return true; // (its tip card shows instead: SSNewUIWindows' syncKitTip)
            const Rml::String text = e->GetAttribute<Rml::String>("title", "");
            if (!text.empty())
            {
                LLToolTipMgr::instance().show(text);
                return true;
            }
        }
        return false;
    }
    // An item of the classic drag tool over `hover`: only its window may take it (`accept` stays as the caller set it
    // off the windows).
    void inventoryDrop(Rml::Element* hover, MASK mask, bool drop, EDragAndDropType type, void* cargo, EAcceptance* accept,
                       std::string& tooltip)
    {
        if (SSNewUIWindow* window = mWindows.windowOf(hover))
            window->inventoryDropAt(hover, mask, drop, type, cargo, accept, tooltip);
    }
    // A key in a typing field: its window's own first (Enter sends, Tab completes ...). True when taken.
    bool windowFieldKey(KEY key, MASK mask, Rml::Element* field) { return mWindows.handleKey(key, mask, field); }
    bool fieldReturn(Rml::Element* field, MASK mask) { return mWindows.handleReturn(field, mask); }
    // A character typed into `field`: its window's open menu closes first (final review I2).
    void typing(Rml::Element* field)
    {
        if (SSNewUIWindow* w = mWindows.windowOf(field); w && w->menuOpen())
            w->closeMenu();
    }

private:
    SSNewUIWindows& mWindows;
    Rml::Context*   mContext;
};
