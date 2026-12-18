// #703 The script and notecard editor's controller (board 28b): the editing model (ssnewuicodeedit.h) driven by the
// person's keys, letters, presses and wheel on the editor's element (ssnewuicodeview.h), and the view kept up to date
// from it each frame (ssnewuicodepaint.h: only the lines in view). One per window; the window hands it the document's
// ce* events and the keys its field gets (SSNewUIWindow::onFieldKey), and reads and sets its text.
//
// The keys are the classic editor's (LLTextEditor, LLScriptEditor): arrows (Ctrl: by words), Home / End (Ctrl: the
// text's start and end), Page Up / Down, Backspace / Delete (Ctrl: a word), Enter (the indent kept, one more after
// '{' in a script), Tab / Shift+Tab (to the next stop of 4, a selection's lines in and out), Ctrl+A / C / X / V,
// Ctrl+Z / Ctrl+Y (and Ctrl+Shift+Z), Shift+Insert / Ctrl+Insert / Shift+Delete. Esc leaves the editor (the framework).
// A press places the caret (Shift: extends), a double press selects a word, a third the line; dragging selects; the
// wheel scrolls three lines (Shift: sideways). The clipboard is the viewer's (LLClipboard).
//
// In a script, typing a word offers the language's words that start with it (sswords: functions and constants first),
// each with its arguments, and the hot one's first line of help: Up / Down pick, Tab or Enter put it in (a function or
// an event with its "("), Esc or any other key leaves it. Pointing at a word of the language gives its signature and
// help as a tooltip (the classic keyword tooltip).
#pragma once

#include "ssnewuicodeview.h"
#include "ssnewuicodelinked.h"
#include "ssnewuiparts.h"
#include "ssnewuiscriptwords.h"
#include "stdtypes.h"
#include "llkeyboard.h"

#include <functional>
#include <memory>
#include <unordered_map>
#include <string>
#include <utility>
#include <vector>

namespace Rml
{
class Element;
class Event;
}
class SSNewUIWindow;

class SSCodeEditor
{
public:
    SSCodeEditor(ssedit::Mode mode, size_t maxBytes);

    ssedit::Buffer&       buffer() { return mBuf; }
    const ssedit::Buffer& buffer() const { return mBuf; }

    // New text (loaded): the saved point, no undo, the caret at the start, scrolled to the top.
    void setText(const std::string& utf8);
    // Another text shown in its place (a script's preprocessed code): the two change places, each with its own caret,
    // undo and saved point.
    void swapBuffer(ssedit::Buffer& other);
    // The colours: the language's words (sswords), the preprocessor's directives; off for a notecard.
    void setLanguage(sssyntax::Lang lang, bool preproc);
    void setColours(bool on) { mPaint.colours = on; mForce = true; }
    // A notecard: its lines wrap to the editor's width (the rows are the wrapped rows: scrolling, Up and Down, the
    // scroll bar); `reading` is the reading view's size (a taller line).
    void setWrap(bool on, bool reading = false);
    // An embedded item's chip: its text and its style (its icon), from the window.
    std::function<std::string(char32_t)> itemLabel;
    std::function<std::string(char32_t)> itemStyle;
    // A press on an embedded item's chip (a click: the window opens it, as classic).
    std::function<void(char32_t)>        onItem;
    // A notecard's links: the window finds them on a line (their columns, [start, end), and a label); a click on one
    // is the window's to open (reading or read only: a click; editing: Ctrl+click, a plain one places the caret). The
    // reading view shows a link's label instead of its text (a resident's name for their link), whole.
    std::function<void(const std::u32string&, std::vector<sscodepaint::LinkRun>&)> findLinks;
    std::function<void(ssedit::Pos)>     onLink;
    // The links' labels changed (a name came in): the rows again.
    void refreshLinks() { mLaidW = -1.f; mForce = true; }
    // The text position under the pointer (its last move over the text); false when it is not over it.
    bool pointerPos(SSNewUIWindow& w, ssedit::Pos& p);
    sssyntax::Lang language() const { return mLang; }
    // Read only: moves, selection and Copy only.
    void setReadOnly(bool on) { mReadOnly = on; mForce = true; }
    bool readOnly() const { return mReadOnly; }
    // The compile's problems (their line and column), the one whose message shows under its line.
    void setProblems(std::vector<sscodepaint::Problem> problems, int shown);
    const std::vector<sscodepaint::Problem>& problems() const { return mPaint.problems; }
    int  problemShown() const { return mPaint.problemShown; }
    // A problem message's tag by its kind: the check's ("While typing") and the save's ("Last save").
    void setProblemTags(std::string check, std::string save);
    // The find bar's matches and the selected one.
    void setFinds(std::vector<ssedit::Range> finds, int on);
    // The caret to `p` (selecting to `to` when given), kept in view a few lines from the edges.
    void goTo(ssedit::Pos p);
    void select(ssedit::Range r);
    // The keyboard into the editor (its element focused).
    void focus(SSNewUIWindow& w);
    bool focused() const { return mFocus; }
    // `e` is the editor's element (the field a key came from).
    static bool isEditor(const Rml::Element* e);

