// #703 The LSL model's tokenizer (checks while typing): the script's lines split into the words, numbers, strings
// and operators the parser reads, each with its place in the editor's columns (char32 units; a tab is one column).
// Comments are dropped. As in the server's lexer, a string may run over lines (one token, its text with the line
// breaks), L"..." is a string, and a character that starts no token (a no-break space, a byte order mark, a stray
// '\\' or '$') is dropped. An unclosed string or block comment is one Bad token at its start (its first letters); the
// rest of the text after it is inside it.
#pragma once
#include "ssnewuicodeedit.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sslsl
{
enum class T : uint8_t
{
    Ident,
    Int,
    Float,
    Str,
    KwType,
    KwIf,
    KwElse,
    KwFor,
    KwDo,
    KwWhile,
    KwJump,
    KwReturn,
    KwState,
    KwDefault,
    Op,
    End,
    Bad
};

struct Token
{
    T              t = T::End;
    std::u32string text; // the letters as written (an operator's letters for Op)
    ssedit::Pos    a, b; // b is one past the last letter
};

namespace lexdetail
{
inline bool letter(char32_t c) { return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c == U'_'; }
inline bool digit(char32_t c) { return c >= U'0' && c <= U'9'; }
inline bool hexDigit(char32_t c) { return digit(c) || (c >= U'a' && c <= U'f') || (c >= U'A' && c <= U'F'); }

inline T wordKind(std::u32string_view w)
{
    struct K
    {
        std::u32string_view w;
        T                   t;
    };
    static const K kinds[] = { { U"integer", T::KwType }, { U"float", T::KwType },   { U"string", T::KwType },
                               { U"key", T::KwType },     { U"vector", T::KwType },  { U"rotation", T::KwType },
                               { U"quaternion", T::KwType }, { U"list", T::KwType }, { U"if", T::KwIf },
                               { U"else", T::KwElse },    { U"for", T::KwFor },      { U"do", T::KwDo },
                               { U"while", T::KwWhile },  { U"jump", T::KwJump },    { U"return", T::KwReturn },
                               { U"state", T::KwState },  { U"default", T::KwDefault } };
    for (const K& k : kinds)
        if (k.w == w) return k.t;
    return T::Ident;
}
} // namespace lexdetail

inline std::vector<Token> lex(const std::vector<std::u32string>& lines)
{
    using namespace lexdetail;
    static const std::u32string_view ops2[] = { U"++", U"--", U"+=", U"-=", U"*=", U"/=", U"%=", U"==", U"!=",
                                                U"<=", U">=", U"&&", U"||", U"<<", U">>" };
    static const std::u32string_view ops1 = U"+-*/%=<>!~&|^(){}[],;.@";
    std::vector<Token> out;
    auto at = [&](size_t l, size_t c) -> char32_t { return c < lines[l].size() ? lines[l][c] : U'\0'; };
    auto add = [&](T t, size_t l, size_t c0, size_t c1) {
        out.push_back(Token{ t, lines[l].substr(c0, c1 - c0), ssedit::Pos{ l, c0 }, ssedit::Pos{ l, c1 } });
    };
    size_t l = 0, c = 0;
    while (l < lines.size())
    {
        const std::u32string& s = lines[l];
        if (c >= s.size())
        {
            ++l;
            c = 0;
            continue;
        }
        {
            char32_t ch = s[c];
            if (ch == U' ' || ch == U'\t' || ch == U'\r' || ch == U'\f' || ch == U'\v')
            {
                ++c;
                continue;
            }
            if (ch == U'/' && at(l, c + 1) == U'/')
            {
                c = s.size();
                continue;
            }
            if (ch == U'/' && at(l, c + 1) == U'*')
            {
                // to the first "*/", over lines; unclosed: one Bad token and nothing after
                size_t sl = l, sc = c, cl = l, cc = c + 2;
                bool closed = false;
                while (cl < lines.size() && !closed)
                {
                    size_t p = lines[cl].find(U"*/", cc);
                    if (p != std::u32string::npos)
                    {
                        closed = true;
                        cc = p + 2;
                        break;
                    }
                    ++cl;
                    cc = 0;
                }
                if (!closed)
                {
                    out.push_back(Token{ T::Bad, U"/*", ssedit::Pos{ sl, sc }, ssedit::Pos{ sl, sc + 2 } });
                    out.push_back(Token{ T::End, U"", ssedit::Pos{ lines.size() - 1, lines.back().size() },
                                         ssedit::Pos{ lines.size() - 1, lines.back().size() } });
                    return out;
                }
                l = cl;
                c = cc;
                continue;
            }
            if (ch == U'"' || (ch == U'L' && at(l, c + 1) == U'"'))
            {
                // to the closing quote, over lines; a backslash escapes the next letter (a line break included)
                size_t sl = l, sc = c, el = l, e = c + (ch == U'L' ? 2 : 1);
                std::u32string text(lines[l], c, e - c);
                bool closed = false, escaped = false;
                while (el < lines.size() && !closed)
                {
                    const std::u32string& t = lines[el];
                    for (; e < t.size(); ++e)
                    {
                        text += t[e];
                        if (escaped) escaped = false;
                        else if (t[e] == U'\\') escaped = true;
                        else if (t[e] == U'"')
                        {
                            closed = true;
                            ++e;
                            break;
                        }
                    }
                    if (closed) break;
                    if (el + 1 >= lines.size()) break;
                    ++el;
                    e = 0;
                    escaped = false;
                    text += U'\n';
                }
                if (!closed)
                {
                    size_t q = ch == U'L' ? 2 : 1; // the opening quote (with its L)
                    out.push_back(Token{ T::Bad, lines[sl].substr(sc, q), ssedit::Pos{ sl, sc }, ssedit::Pos{ sl, sc + q } });
                    out.push_back(Token{ T::End, U"", ssedit::Pos{ lines.size() - 1, lines.back().size() },
                                         ssedit::Pos{ lines.size() - 1, lines.back().size() } });
                    return out;
                }
                out.push_back(Token{ T::Str, std::move(text), ssedit::Pos{ sl, sc }, ssedit::Pos{ el, e } });
                l = el;
                c = e;
                continue;
            }
            if (letter(ch))
            {
                size_t e = c + 1;
                while (e < s.size() && (letter(s[e]) || digit(s[e]))) ++e;
                std::u32string_view w(s.data() + c, e - c);
                add(wordKind(w), l, c, e);
                c = e;
                continue;
            }
            if (digit(ch) || (ch == U'.' && digit(at(l, c + 1))))
            {
                size_t e = c;
                if (ch == U'0' && (at(l, c + 1) == U'x' || at(l, c + 1) == U'X') && hexDigit(at(l, c + 2)))
                {
                    e = c + 2;
                    while (e < s.size() && hexDigit(s[e])) ++e;
                    add(T::Int, l, c, e);
                    c = e;
                    continue;
                }
                bool isFloat = false;
                while (e < s.size() && digit(s[e])) ++e;
                if (e < s.size() && s[e] == U'.')
                {
                    isFloat = true;
                    ++e;
                    while (e < s.size() && digit(s[e])) ++e;
                }
                if (e < s.size() && (s[e] == U'e' || s[e] == U'E'))
                {
                    size_t x = e + 1;
                    if (x < s.size() && (s[x] == U'+' || s[x] == U'-')) ++x;
                    if (x < s.size() && digit(s[x]))
                    {
                        isFloat = true;
                        e = x;
                        while (e < s.size() && digit(s[e])) ++e;
                    }
                }
                if (isFloat && e < s.size() && (s[e] == U'f' || s[e] == U'F')) ++e;
                add(isFloat ? T::Float : T::Int, l, c, e);
                c = e;
                continue;
            }
            bool done = false;
            for (std::u32string_view o : ops2)
                if (s.compare(c, 2, o.data(), 2) == 0)
                {
                    add(T::Op, l, c, c + 2);
                    c += 2;
                    done = true;
                    break;
                }
            if (done) continue;
            if (ops1.find(ch) != std::u32string_view::npos) add(T::Op, l, c, c + 1);
            ++c; // anything else starts no token: dropped, as the server's lexer does
        }
    }
    size_t ll = lines.empty() ? 0 : lines.size() - 1;
    size_t lc = lines.empty() ? 0 : lines.back().size();
    out.push_back(Token{ T::End, U"", ssedit::Pos{ ll, lc }, ssedit::Pos{ ll, lc } });
    return out;
}
} // namespace sslsl
