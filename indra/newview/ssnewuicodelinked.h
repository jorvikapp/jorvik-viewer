// #703 Rename in place (board 29, decision 28): one field where the name stands, every other place of the name
// changed with it as one types, the whole rename one undo step. Standard C++ only, on the editing model
// (ssnewuicodeedit.h), tested by scripts/check/test_newui_codeedit.cpp.
#pragma once

#include "ssnewuicodeedit.h"

#include <algorithm>
#include <string>
#include <vector>

namespace ssedit
{
// A linked edit: the places of one name (ascending, never overlapping, the same text), the caret kept in the primary
// one. Each change is made in every place by Buffer::replaceEach, folded into one step for the whole session.
class Linked
{
public:
    Linked(std::vector<Range> ranges, size_t primary) : mRanges(std::move(ranges)), mPrimary(std::min(primary, mRanges.empty() ? 0 : mRanges.size() - 1)) {}

    Range                     field() const { return mRanges.empty() ? Range{} : mRanges[mPrimary]; }
    const std::vector<Range>& ranges() const { return mRanges; }
    std::u32string            text(const Buffer& b) const { return b.textIn(field()); }
    bool                      edited() const { return mEdited; }

    bool type(Buffer& b, char32_t c) { return change(b, offset(b), offset(b), std::u32string(1, c)); }
    bool backspace(Buffer& b)
    {
        const size_t o = offset(b);
        return o > 0 && change(b, o - 1, o, U"");
    }
    bool del(Buffer& b)
    {
        const size_t o = offset(b);
        return o < length() && change(b, o, o + 1, U"");
    }
    bool left(Buffer& b) { return moveTo(b, offset(b) > 0 ? offset(b) - 1 : npos); }
    bool right(Buffer& b) { return moveTo(b, offset(b) < length() ? offset(b) + 1 : npos); }
    bool home(Buffer& b) { return moveTo(b, offset(b) > 0 ? 0 : npos); }
    bool end(Buffer& b) { return moveTo(b, offset(b) < length() ? length() : npos); }
    // Esc: the session's step taken back, and no redo of it left
    void cancel(Buffer& b)
    {
        if (!mEdited)
            return;
        b.undo();
        b.dropRedo();
        mEdited = false;
    }

private:
    static constexpr size_t npos = size_t(-1);
    std::vector<Range> mRanges;
    size_t             mPrimary = 0;
    bool               mEdited = false;

    size_t length() const { return mRanges.empty() ? 0 : field().b.col - field().a.col; }
    // the caret's place in the field (kept inside it)
    size_t offset(const Buffer& b) const
    {
        const Range f = field();
        const Pos   c = b.cursor();
        if (c.line != f.a.line || c.col < f.a.col) return 0;
        return std::min(c.col - f.a.col, length());
    }
    bool moveTo(Buffer& b, size_t o)
    {
        if (o == npos || mRanges.empty()) return false;
        b.setCursor(Pos{ field().a.line, field().a.col + o }, false);
        return true;
    }
    // [from, to) of the field replaced by `with` in every place
    bool change(Buffer& b, size_t from, size_t to, const std::u32string& with)
    {
        if (mRanges.empty()) return false;
        std::vector<Replacement> edits;
        for (const Range& r : mRanges)
            edits.push_back(Replacement{ Range{ Pos{ r.a.line, r.a.col + from }, Pos{ r.a.line, r.a.col + to } }, with });
        if (!b.replaceEach(edits, mEdited))
            return false;
        mEdited = true;
        // each place moves by the change in the places before it on its line, and grows or shrinks by it
        const long delta = long(with.size()) - long(to - from);
        size_t     before = 0;
        for (size_t i = 0; i < mRanges.size(); ++i)
        {
            before = i > 0 && mRanges[i - 1].a.line == mRanges[i].a.line ? before + 1 : 0;
            const long len   = long(mRanges[i].b.col - mRanges[i].a.col);
            mRanges[i].a.col = size_t(long(mRanges[i].a.col) + long(before) * delta);
            mRanges[i].b.col = size_t(long(mRanges[i].a.col) + len + delta);
        }
        return moveTo(b, from + with.size());
    }
};
} // namespace ssedit
