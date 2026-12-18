// #703 The find bar over a script's or a notecard's text (board 28b), one for both windows: the matches shown in the
// text, "3 of 7", the previous and next, Replace (the selected match, then the next) and All (one undo step). The
// window keeps one, with its view's fields (findOn, findText, replaceText, findCount, replaceOn: the same names in
// both views) and its editor; it focuses the bar's field itself (#scfind, at the next idle) after open().
#pragma once

#include "ssnewuicodeeditor.h"
#include "ssnewuiwindow.h"

#include "lltrans.h"

#include <functional>
#include <string>
#include <vector>

namespace sscodefind
{
template <class View> class Find
{
public:
    Find(SSNewUIWindow& w, SSCodeEditor& ed, View& v) : mW(w), mEd(ed), mV(v) {}

    std::string           noMatches;  // "No matches"
    std::function<void()> onEdited;   // a replace changed the text

    // The bar shown (the selection on one line is what is looked for first, as the classic search floater).
    void open()
    {
        if (!mV.findOn)
        {
            set(mV.findOn, true, "findOn");
            const ssedit::Range s = mEd.buffer().selection();
            if (!s.empty() && s.a.line == s.b.line)
                set(mV.findText, mEd.buffer().selectedText(), "findText");
        }
        changed();
    }
    void close()
    {
        set(mV.findOn, false, "findOn");
        mEd.setFinds({}, -1);
        mEd.focus(mW);
    }
    // The text looked for changed: every match, the first one from the selection on selected.
    void changed()
    {
        const std::u32string q = query();
        std::vector<ssedit::Range> all = q.empty() ? std::vector<ssedit::Range>() : mEd.buffer().findAll(q, false);
        int on = -1;
        const ssedit::Pos c = mEd.buffer().selection().a;
        for (size_t i = 0; i < all.size(); ++i)
            if (c <= all[i].a)
            {
                on = int(i);
                break;
            }
        if (on < 0 && !all.empty())
            on = 0;
        mMatches = all;
        mEd.setFinds(std::move(all), on);
        if (on >= 0)
            mEd.select(mMatches[size_t(on)]);
        count(on);
    }
    void step(int by)
    {
        const std::u32string q = query();
        if (q.empty())
            return;
        mEd.buffer().findNext(q, false, by < 0);
        mMatches = mEd.buffer().findAll(q, false);
        int on = -1;
        const ssedit::Range s = mEd.buffer().selection();
        for (size_t i = 0; i < mMatches.size(); ++i)
            if (mMatches[i] == s)
                on = int(i);
        mEd.setFinds(mMatches, on);
        mEd.goTo(s.b);
        mEd.select(s);
        count(on);
    }
    void replaceOne()
    {
        if (!mV.replaceOn)
            return;
        if (mEd.buffer().replaceCurrent(query(), ssedit::fromUtf8(mV.replaceText), false) && onEdited)
            onEdited();
        step(1);
    }
    void replaceAll()
    {
        if (!mV.replaceOn)
            return;
        if (mEd.buffer().replaceAll(query(), ssedit::fromUtf8(mV.replaceText), false) > 0 && onEdited)
            onEdited();
        changed();
    }

private:
    std::u32string query() const { return ssedit::fromUtf8(mV.findText); }
    void count(int on)
    {
        std::string text;
        if (!mV.findText.empty())
        {
            if (mMatches.empty())
                text = noMatches;
            else
            {
                LLStringUtil::format_map_t args;
                args["[AT]"]    = std::to_string(on + 1);
                args["[COUNT]"] = std::to_string(mMatches.size());
                text = LLTrans::getString("NewUIScriptFindCount", args);
            }
        }
        set(mV.findCount, text, "findCount");
    }
    template <typename T> void set(T& field, const T& value, const char* variable)
    {
        if (field == value)
            return;
        field = value;
        mW.dirty(variable);
    }

    SSNewUIWindow&             mW;
    SSCodeEditor&              mEd;
    View&                      mV;
    std::vector<ssedit::Range> mMatches;
};
} // namespace sscodefind
