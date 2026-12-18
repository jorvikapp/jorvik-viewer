// #703 A window's icon (board 43; decision 26 as amended 2026-12-13: every window shows its icon before its title).
// One lookup for the header's icon and Own window's taskbar icon (ssnewuiwindowout.cpp).
#pragma once

#include "ssnewuiicons.h"
#include "ssnewuiwindowroute.h"

#include <cctype>
#include <string>

namespace sswinicon
{
// The icon a window's document draws in its own header (a .wtic rule with an llimage in its style), else "".
inline std::string ofDocument(const std::string& rml)
{
    for (size_t at = rml.find(".wtic"); at != std::string::npos; at = rml.find(".wtic", at + 5))
    {
        const char next = at + 5 < rml.size() ? rml[at + 5] : ' ';
        if (std::isalnum((unsigned char)next) || next == '-' || next == '_')
            continue; // (another class: .wtick)
        const size_t end = rml.find('}', at), img = rml.find("llimage(", at);
        if (img != std::string::npos && img < end)
        {
            const size_t b = img + 8, e = rml.find_first_of(" )", b);
            if (e != std::string::npos && e > b)
                return rml.substr(b, e - b);
        }
    }
    return std::string();
}

// The icon of a window of `kind` drawn from `rml`: its document's own, else the classic window's it stands for
// (ssroute's panel -> ssicons), else its kind's own row in the set, else "".
inline std::string of(const std::string& rml, const std::string& kind)
{
    std::string own = ofDocument(rml);
    if (!own.empty())
        return own;
    for (const ssroute::Panel& p : ssroute::kPanels)
        if (kind == p.kind)
            if (const char* t = ssicons::forWindow(p.classic); t && *t)
                return t;
    const char* k = ssicons::forWindow(kind.c_str());
    return k ? k : "";
}
} // namespace sswinicon