    // Completion while typing (a script's; off for a notecard).
    void setCompletion(bool on);
    // A row of the completion list: the name, its arguments ("(float fade)"), its kind and type ("local · integer"),
    // the line of help under the list when it is the hot one, and whether putting it in adds its "(".
    struct CompItem
    {
        std::string name, args, kind, doc;
        bool        call = false;
    };
    // The script's own names that start with `prefix` at `at` (the window's, from its model): listed before the
    // language's words, a word of the same name left out.
    std::function<void(ssedit::Pos at, const std::string& prefix, std::vector<CompItem>& out)> ownNames;
    // Argument hints: the signature of the call around the caret, the argument being typed apart, and its line of help
    // (the window's; asked only when the caret or the text moved, never each frame). Shown over the caret's line at
    // the call's name; Esc hides it until the caret moves.
    struct SigCard
    {
        std::string before, arg, after, doc;
        ssedit::Pos nameAt;
    };
    std::function<bool(ssedit::Pos caret, SigCard& out)> signatureAt;
    bool hinting() const { return mSigOn && !mSigHidden; }
    // Go to definition: the names on a line a Ctrl+click follows (underlined while Ctrl is held), and the follow (a
    // left press with Ctrl on one, on its release).
    std::function<void(size_t line, std::vector<ssedit::Range>& out)> followableOn;
    std::function<void(ssedit::Pos)>                                   onFollow;
    // The line a jump landed on, tinted until `until` (seconds, the frame's clock).
    void land(size_t line, F64 until);
    // The uses of the name at the caret (the window's, when its model matches the text): boxed, the caret's brighter,
    // with a pill at the top right (the name, "2 of 3", previous / next: ceUsePrev / ceUseNext select that place).
    void setUses(std::vector<ssedit::Range> uses, int on, std::string name);
    // Rename in place (F2): the places of a name, the primary one a field where it stands; letters, Backspace, Delete,
    // Left, Right, Home and End act in the field and every place changes with it (one undo step). Enter ends it when
    // `refusal(name)` is "" (else nothing), Esc takes it all back; a press elsewhere, the focus leaving or any other
    // key ends it when the name is allowed, else takes it back. The pop under the field says `hint(count)` or the
    // refusal.
    void beginLinked(std::vector<ssedit::Range> ranges, size_t primary, std::function<std::string(const std::u32string& name)> refusal,
                     std::function<std::string(size_t count)> hint);
    bool linking() const { return mLinked != nullptr; }
    // Ends it: kept when the name is allowed, else taken back.
    void endLinked();
    // Ends it, taken back whatever the name.
    void cancelLinked();
    // A word under the name at `at` (a rename refused before it began), until the caret or the text moves.
    void showPop(ssedit::Pos at, std::string text, bool bad);
    // The rows made again (what they show from the window changed: a new script model).
    void repaint() { mForce = true; }
    // Folding (a script, board 29): what can fold (the model's, at each build) and the shut folds' chip; the folds
    // follow the edits through folds().edited (the window takes the buffer's changes). A press on a fold's mark or
    // chip shuts or opens it; a line the editor must show (goTo, select, the selected find, the shown problem, the
    // caret) opens what hides it.
    void setFoldable(std::vector<ssedit::Range> r, std::function<std::string(size_t count)> label);
    ssfold::Folds& folds() { return mFolds; }
    void foldsEdited(const std::vector<ssedit::Buffer::Change>& changes);
    bool completing() const { return mComp.open; }
    // A press on the completion list's row `row` (ceComp): that word put in.
    void pickCompletion(int row);
    // The language's word at the caret (or at the selection's start), "" when it is none (Keyword help).
    std::string wordAtCaret() const;
    // The tooltip for the language's word under the pointer (its last ceHover), "" when there is none.
    std::string hoverHelp(SSNewUIWindow& w) const;

