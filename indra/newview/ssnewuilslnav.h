// #703 The script window's moving around its names (board 29, decision 28): go to definition (Ctrl+click, F12),
// back and forward (Alt+Left, Alt+Right), and later the uses of a name and rename. Standard C++ only, on the script
// model (ssnewuilsl.h), tested by scripts/check/test_lsl_model.cpp.
#pragma once

#include "ssnewuilsl.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sslsl
{
enum class Target : uint8_t
{
    None,     // nothing at the place
    Declared, // the script's own name: its declaration's range
    Builtin   // a name of the language (a built-in, an event's name): its help
};
// What the name at p goes to: the declaration of the script's own name (on the declaration itself: itself), or the
// language's name (`builtin` its name).
Target definitionAt(const Model& m, ssedit::Pos p, Range& decl, std::string& builtin);

// The places on a line a Ctrl+click follows: the uses of the script's own names that have a declaration (not the
// declarations, not the language's names), in the line's order.
std::vector<Range> followable(const Model& m, size_t line);

// The places of the script's own name at p (not a built-in or an event's): its declaration and its uses in the
// text's order, `on` the one holding p. False when there is none or it stands in one place only.
bool usesOf(const Model& m, ssedit::Pos p, std::vector<Range>& out, int& on);

// Rename (F2): what is renamed, and why a new name is refused (in words by the window).
enum class Refusal : uint8_t
{
    None,         // nothing refuses it (renameTarget: nothing there)
    Language,     // the name at the caret is the language's (a built-in, an event's, default)
    Taken,        // a name already declared where the new one would be seen
    LanguageName, // a name of the language (the keyword file's)
    Keyword,      // a word of the language (integer, if, state, ...)
    NotAName,     // not [A-Za-z_][A-Za-z0-9_]*
    Empty
};
// The script's own symbol at p, -1 with why (Language, or None when there is nothing to rename).
int renameTarget(const Model& m, ssedit::Pos p, Refusal& why);
// Whether symbol s may be called `name`: refused when it is empty, not a name, a word or a name of the language, or
// when a name of that spelling is in reach at s's declaration or any of its uses, or a use of one lies where s is in
// reach (it would be caught). Its own name is fine.
Refusal renameCheck(const Model& m, const Builtins& b, int s, std::u32string_view name);
// s's declaration and uses, in the text's order.
std::vector<Range> renameRanges(const Model& m, int s);
// integer float string key vector rotation quaternion list if else for do while jump return state default print
bool isKeyword(std::u32string_view w);

// Where the caret was before each jump (go to definition, the outline, Go to line): back and forward. The window's
// own, never saved.
class History
{
public:
    static constexpr size_t kMost = 50;
    // a jump from `from`: the places forward are dropped, the oldest past kMost too
    void jumped(ssedit::Pos from);
    bool back(ssedit::Pos current, ssedit::Pos& to);
    bool forward(ssedit::Pos current, ssedit::Pos& to);

private:
    std::vector<ssedit::Pos> mBack, mForward;
};
} // namespace sslsl
