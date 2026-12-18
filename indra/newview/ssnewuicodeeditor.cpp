// #703 The script and notecard editor's controller (ssnewuicodeeditor.h).
#include "llviewerprecompiledheaders.h"

#include "ssnewuicodeeditor.h"
#include "ssnewuiscriptwords.h"
#include "ssnewuiwindow.h"

#include "llclipboard.h"
#include "lltrans.h"
#include "llstring.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/Event.h>

#include <algorithm>
#include <cmath>

namespace
{
constexpr F64   kBlinkHalf    = 0.53;  // the caret's on and off halves (LLTextBase's CURSOR_FLASH_DELAY)
constexpr F64   kMultiPress   = 0.45;  // a second / third press this soon after is a double / triple
constexpr float kLineDp       = 20.f;  // .cer's height
constexpr float kPadDp        = 6.f;   // .ced's padding above and below
constexpr int   kWheelLines   = 3;
constexpr size_t kSideMargin  = 4;     // columns kept between the caret and the side it scrolls from
constexpr size_t kCompRows    = 8;     // the completion list's rows
constexpr size_t kCompFrom    = 2;     // letters typed before it offers
constexpr float  kGutterDp    = 46.f;  // .ceno's width
constexpr float  kCompWDp     = 400.f; // .cecomp's width
constexpr float  kCompRowDp   = 22.f;  // .cecr's line
constexpr float  kReadLineDp  = 22.f;  // .ced.read .cer's height
constexpr float  kChipDp      = 32.f;  // a chip's width past its text: .c-item's padding (23 + 7) and margin (1 + 1)

LLWString toLL(const std::u32string& s)
{
    LLWString w;
    w.reserve(s.size());
    for (const char32_t c : s)
        w += llwchar(c);
    return w;
}
} // namespace

SSCodeEditor::SSCodeEditor(ssedit::Mode mode, size_t maxBytes) : mBuf(mode, maxBytes)
{
    mPaint.colours = mode == ssedit::Mode::Code;
    mCompletion    = mode == ssedit::Mode::Code;
}

void SSCodeEditor::setCompletion(bool on)
{
    mCompletion = on;
    if (!on)
        compClose();
}

void SSCodeEditor::setWrap(bool on, bool reading)
{
    mWrap    = on;
    mReading = on && reading;
    mPaint.breaks = on ? &mBreaks : nullptr;
    mPaint.topSub = 0;
    mLaidW        = -1.f;
    mForce        = true;
}

// ---- wrapped rows ----

size_t SSCodeEditor::rowCount() const
{
    if (folding())
        return mFolds.visibleCount(mBuf.lineCount());
    if (!mWrap || mRowStart.size() != mBuf.lineCount() + 1)
        return mBuf.lineCount();
    return mRowStart.back();
}

size_t SSCodeEditor::topRow() const
{
    if (folding())
        return mFolds.visibleIndex(mPaint.top);
    if (!mWrap || mPaint.top >= mRowStart.size())
        return mPaint.top;
    return mRowStart[mPaint.top] + mPaint.topSub;
}

void SSCodeEditor::setTopRow(size_t row)
{
    row = std::min(row, maxTopRow());
    if (folding())
    {
        mPaint.top    = std::min(mFolds.lineAt(row), mBuf.lineCount() ? mBuf.lineCount() - 1 : 0);
        mPaint.topSub = 0;
        return;
    }
    if (!mWrap || mRowStart.size() != mBuf.lineCount() + 1)
    {
        mPaint.top    = std::min(row, mBuf.lineCount() ? mBuf.lineCount() - 1 : 0);
        mPaint.topSub = 0;
        return;
    }
    const size_t line = size_t(std::upper_bound(mRowStart.begin(), mRowStart.end(), row) - mRowStart.begin()) - 1;
    mPaint.top    = std::min(line, mBuf.lineCount() - 1);
    mPaint.topSub = row - mRowStart[mPaint.top];
}

size_t SSCodeEditor::rowOf(ssedit::Pos p) const
{
    if (folding())
        return mFolds.visibleIndex(p.line);
    if (!mWrap || p.line >= mBreaks.size() || mRowStart.size() != mBuf.lineCount() + 1)
        return p.line;
    const std::vector<size_t>& b = mBreaks[p.line];
    return mRowStart[p.line] + size_t(std::upper_bound(b.begin(), b.end(), p.col) - b.begin());
}

float SSCodeEditor::widthOf(char32_t c) const
{
    auto it = mCharW.find(c);
    return it != mCharW.end() ? it->second : mM.charPx;
}

// The wrap points again when the text, the width or the font changed (a line kept as it was keeps its points).
void SSCodeEditor::layout(SSNewUIWindow& w)
{
    if (!mWrap || !mM.ok || !w.doc)
        return;
    Rml::Element* ced = w.doc->GetElementById("ced");
    if (!ced)
        return;
    // the text's width: the editor's content box (a notecard has no gutter; its rows are as wide)
    const float width = ced->GetBox().GetSize(Rml::BoxArea::Content).x - 1.f;
    const float font  = mM.charPx;
    if (std::fabs(width - mLaidW) < 0.5f && std::fabs(font - mLaidFont) < 0.01f && mBuf.textVersion() == mLaidVersion)
        return;
    if (std::fabs(font - mLaidFont) >= 0.01f)
        mCharW.clear();
    auto charW = [&](char32_t c) -> float
    {
        auto it = mCharW.find(c);
        if (it != mCharW.end())
            return it->second;
        float px;
        if (ssedit::isEmbedded(c))
            px = float(Rml::ElementUtilities::GetStringWidth(ced, itemLabel ? itemLabel(c) : std::string("?"))) + kChipDp * mM.dp;
        else
        {
            std::string one;
            ssedit::appendUtf8(one, c == U'\t' ? U' ' : c);
            px = float(Rml::ElementUtilities::GetStringWidth(ced, one));
            if (c == U'\t')
                px *= float(ssedit::kTab);
        }
        mCharW[c] = px;
        return px;
    };
    std::unordered_map<std::u32string, std::vector<size_t>> before;
    if (std::fabs(width - mLaidW) < 0.5f && std::fabs(font - mLaidFont) < 0.01f)
        for (size_t i = 0; i < mBreaks.size() && i < mLaidLines.size(); ++i)
            before.emplace(mLaidLines[i], mBreaks[i]);
    mBreaks.assign(mBuf.lineCount(), {});
    mRowStart.assign(mBuf.lineCount() + 1, 0);
    for (size_t i = 0; i < mBuf.lineCount(); ++i)
    {
        const std::u32string& l = mBuf.lines()[i];
        auto it = before.find(l);
        if (it != before.end())
            mBreaks[i] = it->second;
        else if (mReading && findLinks)
        {
            // a labelled link: as wide as its label, its letters after the first none (never cut)
            std::vector<sscodepaint::LinkRun> links;
            findLinks(l, links);
            mBreaks[i] = sscodepaint::wrapLineAt(l, std::max(1.f, width), [&](size_t k) -> float
            {
                for (const sscodepaint::LinkRun& r : links)
                    if (!r.label.empty() && k >= r.a && k < r.e)
                        return k == r.a ? float(Rml::ElementUtilities::GetStringWidth(ced, r.label)) : 0.f;
                return charW(l[k]);
            });
        }
        else
            mBreaks[i] = sscodepaint::wrapLine(l, std::max(1.f, width), charW);
        mRowStart[i + 1] = mRowStart[i] + mBreaks[i].size() + 1;
    }
    mLaidLines   = mBuf.lines();
    mLaidW       = width;
    mLaidFont    = font;
    mLaidVersion = mBuf.textVersion();
    mPaint.topSub = std::min(mPaint.topSub, mPaint.top < mBreaks.size() ? mBreaks[mPaint.top].size() : size_t(0));
    mForce = true;
}