    // Its events into a window's event table (every ce* the editor's part of the document sends, ceComp too).
    void addEvents(ssparts::Events& events, SSNewUIWindow& w);
    // The document's ce* events (ceDown, ceMove, ceUp, ceDbl, ceWheel, ceText, ceFocus, ceBlur, ceHover); true when it was
    // one. (ceComp carries the row: the window calls pickCompletion.)
    bool event(SSNewUIWindow& w, const std::string& name, Rml::Event& e);
    // A key while the editor has the keyboard; true when it used it.
    bool key(KEY key, MASK mask);
    // The edit rows of its context menu (Undo, Redo, Cut, Copy, Paste, Delete, Select all).
    std::vector<ssparts::MenuRow> contextRows();
    // Each frame: the view from the model (rows in view, caret blink, scroll, scroll bar); true when it changed.
    bool sync(SSNewUIWindow& w, F64 now, sscodeview::EditorView& v);

    // The person changed the text (an edit, undo, paste); the caret moved (the footer's line).
    std::function<void()> onChange, onMove;
    // A right press at xDp, yDp from the window's top left: the window opens its menu there.
    std::function<void(float xDp, float yDp)> onContext;

    // Clipboard actions (the menu's and the keys').
    bool copy();
    bool cut();
    bool paste();
    bool undo();
    // Many edits as one undo step (Format, a rename; ssedit::Buffer::replaceEach), told as a person's edit.
    bool replaceEach(const std::vector<ssedit::Replacement>& edits, bool merge = false);
    bool redo();
    void selectAll();
    bool deleteSelection();

private:
    struct Metrics
    {
        float dp = 1.f;        // RmlUi px per dp
        float charPx = 7.f;    // a letter's width (monospace), px
        float linePx = 20.f;   // a line's height, px
        size_t rows = 30, cols = 80; // lines that fit; columns that fit
        bool  ok = false;
    };
    struct Comp
    {
        bool                       open = false;
        ssedit::Range              word;         // the word typed so far
        std::vector<CompItem>      rows;
        int                        hot = 0;
        bool                       shown = false; // (the view has it)
    };
    void    compUpdate();
    void    compClose();
    bool    compAccept();
    void    compView(SSNewUIWindow& w, sscodeview::EditorView& v, bool& changed);
    void    sigView(SSNewUIWindow& w, sscodeview::EditorView& v, bool& changed);
    void    popView(SSNewUIWindow& w, sscodeview::EditorView& v, bool& changed);
    bool    linkedKey(KEY key, MASK mask);
    void    linkedChanged(bool changed);
    // the language word around `p` on its line (a word letter at p or just before it), its range; false when none
    bool    wordAround(ssedit::Pos p, ssedit::Range& r) const;

