// #703 Format (board 29, decision 28). See ssnewuilslformat.h.
#include "ssnewuilslformat.h"

#include <algorithm>

namespace sslsl
{
namespace
{
bool space(char32_t c) { return c == U' ' || c == U'\t'; }
bool wordStart(char32_t c) { return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c == U'_'; }
bool wordPart(char32_t c) { return wordStart(c) || (c >= U'0' && c <= U'9'); }

// the leading space's width on screen (a tab to the next stop)
size_t indentWidth(const std::u32string& l)
{
    size_t v = 0;
    for (char32_t c : l)
    {
        if (c == U' ') ++v;
        else if (c == U'\t') v += ssedit::kTab - (v % ssedit::kTab);
        else break;
    }
    return v;
}
size_t leadEnd(const std::u32string& l)
{
    size_t i = 0;
    while (i < l.size() && space(l[i]))
        ++i;
    return i;
}
std::u32string rtrim(std::u32string l)
{
    while (!l.empty() && space(l.back()))
        l.pop_back();
    return l;
}

// The words of a line's code (strings and comments left out): each with its column.
struct Word
{
    size_t         at;
    std::u32string w;
};
std::vector<Word> words(const std::u32string& code)
{
    std::vector<Word> out;
    for (size_t i = 0; i < code.size();)
    {
        if (wordStart(code[i]) && (i == 0 || !wordPart(code[i - 1])))
        {
            size_t e = i;
            while (e < code.size() && wordPart(code[e]))
                ++e;
            const bool member = i > 0 && (code[i - 1] == U'.' || code[i - 1] == U':');
            if (!member) out.push_back(Word{ i, code.substr(i, e - i) });
            i = e;
        }
        else
            ++i;
    }
    return out;
}

struct Line
{
    std::u32string  text, code; // code: the line with its strings and comments as spaces
    sssyntax::State in, out;
    bool            inside = false; // starts inside a block comment or long string: its leading space kept
    bool            hash = false;   // an LSL preprocessor line: kept
    bool            blank = false;
};

class Formatter
{
public:
    Formatter(const std::vector<std::u32string>& lines, sssyntax::Lang lang) : mLang(lang)
    {
        static const sssyntax::Words kNone;
        std::vector<sssyntax::Span> spans;
        sssyntax::State st;
        mLines.resize(lines.size());
        for (size_t i = 0; i < lines.size(); ++i)
        {
            Line& l = mLines[i];
            l.text = lines[i];
            l.in   = st;
            st     = sssyntax::tokenize(l.text, st, lang, kNone, spans, false);
            l.out  = st;
            l.code = l.text;
            for (const sssyntax::Span& s : spans)
                if (s.tok == sssyntax::Tok::Comment || s.tok == sssyntax::Tok::String)
                    for (size_t k = s.start; k < s.start + s.len && k < l.code.size(); ++k)
                        l.code[k] = U' ';
            l.inside = l.in.kind != sssyntax::State::Normal;
            const size_t lead = leadEnd(l.text);
            l.hash  = !l.inside && lang == sssyntax::Lang::LSL && lead < l.text.size() && l.text[lead] == U'#';
            l.blank = !l.inside && lead == l.text.size();
        }
        mIndent.assign(lines.size(), size_t(-1));
    }