// Up / Down (Page Up / Down) through wrapped rows, the x kept from where the moves started.
bool SSCodeEditor::wrapMove(int by, bool extend)
{
    if (mRowStart.size() != mBuf.lineCount() + 1 || mBreaks.size() != mBuf.lineCount())
        return false;
    const ssedit::Pos c = mBuf.cursor();
    auto rowCols = [&](size_t line, size_t sub, size_t& a, size_t& b)
    {
        const std::vector<size_t>& br = mBreaks[line];
        a = sub == 0 ? 0 : br[sub - 1];
        b = sub < br.size() ? br[sub] : mBuf.lines()[line].size();
    };
    const size_t from = rowOf(c);
    if (mGoalX < 0.f)
    {
        size_t a, b;
        rowCols(c.line, from - mRowStart[c.line], a, b);
        float x = 0.f;
        for (size_t k = a; k < c.col && k < mBuf.lines()[c.line].size(); ++k)
            x += widthOf(mBuf.lines()[c.line][k]);
        mGoalX = x;
    }
    const long long last = static_cast<long long>(rowCount()) - 1;
    const long long to   = std::max<long long>(0, std::min<long long>(last, static_cast<long long>(from) + by));
    if (size_t(to) == from)
    {
        // the first row up: the text's start; the last down: its end (as a line editor)
        mBuf.setCursor(by < 0 ? ssedit::Pos{ 0, 0 } : ssedit::Pos{ mBuf.lineCount() - 1, mBuf.lines().back().size() }, extend);
        return true;
    }
    const size_t line = size_t(std::upper_bound(mRowStart.begin(), mRowStart.end(), size_t(to)) - mRowStart.begin()) - 1;
    const size_t sub  = size_t(to) - mRowStart[line];
    size_t a, b;
    rowCols(line, sub, a, b);
    const std::u32string& l = mBuf.lines()[line];
    size_t col = a;
    float  x   = 0.f;
    while (col < b)
    {
        const float wch = widthOf(l[col]);
        if (x + wch / 2.f > mGoalX)
            break;
        x += wch;
        ++col;
    }
    if (col == b && sub < mBreaks[line].size() && col > a)
        --col; // (the row's end on a wrapped row is its last letter: the point after it starts the next row)
    const float keep = mGoalX;
    mBuf.setCursor(ssedit::Pos{ line, col }, extend);
    mGoalX = keep;
    return true;
}

// A press in wrapped rows: the row under it from the rows the document has, the column from its runs' widths.
ssedit::Pos SSCodeEditor::hitWrap(SSNewUIWindow& w, float x, float y) const
{
    Rml::Element* rowsEl = w.doc ? w.doc->GetElementById("cerows") : nullptr;
    if (!rowsEl || mBuf.lineCount() == 0 || mShownRowsV.empty())
        return mBuf.cursor();
    const int n = std::min<int>(rowsEl->GetNumChildren(), int(mShownRowsV.size()));
    if (n == 0)
        return mBuf.cursor();
    int at = -1;
    for (int i = 0; i < n; ++i)
    {
        Rml::Element* r = rowsEl->GetChild(i);
        const float   top = r->GetAbsoluteTop(), bottom = top + r->GetOffsetHeight();
        if (i == 0 && y < top)
        {
            // above the rows: the row before the view (a drag scrolls up)
            const size_t row = topRow();
            if (row == 0)
                return ssedit::Pos{};
            const size_t line = size_t(std::upper_bound(mRowStart.begin(), mRowStart.end(), row - 1) - mRowStart.begin()) - 1;
            const size_t sub  = row - 1 - mRowStart[std::min(line, mRowStart.size() - 1)];
            return mBuf.clamp(ssedit::Pos{ line, sub == 0 || line >= mBreaks.size() ? 0 : mBreaks[line][sub - 1] });
        }
        if (y >= top && y < bottom)
        {
            at = i;
            break;
        }
    }
    if (at < 0) // under the last row: the end of the text in view
    {
        const sscodepaint::Row& last = mShownRowsV[size_t(n - 1)];
        return mBuf.clamp(ssedit::Pos{ size_t(last.line) + (last.line + 1 < int(mBuf.lineCount()) ? 1 : 0), size_t(-1) });
    }
    const sscodepaint::Row& row = mShownRowsV[size_t(at)];
    const size_t ln = std::min(size_t(std::max(0, row.line)), mBuf.lineCount() - 1);
    if (row.msg)
        return mBuf.clamp(ssedit::Pos{ ln, size_t(-1) });
    Rml::Element* shift = rowsEl->GetChild(at)->QuerySelector(".ceshift");
    size_t rowA = 0, rowB = mBuf.lines()[ln].size();
    if (ln < mBreaks.size())
    {
        const std::vector<size_t>& br = mBreaks[ln];
        rowA = row.sub == 0 ? 0 : br[size_t(row.sub - 1)];
        if (size_t(row.sub) < br.size())
            rowB = br[size_t(row.sub)] > rowA ? br[size_t(row.sub)] - 1 : rowA;
    }
    if (!shift)
        return ssedit::Pos{ ln, rowA };
    // the runs, in order, are the row's segs
    const int spans = std::min<int>(shift->GetNumChildren(), int(row.segs.size()));
    for (int i = 0; i < spans; ++i)
    {
        const sscodepaint::Seg& sg = row.segs[size_t(i)];
        if (sg.n == 0)
            continue;
        Rml::Element* e   = shift->GetChild(i);
        const float   l   = e->GetAbsoluteLeft(), wdt = e->GetOffsetWidth();
        if (x >= l + wdt)
            continue;
        if (x < l)
            return ssedit::Pos{ ln, sg.a };
        if (sg.atom || sg.c.find("c-item") != std::string::npos)
            return ssedit::Pos{ ln, x < l + wdt / 2.f ? sg.a : sg.a + sg.n };
        // within the run: the letter boundary nearest x
        const std::u32string& text = mBuf.lines()[ln];
        float px = l;
        for (size_t k = 0; k < sg.n; ++k)
        {
            const float wch = widthOf(text[sg.a + k]);
            if (x < px + wch / 2.f)
                return ssedit::Pos{ ln, sg.a + k };
            px += wch;
        }
        return ssedit::Pos{ ln, std::min(sg.a + sg.n, rowB) };
    }
    return ssedit::Pos{ ln, rowB };
}

// The embedded item whose chip `target` is (in a row the document has), 0 when it is none.
static char32_t itemOfChip(Rml::Element* target, const std::vector<sscodepaint::Row>& rows, const ssedit::Buffer& buf)
{
    if (!target || !target->IsClassSet("c-item"))
        return 0;
    Rml::Element* shift = target->GetParentNode();
    Rml::Element* tx    = shift ? shift->GetParentNode() : nullptr;
    Rml::Element* row   = tx ? tx->GetParentNode() : nullptr;
    Rml::Element* all   = row ? row->GetParentNode() : nullptr;
    if (!all)
        return 0;
    int r = -1, k = -1;
    for (int i = 0; i < all->GetNumChildren(); ++i)
        if (all->GetChild(i) == row)
            r = i;
    for (int i = 0; i < shift->GetNumChildren(); ++i)
        if (shift->GetChild(i) == target)
            k = i;
    if (r < 0 || k < 0 || size_t(r) >= rows.size() || size_t(k) >= rows[size_t(r)].segs.size())
        return 0;
    const sscodepaint::Seg& sg = rows[size_t(r)].segs[size_t(k)];
    const int line = rows[size_t(r)].line;
    if (line < 0 || size_t(line) >= buf.lineCount() || sg.a >= buf.lines()[size_t(line)].size())
        return 0;
    const char32_t c = buf.lines()[size_t(line)][sg.a];
    return ssedit::isEmbedded(c) ? c : 0;
}

// ---- words, completion and hover help ----

bool SSCodeEditor::wordAround(ssedit::Pos p, ssedit::Range& r) const
{
    if (p.line >= mBuf.lineCount())
        return false;
    const std::u32string& l    = mBuf.lines()[p.line];
    const bool            luau = mLang == sssyntax::Lang::Luau;
    size_t                a = std::min(p.col, l.size()), b = a;
    while (a > 0 && sswords::wordLetter(l[a - 1], luau))
        --a;
    while (b < l.size() && sswords::wordLetter(l[b], luau))
        ++b;
    if (a == b || (l[a] >= U'0' && l[a] <= U'9'))
        return false;
    r = ssedit::Range{ ssedit::Pos{ p.line, a }, ssedit::Pos{ p.line, b } };
    return true;
}

std::string SSCodeEditor::wordAtCaret() const
{
    ssedit::Range r;
    const ssedit::Pos p = mBuf.hasSelection() ? mBuf.selection().a : mBuf.cursor();
    if (!wordAround(p, r))
        return std::string();
    const std::u32string& l = mBuf.lines()[r.a.line];
    const std::string     w = ssedit::toUtf8(l.substr(r.a.col, r.b.col - r.a.col));
    return sswords::words(mLang).find(w) ? w : std::string();
}

