// #703 The layer editor's pure rules (decision 37, board 45b), standard headers only, tested by
// scripts/check/test_newui_layeredit.cpp (the newui-layeredit check):
//  - one layer's channels split by what the worn body shows (On your body) and the rest (Other channels, folded);
//  - the words when nothing of it shows, and the folded line's;
//  - the status line above the buttons (changes only you see, else the bake's state, as Appearance's bake line);
//  - the buttons: Save and Revert only on a change, Save as… while you may copy it, none once it is no longer worn;
//  - the tint's value; the kinds this editor takes (skin, tattoo, universal).
#pragma once

#include "ssnewuioutfitsmodel.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace sslayer
{
// A layer's channels (bake channel numbers, in bake order) split by the channels the worn body shows.
struct Split
{
    std::vector<int> onBody, other;
};
inline Split split(const std::vector<int>& channels, const std::vector<int>& bodyReads)
{
    Split s;
    for (int c : channels)
        (std::find(bodyReads.begin(), bodyReads.end(), c) != bodyReads.end() ? s.onBody : s.other).push_back(c);
    return s;
}

// The folded line's count: "9 your body does not show".
inline std::string otherCaption(size_t n) { return std::to_string(n) + " your body does not show"; }

// On your body with nothing in it says why, before anyone has to ask.
inline std::string onBodyEmpty(bool bodyFound)
{
    return bodyFound ? "Your body shows none of this layer's channels" : "No worn mesh shows your bakes";
}

// The line above the buttons: a change only you see until it is saved, else where the bake stands (`bakeState` as
// ssoutfits::bakeLine's).
inline std::string statusLine(int bakeState, bool dirty)
{
    return dirty ? std::string("Only you see these changes until you save") : ssoutfits::bakeLine(bakeState, false).text;
}

// Save and Revert only when something changed (the layer, or its name in the field), as Settings' Apply; Save as…
// while you may copy it; nothing once the layer is no longer worn.
struct Buttons
{
    bool save = false, revert = false, saveAs = false;
};
inline Buttons buttons(bool dirty, bool renamed, bool worn, bool canCopy)
{
    Buttons b;
    b.save   = worn && (dirty || renamed);
    b.revert = b.save;
    b.saveAs = worn && canCopy;
    return b;
}

// A tint's value as the field shows it: "#7A4A30".
inline std::string hex(float r, float g, float b)
{
    auto byte = [](float v) { return int(std::min(1.f, std::max(0.f, v)) * 255.f + 0.5f); };
    char buf[8];
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", byte(r), byte(g), byte(b));
    return buf;
}

// The kinds this editor takes (a wearable type's name); the rest keep the classic editor.
inline bool editable(const std::string& type) { return type == "skin" || type == "tattoo" || type == "universal"; }
} // namespace sslayer
