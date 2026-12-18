// #703 Format (board 29, decision 28): a script's indentation made tidy by its structure, as edits the editor makes
// in one undo step (ssedit::Buffer::replaceEach). Standard C++ only, tested by scripts/check/test_lsl_model.cpp.
//
//  - Four spaces a level. LSL: a level per open '{', and one for the single statement after a control header that
//    ends its line with neither '{' nor ';' (if (...), else, for (...), while (...), do). SLua: function / do / then /
//    repeat / '{' open a level, end / until / '}' close it, else and elseif stand at their if's level.
//  - A continuation (a line inside an open '(' or '[', or, in LSL, one after a line of the same statement) keeps its
//    indentation relative to its statement's first line, never less than that line's.
//  - Strings and comments are not structure (sssyntax::tokenize finds them). A line starting inside a block comment
//    or a long string, and an LSL '#' line, keeps its leading space.
//  - Trailing spaces and tabs go (not in a string that runs past the line's end); three or more blank lines in a row
//    become two. Nothing else changes: a `case x:` line is an ordinary one, no brace moves.
//  - Unbalanced braces (SLua: blocks), or a string or block comment never closed: nothing is formatted, and the line
//    to fix is said (the first opener never closed; an extra closer's own line).
#pragma once

#include "ssnewuicodeedit.h"
#include "ssnewuicodesyntax.h"

#include <string>
#include <vector>

namespace sslsl
{
struct Formatted
{
    bool                             ok = true;
    size_t                           blockedLine = 0; // (not ok) the line to fix first, 0-based
    std::vector<ssedit::Replacement> edits;           // ascending; none when it is already formatted
};

// Lines first..last formatted (the whole text read for its structure).
Formatted format(const std::vector<std::u32string>& lines, sssyntax::Lang lang, size_t first, size_t last);
} // namespace sslsl