namespace
{
// A word of the language's kind in the completion list: "function · vector", "constant · integer", "event", ...
std::string languageKind(const sswords::Entry& e)
{
    auto typed = [](const char* kind, const std::string& type)
    {
        if (type.empty())
            return LLTrans::getString(kind);
        LLStringUtil::format_map_t args;
        args["[KIND]"] = LLTrans::getString(kind);
        args["[TYPE]"] = type;
        return LLTrans::getString("NewUIScriptKindTyped", args);
    };
    switch (e.tok)
    {
        case sssyntax::Tok::Function: return typed("NewUIScriptKindFunction", e.ret);
        case sssyntax::Tok::Constant: return typed("NewUIScriptKindConstant", e.value.substr(0, e.value.find(' ')));
        case sssyntax::Tok::Event: return LLTrans::getString("NewUIScriptKindEvent");
        case sssyntax::Tok::Control: return LLTrans::getString("NewUIScriptKindKeyword");
        case sssyntax::Tok::Type: return LLTrans::getString("NewUIScriptKindType");
        default: return std::string();
    }
}
} // namespace

void SSCodeEditor::compClose()
{
    mComp.open = false;
    mComp.rows.clear();
}

// After a letter typed or one taken back: the words that start with the word before the caret, outside comments and
// strings, once it has kCompFrom letters; closed when none is left or the one left is the word itself.
void SSCodeEditor::compUpdate()
{
    ssedit::Range r;
    const ssedit::Pos c = mBuf.cursor();
    if (!mCompletion || mReadOnly || mBuf.hasSelection() || !wordAround(c, r) || r.b != c || c.col - r.a.col < kCompFrom)
        return compClose();
    const sswords::Set& set = sswords::words(mLang);
    mColours.update(mBuf, mLang, &set.words, mPreproc);
    std::vector<sssyntax::Span> spans;
    mColours.spans(mBuf, c.line, spans);
    for (const sssyntax::Span& s : spans)
        if (r.a.col >= s.start && r.a.col < s.start + s.len && (s.tok == sssyntax::Tok::Comment || s.tok == sssyntax::Tok::String))
            return compClose();
    const std::u32string& l      = mBuf.lines()[c.line];
    const std::string     prefix = ssedit::toUtf8(l.substr(r.a.col, c.col - r.a.col));
    // the script's own names first (the window's), then the language's
    std::vector<CompItem> items;
    if (ownNames)
        ownNames(c, prefix, items);
    if (items.size() > kCompRows)
        items.resize(kCompRows);
    for (const sswords::Entry* e : set.starting(prefix, kCompRows))
    {
        if (items.size() >= kCompRows)
            break;
        if (std::any_of(items.begin(), items.end(), [e](const CompItem& i) { return i.name == e->name; }))
            continue;
        CompItem it;
        it.name = e->name;
        it.call = e->tok == sssyntax::Tok::Function || e->tok == sssyntax::Tok::Event;
        if (it.call)
            it.args = "(" + e->args + ")";
        else if (!e->value.empty())
            it.args = "  " + e->value;
        it.kind = languageKind(*e);
        it.doc  = sswords::firstLine(e->tip);
        items.push_back(std::move(it));
    }
    if (items.empty() || (items.size() == 1 && items[0].name == prefix))
        return compClose();
    const std::string hotName = mComp.open && size_t(mComp.hot) < mComp.rows.size() ? mComp.rows[size_t(mComp.hot)].name : std::string();
    mComp.open = true;
    mComp.word = r;
    mComp.rows.clear();
    mComp.hot = 0;
    for (CompItem& it : items)
    {
        if (it.name == hotName)
            mComp.hot = int(mComp.rows.size());
        mComp.rows.push_back(std::move(it));
    }
}

// The hot word in place of the word typed; a function or an event gets its "(" unless one follows already.
bool SSCodeEditor::compAccept()
{
    if (!mComp.open || size_t(mComp.hot) >= mComp.rows.size())
        return false;
    const CompItem e = mComp.rows[size_t(mComp.hot)];
    compClose();
    ssedit::Range r = mComp.word;
    const ssedit::Pos c = mBuf.cursor();
    if (r.a.line != c.line || r.a.col > c.col)
        return false;
    // the whole word under the caret is replaced (the letters after the caret too)
    ssedit::Range whole;
    if (wordAround(c, whole) && whole.a == r.a)
        r.b = whole.b;
    else
        r.b = c;
    std::u32string text = ssedit::fromUtf8(e.name);
    const std::u32string& l = mBuf.lines()[r.a.line];
    const bool paren = e.call && !(r.b.col < l.size() && l[r.b.col] == U'(');
    if (paren)
        text += U'(';
    edited(mBuf.replace(r, text));
    return true;
}

void SSCodeEditor::addEvents(ssparts::Events& events, SSNewUIWindow& w)
{
    for (const char* n : { "ceDown", "ceMove", "ceUp", "ceDbl", "ceWheel", "ceText", "ceFocus", "ceBlur", "ceHover" })
    {
        const std::string name = n;
        events.on(name, [this, &w, name](Rml::Event& e, const ssparts::EvArgs&) { event(w, name, e); });
    }
    // the uses' pill: the previous / next place selected (the press is the pill's: the caret does not go there first)
    for (const char* n : { "ceUsePrev", "ceUseNext" })
    {
        const int dir = std::string(n) == "ceUsePrev" ? -1 : 1;
        events.on(n, [this, dir](Rml::Event& e, const ssparts::EvArgs&)
                  {
                      e.StopPropagation();
                      const int count = int(mPaint.uses.size());
                      if (SSNewUIWindow::buttonOf(e) != 0 || count == 0)
                          return;
                      const int at = mPaint.useOn < 0 ? (dir > 0 ? -1 : 0) : mPaint.useOn;
                      select(mPaint.uses[size_t((at + dir + count) % count)]);
                  });
    }
    // a fold's mark or chip: shut or open it (the press is the mark's: the caret does not go there); a caret it would
    // hide goes to the fold's first line
    events.on("ceFold", [this](Rml::Event& e, const ssparts::EvArgs& a)
              {
                  e.StopPropagation();
                  const int line = a.num(0);
                  if (SSNewUIWindow::buttonOf(e) != 0 || line < 0 || !mPaint.folds || !mFolds.toggle(size_t(line)))
                      return;
                  if (mFolds.hidden(mBuf.cursor().line) || mFolds.hidden(mBuf.selection().a.line))
                      mBuf.setCursor(ssedit::Pos{ size_t(line), mBuf.lines()[size_t(line)].size() }, false);
                  mForce = true;
                  moved();
              });
    events.on("ceComp", [this](Rml::Event& e, const ssparts::EvArgs& a)
              {
                  e.StopPropagation(); // (the caret stays: the press is the list's)
                  if (SSNewUIWindow::buttonOf(e) == 0)
                      pickCompletion(a.num(0));
              });
}

void SSCodeEditor::pickCompletion(int row)
{
    if (!mComp.open || row < 0 || size_t(row) >= mComp.rows.size())
        return;
    mComp.hot = row;
    compAccept();
}

void SSCodeEditor::swapBuffer(ssedit::Buffer& other)
{
    endLinked(); // (a rename's places are in the text going away)
    std::swap(mBuf, other);
    compClose();
    mColours.invalidate();
    mLaidVersion  = ~uint64_t(0);
    mShownVersion = ~uint64_t(0);
    mScrollCol    = 0;
    mDragging     = false;
    mItemDown     = 0;
    mLinkDown     = false;
    mGoalX        = -1.f;
    mForce        = true;
    follow();
}

bool SSCodeEditor::pointerPos(SSNewUIWindow& w, ssedit::Pos& p)
{
    if (mHoverX < 0.f || !measure(w))
        return false;
    p = mWrap ? hitWrap(w, mHoverX, mHoverY) : hit(w, mHoverX, mHoverY);
    return true;
}

