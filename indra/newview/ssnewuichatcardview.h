// #265 Where the Chat panel's animated image cards are in its document (SSNewUIWindowDocs::kChatRml: #history, the
// view; #msgs, one .msg row per line with its line-index; a card's picture .chatcard .photo). RmlUi only: the viewer's
// Chat panel (ssnewuichat.cpp) and the RmlUi lab use this one copy.
#pragma once

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Context.h>

#include <cstddef>
#include <string>
#include <vector>

namespace sschatcards
{
struct CardInView
{
    int           line  = -1;      // the line's index (its row's line-index)
    Rml::Element* photo = nullptr; // its picture
};

// The cards whose picture is in the log's view at the last layout, the newest first, of the lines `wanted(line)` takes;
// at most `most`. None while the log is hidden (another view, the window hidden) or not laid out.
template <class Wanted> std::vector<CardInView> cardsInView(Rml::ElementDocument* doc, size_t most, Wanted wanted)
{
    std::vector<CardInView> out;
    Rml::Element* history = doc ? doc->GetElementById("history") : nullptr;
    Rml::Element* msgs    = doc ? doc->GetElementById("msgs") : nullptr;
    if (!history || !msgs || !history->IsVisible(true) || history->GetClientHeight() <= 0.f)
        return out;
    const float top = history->GetAbsoluteTop() + history->GetClientTop(), bottom = top + history->GetClientHeight();
    for (int i = msgs->GetNumChildren() - 1; i >= 0 && out.size() < most; --i) // (the data-for's rows, in order)
    {
        Rml::Element* row = msgs->GetChild(i);
        if (!row || !row->IsClassSet("msg"))
            continue;
        const int line = row->GetAttribute<int>("line-index", -1);
        if (line < 0 || !wanted(line))
            continue;
        Rml::Element* photo = row->QuerySelector(".chatcard .photo");
        if (!photo || !photo->IsVisible(true))
            continue;
        const float y = photo->GetAbsoluteTop(), h = photo->GetOffsetHeight();
        if (h <= 0.f || y >= bottom || y + h <= top)
            continue; // scrolled out of the log's view
        out.push_back({ line, photo });
    }
    return out;
}

// The line whose card the pointer is on in `doc` (-1: none, or the pointer is over another document).
inline int hoveredCardLine(Rml::ElementDocument* doc)
{
    Rml::Element* hover = doc && doc->GetContext() ? doc->GetContext()->GetHoverElement() : nullptr;
    if (!hover || hover->GetOwnerDocument() != doc)
        return -1;
    for (Rml::Element* e = hover; e && e != doc; e = e->GetParentNode())
        if (e->IsClassSet("chatcard"))
        {
            for (Rml::Element* row = e->GetParentNode(); row && row != doc; row = row->GetParentNode())
                if (row->IsClassSet("msg"))
                    return row->GetAttribute<int>("line-index", -1);
            return -1;
        }
    return -1;
}

// A card's picture as its .photo decorator says it ("none" without one); `aspect` as the line writes it.
inline std::string photoDecorator(const std::string& source, const std::string& aspect)
{
    return source.empty() ? std::string("none") : "llphoto('" + source + "' " + aspect + ")";
}

// A card's frame shown on its picture element at once, without the lines' data model (its decorator view compares
// with the element later and finds it equal when the line says the same).
inline void showCardPicture(Rml::Element* photo, const std::string& decorator)
{
    if (photo)
        photo->SetProperty("decorator", decorator);
}
} // namespace sschatcards
