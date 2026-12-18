// #703 The color picker in the new interface (proposal 35, boards 42 and 42b): the viewer side's door. A new window asks
// for it with what is colored (the header's title and status), the color it has (and its opacity where it has one) and
// how to show, put back and keep a color: Edit for the faces' tints and the light color, the Group window for the name
// tag color, Settings for its color rows. The picker never touches what asked itself. It replaces classic's color picker
// (LLFloaterColorPicker) for those windows; while it cannot open, the caller opens classic's as before.
#pragma once

#include "ssnewuicolorpickerrules.h"

#include "v4color.h"

#include <functional>
#include <string>

struct SSColorPickRequest
{
    std::string owner;            // the asking window's key: the picker closes with it, opens beside it
    std::string title, subject;   // "Base color tint", "Headboard, faces 2, 4"
    LLColor4    current;          // the color it has (its alpha kept as it is: the opacity is below)
    bool        hasOpacity = false; // Opacity shows (rule 2.10: only when the opener's color has one)
    float       opacity    = 1.f;   // 0..1
    bool        faces      = false; // the color goes on faces: shown on them while picking
    // A color shown before Choose (Preview, classic's ApplyColorImmediately) and the old one put back (Cancel, Esc).
    std::function<void(const LLColor4& color, float opacity)> preview;
    std::function<void()>                                     revert;
    // Choose: the color kept.
    std::function<void(const LLColor4& color, float opacity)> choose;
    // What it was asked for still holds (else the picker goes without touching it).
    std::function<bool()> valid;
    // The picker's window could not open: classic's picker instead.
    std::function<void()> fallback;
};

// The native picker can open now (the new interface's windows run and the routing table lets it).
bool ssNewUIColorPickerOn();
// Opens the picker for `request` (one picker: a new request replaces the one open, which puts its color back first).
// False when it cannot open: the caller opens classic's picker.
bool ssNewUIOpenColorPicker(SSColorPickRequest request);
// The window `owner` closes: the picker it asked for goes too, putting the old color back when it previewed one.
void ssNewUICloseColorPicker(const std::string& owner);
// Pick from world's eyedropper (LLToolPipette) tells every listener; only the new window that turned it on takes it.
const void*& ssNewUIPipetteOwner();