std::string SSCodeEditor::hoverHelp(SSNewUIWindow& w) const
{
    if (!mPaint.colours || mHoverX < 0.f || mDragging || !mM.ok || mComp.open)
        return std::string();
    Rml::Element* rowsEl = w.doc ? w.doc->GetElementById("cerows") : nullptr;
    if (!rowsEl)
        return std::string();
    // the row under the pointer (not a problem's message), its line
    const int n  = rowsEl->GetNumChildren();
    size_t    ln = mPaint.top;
    Rml::Element* rowEl = nullptr;
    for (int i = 0; i < n; ++i)
    {
        Rml::Element* r = rowsEl->GetChild(i);
        const bool    msg = r->IsClassSet("msg");
        if (i > 0 && !msg)
            ln = folding() ? mFolds.nextVisible(ln, 1) : ln + 1;
        const float top = r->GetAbsoluteTop();
        if (mHoverY >= top && mHoverY < top + r->GetOffsetHeight())
        {
            rowEl = msg ? nullptr : r;
            break;
        }
    }
    Rml::Element* shift = rowEl ? rowEl->QuerySelector(".ceshift") : nullptr;
    if (!shift || ln >= mBuf.lineCount())
        return std::string();
    const float dx = mHoverX - shift->GetAbsoluteLeft();
    if (dx < 0.f)
        return std::string();
    const std::u32string& l = mBuf.lines()[ln];
    const size_t col = sscodepaint::colAtVisual(l, size_t(dx / mM.charPx));
    if (col >= l.size() || !sswords::wordLetter(l[col], mLang == sssyntax::Lang::Luau))
        return std::string();
    ssedit::Range r;
    if (!wordAround(ssedit::Pos{ ln, col }, r))
        return std::string();
    // not in a comment or a string
    std::vector<sssyntax::Span> spans;
    mColours.spans(mBuf, ln, spans);
    for (const sssyntax::Span& s : spans)
        if (r.a.col >= s.start && r.a.col < s.start + s.len && (s.tok == sssyntax::Tok::Comment || s.tok == sssyntax::Tok::String))
            return std::string();
    const sswords::Entry* e = sswords::words(mLang).find(ssedit::toUtf8(l.substr(r.a.col, r.b.col - r.a.col)));
    return e ? sswords::tooltip(*e) : std::string();
}

// The argument hint's card: over the caret's line at the call's name (under it when the line is the first in view).
void SSCodeEditor::sigView(SSNewUIWindow& w, sscodeview::EditorView& v, bool& changed)
{
    const bool on = hinting() && mM.ok && w.doc && mSig.nameAt.line < mBuf.lineCount();
    float      x = v.sigX, y = v.sigY;
    if (on)
    {
        Rml::Element* ced = w.doc->GetElementById("ced");
        Rml::Element* cur = w.doc->QuerySelector(".cer.cur");
        if (ced && cur)
        {
            const float  dp   = mM.dp;
            const float  rowY = (cur->GetAbsoluteTop() - ced->GetAbsoluteTop()) / dp;
            const float  cedW = ced->GetClientWidth() / dp;
            const size_t vcol = sscodepaint::visualCol(mBuf.lines()[mSig.nameAt.line], mSig.nameAt.col);
            const float  gut  = v.gutter ? kGutterDp : 0.f;
            x = gut + (float(vcol) - float(mScrollCol)) * mM.charPx / dp - 11.f;
            float h = mSig.doc.empty() ? 30.f : 47.f;
            float wd = 0.f;
            if (Rml::Element* card = ced->QuerySelector(".cesig"))
            {
                h  = card->GetOffsetHeight() / dp;
                wd = card->GetOffsetWidth() / dp;
            }
            x = std::max(0.f, std::min(x, cedW - wd - 4.f));
            y = mBuf.cursor().line <= mPaint.top || rowY - h < 0.f ? rowY + kLineDp : rowY - h;
        }
    }
    auto put = [&](auto& field, const auto& value, const char* name)
    {
        if (field == value)
            return;
        field = value;
        w.dirty(name);
        changed = true;
    };
    put(v.sigOn, on, "ceSigOn");
    if (!on)
        return;
    put(v.sigBefore, mSig.before, "ceSigBefore");
    put(v.sigArg, mSig.arg, "ceSigArg");
    put(v.sigAfter, mSig.after, "ceSigAfter");
    put(v.sigDoc, mSig.doc, "ceSigDoc");
    if (std::fabs(x - v.sigX) > 0.01f || std::fabs(y - v.sigY) > 0.01f)
    {
        v.sigX = x;
        v.sigY = y;
        w.dirty("ceSigX");
        w.dirty("ceSigY");
        changed = true;
    }
}

// The word under a rename's field: under the name, on the caret's line.
void SSCodeEditor::popView(SSNewUIWindow& w, sscodeview::EditorView& v, bool& changed)
{
    const bool on = mPop.on && mM.ok && w.doc && mPop.at.line < mBuf.lineCount();
    float      x = v.popX, y = v.popY;
    if (on)
    {
        Rml::Element* ced = w.doc->GetElementById("ced");
        Rml::Element* cur = w.doc->QuerySelector(".cer.cur");
        if (ced && cur)
        {
            const float  dp   = mM.dp;
            const float  rowY = (cur->GetAbsoluteTop() - ced->GetAbsoluteTop()) / dp;
            const size_t vcol = sscodepaint::visualCol(mBuf.lines()[mPop.at.line], mPop.at.col);
            const float  gut  = v.gutter ? kGutterDp : 0.f;
            float        wd   = 0.f;
            if (Rml::Element* pop = ced->QuerySelector(".cepop"))
                wd = pop->GetOffsetWidth() / dp;
            x = std::max(0.f, std::min(gut + (float(vcol) - float(mScrollCol)) * mM.charPx / dp - 11.f, ced->GetClientWidth() / dp - wd - 4.f));
            y = rowY + kLineDp + 2.f;
        }
    }
    auto put = [&](auto& field, const auto& value, const char* name)
    {
        if (field == value)
            return;
        field = value;
        w.dirty(name);
        changed = true;
    };
    put(v.popOn, on, "cePopOn");
    if (!on)
        return;
    put(v.popBad, mPop.bad, "cePopBad");
    put(v.popText, mPop.text, "cePopText");
    if (std::fabs(x - v.popX) > 0.01f || std::fabs(y - v.popY) > 0.01f)
    {
        v.popX = x;
        v.popY = y;
        w.dirty("cePopX");
        w.dirty("cePopY");
        changed = true;
    }
}

void SSCodeEditor::compView(SSNewUIWindow& w, sscodeview::EditorView& v, bool& changed)
{
    std::vector<sscodeview::CompRow> rows;
    std::string                      doc;
    float                            x = 0.f, y = 0.f;
    bool                             above = false;
    if (mComp.open && mM.ok && w.doc)
    {
        for (size_t i = 0; i < mComp.rows.size(); ++i)
        {
            const CompItem&     e = mComp.rows[i];
            sscodeview::CompRow r;
            r.name = e.name;
            r.args = e.args;
            r.kind = e.kind;
            r.on   = int(i) == mComp.hot;
            rows.push_back(std::move(r));
        }
        doc = mComp.rows[size_t(mComp.hot)].doc;
        // under the word's start on the caret's line (above it when the editor has no room under it)
        Rml::Element* ced = w.doc->GetElementById("ced");
        Rml::Element* cur = w.doc->QuerySelector(".cer.cur");
        if (ced && cur)
        {
            const float dp    = mM.dp;
            const float rowY  = (cur->GetAbsoluteTop() - ced->GetAbsoluteTop()) / dp;
            const float cedW  = ced->GetClientWidth() / dp, cedH = ced->GetClientHeight() / dp;
            const size_t vcol = sscodepaint::visualCol(mBuf.lines()[mComp.word.a.line], mComp.word.a.col);
            const float gut   = v.gutter ? kGutterDp : 0.f;
            x = gut + (float(vcol) - float(mScrollCol)) * mM.charPx / dp - 8.f - 4.f;
            x = std::max(0.f, std::min(x, cedW - kCompWDp - 4.f));
            float h = float(rows.size()) * kCompRowDp + 10.f + (doc.empty() ? 0.f : 44.f);
            if (Rml::Element* list = ced->QuerySelector(".cecomp"))
                h = list->GetOffsetHeight() / dp;
            y     = rowY + kLineDp;
            above = y + h > cedH && rowY - h >= 0.f;
            if (above)
                y = rowY - h;
        }
    }
    const bool on = !rows.empty();
    if (on != v.compOn)
    {
        v.compOn = on;
        w.dirty("ceCompOn");
        changed = true;
    }
    if (rows != v.comp)
    {
        v.comp = std::move(rows);
        w.dirty("ceComp");
        changed = true;
    }
    if (doc != v.compDoc)
    {
        v.compDoc = doc;
        w.dirty("ceCompDoc");
        changed = true;
    }
    if (std::fabs(x - v.compX) > 0.01f || std::fabs(y - v.compY) > 0.01f || above != v.compAbove)
    {
        v.compX     = x;
        v.compY     = y;
        v.compAbove = above;
        w.dirty("ceCompX");
        w.dirty("ceCompY");
        w.dirty("ceCompAbove");
        changed = true;
    }
}

