// #703 The text editing model of the new interface's notecard and script windows (board 28b): the text as lines
// of code points, the cursor and the selection, the edits with their undo and redo, find and replace. Standard
// C++ only (tested by scripts/check/test_newui_codeedit.cpp); the editor view (ssnewuicodeview.h) draws it and
// feeds it keys, the windows load and save it through the classic paths.
//
// It edits as the classic text editor edits (lltexteditor.cpp), so a script typed in either behaves the same:
//  - Tab inserts spaces to the next stop of 4 (SPACES_PER_TAB); with a selection over several lines it indents
//    them (Shift+Tab: outdents); Backspace after spaces removes back to the previous stop (removeCharOrTab).
//  - In code, Return keeps the line's leading spaces, one stop more after a '{' (autoIndent), and a '}' typed after
//    nothing but spaces moves back one stop first (unindentLineBeforeCloseBrace).
//  - The text's length is limited in UTF-8 bytes (the classic max_length: a script 262144, a notecard 65536); an
//    insert past it is cut to fit, never inside a letter.
//  - A notecard's embedded items are single code points from U+100000 (LLTextEditor::FIRST_EMBEDDED_CHAR): the
//    model keeps them as one letter each, a word of their own.
// Undo groups typing until a space, a line break, a move or a pause (the view calls breakUndo); every other edit
// (paste, cut, indent, replace all) is one step.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ssedit
{
constexpr size_t   kTab           = 4;        // lltexteditor.cpp: SPACES_PER_TAB
constexpr size_t   kScriptMaxBytes = 262144;  // panel_script_ed.xml: the editor's max_length
constexpr size_t   kNotecardMaxBytes = 65536; // floater_preview_notecard.xml: the editor's max_length
constexpr char32_t kFirstEmbedded = 0x100000; // LLTextEditor::FIRST_EMBEDDED_CHAR
constexpr char32_t kLastEmbedded  = 0x10ffff; // LLTextEditor::LAST_EMBEDDED_CHAR

inline bool isEmbedded(char32_t c) { return c >= kFirstEmbedded && c <= kLastEmbedded; }

// ---- UTF-8 ----
inline size_t utf8Len(char32_t c) { return c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4; }

inline void appendUtf8(std::string& out, char32_t c)
{
    if (c < 0x80)
        out += char(c);
    else if (c < 0x800)
    {
        out += char(0xc0 | (c >> 6));
        out += char(0x80 | (c & 0x3f));
    }
    else if (c < 0x10000)
    {
        out += char(0xe0 | (c >> 12));
        out += char(0x80 | ((c >> 6) & 0x3f));
        out += char(0x80 | (c & 0x3f));
    }
    else
    {
        out += char(0xf0 | (c >> 18));
        out += char(0x80 | ((c >> 12) & 0x3f));
        out += char(0x80 | ((c >> 6) & 0x3f));
        out += char(0x80 | (c & 0x3f));
    }
}

inline std::string toUtf8(const std::u32string& s)
{
    std::string out;
    out.reserve(s.size());
    for (const char32_t c : s)
        appendUtf8(out, c);
    return out;
}

// Invalid or cut sequences become U+FFFD, one per bad byte; "\r\n" and a lone '\r' become '\n' (a file or a
// paste from another system).
inline std::u32string fromUtf8(const std::string& s)
{
    std::u32string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();)
    {
        const unsigned char b = static_cast<unsigned char>(s[i]);
        if (b == '\r')
        {
            out += U'\n';
            i += (i + 1 < s.size() && s[i + 1] == '\n') ? 2 : 1;
            continue;
        }
        if (b < 0x80)
        {
            out += char32_t(b);
            ++i;
            continue;
        }
        size_t n = 0;
        char32_t c = 0;
        if ((b & 0xe0) == 0xc0)
            n = 1, c = b & 0x1f;
        else if ((b & 0xf0) == 0xe0)
            n = 2, c = b & 0x0f;
        else if ((b & 0xf8) == 0xf0)
            n = 3, c = b & 0x07;
        bool ok = n > 0;
        for (size_t k = 1; ok && k <= n; ++k)
        {
            if (i + k >= s.size())
            {
                ok = false;
                break;
            }
            const unsigned char cb = static_cast<unsigned char>(s[i + k]);
            if ((cb & 0xc0) != 0x80)
                ok = false;
            else
                c = (c << 6) | (cb & 0x3f);
        }
        // overlong forms, surrogates and past U+10FFFF are refused
        if (ok && ((n == 1 && c < 0x80) || (n == 2 && c < 0x800) || (n == 3 && c < 0x10000) || (c >= 0xd800 && c <= 0xdfff) || c > 0x10ffff))
            ok = false;
        if (!ok)
        {
            out += char32_t(0xfffd);
            ++i;
            continue;
        }
        out += c;
        i += n + 1;
    }
    return out;
}

