// #703 The script editor's colours (board 28b): a line cut into spans of a kind each, standard C++ only (tested by
// scripts/check/test_newui_codeedit.cpp). The words and their kinds are the classic keyword file's (LLKeywords,
// filled from LLSyntaxIdLSL: constants, controls, events, functions, types, the preprocessor's words); the rest is
// the language's own shapes, as the classic editor's delimiter tokens draw them:
//  - LSL: // to the line's end, /* ... */ (over lines), "strings" with \ escapes (over lines, as LSL allows),
//    numbers (decimal, 0x hex, floats with . and e), and with the preprocessor a # directive at a line's start.
//  - Luau: -- to the line's end, --[[ ... ]] and --[==[ ... ]==] (over lines), "..." '...' `...` strings with backslash
//    escapes (one line), [[ ... ]] long strings (over lines), numbers (decimal, 0x, 0b, _ separators, floats).
// A line's state at its end (inside a comment or a string) is carried into the next, so the view colours only the
// lines it draws, each from the state the line before ended in.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace sssyntax
{
enum class Tok : uint8_t
{
    Plain,
    Comment,
    String,
    Number,
    Control,
    Type,
    Event,
    Function,
    Constant,
    Preproc
};

enum class Lang : uint8_t
{
    LSL,
    Luau
};

struct Span
{
    size_t start = 0, len = 0;
    Tok    tok   = Tok::Plain;
};

// Where a line ends: inside nothing, a block comment, a string, or a long bracket of a level (Luau's [==[).
struct State
{
    enum Kind : uint8_t
    {
        Normal,
        BlockComment, // LSL /* or Luau --[[
        String,       // LSL "
        LongString    // Luau [[
    };
    Kind    kind  = Normal;
    uint8_t level = 0; // the long bracket's '=' count
    friend bool operator==(const State& a, const State& b) { return a.kind == b.kind && a.level == b.level; }
    friend bool operator!=(const State& a, const State& b) { return !(a == b); }
};

struct U32Hash
{
    size_t operator()(const std::u32string& s) const noexcept
    {
        size_t h = 1469598103934665603ull;
        for (const char32_t c : s)
            h = (h ^ size_t(c)) * 1099511628211ull;
        return h;
    }
};
using Words = std::unordered_map<std::u32string, Tok, U32Hash>;

inline bool wordStart(char32_t c) { return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c == U'_'; }
inline bool wordPart(char32_t c) { return wordStart(c) || (c >= U'0' && c <= U'9'); }
inline bool digit(char32_t c) { return c >= U'0' && c <= U'9'; }
inline bool hexDigit(char32_t c) { return digit(c) || (c >= U'a' && c <= U'f') || (c >= U'A' && c <= U'F'); }

namespace detail
{
inline void push(std::vector<Span>& out, size_t start, size_t end, Tok tok)
{
    if (end <= start)
        return;
    if (!out.empty() && out.back().tok == tok && out.back().start + out.back().len == start)
        out.back().len += end - start;
    else
        out.push_back(Span{ start, end - start, tok });
}

// Luau's long bracket at i ("[" then '='s then "["): its level, or -1.
inline int longOpen(const std::u32string& l, size_t i)
{
    if (i >= l.size() || l[i] != U'[')
        return -1;
    size_t j = i + 1;
    while (j < l.size() && l[j] == U'=')
        ++j;
    return (j < l.size() && l[j] == U'[') ? int(j - i - 1) : -1;
}
// The end of a long bracket of a level from i: the index after its "]==]", or npos.
inline size_t longClose(const std::u32string& l, size_t i, uint8_t level)
{
    for (; i < l.size(); ++i)
    {
        if (l[i] != U']')
            continue;
        size_t j = i + 1, n = 0;
        while (j < l.size() && l[j] == U'=')
            ++j, ++n;
        if (n == level && j < l.size() && l[j] == U']')
            return j + 1;
    }
    return std::u32string::npos;
}

// A number from i: its end.
inline size_t number(const std::u32string& l, size_t i, Lang lang)
{
    size_t j = i;
    if (l[j] == U'0' && j + 1 < l.size() && (l[j + 1] == U'x' || l[j + 1] == U'X'))
    {
        j += 2;
        while (j < l.size() && (hexDigit(l[j]) || (lang == Lang::Luau && l[j] == U'_')))
            ++j;
        return j;
    }
    if (lang == Lang::Luau && l[j] == U'0' && j + 1 < l.size() && (l[j + 1] == U'b' || l[j + 1] == U'B'))
    {
        j += 2;
        while (j < l.size() && (l[j] == U'0' || l[j] == U'1' || l[j] == U'_'))
            ++j;
        return j;
    }
    auto digits = [&]()
    {
        while (j < l.size() && (digit(l[j]) || (lang == Lang::Luau && l[j] == U'_')))
            ++j;
    };
    digits();
    if (j < l.size() && l[j] == U'.')
    {
        ++j;
        digits();
    }
    if (j < l.size() && (l[j] == U'e' || l[j] == U'E'))
    {
        size_t k = j + 1;
        if (k < l.size() && (l[k] == U'+' || l[k] == U'-'))
            ++k;
        if (k < l.size() && digit(l[k]))
        {
            j = k;
            digits();
        }
    }
    return j;
}
} // namespace detail

// The line's spans (only the coloured ones; the gaps are plain) and the state it ends in. `preproc`: the LSL
// preprocessor is on, so a '#' directive at the line's start is coloured.
inline State tokenize(const std::u32string& l, State in, Lang lang, const Words& words, std::vector<Span>& out, bool preproc = false)
{
    using detail::push;
    out.clear();
    size_t i = 0;
    State  st = in;

    // what the line before left open
    if (st.kind == State::BlockComment)
    {
        size_t end = std::u32string::npos;
        if (lang == Lang::LSL)
        {
            const size_t k = l.find(U"*/");
            end = k == std::u32string::npos ? k : k + 2;
        }
        else
            end = detail::longClose(l, 0, st.level);
        if (end == std::u32string::npos)
        {
            push(out, 0, l.size(), Tok::Comment);
            return st;
        }
        push(out, 0, end, Tok::Comment);
        i  = end;
        st = State{};
    }
    else if (st.kind == State::String)
    {
        size_t j = 0;
        while (j < l.size() && l[j] != U'"')
            j += (l[j] == U'\\' && j + 1 < l.size()) ? 2 : 1;
        if (j >= l.size())
        {
            push(out, 0, l.size(), Tok::String);
            return st;
        }
        push(out, 0, j + 1, Tok::String);
        i  = j + 1;
        st = State{};
    }
    else if (st.kind == State::LongString)
    {
        const size_t end = detail::longClose(l, 0, st.level);
        if (end == std::u32string::npos)
        {
            push(out, 0, l.size(), Tok::String);
            return st;
        }
        push(out, 0, end, Tok::String);
        i  = end;
        st = State{};
    }

    if (lang == Lang::LSL && preproc && i == 0)
    {
        size_t j = 0;
        while (j < l.size() && (l[j] == U' ' || l[j] == U'\t'))
            ++j;
        if (j < l.size() && l[j] == U'#')
        {
            size_t k = j + 1;
            while (k < l.size() && wordPart(l[k]))
                ++k;
            push(out, j, k, Tok::Preproc);
            i = k;
        }
    }

    while (i < l.size())
    {
        const char32_t c = l[i];
        // comments
        if (lang == Lang::LSL && c == U'/' && i + 1 < l.size() && l[i + 1] == U'/')
        {
            push(out, i, l.size(), Tok::Comment);
            return st;
        }
        if (lang == Lang::LSL && c == U'/' && i + 1 < l.size() && l[i + 1] == U'*')
        {
            const size_t k = l.find(U"*/", i + 2);
            if (k == std::u32string::npos)
            {
                push(out, i, l.size(), Tok::Comment);
                return State{ State::BlockComment, 0 };
            }
            push(out, i, k + 2, Tok::Comment);
            i = k + 2;
            continue;
        }
        if (lang == Lang::Luau && c == U'-' && i + 1 < l.size() && l[i + 1] == U'-')
        {
            const int level = detail::longOpen(l, i + 2);
            if (level >= 0)
            {
                const size_t start = i + 2 + size_t(level) + 2;
                const size_t end   = detail::longClose(l, start, uint8_t(level));
                if (end == std::u32string::npos)
                {
                    push(out, i, l.size(), Tok::Comment);
                    return State{ State::BlockComment, uint8_t(level) };
                }
                push(out, i, end, Tok::Comment);
                i = end;
                continue;
            }
            push(out, i, l.size(), Tok::Comment);
            return st;
        }
        // strings
        if (c == U'"' || (lang == Lang::Luau && (c == U'\'' || c == U'`')))
        {
            size_t j = i + 1;
            while (j < l.size() && l[j] != c)
                j += (l[j] == U'\\' && j + 1 < l.size()) ? 2 : 1;
            if (j >= l.size())
            {
                push(out, i, l.size(), Tok::String);
                // an LSL string goes on over the line; a Luau one ends with it (an unfinished string)
                return lang == Lang::LSL ? State{ State::String, 0 } : st;
            }
            push(out, i, j + 1, Tok::String);
            i = j + 1;
            continue;
        }
        if (lang == Lang::Luau && c == U'[')
        {
            const int level = detail::longOpen(l, i);
            if (level >= 0)
            {
                const size_t start = i + size_t(level) + 2;
                const size_t end   = detail::longClose(l, start, uint8_t(level));
                if (end == std::u32string::npos)
                {
                    push(out, i, l.size(), Tok::String);
                    return State{ State::LongString, uint8_t(level) };
                }
                push(out, i, end, Tok::String);
                i = end;
                continue;
            }
        }
        // numbers (not inside a word: x2 is a name)
        if (digit(c) || (c == U'.' && i + 1 < l.size() && digit(l[i + 1])))
        {
            const size_t end = detail::number(l, i, lang);
            push(out, i, end, Tok::Number);
            i = end;
            continue;
        }
        // words
        if (wordStart(c))
        {
            size_t j = i + 1;
            while (j < l.size() && wordPart(l[j]))
                ++j;
            // Luau: a word after '.' or ':' is a field (ll.Say is a function by its whole name)
            size_t k = j;
            if (lang == Lang::Luau)
                while (k + 1 < l.size() && (l[k] == U'.' || l[k] == U':') && wordStart(l[k + 1]))
                {
                    size_t m = k + 2;
                    while (m < l.size() && wordPart(l[m]))
                        ++m;
                    if (words.count(l.substr(i, m - i)) == 0)
                        break;
                    k = m;
                }
            const auto it = words.find(l.substr(i, k - i));
            if (it != words.end())
                push(out, i, k, it->second);
            i = it != words.end() ? k : j; // (a name not in the file is plain)
            continue;
        }
        ++i;
    }
    return st;
}
} // namespace sssyntax
