// #703 Tests for the notecard and script windows' editing model and colours (board 28b):
// indra/newview/ssnewuicodeedit.h (ssedit) and indra/newview/ssnewuicodesyntax.h (sssyntax).
#include "ssnewuicodeedit.h"
#include "ssnewuicodesyntax.h"
#include "ssnewuicodepaint.h"
#include "ssnewuiscriptmarks.h"
#include "ssnewuicodelinked.h"
#include "ssnewuicodefold.h"

#include <cstdio>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++gFailures;
    }
}
using namespace ssedit;

void utf8()
{
    expect(toUtf8(fromUtf8("caf\xc3\xa9 \xe2\x86\x92 \xf0\x9f\x8c\x88")) == "caf\xc3\xa9 \xe2\x86\x92 \xf0\x9f\x8c\x88", "UTF-8 round trip");
    expect(fromUtf8("a\r\nb\rc") == U"a\nb\nc", "CR LF and CR become LF");
    expect(fromUtf8("a\xff" "b") == U"a\xfffd" "b", "a bad byte is U+FFFD");
    expect(fromUtf8("\xc3") == U"\xfffd", "a cut sequence is U+FFFD");
    expect(fromUtf8("\xc0\xaf") == U"\xfffd\xfffd", "an overlong form is refused");
    expect(fromUtf8("\xed\xa0\x80").size() == 3, "a surrogate is refused, byte by byte");
}

void textAndCursor()
{
    Buffer b;
    b.setText("default\n{\n}");
    expect(b.lineCount() == 3 && b.lines()[1] == U"{", "lines split at breaks");
    expect(b.text() == "default\n{\n}", "the text comes back whole");
    expect(b.bytes() == 11, "bytes count the breaks");
    expect(!b.modified() && !b.canUndo(), "a loaded text is unmodified, no undo");
    b.setCursor(Pos{ 9, 9 }, false);
    expect(b.cursor() == (Pos{ 2, 1 }), "a cursor past the end is clamped");
    b.move(Move::DocStart, false);
    b.move(Move::End, true);
    expect(b.selectedText() == "default", "Shift+End selects to the line's end");
    b.move(Move::Right, false);
    expect(b.cursor() == (Pos{ 0, 7 }) && !b.hasSelection(), "Right with a selection lands on its end");
    b.move(Move::Right, false);
    expect(b.cursor() == (Pos{ 1, 0 }), "Right at a line's end goes to the next line");
    b.move(Move::Left, false);
    expect(b.cursor() == (Pos{ 0, 7 }), "Left at a line's start goes to the line before's end");

    // Up and Down keep the column they started from
    b.setText("abcdef\nab\nabcdef");
    b.setCursor(Pos{ 0, 5 }, false);
    b.move(Move::Down, false);
    expect(b.cursor() == (Pos{ 1, 2 }), "Down onto a short line stops at its end");
    b.move(Move::Down, false);
    expect(b.cursor() == (Pos{ 2, 5 }), "the goal column comes back on a long line");
    b.move(Move::Down, false);
    expect(b.cursor() == (Pos{ 2, 6 }), "Down on the last line goes to its end");
    b.move(Move::PageUp, false, 20);
    expect(b.cursor().line == 0, "Page Up stops at the first line");

    // Home: the first letter, then the line's start
    b.setText("    llSay(0, \"hi\");");
    b.setCursor(Pos{ 0, 10 }, false);
    b.move(Move::Home, false);
    expect(b.cursor() == (Pos{ 0, 4 }), "Home goes to the first letter");
    b.move(Move::Home, false);
    expect(b.cursor() == (Pos{ 0, 0 }), "Home again goes to the line's start");
}

void words()
{
    Buffer b;
    b.setText("llSay(0, \"Next cloud\");");
    b.move(Move::WordRight, false);
    expect(b.cursor() == (Pos{ 0, 5 }), "a word move stops after the word");
    b.move(Move::WordRight, false);
    expect(b.cursor() == (Pos{ 0, 6 }), "punctuation is a word of its own");
    b.move(Move::DocEnd, false);
    b.move(Move::WordLeft, false);
    expect(b.cursor() == (Pos{ 0, 20 }), "word left from the end stops before the punctuation run");
    b.selectWord(Pos{ 0, 16 });
    expect(b.selectedText() == "cloud", "a double-click selects the word");
    b.selectWord(Pos{ 0, 23 });
    expect(b.selectedText() == "\");", "past the end: the last run");

    // an embedded item is one letter and a word by itself
    std::u32string t = U"see ";
    t += char32_t(kFirstEmbedded);
    t += U"here";
    b.setText(t);
    b.setCursor(Pos{ 0, 4 }, false);
    b.move(Move::WordRight, false);
    expect(b.cursor() == (Pos{ 0, 5 }), "an item is a word of one letter");
    b.selectWord(Pos{ 0, 4 });
    expect(b.selectedWText().size() == 1 && isEmbedded(b.selectedWText()[0]), "a double-click on an item selects it alone");
    b.setCursor(Pos{ 0, 5 }, false);
    b.backspace();
    expect(b.wtext() == U"see here", "Backspace removes an item whole");
}

