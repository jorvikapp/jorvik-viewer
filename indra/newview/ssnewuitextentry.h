// #1072 A new-interface text field as a target of the viewer's own text entry.
//
// The VR on-screen keyboard and VR dictation type into the focused text control: a classic LLUICtrl
// that accepts text. A text field of the new interface (RmlUi) is behind an input view instead (an
// LLView that holds the keyboard focus while one of its documents' fields has the RmlUi focus; its
// handleUnicodeChar / handleKey type into that field). Those views implement this, so both paths
// find the field, read its text and place themselves by it.
#pragma once

#include "llrect.h"

#include <string>

namespace Rml
{
class Element;
}

class SSNewUITextEntry
{
public:
    // A text field of this view's documents has the RmlUi focus and takes typed text now.
    virtual bool textEntryFocused() const = 0;
    // That field's text (UTF-8; empty without one or for a field that has no value, the code editor).
    virtual std::string textEntryValue() const = 0;
    // That field's rect in screen (root view) coordinates; empty when it is not on the viewer's layer
    // (a pop-out window's field).
    virtual LLRect textEntryScreenRect() const = 0;
    // Empties that field (dictation replaces what it holds; then the text arrives as typed input).
    virtual void textEntryClear() = 0;

protected:
    ~SSNewUITextEntry() = default;
};

namespace ssnewuitext
{
// The value of an <input> / <textarea> (empty for anything else).
std::string fieldValue(const Rml::Element* field);
// Empties an <input> / <textarea> (true: it was one).
bool clearField(Rml::Element* field);
// The field's border box in root view coordinates (bottom-left origin), from its context's pixels at
// `density` framebuffer pixels per UI unit; empty for no field or no density.
LLRect fieldScreenRect(const Rml::Element* field, float density);
} // namespace ssnewuitext