    Formatted run(size_t first, size_t last)
    {
        Formatted f;
        if (mLines.empty()) return f;
        if (mLang == sssyntax::Lang::LSL) structureLSL();
        else structureLua();
        // a string or block comment never closed comes first (the rest is inside it), then an extra closer, then
        // the first opener never closed
        size_t opened = size_t(-1);
        for (size_t i = 0; i < mLines.size(); ++i)
        {
            const Line& l = mLines[i];
            if (l.out.kind != sssyntax::State::Normal && (l.in.kind == sssyntax::State::Normal || l.in != l.out)) opened = i;
        }
        if (mLines.back().out.kind != sssyntax::State::Normal && opened != size_t(-1)) return blocked(opened);
        if (mExtraCloser != size_t(-1)) return blocked(mExtraCloser);
        if (!mOpeners.empty()) return blocked(mOpeners.front());

        last = std::min(last, mLines.size() - 1);
        // three or more blank lines in a row: two kept
        std::vector<bool> gone(mLines.size(), false);
        for (size_t i = 0, run = 0; i < mLines.size(); ++i)
        {
            run = mLines[i].blank ? run + 1 : 0;
            gone[i] = run > 2 && i >= first && i <= last;
        }
        for (size_t i = first; i <= last; ++i)
        {
            if (gone[i]) continue;
            const Line& l = mLines[i];
            std::u32string now;
            const bool inString = l.out.kind == sssyntax::State::String || l.out.kind == sssyntax::State::LongString;
            if (l.blank) now = std::u32string();
            else if (l.inside || l.hash || mIndent[i] == size_t(-1)) now = inString ? l.text : rtrim(l.text);
            else
            {
                now = std::u32string(mIndent[i], U' ') + l.text.substr(leadEnd(l.text));
                if (!inString) now = rtrim(now);
            }
            if (now != l.text) f.edits.push_back(ssedit::Replacement{ { { i, 0 }, { i, l.text.size() } }, now });
        }
        for (size_t i = first; i <= last; ++i)
        {
            if (!gone[i]) continue;
            size_t e = i;
            while (e + 1 <= last && gone[e + 1])
                ++e;
            const ssedit::Range r = e + 1 < mLines.size()
                                        ? ssedit::Range{ { i, 0 }, { e + 1, 0 } }
                                        : ssedit::Range{ { i - 1, mLines[i - 1].text.size() }, { e, mLines[e].text.size() } };
            f.edits.push_back(ssedit::Replacement{ r, std::u32string() });
            i = e;
        }
        std::sort(f.edits.begin(), f.edits.end(), [](const ssedit::Replacement& x, const ssedit::Replacement& y) { return x.at.a < y.at.a; });
        return f;
    }

private:
    sssyntax::Lang      mLang;
    std::vector<Line>   mLines;
    std::vector<size_t> mIndent;  // each line's new indentation (spaces); -1: kept as it is
    std::vector<size_t> mOpeners; // the lines of the openers not closed yet
    size_t              mExtraCloser = size_t(-1);

    Formatted blocked(size_t line)
    {
        Formatted f;
        f.ok          = false;
        f.blockedLine = line;
        return f;
    }
    void open(size_t line, int& depth)
    {
        ++depth;
        mOpeners.push_back(line);
    }
    void close(size_t line, int& depth)
    {
        if (depth == 0)
        {
            if (mExtraCloser == size_t(-1)) mExtraCloser = line;
            return;
        }
        --depth;
        mOpeners.pop_back();
    }
    static size_t levelIndent(int level) { return size_t(std::max(level, 0)) * ssedit::kTab; }