void typingAndUndo()
{
    Buffer b;
    b.setText("");
    b.type(U"llSay");
    b.type(U"(");
    expect(b.text() == "llSay(", "typed letters go in");
    expect(b.modified(), "typing modifies");
    b.undo();
    expect(b.text().empty() && !b.modified(), "a word typed on is one undo step, back to unmodified");
    b.redo();
    expect(b.text() == "llSay(" && b.cursor() == (Pos{ 0, 6 }), "redo puts it back with the cursor after it");

    b.setText("");
    b.type(U"one ");
    b.type(U"two");
    b.undo();
    expect(b.text() == "one ", "a space ends a typing step");
    b.setText("");
    b.type(U"ab");
    b.breakUndo(); // (a pause, or the cursor moved)
    b.type(U"cd");
    b.undo();
    expect(b.text() == "ab", "a pause ends a typing step");

    b.setText("abc");
    b.selectAll();
    b.type(U"x");
    expect(b.text() == "x", "typing replaces the selection");
    b.undo();
    expect(b.text() == "abc" && b.selectedText() == "abc", "undo brings the selection back");

    b.setText("hello");
    b.move(Move::DocEnd, false);
    b.backspace();
    b.backspace();
    b.backspace();
    b.undo();
    expect(b.text() == "hello", "Backspaces in a row are one step");
    b.setCursor(Pos{ 0, 0 }, false);
    b.del();
    b.del();
    b.undo();
    expect(b.text() == "hello" && b.cursor() == (Pos{ 0, 0 }), "Deletes in a row are one step");

    b.setText("x");
    b.move(Move::DocEnd, false);
    b.type(U"y");
    b.markSaved();
    b.type(U"z");
    expect(b.modified(), "typing after a save modifies");
    b.undo();
    expect(!b.modified() && b.text() == "xy", "undo back to the saved text is unmodified");
    b.undo();
    expect(b.modified() && b.text() == "x", "undo past the save is modified again");

    b.setText("a\tb");
    b.selectAll();
    b.type(U"\t\n");
    expect(b.text() == "a\tb", "control letters are not typed");
    b.setText("x");
    b.move(Move::DocEnd, false);
    b.redo();
    expect(!b.canRedo(), "no redo after a fresh text");
    b.type(U"1");
    b.undo();
    b.type(U"2");
    expect(!b.canRedo(), "a new edit drops the redo");
}

void codeRules()
{
    Buffer b(Mode::Code);
    b.setText("    state_entry()\n    {");
    b.move(Move::DocEnd, false);
    b.newline();
    expect(b.lines()[2] == U"        " && b.cursor() == (Pos{ 2, 8 }), "Return after '{' indents one stop more");
    b.type(U"}");
    expect(b.lines()[2] == U"    }", "'}' after spaces only moves back one stop");
    b.undo();
    expect(b.lines()[2] == U"        ", "the brace and its move are one undo");
    b.setText("    x");
    b.move(Move::DocEnd, false);
    b.newline();
    expect(b.lines()[1] == U"    ", "Return keeps the line's leading spaces");

    b.setText("ab");
    b.setCursor(Pos{ 0, 1 }, false);
    b.tab();
    expect(b.text() == "a   b", "Tab inserts spaces to the next stop");
    b.backspace();
    expect(b.text() == "a  b", "Backspace after spaces that are not a whole stop removes one (as classic)");
    b.setText("        x");
    b.setCursor(Pos{ 0, 8 }, false);
    b.backspace();
    expect(b.text() == "    x", "Backspace after a whole stop of spaces removes back to the stop");
    b.setText("abc  d");
    b.setCursor(Pos{ 0, 5 }, false);
    b.backspace();
    expect(b.text() == "abc d", "spaces short of a stop go one at a time");

    b.setText("a\nb\nc");
    b.select({ Pos{ 0, 0 }, Pos{ 2, 0 } });
    b.tab();
    expect(b.text() == "    a\n    b\nc", "Tab over lines indents them (not the line the selection ends at the start of)");
    b.backtab();
    expect(b.text() == "a\nb\nc", "Shift+Tab outdents them");
    b.undo();
    b.undo();
    expect(b.text() == "a\nb\nc", "indent is one undo step");

    Buffer n(Mode::Prose, kNotecardMaxBytes);
    n.setText("    x {");
    n.move(Move::DocEnd, false);
    n.newline();
    expect(n.lines()[1].empty(), "a notecard does not auto-indent");
    n.type(U"}");
    expect(n.lines()[1] == U"}", "a notecard has no brace rule");
}

void pasteCutLimit()
{
    Buffer b;
    b.setText("ab");
    b.setCursor(Pos{ 0, 1 }, false);
    b.paste("1\r\n2\x01" "3");
    expect(b.text() == "a1\n23b", "a paste normalises breaks and drops control letters");
    expect(b.cursor() == (Pos{ 1, 2 }), "the cursor after the paste");
    b.undo();
    expect(b.text() == "ab", "a paste is one step");
    b.selectAll();
    expect(b.cut() == "ab" && b.text().empty(), "cut returns and removes the selection");
    expect(b.cut().empty(), "cut with nothing selected");

    Buffer s(Mode::Prose, 10);
    s.setText("12345678");
    s.move(Move::DocEnd, false);
    s.paste("ab\xc3\xa9" "cd");
    expect(s.text() == "12345678ab", "a paste is cut at the byte limit");
    s.type(U"x");
    expect(s.text() == "12345678ab", "typing at the limit does nothing");
    s.setText("123456789");
    s.move(Move::DocEnd, false);
    s.paste("\xc3\xa9");
    expect(s.text() == "123456789", "never cut inside a letter");
    s.selectAll();
    s.paste("\xc3\xa9");
    expect(s.text() == "\xc3\xa9", "replacing frees room");
    Buffer big(Mode::Prose, 4);
    big.setText("123456");
    expect(big.text() == "123456", "a text loaded past the limit stays whole");
}

