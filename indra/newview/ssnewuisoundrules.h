// Which press or click in the new interface (every RmlUi document: the windows, the bars, Photo Studio) plays which of
// classic's UI sounds, the ones Settings > Sounds sets: a control clicks on its press (UISndClick, classic's buttons,
// sliders and list rows), a menu row plays the release when picked (UISndClickRelease, classic's menus). Silent: text
// fields, greyed controls (classic's disabled buttons are), and a window's own surfaces, whose handlers close menus or
// start drags. Std-only: scripts/check/test_newui_sounds.cpp tests it (newui-sounds).
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace ssuisound
{
enum class Sound { None, Click, Release };

// One element from the one pressed up to the document: its tag, its input type, its classes, whether it has an event
// handler of its own (data-event-click / mousedown / mouseup / dblclick), whether it is disabled.
struct Node
{
    std::string tag, type, classes;
    bool        handler = false, disabled = false;
};

inline bool hasClass(std::string_view classes, std::string_view name)
{
    size_t at = 0;
    while (at < classes.size())
    {
        const size_t end = classes.find(' ', at);
        const std::string_view word = classes.substr(at, end == std::string_view::npos ? std::string_view::npos : end - at);
        if (word == name)
            return true;
        if (end == std::string_view::npos)
            break;
        at = end + 1;
    }
    return false;
}

inline bool typingField(const Node& n)
{
    if (n.tag == "textarea")
        return true;
    return n.tag == "input" && (n.type.empty() || n.type == "text" || n.type == "password" || n.type == "search" || n.type == "number");
}

// A window's own surfaces: a handler there is the window's (close a menu, start a drag), not a control's.
inline bool surface(const Node& n)
{
    for (const char* name : { "wbody", "wframe", "viewport", "scrim", "pvbody", "pvwave", "field" })
        if (hasClass(n.classes, name))
            return true;
    return false;
}

inline bool control(const Node& n)
{
    if (n.tag == "button" || n.tag == "select")
        return true;
    if (n.tag == "input" && !typingField(n))
        return true;
    return n.handler || hasClass(n.classes, "wbtn"); // (a window's own buttons: the header's, handled by its controller)
}

inline bool greyed(const Node& n) { return n.disabled || hasClass(n.classes, "off") || hasClass(n.classes, "dis"); }

// The control a press or click lands on (index into the chain), -1 none; `quiet` when it, or anything between it and
// the element pressed, is greyed, or the press is in a text field.
inline int target(const std::vector<Node>& chain, bool& quiet)
{
    quiet = !chain.empty() && typingField(chain.front());
    for (size_t i = 0; i < chain.size(); ++i)
    {
        if (greyed(chain[i]))
            quiet = true;
        if (control(chain[i]))
            return surface(chain[i]) ? -1 : int(i);
    }
    return -1;
}

inline bool menuRow(const Node& n) { return hasClass(n.classes, "opt"); }

// The sound a press (mousedown) plays.
inline Sound onPress(const std::vector<Node>& chain)
{
    bool quiet = false;
    const int at = target(chain, quiet);
    if (at < 0 || quiet || menuRow(chain[size_t(at)]))
        return Sound::None;
    return Sound::Click;
}

// The sound a click plays: a menu row's pick; everything else sounded on its press.
inline Sound onClick(const std::vector<Node>& chain)
{
    bool quiet = false;
    const int at = target(chain, quiet);
    if (at < 0 || quiet || !menuRow(chain[size_t(at)]) || hasClass(chain[size_t(at)].classes, "head"))
        return Sound::None;
    return Sound::Release;
}
} // namespace ssuisound
