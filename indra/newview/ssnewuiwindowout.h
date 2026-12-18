// #703 Own window (rule 2.3, plan step 3): a framework window (ssnewuiwindow.h) out in an operating-system window of
// its own. As the native-only windows do it (ssnativewindows.cpp, #1013): LLFloaterPopout carries a chromeless floater
// (the carrier) into the OS window; the carrier's input view feeds the window's own RmlUi context (ssRmlUiAuxContext)
// through the window input adapter (ssnewuiwindowinput.h), and LLFloaterPopout::sWindowsRender draws that context there.
// The framework moves the window's document and model between the contexts (SSNewUIWindows::moveOut / moveBack); this
// file owns the carriers and their slots (ssrmluiauxslots.h, shared with the native-only windows).
//
// Every change happens in LLFloaterPopout::update (sWindowsUpdate): outside event propagation, root traversal and draw.
#pragma once

#include "stdtypes.h"
#include "llkeyboard.h" // KEY, MASK

class LLFocusableElement;
class SSNewUIWindow;
namespace Rml
{
class Element;
}

namespace ssnewuiout
{
// Pop-out windows work now and a slot is free.
bool available();
// `w` goes out at the next pop-out update (`restore`: into the OS place saved for it). False when it cannot.
bool request(SSNewUIWindow* w, bool restore);
// `w` comes back at the next pop-out update (its carrier docks); nothing when it is neither out nor waiting.
void requestBack(SSNewUIWindow* w);
// `w` closes (its × , Esc, the interface stopping): its carrier goes at the next updates; it is never touched again.
void closed(SSNewUIWindow* w);
// `w` (closed, out) is destroyed now: its context goes first, its document and model in it.
void release(SSNewUIWindow* w);
// A carrier's input view has the keyboard (a field of a window out in its own types).
bool ownsKeyboard(const LLFocusableElement* focus);
// Pop-out windows work now (the Vulkan interface layer runs).
bool usable();
// decision 36: the out window's header's Minimize and Maximize (Restore while maximized), as its OS window's.
void minimize(SSNewUIWindow* w);
void toggleMaximize(SSNewUIWindow* w);
// decision 36 (board 44c): a new message for the viewer's IM flash (`setting`, Notification<Type>FlashTaskbar): while a
// Chat window is out, its taskbar entry flashes instead of the viewer's, until it comes to the front. False: no Chat window
// is out (the viewer's entry flashes as before).
bool flashChat(const char* setting);
// decision 36 (board 44): a header drag past the viewer's edge, the pointer at (`px`, `py`) dp in the viewer (past its
// edge), `w` grabbed at (`grabX`, `grabY`) dp from its top left: the outline of the OS window it will get, under the
// pointer (false: the platform places its windows itself, Wayland: none); hidden again; let go: out there, at its size.
bool outlineAt(SSNewUIWindow* w, float px, float py, float grabX, float grabY);
void hideOutline();
bool goOutAt(SSNewUIWindow* w, float px, float py, float grabX, float grabY);
// A Ctrl / Alt key while the carrier holding the keyboard types (before the viewer's menus): the window's command keys,
// then the field's editing keys (as SSNewUI::handleFieldCommandKey in the viewer). True when taken.
bool commandKey(KEY key, MASK mask);
// The field with the caret in `w`'s own context (out), or null.
Rml::Element* focusedField(SSNewUIWindow* w);
// `w`'s carrier takes the keyboard (its window focused a field of its own).
void adoptField(SSNewUIWindow* w);
// `field` (in an out window's context: the window's own, one shown in it, a question it asked) focused, and that
// window's carrier takes the keyboard (SSNewUI::takeKeyboard for a field not in the shared context). True when it has it.
bool takeKeyboard(Rml::Element* field);
// `field` has the caret and its carrier the keyboard.
bool hasKeyboard(const Rml::Element* field);
} // namespace ssnewuiout