void find()
{
    Buffer b;
    b.setText("gDelay = 30;\nllSetTimerEvent(gDelay);\nGDELAY");
    std::vector<Range> all = b.findAll(U"gdelay", false);
    expect(all.size() == 3, "find ignores case by default");
    expect(b.findAll(U"gDelay", true).size() == 2, "match case");
    expect(all[1].a == (Pos{ 1, 16 }) && all[1].b == (Pos{ 1, 22 }), "a match's range");
    expect(b.findAll(U"30;\nll", true).size() == 1, "a query over lines");
    b.setCursor(Pos{ 0, 3 }, false);
    expect(b.findNext(U"gDelay", true, false) && b.selection().a == (Pos{ 1, 16 }), "find next after the cursor");
    expect(b.findNext(U"gDelay", true, false) && b.selection().a == (Pos{ 0, 0 }), "find next wraps round");
    expect(b.findNext(U"gDelay", true, true) && b.selection().a == (Pos{ 1, 16 }), "find previous wraps back");
    expect(!b.findNext(U"nothing", true, false), "no match");

    b.setText("a b a b a");
    b.setCursor(Pos{ 0, 0 }, false);
    b.findNext(U"a", true, false);
    expect(b.selection().a == (Pos{ 0, 0 }), "find next from a bare cursor takes a match starting there");
    expect(b.findNext(U"a", true, false) && b.selection().a == (Pos{ 0, 4 }), "and then the one after it");
    b.setCursor(Pos{ 0, 0 }, false);
    b.select({ Pos{ 0, 0 }, Pos{ 0, 1 } });
    expect(b.replaceCurrent(U"a", U"xx", true) && b.text() == "xx b a b a", "replace the selected match");
    expect(b.selectedText() == "a" && b.selection().a == (Pos{ 0, 5 }), "then the next is selected");
    expect(b.replaceAll(U"a", U"c", true) == 2 && b.text() == "xx b c b c", "replace all");
    b.undo();
    expect(b.text() == "xx b a b a", "replace all is one undo");
    b.setText("aaa");
    expect(b.replaceAll(U"aa", U"b", true) == 1 && b.text() == "ba", "matches never overlap");
    b.setText("x\ny\nx");
    expect(b.replaceAll(U"x", U"one\ntwo", true) == 2 && b.text() == "one\ntwo\ny\none\ntwo", "a replacement with breaks");
    b.undo();
    expect(b.text() == "x\ny\nx", "and its undo");
}

void syntax()
{
    using namespace sssyntax;
    Words w{ { U"default", Tok::Control }, { U"integer", Tok::Type }, { U"state_entry", Tok::Event }, { U"llSay", Tok::Function },
             { U"TRUE", Tok::Constant }, { U"ll.Say", Tok::Function }, { U"local", Tok::Control } };
    std::vector<Span> s;
    State st = tokenize(U"integer gDelay = 30; // wait", State{}, Lang::LSL, w, s);
    expect(st == State{} && s.size() == 3, "a declaration: type, number, comment");
    expect(s[0].tok == Tok::Type && s[0].len == 7, "the type word");
    expect(s[1].tok == Tok::Number && s[1].start == 17 && s[1].len == 2, "the number");
    expect(s[2].tok == Tok::Comment && s[2].start == 21, "the comment to the end");
    tokenize(U"llSay(0, \"a \\\" b\");", State{}, Lang::LSL, w, s);
    expect(s.size() == 3 && s[2].tok == Tok::String && s[2].len == 8, "a string with an escaped quote");
    tokenize(U"x2 = 0x1F + 1.5e3 + .5;", State{}, Lang::LSL, w, s);
    expect(s.size() == 3 && s[0].start == 5 && s[0].len == 4 && s[1].len == 5 && s[2].len == 2, "hex, float, a name with a digit is plain");
    st = tokenize(U"a /* open", State{}, Lang::LSL, w, s);
    expect(st.kind == State::BlockComment, "a block comment goes on");
    st = tokenize(U"still */ TRUE", st, Lang::LSL, w, s);
    expect(st == State{} && s.size() == 2 && s[0].len == 8 && s[1].tok == Tok::Constant, "and ends on the next line");
    st = tokenize(U"\"two", State{}, Lang::LSL, w, s);
    expect(st.kind == State::String, "an LSL string goes on over the line");
    st = tokenize(U"lines\" default", st, Lang::LSL, w, s);
    expect(st == State{} && s[0].len == 6 && s[1].tok == Tok::Control, "and ends");
    tokenize(U"#include \"x\"", State{}, Lang::LSL, w, s, true);
    expect(s.size() == 2 && s[0].tok == Tok::Preproc && s[0].len == 8, "a directive with the preprocessor");
    tokenize(U"#include", State{}, Lang::LSL, w, s, false);
    expect(s.empty(), "no directive without it");
    tokenize(U"defaults", State{}, Lang::LSL, w, s);
    expect(s.empty(), "a longer name is not the keyword");

    st = tokenize(U"local x = ll.Say(0, 'hi') -- note", State{}, Lang::Luau, w, s);
    expect(st == State{} && s.size() == 5, "Luau: control, function, number, string, comment");
    expect(s[1].tok == Tok::Function && s[1].len == 6, "a dotted function name whole");
    st = tokenize(U"--[==[ open ]] still", State{}, Lang::Luau, w, s);
    expect(st.kind == State::BlockComment && st.level == 2, "a level 2 block comment goes on (]] does not end it)");
    st = tokenize(U"x ]==] 0b1010", st, Lang::Luau, w, s);
    expect(st == State{} && s.size() == 2 && s[0].len == 6 && s[1].tok == Tok::Number, "it ends at ]==]");
    st = tokenize(U"s = [[long", State{}, Lang::Luau, w, s);
    expect(st.kind == State::LongString, "a long string goes on");
    st = tokenize(U"'unfinished", State{}, Lang::Luau, w, s);
    expect(st == State{}, "a Luau quoted string ends with its line");
    tokenize(U"1_000 0xFF_FF", State{}, Lang::Luau, w, s);
    expect(s.size() == 2 && s[0].len == 5 && s[1].len == 7, "Luau numbers with separators");
}