bool SSCodeEditor::isEditor(const Rml::Element* e) { return e && e->GetId() == "ced"; }

void SSCodeEditor::setText(const std::string& utf8)
{
    endLinked(); // (a rename's places are in the text going away)
    mBuf.setText(utf8);
    mPaint.top  = 0;
    mScrollCol  = 0;
    mPaint.finds.clear();
    mPaint.findOn = -1;
    mForce = true;
}

void SSCodeEditor::setLanguage(sssyntax::Lang lang, bool preproc)
{
    if (lang != mLang || preproc != mPreproc)
        mForce = true;
    mLang    = lang;
    mPreproc = preproc;
}

void SSCodeEditor::setProblems(std::vector<sscodepaint::Problem> problems, int shown)
{
    mPaint.problems     = std::move(problems);
    mPaint.problemShown = shown;
    mForce              = true; // (a fold shut over the shown one stays shut: the next-problem jump, goTo, opens it)
}

void SSCodeEditor::setUses(std::vector<ssedit::Range> uses, int on, std::string name)
{
    if (uses == mPaint.uses && on == mPaint.useOn && name == mUseName)
        return;
    mPaint.uses  = std::move(uses);
    mPaint.useOn = on;
    mUseName     = std::move(name);
    mForce       = true;
}

void SSCodeEditor::beginLinked(std::vector<ssedit::Range> ranges, size_t primary, std::function<std::string(const std::u32string&)> refusal,
                               std::function<std::string(size_t)> hint)
{
    endLinked();
    if (ranges.empty() || mReadOnly)
        return;
    compClose();
    mLinked  = std::make_unique<ssedit::Linked>(std::move(ranges), primary);
    mRefusal = std::move(refusal);
    mHint    = std::move(hint);
    const ssedit::Range f = mLinked->field();
    if (!(f.a <= mBuf.cursor() && mBuf.cursor() <= f.b))
        mBuf.setCursor(f.b, false);
    linkedChanged(false);
}

// After a change in the session: the field and its word under it.
void SSCodeEditor::linkedChanged(bool changed)
{
    if (!mLinked)
        return;
    const std::string why = mRefusal ? mRefusal(mLinked->text(mBuf)) : std::string();
    mPaint.field    = mLinked->field();
    mPaint.fieldBad = !why.empty();
    mPop.on         = true;
    mPop.bad        = !why.empty();
    mPop.text       = why.empty() ? (mHint ? mHint(mLinked->ranges().size()) : std::string()) : why;
    mPop.at         = mLinked->field().a;
    mForce          = true;
    edited(changed);
}

void SSCodeEditor::cancelLinked()
{
    if (!mLinked)
        return;
    const bool was = mLinked->edited();
    mLinked->cancel(mBuf);
    mLinked.reset();
    mPaint.field = ssedit::Range{};
    mPop.on      = false;
    mForce       = true;
    edited(was);
}

void SSCodeEditor::endLinked()
{
    if (!mLinked)
        return;
    if (mRefusal && !mRefusal(mLinked->text(mBuf)).empty())
        return cancelLinked(); // (a refused name is never left in the text)
    mLinked.reset();
    mBuf.breakUndo();
    mPaint.field = ssedit::Range{};
    mPop.on      = false;
    mForce       = true;
}

void SSCodeEditor::showPop(ssedit::Pos at, std::string text, bool bad)
{
    mPop.on      = true;
    mPop.bad     = bad;
    mPop.text    = std::move(text);
    mPop.at      = at;
    mPop.caret   = mBuf.cursor();
    mPop.version = mBuf.version();
}

// A key while renaming: the field's keys; a letter's key is its typed letter's (ceText); any other ends it first.
bool SSCodeEditor::linkedKey(KEY key, MASK mask)
{
    if (mask == MASK_NONE)
        switch (key)
        {
            case KEY_BACKSPACE: linkedChanged(mLinked->backspace(mBuf)); return true;
            case KEY_DELETE: linkedChanged(mLinked->del(mBuf)); return true;
            case KEY_LEFT: mLinked->left(mBuf); moved(); return true;
            case KEY_RIGHT: mLinked->right(mBuf); moved(); return true;
            case KEY_HOME: mLinked->home(mBuf); moved(); return true;
            case KEY_END: mLinked->end(mBuf); moved(); return true;
            case KEY_RETURN:
            case KEY_PAD_RETURN:
                if (!mRefusal || mRefusal(mLinked->text(mBuf)).empty())
                    endLinked();
                return true; // (refused: Enter does nothing)
            case KEY_ESCAPE: cancelLinked(); return true;
            default: break;
        }
    if (key == KEY_SHIFT || key == KEY_CONTROL || key == KEY_ALT || key == KEY_CAPSLOCK)
        return false;
    if (!(mask & (MASK_CONTROL | MASK_ALT)) && key >= 0x20 && key < KEY_SPECIAL)
        return true; // (its letter comes as ceText; the editor's own handling is not for it)
    endLinked();
    return false;
}

void SSCodeEditor::setFoldable(std::vector<ssedit::Range> r, std::function<std::string(size_t)> label)
{
    mFolds.setFoldable(std::move(r));
    mPaint.folds     = &mFolds;
    mPaint.foldLabel = std::move(label);
    revealLine(mBuf.cursor().line);
    mForce = true;
}

void SSCodeEditor::foldsEdited(const std::vector<ssedit::Buffer::Change>& changes)
{
    if (changes.empty() || !mPaint.folds)
        return;
    mFolds.edited(changes);
    mForce = true;
}

void SSCodeEditor::revealLine(size_t line)
{
    if (mPaint.folds && mFolds.reveal(line))
        mForce = true;
}

void SSCodeEditor::land(size_t line, F64 until)
{
    mPaint.land = long(line);
    mLandUntil  = until;
    mForce      = true;
}

void SSCodeEditor::setProblemTags(std::string check, std::string save)
{
    if (check == mPaint.checkTag && save == mPaint.saveTag)
        return;
    mPaint.checkTag = std::move(check);
    mPaint.saveTag  = std::move(save);
    mForce          = true;
}

void SSCodeEditor::setFinds(std::vector<ssedit::Range> finds, int on)
{
    mPaint.finds  = std::move(finds);
    mPaint.findOn = on;
    mForce        = true;
    if (on >= 0 && size_t(on) < mPaint.finds.size())
        revealLine(mPaint.finds[size_t(on)].a.line);
}

void SSCodeEditor::goTo(ssedit::Pos p)
{
    revealLine(mBuf.clamp(p).line);
    mBuf.setCursor(p, false);
    follow();
    moved();
}

void SSCodeEditor::select(ssedit::Range r)
{
    revealLine(r.a.line);
    revealLine(r.b.line);
    mBuf.select(r);
    follow();
    moved();
}

void SSCodeEditor::thumbTo(Rml::Element* track, float y)
{
    Rml::Element* thumb  = track ? track->QuerySelector(".cethumb") : nullptr;
    const size_t  maxTop = maxTopRow();
    if (!thumb || maxTop == 0)
        return;
    const float room = track->GetOffsetHeight() - thumb->GetOffsetHeight();
    const float at   = room > 0.f ? std::clamp((y - mThumbGrab - track->GetAbsoluteTop()) / room, 0.f, 1.f) : 0.f;
    setTopRow(size_t(std::lround(at * float(maxTop))));
    mFollow = false;
    mForce  = true;
}

void SSCodeEditor::focus(SSNewUIWindow& w)
{
    if (Rml::Element* e = w.doc ? w.doc->GetElementById("ced") : nullptr)
        e->Focus();
}

bool SSCodeEditor::replaceEach(const std::vector<ssedit::Replacement>& edits, bool merge)
{
    if (mReadOnly)
        return false;
    const bool changed = mBuf.replaceEach(edits, merge);
    edited(changed);
    return changed;
}

void SSCodeEditor::edited(bool changed)
{
    follow();
    if (changed && onChange)
        onChange();
    moved();
}

void SSCodeEditor::moved()
{
    if (mBuf.cursor() != mLastCursor)
    {
        mLastCursor = mBuf.cursor();
        if (onMove)
            onMove();
    }
}

// ---- clipboard and the edit rows ----

bool SSCodeEditor::copy()
{
    if (!mBuf.hasSelection())
        return false;
    const LLWString w = toLL(mBuf.selectedWText());
    return LLClipboard::instance().copyToClipboard(w, 0, S32(w.size()));
}

bool SSCodeEditor::cut()
{
    if (mReadOnly || !mBuf.hasSelection())
        return false;
    copy();
    mBuf.cut();
    edited(true);
    return true;
}

