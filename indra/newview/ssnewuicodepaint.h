// #703 What the script and notecard editor draws (board 28b), standard C++ only (tested by
// scripts/check/test_newui_codeedit.cpp): the lines in view as rows of runs, each run one class (its colour, the
// selection, a find match, a problem's wavy line) and the caret a run of its own, so the document draws all of it
// as text and nothing is measured to draw. The view (ssnewuicodeview.h) binds the rows; the editor
// (ssnewuicodeeditor.h) keeps the lines in view and the colours' states.
//
//  - A tab shows as spaces to the next stop of 4 (as the classic editor draws it); columns on screen are counted
//    after that (visualCol / colAtVisual), which is what a click's place is turned back through.
//  - Only the rows in view are made (a 256 KB script is thousands of lines); the colours' state at each line's
//    start is kept for all of them (Colours), worked out again when the text changes.
//  - A problem (a compile error) marks its line in the margin (the number gives way to a dot), puts a wavy line
//    under the word at its place and, when it is the one shown, its message on a row of its own under the line.
#pragma once

#include "ssnewuicodeedit.h"
#include "ssnewuicodesyntax.h"
#include "ssnewuicodefold.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace sscodepaint
{
using ssedit::Pos;
using ssedit::Range;

// a run: its text (tabs already spaces) and its class ("" plain; the token's; "c-sel", "c-fh", "c-on", "c-sq";
// "c-caret" for the caret's own empty run)
struct Seg
{
    std::string t, c;
    std::string s;            // its own style (a chip's icon)
    size_t      a = 0, n = 0; // the text columns it covers: from a, n of them (a chip: 1; the caret, a line break: 0)
    bool        atom = false; // shown as a whole, not letter by letter (a chip, a labelled link): hit at its middle
    bool operator==(const Seg& o) const { return t == o.t && c == o.c && s == o.s && a == o.a && n == o.n && atom == o.atom; }
};
struct Row
{
    int              line = -1;  // the text's line (0-based); a message row has its line's
    int              sub  = 0;   // a wrapped line's row (0 the first)
    std::string      no;         // the line's number as shown ("" when a dot shows instead)
    bool             err = false, cur = false, msg = false;
    bool             chk = false;  // the line's shown mark, or this message, is the check's (while typing), not the save's
    bool             land = false; // the line a jump landed on (tinted a moment)
    int              fold = 0;     // its fold mark: 0 none, 1 open, 2 shut
    std::string      foldChip;     // a shut fold's chip after the text ("4 lines")
    std::string      text;       // a message row's message
    std::string      src;        // a message row's tag: "While typing" or "Last save"
    std::vector<Seg> segs;
    bool operator==(const Row& o) const
    {
        return line == o.line && sub == o.sub && no == o.no && err == o.err && cur == o.cur && msg == o.msg && chk == o.chk && land == o.land &&
               fold == o.fold && foldChip == o.foldChip && text == o.text && src == o.src && segs == o.segs;
    }
};
struct Problem
{
    size_t      line = 0, col = 0;
    std::string text;
    bool        check = false; // the check's (while typing); false: the last save's (the compile's)
};

inline const char* tokClass(sssyntax::Tok t)
{
    switch (t)
    {
        case sssyntax::Tok::Comment: return "c-cm";
        case sssyntax::Tok::String: return "c-str";
        case sssyntax::Tok::Number: return "c-num";
        case sssyntax::Tok::Control: return "c-kw";
        case sssyntax::Tok::Type: return "c-ty";
        case sssyntax::Tok::Event: return "c-ev";
        case sssyntax::Tok::Function: return "c-fn";
        case sssyntax::Tok::Constant: return "c-co";
        case sssyntax::Tok::Preproc: return "c-pp";
        default: return "";
    }
}

// The column on screen of a text column (tabs to the next stop), and back (a column inside a tab's spaces is the
// tab's start, or its end past the middle).
inline size_t visualCol(const std::u32string& l, size_t col)
{
    size_t v = 0;
    for (size_t i = 0; i < col && i < l.size(); ++i)
        v += l[i] == U'\t' ? ssedit::kTab - (v % ssedit::kTab) : 1;
    return v;
}
inline size_t colAtVisual(const std::u32string& l, size_t vcol)
{
    size_t v = 0;
    for (size_t i = 0; i < l.size(); ++i)
    {
        const size_t w = l[i] == U'\t' ? ssedit::kTab - (v % ssedit::kTab) : 1;
        if (vcol < v + w)
            return (vcol - v) * 2 < w ? i : i + 1;
        v += w;
    }
    return l.size();
}

// The colours' state at each line's start, for the whole text, worked out when its text version moves.
class Colours
{
public:
    void update(const ssedit::Buffer& b, sssyntax::Lang lang, const sssyntax::Words* words, bool preproc)
    {
        if (b.textVersion() == mVersion && lang == mLang && words == mWords && preproc == mPreproc)
            return;
        mVersion = b.textVersion();
        mLang    = lang;
        mWords   = words;
        mPreproc = preproc;
        mStates.assign(b.lineCount() + 1, sssyntax::State{});
        std::vector<sssyntax::Span> spans;
        static const sssyntax::Words kNone;
        for (size_t i = 0; i < b.lineCount(); ++i)
            mStates[i + 1] = sssyntax::tokenize(b.lines()[i], mStates[i], lang, words ? *words : kNone, spans, preproc);
    }
    void spans(const ssedit::Buffer& b, size_t line, std::vector<sssyntax::Span>& out) const
    {
        static const sssyntax::Words kNone;
        if (line >= b.lineCount() || line >= mStates.size())
        {
            out.clear();
            return;
        }
        sssyntax::tokenize(b.lines()[line], mStates[line], mLang, mWords ? *mWords : kNone, out, mPreproc);
    }
    bool plain() const { return mWords == nullptr; }
    // worked out again at the next update (the words' kinds changed in place: the region's keyword file came in)
    void invalidate() { mVersion = ~uint64_t(0); }

private:
    uint64_t                     mVersion = 0;
    sssyntax::Lang               mLang    = sssyntax::Lang::LSL;
    const sssyntax::Words*       mWords   = nullptr;
    bool                         mPreproc = false;
    std::vector<sssyntax::State> mStates;
};

// A link on a line: its columns [a, e) and what it shows instead of them ("" its text: a web address).
struct LinkRun
{
    size_t      a = 0, e = 0;
    std::string label;
};

struct Paint
{
    size_t                    top = 0, rows = 30; // the first line in view, how many fit
    bool                      caret = true;       // the caret shows (focused, editable)
    bool                      colours = true;     // a script (a notecard is plain)
    std::vector<Range>        finds;              // the find bar's matches
    int                       findOn = -1;        // the one selected
    std::vector<Problem>      problems;
    int                       problemShown = -1;  // its message under its line
    std::string               checkTag, saveTag;  // a message's tag by its kind ("While typing", "Last save")
    // a script's names a Ctrl+click follows on a line (runs of their own, "c-def"); the line a jump landed on
    std::function<void(size_t line, std::vector<Range>&)> defs;
    long                      land = -1;
    std::vector<Range>        uses;               // the uses of the name at the caret, boxed ("c-use")
    int                       useOn = -1;         // the caret's one ("c-use c-on")
    Range                     field;              // a rename's field ("c-ren"; empty: none), refused ("c-ren bad")
    bool                      fieldBad = false;
    // a script's folds (null: none): the lines a shut one hides are left out, a fold's first line marked, a shut
    // one's chipped with foldLabel(count)
    const ssfold::Folds*                 folds = nullptr;
    std::function<std::string(size_t)>   foldLabel;
    // a notecard: each line's wrap points (the columns its next rows start at; none for a line that fits), the
    // rows of the first line in view scrolled past, and an embedded item's chip text
    const std::vector<std::vector<size_t>>* breaks = nullptr;
    size_t                                  topSub = 0;
    std::function<std::string(char32_t)>    itemLabel;
    std::function<std::string(char32_t)>    itemStyle;
    // a notecard's links on a line: a run of their own, "c-link"; with linkLabels (the reading view) one with a label
    // shows it, whole
    std::function<void(const std::u32string&, std::vector<LinkRun>&)> links;
    bool                                    linkLabels = false;
};

namespace detail
{
// The end of the word at col (the wavy line's length): the word, else one letter.
inline size_t wordEnd(const std::u32string& l, size_t col)
{
    if (col >= l.size())
        return col;
    size_t e = col;
    while (e < l.size() && ssedit::classOf(l[e]) == ssedit::Class::Word)
        ++e;
    return e > col ? e : col + 1;
}
inline void addCut(std::vector<size_t>& cuts, size_t c, size_t max)
{
    if (c <= max)
        cuts.push_back(c);
}
} // namespace detail

// The rows in view: each line cut at every place its class changes (a token's edge, the selection's, a match's,
// a problem's), the caret's run where it stands, a selected line's break shown as one selected space.
inline std::vector<Row> rows(const ssedit::Buffer& b, const Colours& colours, const Paint& p)
{
    std::vector<Row> out;
    if (b.lineCount() == 0)
        return out;
    const Range  sel   = b.selection();
    const Pos    cur   = b.cursor();
    const size_t first = std::min(p.top, b.lineCount() - 1);
    const size_t last  = std::min(b.lineCount(), first + std::max<size_t>(1, p.rows));
    std::vector<sssyntax::Span> spans;
    size_t shown = 0; // (with folds: the visible lines so far)
    for (size_t ln = first; p.folds ? ln < b.lineCount() && shown < std::max<size_t>(1, p.rows) : ln < last;
         ln = p.folds ? p.folds->nextVisible(ln, 1) : ln + 1)
    {
        ++shown;
        const std::u32string& l = b.lines()[ln];
        Row r;
        r.line = int(ln);
        if (p.folds && p.folds->foldable(ln))
        {
            r.fold = p.folds->folded(ln) ? 2 : 1;
            if (r.fold == 2 && p.foldLabel)
                r.foldChip = p.foldLabel(p.folds->hiddenCount(ln));
        }
        r.cur  = ln == cur.line;
        r.land = p.land >= 0 && size_t(p.land) == ln;
        int shownProblem = -1;
        for (size_t k = 0; k < p.problems.size(); ++k)
            if (p.problems[k].line == ln)
            {
                r.err = true;
                if (shownProblem < 0 || int(k) == p.problemShown)
                    shownProblem = int(k);
            }
        r.no  = r.err ? std::string() : std::to_string(ln + 1);
        r.chk = shownProblem >= 0 && p.problems[size_t(shownProblem)].check;

        if (p.colours)
            colours.spans(b, ln, spans);
        else
            spans.clear();
        // the places a run ends
        std::vector<size_t> cuts{ 0, l.size() };
        for (const sssyntax::Span& s : spans)
        {
            detail::addCut(cuts, s.start, l.size());
            detail::addCut(cuts, s.start + s.len, l.size());
        }
        auto rangeCuts = [&](const Range& g)
        {
            if (g.a.line == ln)
                detail::addCut(cuts, g.a.col, l.size());
            if (g.b.line == ln)
                detail::addCut(cuts, g.b.col, l.size());
        };
        rangeCuts(sel);
        std::vector<Range> defRuns;
        if (p.defs)
            p.defs(ln, defRuns);
        for (const Range& g : defRuns)
            rangeCuts(g);
        for (const Range& g : p.uses)
            if (g.a.line <= ln && g.b.line >= ln)
                rangeCuts(g);
        if (!p.field.empty())
            rangeCuts(p.field);
        for (const Range& f : p.finds)
            if (f.a.line <= ln && f.b.line >= ln)
                rangeCuts(f);
        struct Squig
        {
            size_t a, e;
            bool   check;
        };
        std::vector<Squig> squigs;
        for (const Problem& pr : p.problems)
            if (pr.line == ln)
            {
                const size_t a = std::min(pr.col, l.size() ? l.size() - 1 : 0);
                const size_t e = detail::wordEnd(l, a);
                squigs.push_back(Squig{ a, e, pr.check });
                detail::addCut(cuts, a, l.size());
                detail::addCut(cuts, e, l.size());
            }
        const bool caretHere = p.caret && cur.line == ln;
        if (caretHere)
            detail::addCut(cuts, std::min(cur.col, l.size()), l.size());
        const std::vector<size_t>* brk = p.breaks && ln < p.breaks->size() ? &(*p.breaks)[ln] : nullptr;
        if (brk)
            for (size_t c : *brk)
                detail::addCut(cuts, c, l.size());
        std::vector<LinkRun> linkCols;
        if (p.links)
            p.links(l, linkCols);
        for (const LinkRun& k : linkCols)
        {
            detail::addCut(cuts, k.a, l.size());
            detail::addCut(cuts, k.e, l.size());
        }
        // an embedded item is a run of its own (its chip)
        for (size_t k = 0; k < l.size(); ++k)
            if (ssedit::isEmbedded(l[k]))
            {
                cuts.push_back(k);
                cuts.push_back(k + 1);
            }
        std::sort(cuts.begin(), cuts.end());
        cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
        // a labelled link is shown whole: nothing cuts it (the wrap never does, its letters after the first have no width)
        auto labelled = [&](size_t c) -> const LinkRun*
        {
            if (p.linkLabels)
                for (const LinkRun& k : linkCols)
                    if (!k.label.empty() && c >= k.a && c < k.e)
                        return &k;
            return nullptr;
        };
        if (p.linkLabels)
            cuts.erase(std::remove_if(cuts.begin(), cuts.end(), [&](size_t c)
                                      {
                                          const LinkRun* k = labelled(c);
                                          return k && c > k->a;
                                      }),
                       cuts.end());

        auto inRange = [&](const Range& g, size_t c) { return Pos{ ln, c } < g.b && g.a <= Pos{ ln, c }; };
        size_t vcol = 0, nextBreak = 0;
        // the rows of the first line scrolled past are left out
        const size_t skip = ln == first ? p.topSub : 0;
        int          sub  = 0;
        for (size_t i = 0; i + 1 <= cuts.size(); ++i)
        {
            const size_t a = cuts[i];
            if (brk && nextBreak < brk->size() && a == (*brk)[nextBreak])
            {
                ++nextBreak;
                if (size_t(sub) >= skip)
                {
                    Row next;
                    next.line = r.line;
                    next.cur  = r.cur;
                    next.sub  = sub + 1;
                    out.push_back(std::move(r));
                    r = std::move(next);
                }
                else
                {
                    r.segs.clear();
                    r.sub = sub + 1;
                }
                ++sub;
            }
            if (caretHere && a == std::min(cur.col, l.size()))
            {
                Seg c;
                c.c = "c-caret";
                c.a = a;
                r.segs.push_back(std::move(c));
            }
            if (i + 1 == cuts.size())
                break;
            const size_t e = cuts[i + 1];
            if (e <= a)
                continue;
            std::string cls;
            for (const sssyntax::Span& s : spans)
                if (a >= s.start && a < s.start + s.len)
                {
                    cls = tokClass(s.tok);
                    break;
                }
            for (const LinkRun& k : linkCols)
                if (a >= k.a && a < k.e)
                {
                    cls += cls.empty() ? "c-link" : " c-link";
                    break;
                }
            for (const Range& g : defRuns)
                if (inRange(g, a))
                {
                    cls += cls.empty() ? "c-def" : " c-def";
                    break;
                }
            if (!p.field.empty() && inRange(p.field, a))
                cls += std::string(cls.empty() ? "" : " ") + (p.fieldBad ? "c-ren bad" : "c-ren");
            for (size_t k = 0; k < p.uses.size(); ++k)
                if (inRange(p.uses[k], a))
                {
                    cls += cls.empty() ? "c-use" : " c-use";
                    if (int(k) == p.useOn)
                        cls += " c-on";
                    break;
                }
            if (!sel.empty() && inRange(sel, a))
                cls += cls.empty() ? "c-sel" : " c-sel";
            for (size_t k = 0; k < p.finds.size(); ++k)
                if (inRange(p.finds[k], a))
                {
                    cls += cls.empty() ? "c-fh" : " c-fh";
                    if (int(k) == p.findOn)
                        cls += " c-on";
                    break;
                }
            for (const Squig& q : squigs)
                if (a >= q.a && a < q.e)
                {
                    const char* sq = q.check ? "c-sqd" : "c-sq"; // the check's: a thinner, fainter line
                    cls += cls.empty() ? sq : std::string(" ") + sq;
                    break;
                }
            Seg seg;
            seg.c = cls;
            seg.a = a;
            seg.n = e - a;
            if (const LinkRun* k = labelled(a))
            {
                seg.t    = k->label;
                seg.n    = k->e - a;
                seg.atom = true;
                r.segs.push_back(std::move(seg));
                ++vcol;
                continue;
            }
            if (e == a + 1 && ssedit::isEmbedded(l[a]))
            {
                seg.c += seg.c.empty() ? "c-item" : " c-item";
                seg.t = p.itemLabel ? p.itemLabel(l[a]) : std::string("?");
                if (p.itemStyle)
                    seg.s = p.itemStyle(l[a]);
                r.segs.push_back(std::move(seg));
                ++vcol;
                continue;
            }
            for (size_t k = a; k < e; ++k)
            {
                if (l[k] == U'\t')
                {
                    const size_t w = ssedit::kTab - (vcol % ssedit::kTab);
                    seg.t.append(w, ' ');
                    vcol += w;
                }
                else
                {
                    ssedit::appendUtf8(seg.t, l[k]);
                    ++vcol;
                }
            }
            r.segs.push_back(std::move(seg));
        }
        // a selected line break: one selected space after the line
        if (!sel.empty() && sel.a.line <= ln && sel.b.line > ln)
        {
            Seg brSeg;
            brSeg.t = " ";
            brSeg.c = "c-sel";
            brSeg.a = l.size();
            r.segs.push_back(std::move(brSeg));
        }
        out.push_back(std::move(r));
        if (shownProblem >= 0)
        {
            Row m;
            m.line = int(ln);
            m.msg  = true;
            m.chk  = p.problems[size_t(shownProblem)].check;
            m.text = p.problems[size_t(shownProblem)].text;
            m.src  = m.chk ? p.checkTag : p.saveTag;
            out.push_back(std::move(m));
        }
    }
    return out;
}

// A notecard's line wrapped to `width` (the letters' widths from `widthOf`, an item's chip included): the columns its
// next rows start at. A row breaks after the spaces that follow its last word that fits (spaces hang past the edge),
// or inside a word wider than a row; a row takes at least one letter. By column: `widthAt(i)` is the letter at i's
// width; one of no width never starts a row (a labelled link's letters after its first: the label is the first's width).
template <typename WidthAt> std::vector<size_t> wrapLineAt(const std::u32string& l, float width, WidthAt widthAt)
{
    std::vector<size_t> out;
    float  x = 0.f;
    size_t rowStart = 0, after = size_t(-1); // after: the column after the row's last run of spaces
    for (size_t i = 0; i < l.size(); ++i)
    {
        const float w = widthAt(i);
        if (l[i] == U' ')
        {
            x += w;
            after = i + 1;
            continue;
        }
        if (w > 0.f && x + w > width && i > rowStart)
        {
            size_t at = i;
            if (after != size_t(-1) && after > rowStart && after <= i)
                at = after;
            out.push_back(at);
            rowStart = at;
            after    = size_t(-1);
            x        = 0.f;
            for (size_t k = at; k < i; ++k)
                x += widthAt(k);
        }
        x += w;
    }
    return out;
}
// The same by letter: `widthOf(c)`.
template <typename WidthOf> std::vector<size_t> wrapLine(const std::u32string& l, float width, WidthOf widthOf)
{
    return wrapLineAt(l, width, [&](size_t i) { return widthOf(l[i]); });
}

// The first line in view that keeps the cursor's line in view (`margin` lines from the edges where it can).
inline size_t scrollToShow(size_t top, size_t rows, size_t line, size_t lines, size_t margin = 2)
{
    rows = std::max<size_t>(1, rows);
    margin = std::min(margin, (rows - 1) / 2);
    if (line < top + margin)
        top = line > margin ? line - margin : 0;
    else if (line + margin >= top + rows)
        top = line + margin + 1 - rows;
    const size_t maxTop = lines > rows ? lines - rows : 0;
    return std::min(top, maxTop);
}
} // namespace sscodepaint