void paint()
{
    using namespace sscodepaint;
    sssyntax::Words w{ { U"integer", sssyntax::Tok::Type }, { U"llSay", sssyntax::Tok::Function } };
    ssedit::Buffer b;
    b.setText("integer x = 30;\n\tllSay(0, x);\n}");
    Colours c;
    c.update(b, sssyntax::Lang::LSL, &w, false);
    Paint p;
    p.caret = false;
    std::vector<Row> r = rows(b, c, p);
    expect(r.size() == 3 && r[0].no == "1" && r[2].no == "3", "a row per line, numbered");
    expect(r[0].segs.size() == 4 && r[0].segs[0].c == "c-ty" && r[0].segs[0].t == "integer" && r[0].segs[2].c == "c-num", "runs by token");
    expect(r[1].segs[0].t == "    " && r[1].segs[1].c == "c-fn", "a tab shows as spaces to the stop");
    expect(visualCol(b.lines()[1], 1) == 4 && colAtVisual(b.lines()[1], 4) == 1 && colAtVisual(b.lines()[1], 1) == 0 &&
               colAtVisual(b.lines()[1], 3) == 1,
           "columns on screen and back through a tab");

    p.caret = true;
    b.setCursor(ssedit::Pos{ 0, 3 }, false);
    r = rows(b, c, p);
    expect(r[0].cur && !r[1].cur, "the cursor's line is marked");
    expect(r[0].segs[0].t == "int" && r[0].segs[1].c == "c-caret" && r[0].segs[2].t == "eger" && r[0].segs[2].c == "c-ty", "the caret cuts a token");
    b.setCursor(ssedit::Pos{ 2, 1 }, false);
    r = rows(b, c, p);
    expect(r[2].segs.back().c == "c-caret", "the caret at a line's end");

    b.select({ ssedit::Pos{ 0, 12 }, ssedit::Pos{ 1, 0 } });
    p.caret = false;
    r = rows(b, c, p);
    expect(r[0].segs[r[0].segs.size() - 3].c == "c-num c-sel" && r[0].segs[r[0].segs.size() - 2].c == "c-sel" && r[0].segs.back().t == " " && r[0].segs.back().c == "c-sel", "a selection over a break");
    b.setCursor(ssedit::Pos{}, false);

    p.finds = b.findAll(U"x", true);
    p.findOn = 1;
    r = rows(b, c, p);
    bool sawOff = false, sawOn = false;
    for (const Row& row : r)
        for (const Seg& s : row.segs)
        {
            sawOff |= s.c == "c-fh" && s.t == "x";
            sawOn |= s.c == "c-fh c-on" && s.t == "x";
        }
    expect(sawOff && sawOn, "find matches, the selected one marked");
    p.finds.clear();

    p.problems = { Problem{ 1, 1, "Syntax error" } };
    p.problemShown = 0;
    r = rows(b, c, p);
    expect(r.size() == 4 && r[1].err && r[1].no.empty() && r[2].msg && r[2].text == "Syntax error", "a problem: a dot and its message under the line");
    expect(r[1].segs[1].c == "c-fn c-sq" && r[1].segs[1].t == "llSay", "the wavy line under the word");

    p.problems.clear();
    p.top  = 1;
    p.rows = 1;
    r = rows(b, c, p);
    expect(r.size() == 1 && r[0].line == 1, "only the rows in view");

    expect(scrollToShow(0, 10, 3, 100) == 0, "a line in view keeps the scroll");
    expect(scrollToShow(0, 10, 9, 100) == 2, "a line at the bottom scrolls, keeping a margin");
    expect(scrollToShow(50, 10, 10, 100) == 8, "a line above scrolls up");
    expect(scrollToShow(0, 10, 99, 100) == 90, "never past the end");

    // the colours carried over lines
    b.setText("a /* x\ny */ integer");
    c.update(b, sssyntax::Lang::LSL, &w, false);
    p = Paint();
    p.caret = false;
    r = rows(b, c, p);
    expect(r[1].segs[0].c == "c-cm" && r[1].segs[2].c == "c-ty", "a block comment's colour goes on to the next line");
    p.colours = false;
    r = rows(b, c, p);
    expect(r[1].segs.size() == 1 && r[1].segs[0].c.empty(), "a notecard has no colours");
}
// A save that failed: the text counts as changed again (so closing still asks).
void unsaved()
{
    Buffer b;
    b.setText("abc");
    b.markSaved();
    b.markUnsaved();
    expect(b.modified(), "a failed save leaves the text changed");
    b.markSaved();
    expect(!b.modified(), "a later save is the saved point again");
}