bool SSCodeEditor::paste()
{
    if (mReadOnly)
        return false;
    LLWString w;
    if (!LLClipboard::instance().pasteFromClipboard(w) || w.empty())
        return false;
    // (line breaks of any kind become the text's own, ssedit::fromUtf8)
    edited(mBuf.paste(wstring_to_utf8str(w)));
    return true;
}

bool SSCodeEditor::undo()
{
    if (mReadOnly || !mBuf.undo())
        return false;
    edited(true);
    return true;
}

bool SSCodeEditor::redo()
{
    if (mReadOnly || !mBuf.redo())
        return false;
    edited(true);
    return true;
}

void SSCodeEditor::selectAll()
{
    mBuf.selectAll();
    mForce = true;
    moved();
}

bool SSCodeEditor::deleteSelection()
{
    if (mReadOnly || !mBuf.hasSelection())
        return false;
    edited(mBuf.del());
    return true;
}

std::vector<ssparts::MenuRow> SSCodeEditor::contextRows()
{
    std::vector<ssparts::MenuRow> rows;
    auto row = [&](const char* name, const char* keys, bool on, std::function<void()> run, bool sep = false)
    {
        ssparts::MenuRow r;
        r.label = LLTrans::getString(name);
        r.keys  = keys;
        r.off   = !on;
        r.sep   = sep;
        r.run   = on ? std::move(run) : std::function<void()>([] {});
        rows.push_back(std::move(r));
    };
    const bool sel = mBuf.hasSelection(), rw = !mReadOnly;
    row("NewUIEditUndo", "Ctrl+Z", rw && mBuf.canUndo(), [this] { undo(); });
    row("NewUIEditRedo", "Ctrl+Y", rw && mBuf.canRedo(), [this] { redo(); });
    row("NewUIEditCut", "Ctrl+X", rw && sel, [this] { cut(); }, true);
    row("NewUIEditCopy", "Ctrl+C", sel, [this] { copy(); });
    row("NewUIEditPaste", "Ctrl+V", rw && LLClipboard::instance().isTextAvailable(), [this] { paste(); });
    row("NewUIEditDelete", "Del", rw && sel, [this] { deleteSelection(); });
    row("NewUIEditSelectAll", "Ctrl+A", !mBuf.empty(), [this] { selectAll(); }, true);
    return rows;
}

// ---- keys ----

bool SSCodeEditor::key(KEY key, MASK mask)
{
    if (mLinked && linkedKey(key, mask))
        return true;
    mPop.on = mPop.on && mLinked != nullptr;
    const bool ctrl = (mask & MASK_CONTROL) != 0, shift = (mask & MASK_SHIFT) != 0, alt = (mask & MASK_ALT) != 0;
    if (alt)
    {
        compClose();
        return false;
    }
    if (mComp.open)
    {
        const int n = int(mComp.rows.size());
        if (mask == MASK_NONE && (key == KEY_UP || key == KEY_DOWN))
        {
            mComp.hot = (mComp.hot + (key == KEY_UP ? n - 1 : 1)) % std::max(1, n);
            return true;
        }
        if (mask == MASK_NONE && (key == KEY_TAB || key == KEY_RETURN || key == KEY_PAD_RETURN))
            return compAccept() || true;
        if (key == KEY_ESCAPE)
        {
            compClose();
            return true;
        }
        if (key == KEY_BACKSPACE && mask == MASK_NONE && !mReadOnly)
        {
            edited(mBuf.backspace());
            compUpdate();
            return true;
        }
        if (key == KEY_SHIFT || key == KEY_CONTROL || key == KEY_ALT || key == KEY_CAPSLOCK)
            return false;
        // a letter's key: its typed letter (ceText) decides; any other key leaves the list
        if ((mask & MASK_CONTROL) || key < 0x20 || key >= KEY_SPECIAL)
            compClose();
    }
    if (hinting() && key == KEY_ESCAPE && mask == MASK_NONE)
    {
        mSigHidden = true; // (the argument hint: until the caret moves)
        return true;
    }
    if (!(key == KEY_UP || key == KEY_DOWN || key == KEY_PAGE_UP || key == KEY_PAGE_DOWN))
        mGoalX = -1.f;
    if (mWrap && !ctrl && (key == KEY_UP || key == KEY_DOWN || key == KEY_PAGE_UP || key == KEY_PAGE_DOWN))
    {
        const int page = int(std::max<size_t>(1, mM.rows - 1));
        const int by   = key == KEY_UP ? -1 : key == KEY_DOWN ? 1 : key == KEY_PAGE_UP ? -page : page;
        if (wrapMove(by, shift))
        {
            follow();
            const float keep = mGoalX;
            moved();
            mGoalX = keep;
            return true;
        }
    }
    auto go = [&](ssedit::Move m)
    {
        mBuf.move(m, shift, std::max<size_t>(1, mM.rows - 1));
        // Up / Down over a shut fold: on to the next line it does not hide (the column kept as a move keeps it)
        const bool vertical = m == ssedit::Move::Up || m == ssedit::Move::Down || m == ssedit::Move::PageUp || m == ssedit::Move::PageDown;
        for (size_t guard = mBuf.lineCount(); vertical && folding() && mFolds.hidden(mBuf.cursor().line) && guard > 0; --guard)
        {
            const size_t before = mBuf.cursor().line;
            mBuf.move(m == ssedit::Move::Up || m == ssedit::Move::PageUp ? ssedit::Move::Up : ssedit::Move::Down, shift, 1);
            if (mBuf.cursor().line == before)
                break;
        }
        follow();
        moved();
        return true;
    };
    switch (key)
    {
        case KEY_LEFT: return go(ctrl ? ssedit::Move::WordLeft : ssedit::Move::Left);
        case KEY_RIGHT: return go(ctrl ? ssedit::Move::WordRight : ssedit::Move::Right);
        case KEY_UP:
            if (ctrl) // (as the classic editor: the view one line up, the caret stays)
            {
                setTopRow(topRow() > 0 ? topRow() - 1 : 0);
                mForce = true;
                return true;
            }
            return go(ssedit::Move::Up);
        case KEY_DOWN:
            if (ctrl)
            {
                setTopRow(topRow() + 1);
                mForce = true;
                return true;
            }
            return go(ssedit::Move::Down);
        case KEY_HOME: return go(ctrl ? ssedit::Move::DocStart : ssedit::Move::Home);
        case KEY_END: return go(ctrl ? ssedit::Move::DocEnd : ssedit::Move::End);
        case KEY_PAGE_UP: return go(ssedit::Move::PageUp);
        case KEY_PAGE_DOWN: return go(ssedit::Move::PageDown);
        case KEY_BACKSPACE:
            if (mReadOnly)
                return true;
            edited(ctrl ? mBuf.wordBackspace() : mBuf.backspace());
            return true;
        case KEY_DELETE:
            if (shift && !ctrl)
                return cut() || true;
            if (mReadOnly)
                return true;
            edited(ctrl ? mBuf.wordDelete() : mBuf.del());
            return true;
        case KEY_INSERT:
            if (shift && !ctrl)
                return paste() || true;
            if (ctrl && !shift)
                return copy() || true;
            return false;
        case KEY_RETURN:
        case KEY_PAD_RETURN:
            if (ctrl)
                return false;
            if (!mReadOnly)
                edited(mBuf.newline());
            return true;
        case KEY_TAB:
            if (ctrl)
                return false; // (the framework's: the next control)
            if (!mReadOnly)
                edited(shift ? mBuf.backtab() : mBuf.tab());
            return true;
        default: break;
    }
    if (ctrl)
    {
        switch (key)
        {
            case 'A': selectAll(); return true;
            case 'C': copy(); return true;
            case 'X': cut(); return true;
            case 'V': paste(); return true;
            case 'Z':
                if (shift)
                    redo();
                else
                    undo();
                return true;
            case 'Y': redo(); return true;
            default: break;
        }
    }
    return false;
}

// ---- the pointer ----

