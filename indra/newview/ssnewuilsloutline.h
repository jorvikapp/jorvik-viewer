// #703 The outline (board 29, decision 28): the path to the caret shown in the script window's header, and the list
// behind it, Go to a name (Ctrl+Shift+O). Built on Model::outline(). Standard C++ only, tested by
// scripts/check/test_lsl_model.cpp.
#pragma once

#include "ssnewuilsl.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sslsl
{
// Where p is: {state, event}, {state} between its events, {function}; empty outside every body.
std::vector<std::string> pathAt(const std::vector<OutlineItem>& items, ssedit::Pos p);

struct OutlineRow
{
    enum class Kind : uint8_t
    {
        Globals, // the headings
        Functions,
        States,
        Global,
        Function,
        State,
        Event
    } kind = Kind::Global;
    std::string name;
    std::string type; // a global's, a function's return ("" none)
    std::string in;   // an event's state
    size_t      line = 0;
    ssedit::Pos at; // the declaration's name
};

// Empty query: the headings (an empty section left out) each with its rows, events after their state, in the text's
// order. Otherwise the names containing the query (ASCII case folded), no headings.
std::vector<OutlineRow> outlineRows(const std::vector<OutlineItem>& items, std::string_view query);
} // namespace sslsl