// A notecard's wrapping (sscodepaint::wrapLine) and its rows (Paint::breaks, topSub, item chips).
void wrapping()
{
    using namespace sscodepaint;
    auto one = [](char32_t) { return 1.f; };
    expect(wrapLine(U"aaa bbb ccc", 7.f, one) == std::vector<size_t>{ 8 }, "a row ends after the last word that fits");
    expect(wrapLine(U"aaa bbb ccc", 5.f, one) == std::vector<size_t>{ 4, 8 }, "each word that does not fit starts a row");
    expect(wrapLine(U"abcdefgh", 3.f, one) == std::vector<size_t>{ 3, 6 }, "a word wider than the row is cut by letters");
    expect(wrapLine(U"", 3.f, one).empty(), "an empty line has no wrap points");
    expect(wrapLine(U"abc", 0.5f, one) == std::vector<size_t>{ 1, 2 }, "a row too narrow still takes a letter");
    expect(wrapLine(U"ab      cd", 4.f, one) == std::vector<size_t>{ 8 }, "spaces at a row's end hang past it");

    Buffer b;
    b.setText("aaa bbb ccc");
    Colours c;
    Paint p;
    p.colours = false;
    p.caret   = false;
    const std::vector<std::vector<size_t>> br{ { 4, 8 } };
    p.breaks = &br;
    std::vector<Row> r = rows(b, c, p);
    expect(r.size() == 3 && r[0].sub == 0 && r[1].sub == 1 && r[2].sub == 2, "a wrapped line is a row per wrap");
    expect(r.size() == 3 && r[1].segs.size() == 1 && r[1].segs[0].t == "bbb " && r[1].segs[0].a == 4, "a row holds its own columns");
    p.topSub = 1;
    r = rows(b, c, p);
    expect(r.size() == 2 && r[0].sub == 1 && r[0].segs[0].t == "bbb ", "the rows scrolled past are left out");
    p.topSub = 0;
    p.caret  = true;
    b.setCursor(Pos{ 0, 4 }, false);
    r = rows(b, c, p);
    expect(r.size() == 3 && r[0].segs.back().c != "c-caret" && r[1].segs[0].c == "c-caret", "a caret on a wrap point starts the next row");

    Buffer n(Mode::Prose, 65536);
    n.setText(std::u32string(U"see ") + char32_t(0x100000) + U" here");
    Paint q;
    q.colours   = false;
    q.caret     = false;
    q.itemLabel = [](char32_t) { return std::string("Weather Factory"); };
    r = rows(n, c, q);
    bool chip = false;
    for (const Seg& s : r[0].segs)
        chip |= s.c == "c-item" && s.t == "Weather Factory" && s.a == 4 && s.n == 1;
    expect(chip, "an embedded item is a chip with its name, one column");
}

// A notecard's links (Paint::links: the window finds them, the rows mark them).
void links()
{
    using namespace sscodepaint;
    Buffer n(Mode::Prose, 65536);
    n.setText("go to http://x.y now\nnone here");
    Colours c;
    Paint p;
    p.colours = false;
    p.caret   = false;
    p.links   = [](const std::u32string& l, std::vector<LinkRun>& out)
    {
        const size_t at = l.find(U"http");
        if (at != std::u32string::npos)
            out.push_back(LinkRun{ at, at + 10, "Sky Line" });
    };
    std::vector<Row> r = rows(n, c, p);
    std::string linked, plain;
    for (const Seg& s : r[0].segs)
        (s.c == "c-link" ? linked : plain) += s.t;
    expect(linked == "http://x.y", "a link is a run of its own");
    expect(plain == "go to  now", "the text around a link is plain");
    bool any = false;
    for (const Seg& s : r[1].segs)
        any |= s.c.find("c-link") != std::string::npos;
    expect(!any, "a line without a link has none");
    n.setCursor(Pos{ 0, 8 }, false);
    n.setCursor(Pos{ 0, 10 }, true);
    r = rows(n, c, p);
    bool both = false;
    for (const Seg& s : r[0].segs)
        both |= s.c == "c-link c-sel";
    expect(both, "a selected link is both");

    // the reading view: a link with a label is one run showing it, its columns kept
    n.setCursor(Pos{ 0, 0 }, false);
    p.linkLabels = true;
    r = rows(n, c, p);
    bool label = false, raw = false;
    for (const Seg& s : r[0].segs)
    {
        label |= s.c == "c-link" && s.t == "Sky Line" && s.a == 6 && s.n == 10 && s.atom;
        raw |= s.t.find("http") != std::string::npos;
    }
    expect(label && !raw, "a labelled link is one run with its label");
    n.setCursor(Pos{ 0, 8 }, false);
    n.setCursor(Pos{ 0, 10 }, true);
    r = rows(n, c, p);
    int runs = 0;
    for (const Seg& s : r[0].segs)
        runs += s.c.find("c-link") != std::string::npos ? 1 : 0;
    expect(runs == 1, "a selection inside a labelled link does not cut it");

    // wrapping: a labelled link is as wide as its label and never cut (its other letters have no width)
    std::vector<float> wd{ 1, 1, 1, 6, 0, 0, 0, 1, 1 };
    auto at = [&](size_t i) { return wd[i]; };
    expect(wrapLineAt(U"aa Lxxx b", 4.f, at) == std::vector<size_t>{ 3, 8 }, "a label too wide for a row is a row of its own, not cut");
}
} // namespace