    // wrap mode: the rows as a whole (a line is one row when nothing wraps)
    size_t  rowCount() const;
    size_t  topRow() const;
    void    setTopRow(size_t row);
    size_t  rowOf(ssedit::Pos p) const;
    size_t  maxTopRow() const { return rowCount() > mM.rows ? rowCount() - mM.rows : 0; }
    bool    folding() const { return !mWrap && mPaint.folds && mFolds.any(); }
    void    revealLine(size_t line);
    float   widthOf(char32_t c) const;
    void    layout(SSNewUIWindow& w);
    bool    wrapMove(int rows, bool extend);
    ssedit::Pos hitWrap(SSNewUIWindow& w, float x, float y) const;

    bool    measure(SSNewUIWindow& w);
    ssedit::Pos hit(SSNewUIWindow& w, float x, float y) const;
    void    edited(bool changed);
    void    moved();
    void    follow() { mFollow = true; mBlinkFrom = 0.0; }

    ssedit::Buffer          mBuf;
    sscodepaint::Colours    mColours;
    sscodepaint::Paint      mPaint;
    sssyntax::Lang          mLang = sssyntax::Lang::LSL;
    bool                    mPreproc = false;
    uint64_t                mWordsVersion = 0;
    bool                    mReadOnly = false, mFocus = false, mFollow = false, mForce = true, mDragging = false;
    bool                    mThumbDrag = false; // the scroll bar's thumb held (a press on the track jumps there first)
    float                   mThumbGrab = 0.f;   // where in the thumb it was pressed (px from its top)
    // The scroll bar under the pointer at `y` (px): the top row that puts the thumb's grabbed point there.
    void    thumbTo(Rml::Element* track, float y);
    size_t                  mScrollCol = 0; // columns scrolled sideways (screen columns)
    Metrics                 mM;
    F64                     mBlinkFrom = 0.0;        // the caret's blink starts over (after a key or a press)
    F64                     mLastPress = 0.0, mLastDouble = 0.0;
    uint64_t                mShownVersion = ~uint64_t(0);
    size_t                  mShownTop = size_t(-1), mShownRows = 0, mShownScroll = size_t(-1);
    bool                    mShownFocus = false, mShownRO = false;
    ssedit::Pos             mLastCursor;
    bool                    mWrap = false, mReading = false;
    std::vector<std::vector<size_t>> mBreaks;     // each line's wrap points
    std::vector<size_t>     mRowStart;            // each line's first row (one more: the rows in all)
    std::vector<std::u32string> mLaidLines;       // the lines the breaks are for
    std::unordered_map<char32_t, float> mCharW;   // a letter's width, px (the font's)
    float                   mLaidW = -1.f, mLaidFont = -1.f; // the width and the font the breaks are for
    uint64_t                mLaidVersion = ~uint64_t(0);
    float                   mGoalX = -1.f;        // Up / Down in wrapped rows: the x kept
    char32_t                mItemDown = 0;        // the chip a left press began on
    bool                    mLinkDown = false;    // a left press on a link (to open on its release)
    bool                    mDefDown = false;     // a left press with Ctrl on a name to follow (on its release)
    std::string             mUseName;             // the name whose uses are boxed
    ssfold::Folds           mFolds;               // a script's (board 29)
    std::unique_ptr<ssedit::Linked> mLinked;      // a rename's session
    std::function<std::string(const std::u32string&)> mRefusal;
    std::function<std::string(size_t)>                mHint;
    struct Pop
    {
        bool        on = false, bad = false;
        std::string text;
        ssedit::Pos at, caret;
        uint64_t    version = 0;
    } mPop;                                       // the word under a field (a rename's)
    F64                     mLandUntil = 0.0;     // the landed line's tint ends
    ssedit::Pos             mLinkPos;
    std::vector<sscodepaint::Row> mShownRowsV;    // the rows the document has (hit-testing wrapped rows)
    bool                    mCompletion = false;
    Comp                    mComp;
    SigCard                 mSig;                 // the argument hint's card
    bool                    mSigOn = false, mSigHidden = false;
    ssedit::Pos             mSigCaret;            // the caret and the text it was asked for
    uint64_t                mSigVersion = ~uint64_t(0);
    float                   mHoverX = -1.f, mHoverY = -1.f; // the pointer over the editor (RmlUi px), -1 away
};