bool SSCodeEditor::measure(SSNewUIWindow& w)
{
    Rml::Element* ced = w.doc ? w.doc->GetElementById("ced") : nullptr;
    Rml::Element* m   = w.doc ? w.doc->GetElementById("cemeasure") : nullptr;
    Rml::Context* c   = w.doc ? w.doc->GetContext() : nullptr;
    if (!ced || !m || !c)
        return mM.ok = false;
    Metrics n;
    n.dp     = std::max(0.25f, c->GetDensityIndependentPixelRatio());
    n.linePx = (mReading ? kReadLineDp : kLineDp) * n.dp;
    n.charPx = std::max(1.f, m->GetOffsetWidth() / 10.f);
    const float h = ced->GetClientHeight() - 2.f * kPadDp * n.dp;
    n.rows        = size_t(std::max(1.f, std::floor(h / n.linePx)));
    float textW   = ced->GetClientWidth();
    if (Rml::Element* tx = w.doc->QuerySelector(".cetx"))
        textW = tx->GetClientWidth();
    n.cols = size_t(std::max(1.f, std::floor(textW / n.charPx)));
    n.ok   = true;
    mM     = n;
    return true;
}

ssedit::Pos SSCodeEditor::hit(SSNewUIWindow& w, float x, float y) const
{
    Rml::Element* rowsEl = w.doc ? w.doc->GetElementById("cerows") : nullptr;
    if (!rowsEl || mBuf.lineCount() == 0)
        return mBuf.cursor();
    // The row under y, and its line: the rows drawn are the view's, in order, a problem's message row after its line.
    // Above the first row: the line before the view; under the last: the line after it (a drag scrolls).
    const int n    = rowsEl->GetNumChildren();
    size_t    ln   = mPaint.top;
    Rml::Element* rowEl = nullptr;
    for (int i = 0; i < n; ++i)
    {
        Rml::Element* r   = rowsEl->GetChild(i);
        const bool    msg = r->IsClassSet("msg");
        if (i > 0 && !msg)
            ln = folding() ? mFolds.nextVisible(ln, 1) : ln + 1;
        const float top = r->GetAbsoluteTop(), bottom = top + r->GetOffsetHeight();
        if (i == 0 && y < top)
            return mBuf.clamp(ssedit::Pos{ folding() ? mFolds.nextVisible(mPaint.top, -1) : mPaint.top > 0 ? mPaint.top - 1 : 0, 0 });
        if (y >= top && y < bottom)
        {
            if (msg) // (a press on a problem's message: its line's end)
                return mBuf.clamp(ssedit::Pos{ ln, size_t(-1) });
            rowEl = r;
            break;
        }
    }
    if (!rowEl)
        ln = std::min(mBuf.lineCount() - 1, folding() ? mFolds.lineAt(topRow() + mM.rows) : mPaint.top + mM.rows);
    ln = std::min(ln, mBuf.lineCount() - 1);
    float left = 0.f;
    if (Rml::Element* shift = rowEl ? rowEl->QuerySelector(".ceshift") : w.doc->QuerySelector(".ceshift"))
        left = shift->GetAbsoluteLeft();
    const size_t v = size_t(std::max(0.f, (x - left) / mM.charPx) + 0.5f);
    return ssedit::Pos{ ln, sscodepaint::colAtVisual(mBuf.lines()[ln], v) };
}

bool SSCodeEditor::event(SSNewUIWindow& w, const std::string& name, Rml::Event& e)
{
    if (name.size() < 3 || name.compare(0, 2, "ce") != 0)
        return false;
    const float x = e.GetParameter<float>("mouse_x", 0.f), y = e.GetParameter<float>("mouse_y", 0.f);
    const F64   now = LLTimer::getTotalSeconds();
    if (name == "ceHover")
    {
        mHoverX = x;
        mHoverY = y;
        return true;
    }
    if (name != "ceText" && name != "ceWheel")
        compClose();
    // renaming: letters go into the field; a press in it moves the caret there, one elsewhere (or the focus leaving)
    // ends the rename first
    if (mLinked && name == "ceText")
    {
        for (char32_t c : ssedit::fromUtf8(e.GetParameter<Rml::String>("text", "")))
            if (c >= 0x20)
                linkedChanged(mLinked->type(mBuf, c));
        return true;
    }
    if (mLinked && name == "ceDown" && measure(w))
    {
        const ssedit::Pos   p = hit(w, x, y);
        const ssedit::Range f = mLinked->field();
        if (SSNewUIWindow::buttonOf(e) == 0 && f.a <= p && p <= f.b)
        {
            mBuf.setCursor(p, false);
            moved();
            return true;
        }
        endLinked();
    }
    if (mLinked && name == "ceBlur")
        endLinked();
    if (name == "ceDown")
    {
        if (!measure(w))
            return true;
        const int button = SSNewUIWindow::buttonOf(e);
        // the scroll bar: its thumb dragged, or a press on the track brings the thumb there (owner, 2026-12-07)
        {
            Rml::Element* track = e.GetTargetElement();
            while (track && track != e.GetCurrentElement() && !track->IsClassSet("cetrack"))
                track = track->GetParentNode();
            if (track && track->IsClassSet("cetrack"))
            {
                if (button == 0)
                {
                    Rml::Element* thumb = track->QuerySelector(".cethumb");
                    const float   tTop  = thumb ? thumb->GetAbsoluteTop() : 0.f;
                    const float   tH    = thumb ? thumb->GetOffsetHeight() : 0.f;
                    mThumbGrab = thumb && y >= tTop && y <= tTop + tH ? y - tTop : tH * 0.5f;
                    mThumbDrag = true;
                    thumbTo(track, y);
                }
                return true;
            }
        }
        const ssedit::Pos p = mWrap ? hitWrap(w, x, y) : hit(w, x, y);
        mGoalX = -1.f;
        mItemDown = button == 0 ? itemOfChip(e.GetTargetElement(), mShownRowsV, mBuf) : 0;
        {
            const Rml::Element* t = e.GetTargetElement();
            const bool ctrl = e.GetParameter<int>("ctrl_key", 0) != 0;
            mLinkDown = button == 0 && t && t->IsClassSet("c-link") && (mReading || mReadOnly || ctrl);
            mDefDown  = button == 0 && t && t->IsClassSet("c-def") && ctrl && onFollow;
            mLinkPos  = p;
        }
        if (button == 1)
        {
            // a right press outside the selection moves the caret there first (as classic)
            const ssedit::Range s = mBuf.selection();
            if (!mBuf.hasSelection() || p < s.a || s.b < p)
                mBuf.setCursor(p, false);
            if (onContext && w.doc)
                onContext(x / mM.dp - w.doc->GetAbsoluteLeft() / mM.dp, y / mM.dp - w.doc->GetAbsoluteTop() / mM.dp);
            mForce = true;
            moved();
            return true;
        }
        if (button != 0)
            return true;
        const bool shift = (e.GetParameter<int>("shift_key", 0)) != 0;
        if (now - mLastDouble < kMultiPress && !shift)
            mBuf.selectLine(p.line); // a third press
        else
            mBuf.setCursor(p, shift);
        mLastPress = now;
        mDragging  = true;
        follow();
        moved();
        return true;
    }
    if (name == "ceDbl")
    {
        if (!measure(w) || mThumbDrag)
            return true;
        mBuf.selectWord(mWrap ? hitWrap(w, x, y) : hit(w, x, y));
        mLastDouble = now;
        mDragging   = false;
        follow();
        moved();
        return true;
    }
    if (name == "ceMove" && mThumbDrag)
    {
        Rml::Element* track = w.doc ? w.doc->QuerySelector("#ced .cetrack") : nullptr;
        if (track)
            thumbTo(track, y);
        return true;
    }
    if (name == "ceMove")
    {
        if (!mDragging || !measure(w))
            return true;
        const ssedit::Pos p = mWrap ? hitWrap(w, x, y) : hit(w, x, y);
        if (p != mBuf.cursor())
        {
            mItemDown = 0; // (a drag from a chip or a link selects; it does not open)
            mLinkDown = false;
            mDefDown  = false;
        }
        mBuf.setCursor(p, true);
        follow();
        moved();
        return true;
    }
    if (name == "ceUp")
    {
        mDragging = false;
        if (mThumbDrag)
        {
            mThumbDrag = false;
            mItemDown  = 0;
            mLinkDown  = false;
            mDefDown   = false;
            return true;
        }
        const char32_t item = mItemDown;
        mItemDown = 0;
        if (item && !mBuf.hasSelection() && onItem && itemOfChip(e.GetTargetElement(), mShownRowsV, mBuf) == item)
            onItem(item);
        const bool link = mLinkDown;
        mLinkDown = false;
        if (link && !mBuf.hasSelection() && onLink)
            onLink(mLinkPos);
        const bool def = mDefDown;
        mDefDown = false;
        if (def && !mBuf.hasSelection() && onFollow)
            onFollow(mLinkPos);
        return true;
    }
    if (name == "ceWheel")
    {
        const float dy = e.GetParameter<float>("wheel_delta_y", 0.f);
        const float dx = e.GetParameter<float>("wheel_delta_x", 0.f);
        const bool  side = e.GetParameter<int>("shift_key", 0) != 0 || std::fabs(dx) > std::fabs(dy);
        const int   by   = int(std::lround((side && std::fabs(dx) > std::fabs(dy) ? dx : dy) * kWheelLines));
        if (side && mWrap)
            ;
        else if (side)
            mScrollCol = by < 0 ? (mScrollCol > size_t(-by) ? mScrollCol - size_t(-by) : 0) : mScrollCol + size_t(by);
        else
            setTopRow(by < 0 ? (topRow() > size_t(-by) ? topRow() - size_t(-by) : 0) : topRow() + size_t(by));
        mFollow = false;
        mForce  = true;
        e.StopPropagation();
        return true;
    }
    if (name == "ceText")
    {
        if (mReadOnly)
            return true;
        const std::string t = e.GetParameter<Rml::String>("text", "");
        if (!t.empty())
        {
            edited(mBuf.type(ssedit::fromUtf8(t)));
            const std::u32string typed = ssedit::fromUtf8(t);
            if (typed.size() == 1 && sswords::wordLetter(typed[0], mLang == sssyntax::Lang::Luau))
                compUpdate();
            else
                compClose();
        }
        return true;
    }
    if (name == "ceFocus" || name == "ceBlur")
    {
        mFocus     = name == "ceFocus";
        mDragging  = false;
        mBlinkFrom = 0.0;
        mForce     = true;
        return true;
    }
    return false;
}

