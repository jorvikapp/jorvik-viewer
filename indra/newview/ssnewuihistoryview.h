// #703 The Chat history window's data model (board 36; data model "hist", SSNewUIHistoryDocs::kHistoryRml): what the
// document binds, and the one event it sends (hev). RmlUi only, no viewer code: the controller (ssnewuihistory.cpp)
// fills it from the conversation log, the lab (rmluilab_newui.cpp) from the board's sample, through the same bind().
// Every word shown comes from strings.xml (NewUIHistory*; the defaults here are the English, for the lab).
#pragma once

#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <string>
#include <vector>

namespace sshistv
{
struct Words
{
    std::string search = "Search all conversations", clear = "Clear search", all = "All", people = "People", groups = "Groups",
                nearby = "Nearby", profile = "Profile", groupProfile = "Group profile", message = "Message",
                older = "Older match (Enter)", newer = "Newer match (Shift+Enter)", jump = "Jump to a date", friendTip = "Friend",
                openFolder = "Open the log folder", pickOne = "Pick a conversation to read it.",
                noConversations = "No conversations are logged yet.", noMatches = "Nothing matches that.",
                loading = "Reading the log\xE2\x80\xA6", emptyLog = "Nothing is logged for this conversation.",
                kept = "Kept on this computer", newest = "The newest", beginning = "The beginning",
                prevMonth = "Previous month", nextMonth = "Next month";
};

// One row of the list: a section heading (`head`), or a conversation.
struct RowV
{
    bool        head = false;
    std::string section = " "; // the heading's text
    std::string name = " ", sub = " ", time = " "; // `sub` is RML (the match marked); `time` is the match count while searching
    std::string initial = " ", disc = "none", avatar = "none";
    bool        picture = false, group = false, nearby = false, sel = false, searching = false, friendMark = false;
};
// A line of the transcript: a message, or the line between days (`day`).
struct LineV
{
    bool        day = false;
    std::string dayText = " ";
    std::string time = " ", who = " ", rich = " "; // `rich` is RML (the match marked)
    bool        me = false, sys = false, hit = false, cur = false;
};
// A day of the calendar: its number (empty for a blank), no messages that day (`off`), the day in view, today.
struct CellV
{
    std::string label = " ";
    bool        blank = false, off = false, cur = false, today = false;
};
struct SegV
{
    std::string label = " ";
    bool        on = false;
};

struct View
{
    Words              w;
    std::vector<RowV>  rows;
    std::vector<LineV> lines;
    std::vector<SegV>  segs;
    std::vector<CellV> cal;               // the calendar popover's days
    std::vector<std::string> calHead;     // its weekday letters
    std::string        calTitle = " ";
    bool               calOn = false;
    std::string        query;                 // the search field's text
    bool               hasQuery = false;      // it has text (the clear button; the right edge shows counts)
    bool               hasSel = false;        // a conversation is open
    std::string        title = " ", chip = " ", hitText = " ", since = " ";
    bool               friendMark = false, stepping = false, headButtons = false, groupSel = false;
    bool               loading = false, emptyLog = false, noRows = false, noMatch = false;
    std::string        listNote = " ";        // what an empty list says
};

// The document's one event: hev('name', ...) with the mouse event.
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    if (auto r = m.RegisterStruct<RowV>())
    {
        r.RegisterMember("head", &RowV::head);
        r.RegisterMember("section", &RowV::section);
        r.RegisterMember("name", &RowV::name);
        r.RegisterMember("sub", &RowV::sub);
        r.RegisterMember("time", &RowV::time);
        r.RegisterMember("initial", &RowV::initial);
        r.RegisterMember("disc", &RowV::disc);
        r.RegisterMember("avatar", &RowV::avatar);
        r.RegisterMember("picture", &RowV::picture);
        r.RegisterMember("group", &RowV::group);
        r.RegisterMember("nearby", &RowV::nearby);
        r.RegisterMember("sel", &RowV::sel);
        r.RegisterMember("searching", &RowV::searching);
        r.RegisterMember("friendMark", &RowV::friendMark);
    }
    if (auto r = m.RegisterStruct<LineV>())
    {
        r.RegisterMember("day", &LineV::day);
        r.RegisterMember("dayText", &LineV::dayText);
        r.RegisterMember("time", &LineV::time);
        r.RegisterMember("who", &LineV::who);
        r.RegisterMember("rich", &LineV::rich);
        r.RegisterMember("me", &LineV::me);
        r.RegisterMember("sys", &LineV::sys);
        r.RegisterMember("hit", &LineV::hit);
        r.RegisterMember("cur", &LineV::cur);
    }
    if (auto r = m.RegisterStruct<SegV>())
    {
        r.RegisterMember("label", &SegV::label);
        r.RegisterMember("on", &SegV::on);
    }
    if (auto r = m.RegisterStruct<CellV>())
    {
        r.RegisterMember("label", &CellV::label);
        r.RegisterMember("blank", &CellV::blank);
        r.RegisterMember("off", &CellV::off);
        r.RegisterMember("cur", &CellV::cur);
        r.RegisterMember("today", &CellV::today);
    }
    m.RegisterArray<std::vector<CellV>>();
    m.RegisterArray<std::vector<std::string>>();
    m.RegisterArray<std::vector<RowV>>();
    m.RegisterArray<std::vector<LineV>>();
    m.RegisterArray<std::vector<SegV>>();
    bool ok = true;
    ok &= bool(m.Bind("wSearch", &v.w.search));
    ok &= bool(m.Bind("wClear", &v.w.clear));
    ok &= bool(m.Bind("wProfile", &v.w.profile));
    ok &= bool(m.Bind("wGroupProfile", &v.w.groupProfile));
    ok &= bool(m.Bind("wMessage", &v.w.message));
    ok &= bool(m.Bind("wOlder", &v.w.older));
    ok &= bool(m.Bind("wNewer", &v.w.newer));
    ok &= bool(m.Bind("wJump", &v.w.jump));
    ok &= bool(m.Bind("wFriend", &v.w.friendTip));
    ok &= bool(m.Bind("wOpenFolder", &v.w.openFolder));
    ok &= bool(m.Bind("wPickOne", &v.w.pickOne));
    ok &= bool(m.Bind("wLoading", &v.w.loading));
    ok &= bool(m.Bind("wEmptyLog", &v.w.emptyLog));
    ok &= bool(m.Bind("wNewest", &v.w.newest));
    ok &= bool(m.Bind("wBeginning", &v.w.beginning));
    ok &= bool(m.Bind("wPrevMonth", &v.w.prevMonth));
    ok &= bool(m.Bind("wNextMonth", &v.w.nextMonth));
    ok &= bool(m.Bind("cal", &v.cal));
    ok &= bool(m.Bind("calHead", &v.calHead));
    ok &= bool(m.Bind("calTitle", &v.calTitle));
    ok &= bool(m.Bind("calOn", &v.calOn));
    ok &= bool(m.Bind("rows", &v.rows));
    ok &= bool(m.Bind("lines", &v.lines));
    ok &= bool(m.Bind("segs", &v.segs));
    ok &= bool(m.Bind("query", &v.query));
    ok &= bool(m.Bind("hasQuery", &v.hasQuery));
    ok &= bool(m.Bind("hasSel", &v.hasSel));
    ok &= bool(m.Bind("hTitle", &v.title));
    ok &= bool(m.Bind("chip", &v.chip));
    ok &= bool(m.Bind("hitText", &v.hitText));
    ok &= bool(m.Bind("since", &v.since));
    ok &= bool(m.Bind("friendMark", &v.friendMark));
    ok &= bool(m.Bind("stepping", &v.stepping));
    ok &= bool(m.Bind("headButtons", &v.headButtons));
    ok &= bool(m.Bind("groupSel", &v.groupSel));
    ok &= bool(m.Bind("loading", &v.loading));
    ok &= bool(m.Bind("emptyLog", &v.emptyLog));
    ok &= bool(m.Bind("listNote", &v.listNote));
    ok &= ssparts::bindEvent(m, "hev", dispatch);
    return ok;
}
} // namespace sshistv