// ---- positions ----
struct Pos
{
    size_t line = 0, col = 0;
    friend bool operator==(const Pos& a, const Pos& b) { return a.line == b.line && a.col == b.col; }
    friend bool operator!=(const Pos& a, const Pos& b) { return !(a == b); }
    friend bool operator<(const Pos& a, const Pos& b) { return a.line < b.line || (a.line == b.line && a.col < b.col); }
    friend bool operator<=(const Pos& a, const Pos& b) { return !(b < a); }
};

struct Range
{
    Pos  a, b; // a <= b
    bool empty() const { return a == b; }
    friend bool operator==(const Range& x, const Range& y) { return x.a == y.a && x.b == y.b; }
};

// One of many edits made as one step (Buffer::replaceEach): the range and what takes its place.
struct Replacement
{
    Range          at;
    std::u32string text;
};

// What a letter is for word moves and double-click: a word letter (letters, digits, '_', anything past ASCII but
// an embedded item), a space, an embedded item (a word by itself), or punctuation.
enum class Class
{
    Word,
    Space,
    Item,
    Punct
};
inline Class classOf(char32_t c)
{
    if (isEmbedded(c))
        return Class::Item;
    if (c == U' ' || c == U'\t')
        return Class::Space;
    if ((c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || (c >= U'0' && c <= U'9') || c == U'_' || c >= 0x80)
        return Class::Word;
    return Class::Punct;
}

enum class Mode
{
    Code,  // a script: auto-indent, the brace rule
    Prose  // a notecard
};

enum class Move
{
    Left,
    Right,
    WordLeft,
    WordRight,
    Home, // the first letter that is not a space, then the line's start (as classic's Home)
    End,
    Up,
    Down,
    PageUp,
    PageDown,
    DocStart,
    DocEnd
};

class Buffer
{
public:
    explicit Buffer(Mode mode = Mode::Code, size_t maxBytes = kScriptMaxBytes) : mMode(mode), mMaxBytes(maxBytes) {}

    // ---- the text ----
    // Replaces everything: no undo, the cursor at the start, unmodified.
    void setText(const std::string& utf8) { setText(fromUtf8(utf8)); }
    void setText(const std::u32string& text)
    {
        mLines.assign(1, std::u32string());
        for (const char32_t c : text)
        {
            if (c == U'\n')
                mLines.emplace_back();
            else
                mLines.back() += c;
        }
        mBytes = countBytes();
        if (mBytes > mMaxBytes) // (a text loaded past the limit stays whole: only edits are limited)
            mMaxBytes = mBytes;
        mCursor = mAnchor = Pos{};
        mGoalCol = npos;
        mUndo.clear();
        mRedo.clear();
        mSavedAt = 0;
        mStep    = 0;
        mNextStep = 1;
        mMerge   = MergeKind::None;
        mChanges.clear();
        ++mVersion;
        ++mTextVersion;
    }
    std::string     text() const { return toUtf8(wtext()); }
    std::u32string  wtext() const
    {
        std::u32string out;
        for (size_t i = 0; i < mLines.size(); ++i)
        {
            if (i)
                out += U'\n';
            out += mLines[i];
        }
        return out;
    }
    const std::vector<std::u32string>& lines() const { return mLines; }
    size_t lineCount() const { return mLines.size(); }
    size_t bytes() const { return mBytes; }
    size_t maxBytes() const { return mMaxBytes; }
    Mode   mode() const { return mMode; }
    bool   empty() const { return mLines.size() == 1 && mLines[0].empty(); }
    // Bumped by every change of the text, the cursor or the selection: the view redraws when it moves.
    uint64_t version() const { return mVersion; }
    // Bumped by every change of the text only (the colours are worked out again).
    uint64_t textVersion() const { return mTextVersion; }

    // The text's changes since the last take, by lines: from `line`, `removed` lines (those the replaced range
    // spanned) became `added` (a change inside one line is {line, 1, 1}). Every edit, undo and redo adds one;
    // setText clears them. A log never taken stops at a few thousand as one {0, npos, 0}: everything changed.
    struct Change
    {
        size_t line = 0, removed = 0, added = 0;
    };
    std::vector<Change> takeChanges()
    {
        std::vector<Change> out;
        out.swap(mChanges);
        return out;
    }

    // ---- the cursor and the selection ----
    Pos   cursor() const { return mCursor; }
    Pos   anchor() const { return mAnchor; }
    bool  hasSelection() const { return mCursor != mAnchor; }
    Range selection() const { return mCursor < mAnchor ? Range{ mCursor, mAnchor } : Range{ mAnchor, mCursor }; }
    std::u32string selectedWText() const { return textIn(selection()); }
    std::string    selectedText() const { return toUtf8(selectedWText()); }

    Pos clamp(Pos p) const
    {
        p.line = std::min(p.line, mLines.size() - 1);
        p.col  = std::min(p.col, mLines[p.line].size());
        return p;
    }
    // A click or a view's own move (a wrapped line's up and down): the goal column forgotten, typing's undo
    // group closed.
    void setCursor(Pos p, bool extend)
    {
        p = clamp(p);
        mCursor = p;
        if (!extend)
            mAnchor = p;
        mGoalCol = npos;
        breakUndo();
        ++mVersion;
    }
    void select(Range r)
    {
        mAnchor = clamp(r.a);
        mCursor = clamp(r.b);
        mGoalCol = npos;
        breakUndo();
        ++mVersion;
    }
    void selectAll() { select({ Pos{}, endPos() }); }
    // A double-click: the word, the run of spaces or of punctuation, or the item under p.
    void selectWord(Pos p)
    {
        p = clamp(p);
        const std::u32string& l = mLines[p.line];
        if (l.empty())
        {
            select({ p, p });
            return;
        }
        size_t c = std::min(p.col, l.size() - 1);
        if (p.col == l.size())
            c = p.col - 1; // (past the line's end: its last word)
        const Class k = classOf(l[c]);
        size_t a = c, b = c + 1;
        if (k != Class::Item)
        {
            while (a > 0 && classOf(l[a - 1]) == k)
                --a;
            while (b < l.size() && classOf(l[b]) == k)
                ++b;
        }
        select({ Pos{ p.line, a }, Pos{ p.line, b } });
    }
    // A triple-click or a click in the margin: the line with its break.
    void selectLine(size_t line)
    {
        line = std::min(line, mLines.size() - 1);
        const Pos b = line + 1 < mLines.size() ? Pos{ line + 1, 0 } : Pos{ line, mLines[line].size() };
        select({ Pos{ line, 0 }, b });
    }

    void move(Move m, bool extend, size_t page = 20)
    {
        Pos p = mCursor;
        size_t goal = npos;
        if (!extend && hasSelection() && (m == Move::Left || m == Move::Right))
        {
            // an arrow with a selection lands on its edge
            p = m == Move::Left ? selection().a : selection().b;
        }
        else
        {
            switch (m)
            {
            case Move::Left:
                if (p.col > 0)
                    --p.col;
                else if (p.line > 0)
                    p = Pos{ p.line - 1, mLines[p.line - 1].size() };
                break;
            case Move::Right:
                if (p.col < mLines[p.line].size())
                    ++p.col;
                else if (p.line + 1 < mLines.size())
                    p = Pos{ p.line + 1, 0 };
                break;
            case Move::WordLeft:
                p = wordLeft(p);
                break;
            case Move::WordRight:
                p = wordRight(p);
                break;
            case Move::Home:
            {
                const size_t first = firstNonSpace(p.line);
                p.col = (p.col == first) ? 0 : first;
                break;
            }
            case Move::End:
                p.col = mLines[p.line].size();
                break;
            case Move::Up:
            case Move::Down:
            case Move::PageUp:
            case Move::PageDown:
            {
                goal = mGoalCol == npos ? p.col : mGoalCol;
                const size_t step = (m == Move::Up || m == Move::Down) ? 1 : std::max<size_t>(1, page);
                if (m == Move::Up || m == Move::PageUp)
                {
                    if (p.line == 0)
                        p.col = 0, goal = npos;
                    else
                        p.line = p.line > step ? p.line - step : 0;
                }
                else
                {
                    if (p.line + 1 >= mLines.size())
                        p.col = mLines[p.line].size(), goal = npos;
                    else
                        p.line = std::min(mLines.size() - 1, p.line + step);
                }
                if (goal != npos)
                    p.col = std::min(goal, mLines[p.line].size());
                break;
            }
            case Move::DocStart:
                p = Pos{};
                break;
            case Move::DocEnd:
                p = endPos();
                break;
            }
        }
        mCursor = p;
        if (!extend)
            mAnchor = p;
        mGoalCol = goal;
        breakUndo();
        ++mVersion;
    }

    // ---- edits (each returns whether the text changed) ----
    // Typed letters, replacing the selection; in code a '}' after nothing but spaces moves back one stop first.
    bool type(const std::u32string& s)
    {
        if (s.empty())
            return false;
        std::u32string t;
        for (const char32_t c : s)
            if (c >= 0x20 && c != 0x7f)
                t += c;
        if (t.empty())
            return false;
        const bool spaceEnds = t.back() == U' ';
        if (mMode == Mode::Code && t == U"}" && !hasSelection())
        {
            const std::u32string& l = mLines[mCursor.line];
            if (mCursor.col > 0 && l[mCursor.col - 1] == U' ' && firstNonSpace(mCursor.line) >= mCursor.col)
            {
                const size_t remove = removeCount(mCursor);
                edit({ Pos{ mCursor.line, mCursor.col - remove }, mCursor }, t, MergeKind::None);
                breakUndo();
                return true;
            }
        }
        const bool changed = edit(selection(), t, MergeKind::Typing);
        if (spaceEnds)
            breakUndo();
        return changed;
    }
    // Return: a line break, in code with the line's leading spaces (one stop more after a '{').
    bool newline()
    {
        std::u32string t = U"\n";
        if (mMode == Mode::Code)
        {
            const Range r = selection();
            const std::u32string& l = mLines[r.a.line];
            size_t spaces = 0;
            while (spaces < l.size() && spaces < r.a.col && l[spaces] == U' ')
                ++spaces;
            if (r.a.col > 0 && l[r.a.col - 1] == U'{')
                spaces += kTab;
            t.append(spaces, U' ');
        }
        const bool changed = edit(selection(), t, MergeKind::None);
        breakUndo();
        return changed;
    }
    // Backspace: the selection, else the letter before (the spaces back to the previous stop, after spaces).
    bool backspace()
    {
        if (hasSelection())
            return edit(selection(), U"", MergeKind::None);
        if (mCursor == Pos{})
            return false;
        if (mCursor.col == 0)
            return edit({ Pos{ mCursor.line - 1, mLines[mCursor.line - 1].size() }, mCursor }, U"", MergeKind::Deleting);
        const size_t n = removeCount(mCursor);
        return edit({ Pos{ mCursor.line, mCursor.col - n }, mCursor }, U"", MergeKind::Deleting);
    }
    // Delete: the selection, else the letter after.
    bool del()
    {
        if (hasSelection())
            return edit(selection(), U"", MergeKind::None);
        const Pos e = endPos();
        if (mCursor == e)
            return false;
        Pos b = mCursor;
        if (b.col < mLines[b.line].size())
            ++b.col;
        else
            b = Pos{ b.line + 1, 0 };
        return edit({ mCursor, b }, U"", MergeKind::DeletingForward);
    }
    bool wordBackspace()
    {
        if (hasSelection())
            return backspace();
        const Pos a = wordLeft(mCursor);
        return a != mCursor && edit({ a, mCursor }, U"", MergeKind::None);
    }
    bool wordDelete()
    {
        if (hasSelection())
            return del();
        const Pos b = wordRight(mCursor);
        return b != mCursor && edit({ mCursor, b }, U"", MergeKind::None);
    }
    // Tab: spaces to the next stop (replacing a selection inside a line); a selection over lines is indented.
    bool tab()
    {
        if (hasSelection() && selection().a.line != selection().b.line)
            return indentLines(int(kTab));
        const Range r = selection();
        const size_t n = kTab - (r.a.col % kTab);
        const bool changed = edit(r, std::u32string(n, U' '), MergeKind::None);
        breakUndo();
        return changed;
    }
    // Shift+Tab: the selected lines (or the cursor's) moved back one stop.
    bool backtab() { return indentLines(-int(kTab)); }

    // A paste: line breaks normalised, control letters dropped but tabs (kept as the text has them).
    bool paste(const std::string& utf8) { return paste(fromUtf8(utf8)); }
    bool paste(const std::u32string& s)
    {
        std::u32string t;
        for (const char32_t c : s)
            if (c == U'\n' || c == U'\t' || (c >= 0x20 && c != 0x7f))
                t += c;
        if (t.empty() && !hasSelection())
            return false;
        const bool changed = edit(selection(), t, MergeKind::None);
        breakUndo();
        return changed;
    }
    // Cut: the selection's text, removed (empty when nothing is selected).
    std::string cut()
    {
        if (!hasSelection())
            return std::string();
        const std::string out = selectedText();
        edit(selection(), U"", MergeKind::None);
        breakUndo();
        return out;
    }
    // Any range replaced as one step (find and replace, a completion, an item dropped in).
    bool replace(Range r, const std::u32string& s)
    {
        r = Range{ clamp(r.a), clamp(r.b) };
        if (r.b < r.a)
            std::swap(r.a, r.b);
        const bool changed = edit(r, s, MergeKind::None);
        breakUndo();
        return changed;
    }

    // ---- undo ----
    void breakUndo() { mMerge = MergeKind::None; }
    bool canUndo() const { return !mUndo.empty(); }
    bool canRedo() const { return !mRedo.empty(); }
    bool undo()
    {
        if (mUndo.empty())
            return false;
        Step s = mUndo.back();
        mUndo.pop_back();
        for (size_t i = s.edits.size(); i-- > 0;)
        {
            const Edit& e = s.edits[i];
            rawReplace({ e.at, endOf(e.at, e.inserted) }, e.removed);
        }
        mCursor = s.cursorBefore;
        mAnchor = s.anchorBefore;
        mStep   = s.before;
        mRedo.push_back(std::move(s));
        mMerge   = MergeKind::None;
        mGoalCol = npos;
        ++mVersion;
        return true;
    }
    bool redo()
    {
        if (mRedo.empty())
            return false;
        Step s = mRedo.back();
        mRedo.pop_back();
        for (const Edit& e : s.edits)
            rawReplace({ e.at, endOf(e.at, e.removed) }, e.inserted);
        mCursor = mAnchor = s.cursorAfter;
        mStep = s.id;
        mUndo.push_back(std::move(s));
        mMerge   = MergeKind::None;
        mGoalCol = npos;
        ++mVersion;
        return true;
    }
    // Changed since it was loaded or saved (undoing back to the saved text is unchanged).
    bool modified() const { return mStep != mSavedAt; }
    // A save that failed: changed again (no step is the saved point).
    void markUnsaved()
    {
        mSavedAt = ~decltype(mSavedAt)(0);
        ++mVersion;
    }
    void markSaved()
    {
        mSavedAt = mStep;
        mMerge   = MergeKind::None; // (typing on starts a new step, so undo can come back to the saved text)
        ++mVersion;
    }

    // ---- find and replace ----
    // Every match of q (case folded for ASCII letters unless matchCase), never overlapping, in order.
    std::vector<Range> findAll(const std::u32string& q, bool matchCase) const
    {
        std::vector<Range> out;
        if (q.empty())
            return out;
        // a query over lines: matched against the whole text
        const std::u32string all = wtext();
        size_t line = 0, col = 0, i = 0;
        auto advanceTo = [&](size_t to)
        {
            for (; i < to; ++i)
            {
                if (all[i] == U'\n')
                    ++line, col = 0;
                else
                    ++col;
            }
        };
        for (size_t at = 0; at + q.size() <= all.size();)
        {
            if (matches(all, at, q, matchCase))
            {
                advanceTo(at);
                const Pos a{ line, col };
                advanceTo(at + q.size());
                out.push_back({ a, Pos{ line, col } });
                at += q.size();
            }
            else
                ++at;
        }
        return out;
    }
    // Selects the next match after the cursor (before it, backwards), wrapping round; false when there is none.
    bool findNext(const std::u32string& q, bool matchCase, bool backwards)
    {
        const std::vector<Range> all = findAll(q, matchCase);
        if (all.empty())
            return false;
        const Range sel = selection();
        const Range* pick = nullptr;
        if (!backwards)
        {
            for (const Range& r : all)
                if (sel.b <= r.a && !(r == sel))
                {
                    pick = &r;
                    break;
                }
            if (!pick)
                pick = &all.front();
        }
        else
        {
            for (size_t i = all.size(); i-- > 0;)
                if (all[i].b <= sel.a && !(all[i] == sel))
                {
                    pick = &all[i];
                    break;
                }
            if (!pick)
                pick = &all.back();
        }
        select(*pick);
        return true;
    }
    // Replace: the selected match replaced, then the next one selected; when the selection is not a match it
    // only finds the next.
    bool replaceCurrent(const std::u32string& q, const std::u32string& with, bool matchCase)
    {
        const Range sel = selection();
        const std::u32string cur = selectedWText();
        if (!q.empty() && cur.size() == q.size() && matches(cur, 0, q, matchCase))
        {
            replace(sel, with);
            findNext(q, matchCase, false);
            return true;
        }
        findNext(q, matchCase, false);
        return false;
    }
    // Every match replaced as one step (one undo); the count replaced.
    size_t replaceAll(const std::u32string& q, const std::u32string& with, bool matchCase)
    {
        const std::vector<Range> all = findAll(q, matchCase);
        if (all.empty())
            return 0;
        size_t n = 0;
        mMerge = MergeKind::None;
        // from the end, so earlier positions stay right; folded into one step
        for (size_t i = all.size(); i-- > 0;)
        {
            if (!edit(all[i], with, i + 1 == all.size() ? MergeKind::None : MergeKind::ReplaceAll))
                break;
            mMerge = MergeKind::ReplaceAll;
            ++n;
        }
        breakUndo();
        return n;
    }

    // Whether the edits all fit under the byte limit together (replaceEach applies all of them or none).
    bool fits(const std::vector<Replacement>& edits) const
    {
        size_t add = 0, gone = 0;
        for (const Replacement& e : edits)
        {
            add += bytesOf(e.text);
            gone += bytesOf(textIn(e.at));
        }
        return add <= gone || mBytes + (add - gone) <= mMaxBytes;
    }

    // Many edits as one undo step (Format, a rename): ranges ascending, never overlapping; all of them or none (past
    // the byte limit nothing changes, as typing into a full script: never one clipped, never some of a rename's places).
    // `merge`: folded into the step before when that one was a merged replaceEach too (a rename's letters, one step for
    // the whole rename). The caret stays on its text (moved by the edits before it; on a line given new indentation,
    // on the same letter); the selection goes. True when the text changed.
    bool replaceEach(const std::vector<Replacement>& edits, bool merge = false)
    {
        if (edits.empty() || !fits(edits))
            return false;
        Pos caret = mCursor;
        bool changed = false;
        // (merged into the step before when that one was a replaceEach too, caret moves between them or not: a rename)
        if (merge && !mUndo.empty() && mUndo.back().each && mStep == mUndo.back().id)
            mMerge = MergeKind::Each;
        MergeKind kind = merge && mMerge == MergeKind::Each ? MergeKind::Each : MergeKind::None;
        // from the last, so the ranges before it stay right
        for (size_t i = edits.size(); i-- > 0;)
        {
            const Range          r{ clamp(edits[i].at.a), clamp(edits[i].at.b) };
            const std::u32string removed = textIn(r);
            if (!edit(r, edits[i].text, kind))
                continue;
            changed = true;
            kind = mMerge = MergeKind::Each;
            const Pos after = mCursor;
            if (r.b <= caret)
            {
                if (caret.line == r.b.line)
                    caret = Pos{ after.line, after.col + (caret.col - r.b.col) };
                else
                    caret.line = caret.line + after.line - r.b.line;
            }
            else if (r.a < caret)
                caret = reindented(r, removed, edits[i].text, caret, after);
        }
        if (!changed)
            return false;
        mCursor = mAnchor = clamp(caret);
        mUndo.back().cursorAfter = mCursor;
        mUndo.back().each        = true;
        mMerge = MergeKind::Each;
        return true;
    }
    // The caret inside a one-line edit: where its letter went when the edit only changed the line's leading space (and
    // trailing space: Format), else the edit's end. In the old indentation: the new one's end.
    static Pos reindented(Range r, const std::u32string& was, const std::u32string& now, Pos caret, Pos after)
    {
        if (r.a.line != r.b.line || now.find(U'\n') != std::u32string::npos)
            return after;
        auto lead = [](const std::u32string& t)
        {
            size_t i = 0;
            while (i < t.size() && (t[i] == U' ' || t[i] == U'\t'))
                ++i;
            return i;
        };
        const size_t oldLead = lead(was), newLead = lead(now), at = caret.col - r.a.col;
        if (at <= oldLead)
            return Pos{ r.a.line, r.a.col + newLead };
        const size_t k = at - oldLead;
        if (was.compare(oldLead, k, now, newLead, k) != 0)
            return after;
        return Pos{ r.a.line, r.a.col + newLead + k };
    }
    // The redo steps dropped (a rename cancelled leaves no trace).
    void dropRedo() { mRedo.clear(); }

    Pos endPos() const { return Pos{ mLines.size() - 1, mLines.back().size() }; }
    std::u32string textIn(Range r) const
    {
        std::u32string out;
        r = Range{ clamp(r.a), clamp(r.b) };
        for (size_t l = r.a.line; l <= r.b.line; ++l)
        {
            const size_t a = l == r.a.line ? r.a.col : 0;
            const size_t b = l == r.b.line ? r.b.col : mLines[l].size();
            out.append(mLines[l], a, b - a);
            if (l != r.b.line)
                out += U'\n';
        }
        return out;
    }

private:
    static constexpr size_t npos = size_t(-1);
    enum class MergeKind
    {
        None,
        Typing,
        Deleting,
        DeletingForward,
        ReplaceAll,
        Each // replaceEach's edits: one step
    };
    struct Edit
    {
        Pos            at;
        std::u32string removed, inserted;
    };
    struct Step
    {
        std::vector<Edit> edits;
        Pos               cursorBefore, anchorBefore, cursorAfter;
        uint64_t          id = 0, before = 0;
        bool              each = false; // made by replaceEach (a later merged one folds into it)
    };

    static bool foldEq(char32_t a, char32_t b, bool matchCase)
    {
        if (matchCase)
            return a == b;
        auto f = [](char32_t c) { return (c >= U'A' && c <= U'Z') ? char32_t(c + 32) : c; };
        return f(a) == f(b);
    }
    static bool matches(const std::u32string& s, size_t at, const std::u32string& q, bool matchCase)
    {
        for (size_t k = 0; k < q.size(); ++k)
            if (!foldEq(s[at + k], q[k], matchCase))
                return false;
        return true;
    }

    size_t countBytes() const
    {
        size_t n = mLines.size() - 1;
        for (const std::u32string& l : mLines)
            for (const char32_t c : l)
                n += utf8Len(c);
        return n;
    }
    static size_t bytesOf(const std::u32string& s)
    {
        size_t n = 0;
        for (const char32_t c : s)
            n += utf8Len(c);
        return n;
    }

    size_t firstNonSpace(size_t line) const
    {
        const std::u32string& l = mLines[line];
        size_t i = 0;
        while (i < l.size() && (l[i] == U' ' || l[i] == U'\t'))
            ++i;
        return i;
    }
    // removeCharOrTab: after spaces, back to the previous stop when all of it is spaces; else one letter.
    size_t removeCount(Pos p) const
    {
        const std::u32string& l = mLines[p.line];
        if (p.col == 0 || l[p.col - 1] != U' ')
            return 1;
        size_t n = p.col % kTab;
        if (n == 0)
            n = kTab;
        for (size_t i = 0; i < n; ++i)
            if (l[p.col - i - 1] != U' ')
                return 1;
        return n;
    }
    Pos wordLeft(Pos p) const
    {
        if (p.col == 0)
            return p.line > 0 ? Pos{ p.line - 1, mLines[p.line - 1].size() } : p;
        const std::u32string& l = mLines[p.line];
        size_t c = p.col;
        while (c > 0 && classOf(l[c - 1]) == Class::Space)
            --c;
        if (c == 0)
            return Pos{ p.line, 0 };
        const Class k = classOf(l[c - 1]);
        if (k == Class::Item)
            return Pos{ p.line, c - 1 };
        while (c > 0 && classOf(l[c - 1]) == k)
            --c;
        return Pos{ p.line, c };
    }
    Pos wordRight(Pos p) const
    {
        const std::u32string& l = mLines[p.line];
        if (p.col >= l.size())
            return p.line + 1 < mLines.size() ? Pos{ p.line + 1, 0 } : p;
        size_t c = p.col;
        const Class k = classOf(l[c]);
        if (k == Class::Item)
            ++c;
        else
            while (c < l.size() && classOf(l[c]) == k)
                ++c;
        while (c < l.size() && classOf(l[c]) == Class::Space)
            ++c;
        return Pos{ p.line, c };
    }
    Pos endOf(Pos at, const std::u32string& s) const
    {
        Pos p = at;
        for (const char32_t c : s)
        {
            if (c == U'\n')
                ++p.line, p.col = 0;
            else
                ++p.col;
        }
        return p;
    }

    // The text replaced, no undo, no limit (undo and redo restore what was there).
    void rawReplace(Range r, const std::u32string& s)
    {
        const std::u32string tail = mLines[r.b.line].substr(r.b.col);
        const std::u32string head = mLines[r.a.line].substr(0, r.a.col);
        const size_t removedBytes = bytesOf(textIn(r));
        mLines.erase(mLines.begin() + std::ptrdiff_t(r.a.line) + 1, mLines.begin() + std::ptrdiff_t(r.b.line) + 1);
        std::vector<std::u32string> parts(1);
        for (const char32_t c : s)
        {
            if (c == U'\n')
                parts.emplace_back();
            else
                parts.back() += c;
        }
        mLines[r.a.line] = head + parts[0];
        for (size_t i = 1; i < parts.size(); ++i)
            mLines.insert(mLines.begin() + std::ptrdiff_t(r.a.line + i), parts[i]);
        mLines[r.a.line + parts.size() - 1] += tail;
        mBytes = mBytes - removedBytes + bytesOf(s);
        ++mTextVersion;
        if (mChanges.size() >= kMaxChanges)
            mChanges.assign(1, Change{ 0, npos, 0 });
        else if (mChanges.empty() || mChanges[0].removed != npos)
        {
            // whole lines in or out (Enter at a line's start, a line deleted): the line after them is untouched
            if (r.a.col == 0 && r.b.col == 0 && (s.empty() || s.back() == U'\n'))
                mChanges.push_back(Change{ r.a.line, r.b.line - r.a.line, parts.size() - 1 });
            else
                mChanges.push_back(Change{ r.a.line, r.b.line - r.a.line + 1, parts.size() });
        }
    }

    // An edit through undo: cut to the byte limit (never inside a letter), merged with the last step when it
    // continues it (typing on, deleting on), the redo dropped.
    bool edit(Range r, std::u32string s, MergeKind kind)
    {
        const std::u32string removed = textIn(r);
        const size_t removedBytes = bytesOf(removed);
        const size_t room = mMaxBytes + removedBytes > mBytes ? mMaxBytes + removedBytes - mBytes : 0;
        if (bytesOf(s) > room)
        {
            size_t used = 0, keep = 0;
            while (keep < s.size() && used + utf8Len(s[keep]) <= room)
                used += utf8Len(s[keep++]);
            s.resize(keep);
        }
        if (removed.empty() && s.empty())
            return false;
        const Pos cursorBefore = mCursor, anchorBefore = mAnchor;
        rawReplace(r, s);
        const Pos after = endOf(r.a, s);
        mCursor = mAnchor = after;
        mGoalCol = npos;
        mRedo.clear();

        bool merged = false;
        if (kind != MergeKind::None && kind == mMerge && !mUndo.empty() && mStep == mUndo.back().id)
        {
            Step& last = mUndo.back();
            Edit& e    = last.edits.back();
            if (kind == MergeKind::Typing && removed.empty() && endOf(e.at, e.inserted) == r.a)
            {
                e.inserted += s;
                merged = true;
            }
            else if (kind == MergeKind::Deleting && s.empty() && e.inserted.empty() && r.b == e.at)
            {
                e.removed = removed + e.removed;
                e.at      = r.a;
                merged    = true;
            }
            else if (kind == MergeKind::DeletingForward && s.empty() && e.inserted.empty() && r.a == e.at)
            {
                e.removed += removed;
                merged = true;
            }
            else if (kind == MergeKind::ReplaceAll || kind == MergeKind::Each)
            {
                last.edits.push_back(Edit{ r.a, removed, s });
                merged = true;
            }
            if (merged)
                last.cursorAfter = after;
        }
        if (!merged)
        {
            Step st;
            st.edits.push_back(Edit{ r.a, removed, s });
            st.cursorBefore = cursorBefore;
            st.anchorBefore = anchorBefore;
            st.cursorAfter  = after;
            st.before       = mStep;
            st.id           = mNextStep++;
            mUndo.push_back(std::move(st));
            mStep = mUndo.back().id;
        }
        mMerge = kind;
        ++mVersion;
        return true;
    }

    bool indentLines(int by)
    {
        const Range  r     = selection();
        const size_t first = r.a.line;
        size_t       last  = r.b.line;
        if (last > first && r.b.col == 0)
            --last; // (a selection ending at a line's start leaves that line)
        bool any = false;
        const Pos cursorBefore = mCursor, anchorBefore = mAnchor;
        Step st;
        for (size_t l = first; l <= last; ++l)
        {
            if (by > 0)
            {
                if (mLines[l].empty())
                    continue;
                const std::u32string add(size_t(by), U' ');
                if (mBytes + add.size() > mMaxBytes)
                    break;
                rawReplace({ Pos{ l, 0 }, Pos{ l, 0 } }, add);
                st.edits.push_back(Edit{ Pos{ l, 0 }, U"", add });
            }
            else
            {
                size_t n = 0;
                while (n < size_t(-by) && n < mLines[l].size() && mLines[l][n] == U' ')
                    ++n;
                if (!n)
                    continue;
                st.edits.push_back(Edit{ Pos{ l, 0 }, std::u32string(n, U' '), U"" });
                rawReplace({ Pos{ l, 0 }, Pos{ l, n } }, U"");
            }
            any = true;
        }
        if (!any)
            return false;
        // the selection kept over the same lines, whole
        const Pos a{ first, 0 };
        const Pos b = last + 1 < mLines.size() && r.b.line > last ? Pos{ last + 1, 0 } : Pos{ last, mLines[last].size() };
        const bool forward = !(mCursor < mAnchor);
        mAnchor = forward ? a : b;
        mCursor = forward ? b : a;
        st.cursorBefore = cursorBefore;
        st.anchorBefore = anchorBefore;
        st.cursorAfter  = mCursor;
        st.before       = mStep;
        st.id           = mNextStep++;
        mUndo.push_back(std::move(st));
        mStep = mUndo.back().id;
        mRedo.clear();
        mMerge   = MergeKind::None;
        mGoalCol = npos;
        ++mVersion;
        return true;
    }

    Mode                        mMode;
    size_t                      mMaxBytes;
    std::vector<std::u32string> mLines{ std::u32string() };
    size_t                      mBytes = 0;
    Pos                         mCursor, mAnchor;
    size_t                      mGoalCol = npos;
    std::vector<Step>           mUndo, mRedo;
    uint64_t                    mStep = 0, mSavedAt = 0, mNextStep = 1, mVersion = 1, mTextVersion = 1;
    MergeKind                   mMerge = MergeKind::None;
    static constexpr size_t     kMaxChanges = 4096;
    std::vector<Change>         mChanges;
};
} // namespace ssedit
