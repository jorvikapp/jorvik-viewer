// #703 The script window's two kinds of problem (board 29, decision 28): the check's (while typing) and the last
// save's (the compile's). Standard C++ only, tested by scripts/check/test_newui_codeedit.cpp.
//  - Where both mark a line, the save's is shown.
//  - The line being typed waits: a check's problem on the caret's line is not marked until the caret leaves the line
//    or typing has rested kHoldTyping seconds. Only the last edited line waits: a line the caret moved to keeps its
//    mark.
#pragma once

#include "ssnewuicodepaint.h"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace ssmarks
{
constexpr double kHoldTyping = 2.0; // seconds of rest before the line being typed is marked

// The line whose check marks wait: the caret's line when it is the last edited one and typing rested under
// kHoldTyping, else -1.
inline long heldLine(size_t caretLine, long lastEditLine, double sinceEdit)
{
    return lastEditLine >= 0 && size_t(lastEditLine) == caretLine && sinceEdit < kHoldTyping ? lastEditLine : -1;
}

// What is shown: all the save's, and the check's on a line the save's does not mark and that is not held; in the
// text's order (line, then column).
inline std::vector<sscodepaint::Problem> merge(const std::vector<sscodepaint::Problem>& save,
                                               const std::vector<sscodepaint::Problem>& check, long held)
{
    std::vector<sscodepaint::Problem> all = save;
    for (const sscodepaint::Problem& p : check)
    {
        if (held >= 0 && p.line == size_t(held))
            continue;
        if (std::none_of(save.begin(), save.end(), [&p](const sscodepaint::Problem& s) { return s.line == p.line; }))
            all.push_back(p);
    }
    std::stable_sort(all.begin(), all.end(), [](const sscodepaint::Problem& a, const sscodepaint::Problem& b) {
        return a.line < b.line || (a.line == b.line && a.col < b.col);
    });
    return all;
}

// The footer's count of each kind: the check's (while typing) and the save's (the loose ones, with no line, are the
// save's too).
struct Counts
{
    size_t typing = 0, save = 0;
};
inline Counts count(const std::vector<sscodepaint::Problem>& shown, size_t loose)
{
    Counts c;
    for (const sscodepaint::Problem& p : shown)
        ++(p.check ? c.typing : c.save);
    c.save += loose;
    return c;
}
} // namespace ssmarks
