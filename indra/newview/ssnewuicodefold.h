// #703 Folding (board 29, decision 28): which lines of the script window's code are hidden under a shut fold. Each fold
// is a range from the script model (Model::folds(): a function, state, event or block over two lines or more); shut,
// it hides lines a.line + 1 .. b.line, its first line staying with a chip of how many. Not saved. Standard C++ only,
// tested by scripts/check/test_newui_codeedit.cpp.
//  - A new build (setFoldable) keeps a shut fold whose first line still starts one (with its new end); the rest open.
//  - An edit (edited, the buffer's changes) moves the folds below it; one whose lines changed opens (an edit of its
//    first line alone keeps it); the whole text replaced opens all.
//  - The editor counts rows by visible lines (visibleCount / visibleIndex / lineAt), Up / Down step over a shut fold
//    (nextVisible), and a line it must show (a jump, a find, a problem) opens what hides it (reveal).
#pragma once

#include "ssnewuicodeedit.h"

#include <algorithm>
#include <map>
#include <utility>
#include <vector>

namespace ssfold
{
class Folds
{
public:
    void setFoldable(std::vector<ssedit::Range> r)
    {
        mFoldable.clear();
        for (const ssedit::Range& f : r)
            if (f.b.line > f.a.line)
                mFoldable[f.a.line] = std::max(mFoldable[f.a.line], f.b.line);
        std::map<size_t, size_t> kept;
        for (const auto& [a, b] : mShut)
            if (auto it = mFoldable.find(a); it != mFoldable.end())
                kept[a] = it->second;
        mShut.swap(kept);
    }
    bool foldable(size_t line) const { return mFoldable.count(line) != 0; }
    bool folded(size_t line) const { return mShut.count(line) != 0; }
    bool any() const { return !mShut.empty(); }
    // Shut it (it can fold) or open it: whether it changed.
    bool toggle(size_t line)
    {
        if (mShut.erase(line))
            return true;
        auto it = mFoldable.find(line);
        if (it == mFoldable.end())
            return false;
        mShut[line] = it->second;
        return true;
    }
    bool   hidden(size_t line) const { return std::any_of(mShut.begin(), mShut.end(), [&](const auto& f) { return line > f.first && line <= f.second; }); }
    size_t hiddenCount(size_t line) const
    {
        auto it = mShut.find(line);
        return it == mShut.end() ? 0 : it->second - it->first;
    }
    // Every shut fold over the line opened: whether one was.
    bool reveal(size_t line)
    {
        bool any = false;
        for (auto it = mShut.begin(); it != mShut.end();)
            if (line > it->first && line <= it->second)
            {
                it  = mShut.erase(it);
                any = true;
            }
            else
                ++it;
        return any;
    }
    void edited(const std::vector<ssedit::Buffer::Change>& changes)
    {
        for (const ssedit::Buffer::Change& c : changes)
        {
            if (c.removed == size_t(-1))
            {
                mShut.clear();
                mFoldable.clear();
                return;
            }
            mFoldable = moved(mFoldable, c, false);
            mShut     = moved(mShut, c, true);
        }
    }
    // The next line in that direction no shut fold hides (the line itself when there is none).
    size_t nextVisible(size_t line, int dir) const
    {
        if (dir < 0)
        {
            for (size_t l = line; l-- > 0;)
                if (!hidden(l))
                    return l;
            return line;
        }
        size_t l = line + 1;
        for (const Span& s : spans())
            if (l >= s.first && l <= s.second)
                l = s.second + 1;
        return l;
    }
    // Rows by visible lines: how many of the first `lines` show, a line's row, a row's line.
    size_t visibleCount(size_t lines) const
    {
        size_t n = lines;
        for (const Span& s : spans())
            if (s.first < lines)
                n -= std::min(s.second + 1, lines) - s.first;
        return n;
    }
    size_t visibleIndex(size_t line) const
    {
        size_t n = line;
        for (const Span& s : spans())
            if (s.first < line)
                n -= std::min(s.second + 1, line) - s.first;
        return n;
    }
    size_t lineAt(size_t index) const
    {
        size_t line = index;
        for (const Span& s : spans())
            if (s.first <= line)
                line += s.second - s.first + 1;
            else
                break;
        return line;
    }

private:
    using Span = std::pair<size_t, size_t>; // hidden lines, first..last
    std::map<size_t, size_t> mFoldable;     // a fold's first line -> its last
    std::map<size_t, size_t> mShut;

    // the hidden lines as spans, merged, in order
    std::vector<Span> spans() const
    {
        std::vector<Span> out;
        for (const auto& [a, b] : mShut)
        {
            if (!out.empty() && a + 1 <= out.back().second + 1)
                out.back().second = std::max(out.back().second, b);
            else
                out.emplace_back(a + 1, b);
        }
        return out;
    }
    // folds after an edit: lines [c.line, c.line + removed) became `added` lines
    static std::map<size_t, size_t> moved(const std::map<size_t, size_t>& in, const ssedit::Buffer::Change& c, bool shut)
    {
        std::map<size_t, size_t> out;
        const long   delta = long(c.added) - long(c.removed);
        const size_t end   = c.line + c.removed; // the first line after the change
        for (const auto& [a, b] : in)
        {
            if (end <= a)
                out[size_t(long(a) + delta)] = size_t(long(b) + delta); // (all of it below the change)
            else if (c.line > b)
                out[a] = b; // (above it)
            else if (c.line == a && c.removed == 1 && c.added == 1)
                out[a] = b; // (its first line edited in place)
            else if (!shut && c.line > a && long(b) + delta > long(a))
                out[a] = size_t(long(b) + delta); // (inside it: a fold that can still be, its end moved)
        }
        return out;
    }
};
} // namespace ssfold