// ---- the view ----

bool SSCodeEditor::sync(SSNewUIWindow& w, F64 now, sscodeview::EditorView& v)
{
    bool changed = false;
    measure(w);
    // the words' kinds (the region's keyword file came in)
    if (mPaint.colours && sswords::version() != mWordsVersion)
    {
        mWordsVersion = sswords::version();
        mColours.invalidate();
        mForce = true;
    }
    if (mPaint.colours)
        mColours.update(mBuf, mLang, &sswords::words(mLang).words, mPreproc);

    layout(w);
    mPaint.rows      = mM.rows;
    mPaint.caret     = mFocus && !mReadOnly;
    mPaint.itemLabel = itemLabel;
    mPaint.links      = findLinks;
    mPaint.linkLabels = mReading;
    mPaint.itemStyle = itemStyle;
    if (mPaint.folds && mFolds.any() && (mFolds.hidden(mBuf.cursor().line) || mFolds.hidden(mBuf.selection().a.line)))
    {
        revealLine(mBuf.cursor().line); // (the caret, or a selection's start, is never hidden: a move into a fold opens it)
        revealLine(mBuf.selection().a.line);
        follow();
    }
    if (!mPaint.defs && followableOn && !mWrap)
        mPaint.defs = followableOn; // (a script's; set once)
    if (mPaint.land >= 0 && now >= mLandUntil)
    {
        mPaint.land = -1;
        mForce      = true;
    }
    if (mFollow && mM.ok && mWrap)
    {
        mFollow = false;
        setTopRow(sscodepaint::scrollToShow(topRow(), mM.rows, rowOf(mBuf.cursor()), rowCount(), 1));
        mScrollCol = 0;
    }
    if (mFollow && mM.ok)
    {
        mFollow    = false;
        setTopRow(sscodepaint::scrollToShow(topRow(), mM.rows, rowOf(mBuf.cursor()), rowCount())); // (by visible lines)
        // sideways: the caret's screen column kept in view
        const size_t vc = sscodepaint::visualCol(mBuf.lines()[mBuf.cursor().line], mBuf.cursor().col);
        if (vc < mScrollCol + (mScrollCol ? kSideMargin : 0))
            mScrollCol = vc > kSideMargin ? vc - kSideMargin : 0;
        else if (vc + kSideMargin >= mScrollCol + mM.cols)
            mScrollCol = vc + kSideMargin + 1 > mM.cols ? vc + kSideMargin + 1 - mM.cols : 0;
    }
    const size_t maxTop = maxTopRow();
    if (topRow() > maxTop)
        setTopRow(maxTop);
    if (mComp.open && (mBuf.cursor().line != mComp.word.a.line || mBuf.cursor() < mComp.word.a || !mFocus))
        compClose();

    if (mForce || mBuf.version() != mShownVersion || topRow() != mShownTop || mM.rows != mShownRows || mFocus != mShownFocus ||
        mReadOnly != mShownRO)
    {
        mForce        = false;
        mShownVersion = mBuf.version();
        mShownTop     = topRow();
        mShownRows    = mM.rows;
        mShownFocus   = mFocus;
        mShownRO      = mReadOnly;
        std::vector<sscodepaint::Row> rows = sscodepaint::rows(mBuf, mColours, mPaint);
        if (rows != v.rows)
        {
            v.rows = std::move(rows);
            w.dirty("ceRows");
            changed = true;
        }
        mShownRowsV = v.rows;
        // the scroll bar
        const size_t all = rowCount();
        const bool  on  = all > mM.rows;
        const float h   = on ? std::max(4.f, 100.f * float(mM.rows) / float(all)) : 0.f;
        const float top = on ? (100.f - h) * float(topRow()) / float(std::max<size_t>(1, maxTop)) : 0.f;
        if (on != v.thumbOn || std::fabs(h - v.thumbH) > 0.01f || std::fabs(top - v.thumbTop) > 0.01f)
        {
            v.thumbOn  = on;
            v.thumbH   = h;
            v.thumbTop = top;
            w.dirty("ceThumbOn");
            w.dirty("ceThumbH");
            w.dirty("ceThumbTop");
            changed = true;
        }
        mBlinkFrom = now;
    }
    if (mScrollCol != mShownScroll && mM.ok)
    {
        mShownScroll = mScrollCol;
        v.shiftDp    = -float(mScrollCol) * mM.charPx / mM.dp;
        w.dirty("ceShift");
        changed = true;
    }
    // Ctrl held: the names a click follows are underlined (read from the keyboard's state, no key compared)
    const bool ctrlHeld = followableOn && gKeyboard && (gKeyboard->currentMask(false) & MASK_CONTROL) != 0;
    if (ctrlHeld != v.ctrl)
    {
        v.ctrl = ctrlHeld;
        w.dirty("ceCtrl");
        changed = true;
    }
    if (v.focus != mFocus)
    {
        v.focus = mFocus;
        w.dirty("ceFocus");
        changed = true;
    }
    compView(w, v, changed);
    // the argument hint: asked again only when the caret or the text moved
    if (signatureAt && mFocus && !mReadOnly)
    {
        if (mBuf.cursor() != mSigCaret || mBuf.textVersion() != mSigVersion)
        {
            mSigCaret   = mBuf.cursor();
            mSigVersion = mBuf.textVersion();
            mSigHidden  = false;
            SigCard c;
            mSigOn = !mBuf.hasSelection() && signatureAt(mBuf.cursor(), c);
            mSig   = std::move(c);
        }
    }
    else
    {
        mSigOn      = false;
        mSigVersion = ~uint64_t(0);
    }
    sigView(w, v, changed);
    if (!mLinked && mPop.on && (mBuf.cursor() != mPop.caret || mBuf.version() != mPop.version || !mFocus))
        mPop.on = false;
    popView(w, v, changed);
    // the uses' pill
    {
        const bool on = !mPaint.uses.empty() && mPaint.colours && !mWrap;
        std::string count;
        if (on)
        {
            LLStringUtil::format_map_t args;
            args["[AT]"]    = std::to_string(mPaint.useOn + 1);
            args["[COUNT]"] = std::to_string(mPaint.uses.size());
            count = LLTrans::getString("NewUIScriptFindCount", args);
        }
        auto put = [&](auto& field, const auto& value, const char* name)
        {
            if (field == value)
                return;
            field = value;
            w.dirty(name);
            changed = true;
        };
        put(v.useOn, on, "ceUseOn");
        put(v.useName, on ? mUseName : std::string(), "ceUseName");
        put(v.useCount, count, "ceUseCount");
    }
    // the caret's blink (on first after a key, a press or an edit)
    if (mBlinkFrom == 0.0)
        mBlinkFrom = now;
    const bool off = mFocus && std::fmod(now - mBlinkFrom, 2.0 * kBlinkHalf) >= kBlinkHalf;
    if (off != v.blink)
    {
        v.blink = off;
        w.dirty("ceBlink");
        changed = true;
    }
    return changed;
}