namespace
{
// the change log the script window moves the compile's marks by (#703, checks while typing)
void changes()
{
    Buffer b(Mode::Prose);
    b.setText("a\nb\nc\nd\ne\nf");
    expect(b.takeChanges().empty(), "a loaded text has no changes");
    b.setCursor(Pos{ 2, 1 }, false);
    b.type(U"x");
    auto c = b.takeChanges();
    expect(c.size() == 1 && c[0].line == 2 && c[0].removed == 1 && c[0].added == 1, "typing in a line: that line");
    expect(b.takeChanges().empty(), "taken once");
    b.newline();
    c = b.takeChanges();
    expect(c.size() == 1 && c[0].line == 2 && c[0].removed == 1 && c[0].added == 2, "Enter: one line becomes two");
    b.select(Range{ Pos{ 4, 0 }, Pos{ 6, 0 } }); // lines 4 and 5 whole ("d", "e")
    b.del();
    c = b.takeChanges();
    expect(c.size() == 1 && c[0].line == 4 && c[0].removed == 2 && c[0].added == 0, "deleting two whole lines: two go, the next is untouched");
    b.undo();
    c = b.takeChanges();
    expect(c.size() == 1 && c[0].line == 4 && c[0].removed == 0 && c[0].added == 2, "undo: two whole lines come back");
    b.redo();
    c = b.takeChanges();
    expect(c.size() == 1 && c[0].line == 4 && c[0].removed == 2 && c[0].added == 0, "redo: the change again");
    b.setCursor(Pos{ 3, 0 }, false);
    b.newline();
    c = b.takeChanges();
    expect(c.size() == 1 && c[0].line == 3 && c[0].removed == 0 && c[0].added == 1, "Enter at a line's start: a line added above it, it untouched");
    b.type(U"q");
    b.setText("new");
    expect(b.takeChanges().empty(), "setText clears the log");
    Buffer big(Mode::Prose);
    big.setText("a");
    for (int i = 0; i < 5000; ++i)
        big.type(U"x");
    c = big.takeChanges();
    expect(c.size() == 1 && c[0].line == 0 && c[0].removed == size_t(-1), "a log never taken stops growing: everything changed");
}

// the check's problems apart from the save's, and the line being typed waits (#703, board 29, decision 28)
void problemKinds()
{
    using sscodepaint::Problem;
    const std::vector<Problem> save{ { 3, 0, "a", false } };
    const std::vector<Problem> chk{ { 3, 2, "b", true }, { 5, 1, "c", true } };
    auto m = ssmarks::merge(save, chk, -1);
    expect(m.size() == 2 && m[0].text == "a" && !m[0].check && m[1].line == 5 && m[1].check, "merge: the save's wins on a line both mark");
    expect(ssmarks::merge(save, chk, 5).size() == 1, "merge: a check's problem on the held line waits");
    expect(ssmarks::heldLine(5, 5, 0.5) == 5, "held: the line being typed");
    expect(ssmarks::heldLine(5, 5, 2.0) == -1, "held: not after 2 s of rest");
    expect(ssmarks::heldLine(6, 5, 0.1) == -1, "held: not once the caret left the line");
    expect(ssmarks::heldLine(5, 3, 0.1) == -1, "held: a line the caret only moved to keeps its mark");
    auto c = ssmarks::count({ { 1, 0, "x", true }, { 2, 0, "y", false }, { 4, 0, "z", false } }, 1);
    expect(c.typing == 1 && c.save == 3, "count: the check's and the save's (loose ones are the save's)");
    // rows: a check's problem has a ring, a dotted line and an outlined message tagged "While typing"
    ssedit::Buffer b(ssedit::Mode::Code, 65536);
    b.setText("integer x = y;\nfoo();");
    sscodepaint::Colours colours;
    sscodepaint::Paint p;
    p.checkTag = "While typing";
    p.saveTag  = "Last save";
    p.problems = { { 0, 12, "y is not declared", true }, { 1, 0, "Syntax error", false } };
    p.problemShown = 0;
    auto rows = sscodepaint::rows(b, colours, p);
    expect(rows.size() == 4 && rows[0].err && rows[0].chk && rows[1].msg && rows[1].chk && rows[1].src == "While typing", "rows: the check's mark and tagged message");
    bool dotted = false;
    for (const auto& s : rows[0].segs)
        dotted |= s.c.find("c-sqd") != std::string::npos;
    expect(dotted, "rows: the check's problem has the dotted class");
    expect(rows[2].err && !rows[2].chk, "rows: the save's mark keeps the dot");
    // go to definition: the names that can be followed are runs of their own; the line landed on is tinted
    p.problems.clear();
    p.defs = [](size_t line, std::vector<ssedit::Range>& out) {
        if (line == 0) out.push_back({ { 0, 12 }, { 0, 13 } });
    };
    p.land = 1;
    rows = sscodepaint::rows(b, colours, p);
    bool def = false;
    for (const auto& s : rows[0].segs)
        def |= s.t == "y" && s.c.find("c-def") != std::string::npos;
    expect(def && !rows[0].land && rows[1].land, "rows: a name to follow, the line landed on");
    // the uses of the name at the caret: boxed, the caret's brighter
    p.defs = nullptr;
    p.uses = { { { 0, 0 }, { 0, 7 } }, { { 1, 0 }, { 1, 3 } } };
    p.useOn = 0;
    rows = sscodepaint::rows(b, colours, p);
    bool useOn = false, useOff = false;
    for (const auto& r : rows)
        for (const auto& s : r.segs)
        {
            useOn |= r.line == 0 && s.c.find("c-use c-on") != std::string::npos;
            useOff |= r.line == 1 && s.t == "foo" && s.c == "c-use";
        }
    expect(useOn && useOff, "rows: the uses boxed, the caret's one marked");
}

// many edits as one undo step: Format, rename (#703, board 29)
void replaceEach()
{
    Buffer b(Mode::Code, 65536);
    b.setText("a x b x\nx");
    b.setCursor(Pos{ 0, 7 }, false);
    expect(b.replaceEach({ { { { 0, 2 }, { 0, 3 } }, U"yy" }, { { { 0, 6 }, { 0, 7 } }, U"yy" }, { { { 1, 0 }, { 1, 1 } }, U"yy" } }), "replaceEach: changed");
    expect(b.text() == "a yy b yy\nyy" && b.cursor() == (Pos{ 0, 9 }), "replaceEach: every range, the caret kept on its text");
    b.undo();
    expect(b.text() == "a x b x\nx" && !b.canUndo(), "replaceEach: one undo step");
    b.redo();
    expect(b.text() == "a yy b yy\nyy", "replaceEach: redo");
    b.undo();
    b.replaceEach({ { { { 0, 0 }, { 0, 1 } }, U"q" } });
    b.replaceEach({ { { { 0, 0 }, { 0, 1 } }, U"qq" } }, true);
    expect(b.text() == "qq x b x\nx", "replaceEach: merged");
    b.undo();
    expect(b.text() == "a x b x\nx", "replaceEach: a merged step undoes with the one before it");
    b.dropRedo();
    expect(!b.canRedo(), "dropRedo");
    b.setText("one\n\n\n\ntwo");
    b.replaceEach({ { { { 2, 0 }, { 3, 0 } }, U"" } });
    expect(b.text() == "one\n\n\ntwo", "replaceEach: a whole line removed");
    // all or nothing at the byte limit: no edit clipped, none applied (final review)
    Buffer full(Mode::Code, 20);
    full.setText("aaaa\nbbbb\ncccc\nddd"); // 18 bytes
    const std::vector<Replacement> grow{ { { { 0, 0 }, { 0, 4 } }, U"aaaaa" }, { { { 1, 0 }, { 1, 4 } }, U"bbbbb" }, { { { 2, 0 }, { 2, 4 } }, U"ccccc" } };
    expect(!full.fits(grow) && !full.replaceEach(grow) && full.text() == "aaaa\nbbbb\ncccc\nddd" && !full.canUndo(),
           "replaceEach: past the limit, nothing applied");
    const std::vector<Replacement> two{ { { { 0, 0 }, { 0, 4 } }, U"aaaaa" }, { { { 1, 0 }, { 1, 4 } }, U"bbbbb" } };
    expect(full.fits(two) && full.replaceEach(two) && full.text() == "aaaaa\nbbbbb\ncccc\nddd", "replaceEach: up to the limit, all applied");
    // a reindented line keeps the caret on its letter (Format; final review)
    b.setText("  foo();\nbar");
    b.setCursor(Pos{ 0, 5 }, false);
    b.replaceEach({ { { { 0, 0 }, { 0, 8 } }, U"    foo();" } });
    expect(b.cursor() == (Pos{ 0, 7 }), "replaceEach: the caret moves with its line's indentation");
    b.setText("        foo();  \nbar");
    b.setCursor(Pos{ 0, 9 }, false);
    b.replaceEach({ { { { 0, 0 }, { 0, 16 } }, U"    foo();" } });
    expect(b.cursor() == (Pos{ 0, 5 }), "replaceEach: less indentation, trailing spaces gone: the caret on its letter");
    b.setCursor(Pos{ 0, 2 }, false);
    b.setText("    x;\ny");
    b.setCursor(Pos{ 0, 2 }, false);
    b.replaceEach({ { { { 0, 0 }, { 0, 6 } }, U"x;" } });
    expect(b.cursor() == (Pos{ 0, 0 }), "replaceEach: a caret in the indentation stays at the line's start of text");
}

// rename in place: one field, every place changed with it, one undo step (#703, board 29)
void linkedEdit()
{
    Buffer b(Mode::Code, 65536);
    b.setText("integer gDelay;\nf(gDelay, gDelay);");
    b.setCursor(Pos{ 0, 14 }, false);
    Linked k({ { { 0, 8 }, { 0, 14 } }, { { 1, 2 }, { 1, 8 } }, { { 1, 10 }, { 1, 16 } } }, 0);
    for (int i = 0; i < 5; ++i)
        k.backspace(b);
    expect(b.text() == "integer g;\nf(g, g);", "linked: Backspace in every place");
    for (char32_t c : std::u32string(U"Wait"))
        k.type(b, c);
    expect(b.text() == "integer gWait;\nf(gWait, gWait);" && k.text(b) == U"gWait", "linked: typing in every place");
    expect(k.ranges()[2].a == (Pos{ 1, 9 }) && k.ranges()[2].b == (Pos{ 1, 14 }), "linked: the places move with the edits before them");
    expect(k.home(b) && b.cursor() == (Pos{ 0, 8 }) && !k.left(b), "linked: the caret stays in the field");
    expect(k.del(b) && b.text() == "integer Wait;\nf(Wait, Wait);" && k.end(b) && b.cursor() == (Pos{ 0, 12 }) && !k.right(b), "linked: Delete, End");
    b.undo();
    expect(b.text() == "integer gDelay;\nf(gDelay, gDelay);", "linked: the whole rename is one undo step");
    Buffer c(Mode::Code, 65536);
    c.setText("integer gDelay;\nf(gDelay);");
    c.setCursor(Pos{ 0, 14 }, false);
    Linked j({ { { 0, 8 }, { 0, 14 } }, { { 1, 2 }, { 1, 8 } } }, 0);
    j.type(c, U'X');
    j.left(c);
    j.type(c, U'Y');
    j.cancel(c);
    expect(c.text() == "integer gDelay;\nf(gDelay);" && !c.canRedo() && !c.canUndo(), "linked: Esc leaves no trace");
    Buffer d(Mode::Code, 65536);
    d.setText("x a a");
    d.setCursor(Pos{ 0, 1 }, false);
    d.type(U"y");
    Linked n({ { { 0, 3 }, { 0, 4 } }, { { 0, 5 }, { 0, 6 } } }, 1);
    n.cancel(d);
    expect(d.text() == "xy a a" && d.canUndo(), "linked: a cancel with no edit undoes nothing");
    expect(n.field() == (Range{ { 0, 5 }, { 0, 6 } }), "linked: the field is the primary place");
    // at the byte limit: a letter that does not fit in every place goes in none, the places stay (final review)
    Buffer cap(Mode::Code, 16);
    cap.setText("ab x ab x ab"); // 12 bytes: room for 4, three places
    cap.setCursor(Pos{ 0, 2 }, false);
    Linked q({ { { 0, 0 }, { 0, 2 } }, { { 0, 5 }, { 0, 7 } }, { { 0, 10 }, { 0, 12 } } }, 0);
    expect(q.type(cap, U'c') && cap.text() == "abc x abc x abc", "linked: a letter that fits goes in every place");
    expect(!q.type(cap, U'd') && cap.text() == "abc x abc x abc" && q.ranges()[2].a == (Pos{ 0, 12 }) && q.ranges()[2].b == (Pos{ 0, 15 }),
           "linked: past the limit, nothing typed and the places kept");
}
} // namespace