    // LSL: braces; a single statement after a control header; a statement over lines
    void structureLSL()
    {
        int    depth = 0, paren = 0, extra = 0, stmtExtra = 0;
        bool   newStmt = true, header = false;
        size_t stmtOld = 0, stmtNew = 0;
        for (size_t i = 0; i < mLines.size(); ++i)
        {
            const Line& l = mLines[i];
            if (l.hash || l.blank) continue;
            const std::u32string& c = l.code;
            const size_t lead = leadEnd(c);
            size_t closers = 0, k = lead;
            while (k < c.size() && (c[k] == U'}' || space(c[k])))
                closers += c[k++] == U'}';
            const bool commentOnly = lead == c.size();
            if (!l.inside)
            {
                const size_t old = indentWidth(l.text);
                if (newStmt)
                {
                    const bool brace = !commentOnly && c[lead] == U'{';
                    const int  level = depth - int(closers) + (closers ? 0 : brace ? std::max(extra - 1, 0) : extra);
                    mIndent[i] = levelIndent(level);
                    if (!commentOnly)
                    {
                        stmtOld   = old;
                        stmtNew   = mIndent[i];
                        stmtExtra = closers ? 0 : extra;
                        const std::vector<Word> w = words(c.substr(k));
                        header = !w.empty() && w[0].at == 0 &&
                                 (w[0].w == U"if" || w[0].w == U"else" || w[0].w == U"for" || w[0].w == U"while" || w[0].w == U"do");
                    }
                }
                else
                    mIndent[i] = std::max(stmtNew, stmtNew + old > stmtOld ? stmtNew + old - stmtOld : 0);
            }
            for (char32_t ch : c)
            {
                if (ch == U'{') open(i, depth);
                else if (ch == U'}') close(i, depth);
                else if (ch == U'(' || ch == U'[') ++paren;
                else if ((ch == U')' || ch == U']') && paren > 0) --paren;
            }
            if (commentOnly || l.inside) continue;
            size_t e = c.size();
            while (e > 0 && space(c[e - 1]))
                --e;
            const char32_t lastCh = c[e - 1];
            std::u32string body = c.substr(k, e - k);
            if (paren > 0) newStmt = false;
            else if (lastCh == U';' || lastCh == U'{' || lastCh == U'}')
            {
                newStmt = true;
                extra   = 0;
            }
            else if (header && (lastCh == U')' || body == U"else" || body == U"do"))
            {
                newStmt = true;
                extra   = stmtExtra + 1;
            }
            else
                newStmt = false;
        }
    }

    // SLua: function / do / then / repeat / '{' open, end / until / '}' close, else and elseif at their if's level
    void structureLua()
    {
        int    depth = 0, paren = 0;
        size_t stmtOld = 0, stmtNew = 0;
        for (size_t i = 0; i < mLines.size(); ++i)
        {
            const Line& l = mLines[i];
            if (l.blank) continue;
            const std::u32string& c = l.code;
            // the tokens in order: words and the brackets
            struct Tk
            {
                size_t         at;
                std::u32string t;
            };
            std::vector<Tk> toks;
            for (const Word& w : words(c))
                toks.push_back(Tk{ w.at, w.w });
            for (size_t k = 0; k < c.size(); ++k)
                if (c[k] == U'{' || c[k] == U'}' || c[k] == U'(' || c[k] == U')' || c[k] == U'[' || c[k] == U']')
                    toks.push_back(Tk{ k, std::u32string(1, c[k]) });
            std::sort(toks.begin(), toks.end(), [](const Tk& a, const Tk& b) { return a.at < b.at; });
            size_t closers = 0;
            for (const Tk& t : toks)
            {
                if (t.t == U"end" || t.t == U"until" || t.t == U"}" || t.t == U"else" || t.t == U"elseif") ++closers;
                else break;
            }
            if (!l.inside)
            {
                const size_t old = indentWidth(l.text);
                if (paren > 0) mIndent[i] = std::max(stmtNew, stmtNew + old > stmtOld ? stmtNew + old - stmtOld : 0);
                else
                {
                    mIndent[i] = levelIndent(depth - int(closers));
                    if (leadEnd(c) < c.size())
                    {
                        stmtOld = old;
                        stmtNew = mIndent[i];
                    }
                }
            }
            for (const Tk& t : toks)
            {
                if (t.t == U"function" || t.t == U"do" || t.t == U"then" || t.t == U"repeat" || t.t == U"{") open(i, depth);
                else if (t.t == U"end" || t.t == U"until" || t.t == U"}" || t.t == U"elseif") close(i, depth);
                else if (t.t == U"else")
                {
                    close(i, depth);
                    open(i, depth);
                }
                else if (t.t == U"(" || t.t == U"[") ++paren;
                else if ((t.t == U")" || t.t == U"]") && paren > 0) --paren;
            }
        }
    }
};
} // namespace

Formatted format(const std::vector<std::u32string>& lines, sssyntax::Lang lang, size_t first, size_t last)
{
    if (lines.empty() || first > last) return Formatted{};
    return Formatter(lines, lang).run(first, last);
}
} // namespace sslsl
