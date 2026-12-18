// #703 The script editor's words (board 28b): the classic keyword file's names and their kinds, for the colours
// (sssyntax::Words) and for completion and hover help (each name's arguments, return type and one line of help).
// Read from the same files the classic editor reads (LLSyntaxIdLSL: the region's LSL syntax, fetched when the region
// changes; LLSyntaxLua: the viewer's SLua file), built again when the region's file changes.
#pragma once

#include "ssnewuicodesyntax.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sswords
{
struct Entry
{
    std::string   name;
    sssyntax::Tok tok = sssyntax::Tok::Plain;
    std::string   ret;        // a function's return type ("" none)
    std::string   args;       // "integer channel, string name" (functions and events)
    std::string   value;      // a constant's type and value ("integer = 0")
    std::string   tip;        // the file's tooltip (its first line is the help shown)
    std::string   sleep;      // a function's delay, seconds ("" none)
    bool          deprecated = false, god = false;
};

struct Set
{
    sssyntax::Words    words;
    std::vector<Entry> entries; // sorted by name
    const Entry* find(const std::string& name) const;
    // the names starting with `prefix` (case kept, as LSL is), at most `most`, functions and constants before the rest
    std::vector<const Entry*> starting(const std::string& prefix, size_t most) const;
};

// The help a word shows when pointed at (LLKeywords::processTokensGroup's tooltip, without the energy line): a
// function's "return name(args);" and its delay, an event's "name(args)", a constant's type and value, then the help.
std::string tooltip(const Entry& e);
// The first line of a word's help (the completion list's).
std::string firstLine(const std::string& tip);
// A letter of a word of the language: ASCII letters, digits, '_' ('.' joins SLua's library names: ll.Say).
inline bool wordLetter(char32_t c, bool luau)
{
    return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || (c >= U'0' && c <= U'9') || c == U'_' || (luau && c == U'.');
}

// The words of LSL or of SLua now (the region's file once it arrived), and a number that moves when they change.
const Set& words(sssyntax::Lang lang);
uint64_t   version();
} // namespace sswords