void folding()
{
    ssfold::Folds f;
    f.setFoldable({ { { 1, 0 }, { 4, 1 } }, { { 2, 4 }, { 3, 5 } } });
    expect(f.foldable(1) && f.foldable(2) && !f.foldable(0), "folds: where they start");
    expect(f.toggle(1) && f.folded(1) && f.hidden(2) && f.hidden(4) && !f.hidden(1) && !f.hidden(5), "folds: a shut fold hides its lines after the first");
    expect(f.hiddenCount(1) == 3, "folds: how many it hides");
    expect(f.nextVisible(1, +1) == 5 && f.nextVisible(5, -1) == 1, "folds: Up and Down step over it");
    expect(f.visibleCount(10) == 7 && f.lineAt(2) == 5 && f.visibleIndex(5) == 2, "folds: rows by visible lines");
    f.edited({ { 0, 0, 2 } });
    expect(f.folded(3) && f.hidden(6) && !f.hidden(7), "folds: lines added above move it");
    f.edited({ { 4, 1, 1 } });
    expect(!f.folded(3), "folds: an edit inside opens it");
    f.toggle(3);
    expect(f.reveal(5) && !f.folded(3), "folds: revealing a hidden line opens its fold");
    f.toggle(3);
    f.edited({ { 3, 1, 1 } });
    expect(f.folded(3), "folds: an edit on its first line keeps it");
    f.setFoldable({ { { 3, 0 }, { 7, 1 } } });
    expect(f.folded(3) && f.hiddenCount(3) == 4, "folds: a new build keeps a shut fold, with its new end");
    f.setFoldable({});
    expect(!f.any(), "folds: gone when the structure no longer has it");
    // nested: the outer shut hides the inner's lines too; the whole text replaced opens all
    ssfold::Folds n;
    n.setFoldable({ { { 0, 0 }, { 9, 1 } }, { { 2, 0 }, { 4, 1 } } });
    n.toggle(2);
    n.toggle(0);
    expect(n.visibleCount(12) == 3 && n.lineAt(1) == 10 && n.nextVisible(0, 1) == 10, "folds: nested");
    expect(n.reveal(3) && !n.folded(0) && !n.folded(2), "folds: revealing opens every fold over the line");
    n.toggle(2);
    n.edited({ { 0, size_t(-1), 0 } });
    expect(!n.any(), "folds: the whole text replaced opens all");
    // rows: a shut fold's lines are left out, its first line marked and chipped
    ssedit::Buffer b(ssedit::Mode::Code, 65536);
    b.setText("a\nb {\nc\nd\n}\ne");
    ssfold::Folds g;
    g.setFoldable({ { { 1, 2 }, { 4, 1 } } });
    g.toggle(1);
    sscodepaint::Paint p;
    p.folds     = &g;
    p.foldLabel = [](size_t n) { return std::to_string(n) + " lines"; };
    sscodepaint::Colours colours;
    auto rows = sscodepaint::rows(b, colours, p);
    expect(rows.size() == 3 && rows[1].line == 1 && rows[1].fold == 2 && rows[1].foldChip == "3 lines" && rows[2].line == 5, "rows: a shut fold");
    expect(rows.size() == 3 && rows[0].fold == 0 && rows[2].fold == 0 && rows[0].foldChip.empty(), "rows: no mark where nothing folds");
    g.toggle(1);
    rows = sscodepaint::rows(b, colours, p);
    expect(rows.size() == 6 && rows[1].fold == 1 && rows[1].foldChip.empty(), "rows: an open fold's mark");
    p.top  = 0;
    p.rows = 2;
    g.toggle(1);
    rows = sscodepaint::rows(b, colours, p);
    expect(rows.size() == 2 && rows[1].line == 1, "rows: the rows that fit, by visible lines");
}

int main()
{
    utf8();
    textAndCursor();
    words();
    typingAndUndo();
    codeRules();
    pasteCutLimit();
    find();
    syntax();
    paint();
    wrapping();
    links();
    unsaved();
    changes();
    problemKinds();
    replaceEach();
    linkedEdit();
    folding();
    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
