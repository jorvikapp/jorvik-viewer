// #703 Where the keyboard goes after a press, and what a typing field does with a key its window did not take: the
// rules the new interface's input view (ssnewui.cpp) and a window out in its own operating-system window share
// (ssnewuiwindowinput.h). Std only, so scripts/check/test_newui_window_layout.cpp tests the same code.
#pragma once

namespace sswininput
{
// A left press over the new interface, once RmlUi has it: the keyboard
enum class PressKeyboard
{
    Take,     // a text field has the focus now: the view takes the keyboard (and the window's text input)
    ToWindow, // a window's control, not a field: no view holds it, keys go to the active window
    ToWorld,  // the view held it, nothing of it types or is open any more: back to the world
    Keep,     // as it was (the command surface, the place field or a Menu page still takes keys)
};

// `field`: a field has the RmlUi focus after the press; `overWindow`: the press was in a window; `surfaceOpen`: the
// command surface is open; `viewHasKeyboard`: the input view held the keyboard before; `placeOpen`, `menuPage`: the
// place field or a Menu page is open (they take keys without a field).
inline PressKeyboard afterPress(bool field, bool overWindow, bool surfaceOpen, bool viewHasKeyboard, bool placeOpen, bool menuPage)
{
    if (field)
        return PressKeyboard::Take;
    if (overWindow && !surfaceOpen)
        return PressKeyboard::ToWindow;
    if (viewHasKeyboard && !surfaceOpen && !placeOpen && !menuPage)
        return PressKeyboard::ToWorld;
    return PressKeyboard::Keep;
}

// A key in a typing field that neither its window nor anything before took
enum class FieldKey
{
    Leave,   // Esc: the field lets go, and its window with it (rule 2.7)
    Return,  // Enter: the window's onReturn
    Tab,     // Tab / Shift+Tab: RmlUi's focus walk
    Forward, // the field's own editing keys
};

inline FieldKey fieldKey(bool escape, bool enter, bool tab, bool ctrlOrAlt)
{
    if (escape)
        return FieldKey::Leave;
    if (enter)
        return FieldKey::Return;
    if (tab && !ctrlOrAlt)
        return FieldKey::Tab;
    return FieldKey::Forward;
}
} // namespace sswininput
