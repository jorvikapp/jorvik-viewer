// #703 The Chat history window in the new interface (board 36): every logged conversation in one list, one search across
// all of them, and the whole log of the one open, read a page at a time. It stands for the classic Conversation log
// ("conversation") and the per-conversation history viewer ("preview_conversation"), routed from them
// (ssnewuiwindowroute.h) on the window framework (ssnewuiwindow.h). What it labels and counts is ssnewuihistoryrules.h
// (sshist, host-tested); the document SSNewUIHistoryDocs::kHistoryRml, its model ssnewuihistoryview.h.
//
// The classic paths, never new ones: the conversations are LLConversationLog's (Remove is its removeConversation); each
// one's log is read through LLChatLogSource (loadPage / loadPageAfter pages, find to step through the matches, search to
// count them, findDate to jump to a day), all on the chat log thread or the general pool, never the main one. The
// actions are LLAvatarActions' and LLGroupActions'. Open the log folder is the viewer window's openFolder.
//
// The transcript holds at most kHeldMax messages: scrolled within kAhead of the oldest (or the newest) held, the page
// beyond it comes in and the far end goes, the message at the top of the view kept where it was.
#include "llviewerprecompiledheaders.h"

#include "ssnewuiwindow.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuihistorydocs.h"
#include "ssnewuihistoryrules.h"
#include "ssnewuihistoryview.h"
#include "ssnewuiavatar.h"
#include "ssnewuichatcards.h"
#include "ssnewuichatmarkup.h"
#include "ssnewuichatpanel.h"
#include "ssnewuiperson.h"

#include "llagent.h"
#include "llagentui.h"
#include "llavataractions.h"
#include "llcallbacklist.h"
#include "llconversationlog.h"
#include "lldir.h"
#include "llfloaterreg.h"
#include "llgroupactions.h"
#include "llinstantmessage.h"
#include "lllogchat.h"
#include "lltimer.h"
#include "lltrans.h"
#include "llurlaction.h"
#include "llviewerwindow.h"
#include "rlvactions.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>

#include <algorithm>
#include <map>
#include <memory>
#include <set>

namespace
{
constexpr char   kKind[]      = "history";
constexpr S32    kPage        = 100; // messages a page reads
constexpr S32    kAround      = 50;  // messages read on each side of a match that was not loaded
constexpr size_t kHeldMax     = 600; // messages held at most
constexpr size_t kAhead       = 40;  // scrolled this near an end of what is held, the next page is read
constexpr int    kSettleFrames = 4;  // frames a new transcript's place is kept (its layout comes a frame later)

std::string word(const char* name) { return LLTrans::getString(name); }

// A time as the logs write it (Second Life time): its day and the time of day.
sshist::Stamp stampOf(time_t utc)
{
    static std::string pattern;
    if (pattern.empty())
        pattern = "[" + word("TimeYear") + "]/[" + word("TimeMonth") + "]/[" + word("TimeDay") + "] [" + word("TimeHour") + "]:[" +
                  word("TimeMin") + "]";
    std::string text = pattern;
    LLSD        substitution;
    substitution["datetime"] = (S32)utc;
    LLStringUtil::format(text, substitution);
    return sshist::parseStamp(text);
}

// Where the stamps sort: days and minutes in Second Life time.
long long keyOf(const sshist::Stamp& s)
{
    if (!s.day.valid())
        return 0;
    return (long long)sshist::daysFromCivil(s.day.y, s.day.m, s.day.d) * 1440 + (s.hh < 0 ? 0 : s.hh * 60 + s.mm);
}

// One conversation of the list.
struct Conv
{
    sshist::Kind kind    = sshist::Kind::Person;
    LLUUID       session;            // the log's session (null: Nearby chat)
    LLUUID       who;                // the person (a person's), else null
    std::string  name, file;         // the shown name; the log file's name (a group's with its suffix)
    bool         isGroup = false, canAct = true;
    sshist::Stamp last;              // when it last spoke
    LLChatLogSource::ptr_t src;      // for the list's reads (never the transcript's)
    // its last line, read once
    bool        lineAsked = false, lineDone = false, lastYou = false;
    std::string lastFrom, lastText;
    // the search: not asked, asked (count < 0) or done
    bool           searchAsked = false;
    int            count       = -1;
    LLChatLogEntry newest;
    std::string key() const { return file; }
};

class HistoryWindow final : public SSNewUIWindow
{
public:
    explicit HistoryWindow(const std::string& arg) : mLife(std::make_shared<char>(0))
    {
        mV.segs.resize(4);
        fillWords();
        mWant = arg;
    }
    ~HistoryWindow() override { cancelAll(); }

    const char* rml() const override { return SSNewUIHistoryDocs::kHistoryRml; }
    const char* model() const override { return "hist"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return sshistv::bind(m, mV, mEvents.dispatcher());
    }
    const char* openField() const override { return "hsearch"; }

    void reveal(const std::string& arg) override
    {
        mWant = arg;
        mStale = true;
    }

    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        updateToday(now);
        const uint64_t names = ssnewui::newuiAvatarNameRevision();
        const size_t   sig   = logSignature();
        if (sig != mSig || names != mNames)
        {
            mSig   = sig;
            mNames = names;
            mStale = true;
        }
        pollQuery(now);
        if (mStale)
        {
            mStale = false;
            refresh();
        }
        pump();
        watchTranscript();
        return false; // (dirty() marks the window changed)
    }

    bool onReturn(Rml::Element* field, MASK mask) override
    {
        if (!field || field->GetId() != "hsearch")
            return false;
        step((mask & MASK_SHIFT) == 0);
        return true;
    }
    bool onKey(KEY key, MASK mask) override
    {
        if (mask & (MASK_CONTROL | MASK_ALT))
            return false;
        if (key == KEY_UP || key == KEY_DOWN)
        {
            moveSelection(key == KEY_UP ? -1 : 1);
            return true;
        }
        return false;
    }
    void onClosed() override
    {
        mClosed = true;
        cancelAll();
    }

private:
    // ---- the words ----
    void fillWords()
    {
        sshistv::Words& w = mV.w;
        w.search          = word("NewUIHistorySearch");
        w.clear           = word("NewUIHistoryClear");
        w.profile         = word("NewUIHistoryProfile");
        w.groupProfile    = word("NewUIHistoryGroupProfile");
        w.message         = word("NewUIHistoryMessage");
        w.older           = word("NewUIHistoryOlder");
        w.newer           = word("NewUIHistoryNewer");
        w.jump            = word("NewUIHistoryJump");
        w.friendTip       = word("NewUIHistoryFriend");
        w.openFolder      = word("NewUIHistoryOpenFolder");
        w.pickOne         = word("NewUIHistoryPickOne");
        w.loading         = word("NewUIHistoryLoading");
        w.emptyLog        = word("NewUIHistoryEmptyLog");
        w.newest          = word("NewUIHistoryNewest");
        w.beginning       = word("NewUIHistoryBeginning");
        w.prevMonth       = word("NewUIHistoryPrevMonth");
        w.nextMonth       = word("NewUIHistoryNextMonth");
        {
            const std::string days = word("NewUIHistoryWeekdays");
            for (size_t at = 0; at < days.size();)
            {
                const size_t end = days.find(' ', at);
                mV.calHead.push_back(days.substr(at, end == std::string::npos ? std::string::npos : end - at));
                if (end == std::string::npos)
                    break;
                at = end + 1;
            }
        }
        const char* segs[] = { "NewUIHistoryAll", "NewUIHistoryPeople", "NewUIHistoryGroups", "NewUIHistoryNearby" };
        for (size_t i = 0; i < 4; ++i)
        {
            mV.segs[i].label = word(segs[i]);
            mV.segs[i].on    = i == 0;
        }
    }

    // ---- today (Second Life time), once a second ----
    void updateToday(F64 now)
    {
        if (now - mTodayAt < 1.0 && mToday.valid())
            return;
        mTodayAt = now;
        const sshist::Day was = mToday;
        mToday = stampOf(time_corrected()).day;
        if (!(was == mToday))
            mStale = true;
    }

    // ---- the list ----
    size_t logSignature() const
    {
        const std::vector<LLConversation>& all = LLConversationLog::instance().getConversations();
        size_t                             sig = all.size();
        for (const LLConversation& c : all)
            sig = sig * 1099511628211ull ^ size_t(c.getTime().value()) ^ size_t(c.getSessionID().getCRC32());
        return sig;
    }

    static sshist::Kind kindOf(const LLConversation& c)
    {
        return c.getConversationType() == LLIMModel::LLIMSession::P2P_SESSION ? sshist::Kind::Person : sshist::Kind::Group;
    }

    // The conversations as the log has them (one per session, the newest entry's), Nearby chat, and the one asked for
    // that the log does not hold (a transcript with no entry).
    void collect()
    {
        std::vector<Conv> next;
        const std::vector<LLConversation>& all = LLConversationLog::instance().getConversations();
        for (const LLConversation& c : all)
        {
            if (c.getHistoryFileName().empty())
                continue;
            auto same = std::find_if(next.begin(), next.end(), [&c](const Conv& o) { return o.session == c.getSessionID(); });
            const sshist::Stamp when = stampOf((time_t)c.getTime().value());
            if (same != next.end())
            {
                if (keyOf(when) > keyOf(same->last))
                    same->last = when;
                continue;
            }
            Conv v;
            v.kind    = kindOf(c);
            v.session = c.getSessionID();
            v.isGroup = c.getConversationType() == LLIMModel::LLIMSession::GROUP_SESSION;
            v.who     = v.kind == sshist::Kind::Person ? c.getParticipantID() : LLUUID::null;
            v.canAct  = v.isGroup || (v.kind == sshist::Kind::Person && v.who.notNull()); // (a conference: listed, nothing to open)
            v.name = v.kind == sshist::Kind::Person && v.who.notNull() ? ssnewui::newuiAvatarName(v.who) : std::string();
            if (v.name.empty())
                v.name = c.getConversationName();
            v.file = c.getHistoryFileName();
            if (v.isGroup && !LLStringUtil::endsWith(v.file, GROUP_CHAT_SUFFIX))
                v.file += GROUP_CHAT_SUFFIX;
            v.last = when;
            next.push_back(std::move(v));
        }
        Conv nearby;
        nearby.kind   = sshist::Kind::Nearby;
        nearby.name   = word("NewUIHistoryNearbyChat");
        nearby.file   = "chat";
        nearby.canAct = false;
        next.push_back(std::move(nearby));
        // the one a person asked for that the log does not hold (viewChatHistory with only an account name)
        if (!mWantFile.empty() && std::none_of(next.begin(), next.end(), [this](const Conv& o) { return o.file == mWantFile; }))
        {
            Conv v;
            v.kind   = sshist::Kind::Person;
            v.name   = mWantName.empty() ? mWantFile : mWantName;
            v.file   = mWantFile;
            v.canAct = false;
            next.push_back(std::move(v));
        }
        // what was read for a conversation stays with it
        for (Conv& v : next)
        {
            auto old = std::find_if(mConvs.begin(), mConvs.end(), [&v](const Conv& o) { return o.file == v.file; });
            if (old == mConvs.end())
                continue;
            v.src = old->src;
            v.lineAsked = old->lineAsked; v.lineDone = old->lineDone; v.lastYou = old->lastYou;
            v.lastFrom = old->lastFrom; v.lastText = old->lastText;
            v.searchAsked = old->searchAsked; v.count = old->count; v.newest = old->newest;
            if (v.kind == sshist::Kind::Nearby || v.session.isNull())
                v.last = old->last;
        }
        for (Conv& v : next)
            if (v.kind == sshist::Kind::Nearby && !v.last.day.valid())
                v.last.day = mToday; // (until its last line is read)
        mConvs = std::move(next);
        collectSorted();
    }

    void refresh()
    {
        collect();
        applyWant();
        rebuildRows();
        rebuildHead();
    }

    // The conversation a request asked for (reveal): "session:<id>" (null: Nearby chat) or "file:<account>\n<name>".
    void applyWant()
    {
        if (mWant.empty())
            return;
        std::string want;
        want.swap(mWant);
        if (want.compare(0, 8, "session:") == 0)
        {
            const LLUUID session(want.substr(8));
            for (size_t i = 0; i < mConvs.size(); ++i)
                if ((session.isNull() && mConvs[i].kind == sshist::Kind::Nearby) || (session.notNull() && mConvs[i].session == session))
                {
                    select(i);
                    return;
                }
        }
        else if (want.compare(0, 5, "file:") == 0)
        {
            const size_t nl = want.find('\n');
            mWantFile = want.substr(5, nl == std::string::npos ? std::string::npos : nl - 5);
            mWantName = nl == std::string::npos ? std::string() : want.substr(nl + 1);
            collect(); // (now with its row)
            for (size_t i = 0; i < mConvs.size(); ++i)
                if (mConvs[i].file == mWantFile)
                {
                    select(i);
                    return;
                }
        }
    }

    sshist::Filter filter() const
    {
        for (size_t i = 0; i < mV.segs.size(); ++i)
            if (mV.segs[i].on)
                return sshist::Filter(i);
        return sshist::Filter::All;
    }
    bool searching() const { return !mActive.empty(); }

    static std::string initialOf(const std::string& name)
    {
        const std::string i = sschat::initials(name, 1);
        return i.empty() ? std::string("?") : i;
    }

    void rebuildRows()
    {
        const bool            query = searching();
        std::vector<sshistv::RowV> rows;
        mRowConv.clear();
        std::string section;
        mSelRow = -1;
        int pending = 0;
        for (size_t i = 0; i < mConvs.size(); ++i)
        {
            Conv& c = mConvs[i];
            if (!sshist::inFilter(c.kind, filter()))
                continue;
            if (query && c.count < 0)
            {
                ++pending;
                continue;
            }
            if (query && c.count == 0)
                continue;
            const std::string label = sshist::section(c.last.day, mToday);
            if (label != section)
            {
                section = label;
                sshistv::RowV head;
                head.head    = true;
                head.section = label.empty() ? std::string(" ") : label;
                rows.push_back(std::move(head));
                mRowConv.push_back(-1);
            }
            sshistv::RowV r;
            r.name      = c.name.empty() ? std::string(" ") : c.name;
            r.nearby    = c.kind == sshist::Kind::Nearby;
            r.group     = c.kind == sshist::Kind::Group;
            r.sel       = int(i) == mSel;
            r.searching = query;
            r.initial   = initialOf(c.name);
            if (c.kind == sshist::Kind::Person)
            {
                if (c.who.notNull() && ssnewui::avatarPresentationAllowed(c.who))
                    r.friendMark = LLAvatarActions::isFriend(c.who);
                const std::string src = c.who.notNull() ? ssnewui::avatarPictureSource(c.who, 28.f * 28.f) : std::string();
                r.picture             = !src.empty();
                if (r.picture)
                    r.avatar = "llavatar('" + src + "')";
                else
                    r.disc = sschat::discDecorator(sschat::seedOf(c.who.notNull() ? c.who.asString() : c.file));
            }
            if (query)
            {
                const std::string text = sshist::snippet(c.newest.mText, mActive);
                const bool you         = isYou(c.newest);
                r.sub  = c.kind == sshist::Kind::Person && !you ? text : lineWith(c.newest.mFrom, text, you);
                r.time = sshist::countLabel(c.count);
            }
            else if (c.lineDone)
            {
                r.sub  = lineWith(c.lastFrom, sshist::snippet(c.lastText, std::string()), c.lastYou);
                r.time = sshist::rowTime(c.last, mToday);
            }
            else
                r.time = sshist::rowTime(c.last, mToday);
            if (r.sub.empty())
                r.sub = " ";
            if (r.time.empty())
                r.time = " ";
            if (int(i) == mSel)
                mSelRow = int(rows.size());
            rows.push_back(std::move(r));
            mRowConv.push_back(int(i));
        }
        mV.rows = std::move(rows);
        dirty("rows");
        std::string note;
        if (mConvs.size() <= 1 && !query)
            note = word("NewUIHistoryNoConversations");
        else if (query && mV.rows.empty())
            note = pending > 0 || mSearchFlight > 0 ? word("NewUIHistoryLoading") : word("NewUIHistoryNoMatches");
        else if (mV.rows.empty())
            note = word("NewUIHistoryNoConversations");
        setText(mV.listNote, note.empty() ? std::string() : note, "listNote");
    }

    // "Name: text" (RML text already), "You: text".
    std::string lineWith(const std::string& from, const std::string& textRml, bool you) const
    {
        std::string who = you ? word("NewUIHistoryYou") : from;
        if (who.empty())
            return textRml;
        std::string escaped;
        for (char ch : who)
        {
            if (ch == '&') escaped += "&amp;";
            else if (ch == '<') escaped += "&lt;";
            else if (ch == '>') escaped += "&gt;";
            else escaped += ch;
        }
        return escaped + ": " + textRml;
    }
    static bool isYou(const LLChatLogEntry& e) { return e.mHasFromID && e.mFromID == gAgentID; }

    void setText(std::string& field, const std::string& value, const char* variable)
    {
        if (field == value)
            return;
        field = value;
        dirty(variable);
    }
    void setFlag(bool& field, bool value, const char* variable)
    {
        if (field == value)
            return;
        field = value;
        dirty(variable);
    }

    // ---- the search across the logs ----
    void pollQuery(F64 now)
    {
        const std::string typed = trimmed(mV.query);
        setFlag(mV.hasQuery, !mV.query.empty(), "hasQuery");
        if (typed != mTyped)
        {
            mTyped   = typed;
            mTypedAt = now;
        }
        if (mTyped != mActive && sshist::debounceDue(int64_t(mTypedAt * 1000.0), int64_t(now * 1000.0)))
        {
            mActive = mTyped;
            startSearch();
        }
    }
    static std::string trimmed(const std::string& s)
    {
        size_t a = 0, b = s.size();
        while (a < b && s[a] == ' ') ++a;
        while (b > a && s[b - 1] == ' ') --b;
        return s.substr(a, b - a);
    }

    void startSearch()
    {
        ++mEpoch;
        mSearchFlight = 0;
        for (Conv& c : mConvs)
        {
            if (c.src)
                c.src->cancelSearch();
            c.searchAsked = false;
            c.count       = -1;
            c.newest      = LLChatLogEntry();
        }
        rebuildRows();
        if (mSel >= 0 && size_t(mSel) < mConvs.size())
        {
            if (!searching())
                rebuildLines(); // (the marks go)
            else
                rebuildHead();
        }
    }

    void ensureSource(Conv& c)
    {
        if (!c.src)
            c.src = LLChatLogSource::create(c.file, c.isGroup);
    }

    // At most four reads at a time: the search first (the nearest conversations first), then the last lines.
    void pump()
    {
        const bool query = searching();
        while (sshist::mayStartSearch(mSearchFlight + mLineFlight))
        {
            Conv* next = nullptr;
            bool  search = false;
            for (Conv& c : mConvs)
                if (query && !c.searchAsked)
                {
                    next   = &c;
                    search = true;
                    break;
                }
            if (!next)
                for (Conv& c : mConvs)
                    if (!c.lineAsked)
                    {
                        next = &c;
                        break;
                    }
            if (!next)
                return;
            ensureSource(*next);
            if (!next->src)
            {
                next->searchAsked = next->lineAsked = true;
                next->count = 0;
                next->lineDone = true;
                continue;
            }
            const std::weak_ptr<char> life = mLife;
            const std::string         file = next->file;
            if (search)
            {
                next->searchAsked = true;
                ++mSearchFlight;
                const U32 epoch = mEpoch;
                next->src->search(mActive, true, [this, life, file, epoch](S32 count, const LLChatLogEntry& newest)
                    {
                        if (life.expired() || epoch != mEpoch)
                            return;
                        if (mSearchFlight > 0)
                            --mSearchFlight;
                        if (Conv* c = byFile(file))
                        {
                            c->count  = count;
                            c->newest = newest;
                            onSearchResult(*c);
                        }
                    });
            }
            else
            {
                next->lineAsked = true;
                ++mLineFlight;
                next->src->loadPage(LLChatLogCursor::end(), 1, [this, life, file](const LLChatLogPage& page)
                    {
                        if (life.expired())
                            return;
                        if (mLineFlight > 0)
                            --mLineFlight;
                        Conv* c = byFile(file);
                        if (!c)
                            return;
                        c->lineDone = true;
                        if (!page.mMessages.empty())
                        {
                            const LLChatLogEntry& e = page.mMessages.back();
                            c->lastFrom = e.mFrom;
                            c->lastText = e.mText;
                            c->lastYou  = isYou(e);
                            const sshist::Stamp at = sshist::parseStamp(e.mDateTime.empty() ? e.mTime : e.mDateTime);
                            if (c->kind == sshist::Kind::Nearby && at.day.valid())
                                c->last = at;
                        }
                        mRowsStale = true;
                    });
            }
        }
    }
    Conv* byFile(const std::string& file)
    {
        for (Conv& c : mConvs)
            if (c.file == file)
                return &c;
        return nullptr;
    }

    void onSearchResult(Conv& c)
    {
        mRowsStale = true;
        if (mSel >= 0 && size_t(mSel) < mConvs.size() && &mConvs[size_t(mSel)] == &c)
        {
            if (c.count > 0)
            {
                mHitN = 1;
                goToCursor(c.newest.mBegin);
            }
            else
            {
                mHitN = 0;
                rebuildLines();
                rebuildHead();
            }
        }
    }

    // ---- the open conversation ----
    void select(size_t i)
    {
        if (i >= mConvs.size())
            return;
        mSel = int(i);
        const Conv& c = mConvs[i];
        mSelFile = c.file;
        ++mSelEpoch;
        ++mTrEpoch;
        closePopover();
        mHeld.clear();
        mAtStart = false;
        mAtEnd   = true;
        mLoadingOlder = mLoadingNewer = false;
        mCur = LLChatLogCursor();
        mHasCur = false;
        mHitN   = 0;
        mOldest = sshist::Stamp();
        mTopDay = sshist::Day();
        mSrc    = LLChatLogSource::create(c.file, c.isGroup);
        mLoading = mSrc != nullptr;
        rebuildLines();
        rebuildRows();
        rebuildHead();
        if (!mSrc)
            return;
        const std::weak_ptr<char> life = mLife;
        const U32                 epoch = mSelEpoch;
        // the first message of the log (cheap: the oldest file's first lines), for the footer's "since"
        mSrc->loadPageAfter(LLChatLogCursor::oldest(), 1, [this, life, epoch](const LLChatLogPage& page)
            {
                if (life.expired() || epoch != mSelEpoch || page.mMessages.empty())
                    return;
                const LLChatLogEntry& e = page.mMessages.front();
                mOldest = sshist::parseStamp(e.mDateTime.empty() ? e.mTime : e.mDateTime);
                rebuildHead();
            });
        if (searching() && c.count > 0)
        {
            mHitN = 1;
            goToCursor(c.newest.mBegin);
        }
        else
            loadTail();
    }

    void loadTail()
    {
        if (!mSrc)
            return;
        const std::weak_ptr<char> life = mLife;
        const U32                 epoch = mTrEpoch;
        mSrc->loadPage(LLChatLogCursor::end(), kPage, [this, life, epoch](const LLChatLogPage& page)
            {
                if (life.expired() || epoch != mTrEpoch)
                    return;
                mHeld    = page.mMessages;
                mAtStart = page.mAtStart;
                mAtEnd   = true;
                mLoading = false;
                setPin(Pin::Bottom);
                rebuildLines();
                rebuildHead();
            });
    }

    // The log from `where` on and the messages before it, in place of what is held; `where` shows in the middle.
    void goToCursor(const LLChatLogCursor& where)
    {
        if (!mSrc)
            return;
        // already held: only the place changes
        for (const LLChatLogEntry& e : mHeld)
            if (e.mBegin == where)
            {
                mCur    = where;
                mCurEnd = e.mEnd;
                mHasCur = true;
                setPin(Pin::Hit);
                rebuildLines();
                rebuildHead();
                return;
            }
        const U32 epoch = ++mTrEpoch;
        mLoading = true;
        auto joined = std::make_shared<std::pair<std::shared_ptr<LLChatLogPage>, std::shared_ptr<LLChatLogPage>>>();
        const std::weak_ptr<char> life = mLife;
        auto finish = [this, life, epoch, joined, where]()
        {
            if (life.expired() || epoch != mTrEpoch || !joined->first || !joined->second)
                return;
            mHeld = joined->first->mMessages;
            mHeld.insert(mHeld.end(), joined->second->mMessages.begin(), joined->second->mMessages.end());
            mAtStart = joined->first->mAtStart;
            mAtEnd   = joined->second->mMessages.size() < size_t(kAround);
            mLoading = false;
            mCur     = where;
            mHasCur  = true;
            for (const LLChatLogEntry& e : mHeld)
                if (e.mBegin == where)
                    mCurEnd = e.mEnd;
            setPin(Pin::Hit);
            rebuildLines();
            rebuildHead();
        };
        mSrc->loadPage(where, kAround, [joined, finish](const LLChatLogPage& page)
            {
                joined->first = std::make_shared<LLChatLogPage>(page);
                finish();
            });
        mSrc->loadPageAfter(where, kAround, [joined, finish](const LLChatLogPage& page)
            {
                joined->second = std::make_shared<LLChatLogPage>(page);
                finish();
            });
    }

    // Older (or newer) messages beside what is held.
    void loadOlder()
    {
        if (!mSrc || mLoadingOlder || mAtStart || mHeld.empty())
            return;
        mLoadingOlder = true;
        const std::weak_ptr<char> life = mLife;
        const U32                 epoch = mTrEpoch;
        mSrc->loadPage(mHeld.front().mBegin, kPage, [this, life, epoch](const LLChatLogPage& page)
            {
                if (life.expired() || epoch != mTrEpoch)
                    return;
                mLoadingOlder = false;
                keepPlace();
                mHeld.insert(mHeld.begin(), page.mMessages.begin(), page.mMessages.end());
                mAtStart = page.mAtStart || page.mMessages.empty();
                if (mHeld.size() > kHeldMax)
                {
                    mHeld.resize(kHeldMax);
                    mAtEnd = false;
                }
                rebuildLines();
            });
    }
    void loadNewer()
    {
        if (!mSrc || mLoadingNewer || mAtEnd || mHeld.empty())
            return;
        mLoadingNewer = true;
        const std::weak_ptr<char> life = mLife;
        const U32                 epoch = mTrEpoch;
        mSrc->loadPageAfter(mHeld.back().mEnd, kPage, [this, life, epoch](const LLChatLogPage& page)
            {
                if (life.expired() || epoch != mTrEpoch)
                    return;
                mLoadingNewer = false;
                keepPlace();
                mHeld.insert(mHeld.end(), page.mMessages.begin(), page.mMessages.end());
                mAtEnd = page.mMessages.size() < size_t(kPage);
                if (mHeld.size() > kHeldMax)
                {
                    mHeld.erase(mHeld.begin(), mHeld.begin() + (mHeld.size() - kHeldMax));
                    mAtStart = false;
                }
                rebuildLines();
            });
    }

    // ---- the header ----
    void rebuildHead()
    {
        const bool has = mSel >= 0 && size_t(mSel) < mConvs.size();
        setFlag(mV.hasSel, has, "hasSel");
        if (!has)
        {
            setFlag(mV.stepping, false, "stepping");
            setFlag(mV.headButtons, false, "headButtons");
            setText(mV.chip, std::string(), "chip");
            setText(mV.since, word("NewUIHistoryKept"), "since");
            return;
        }
        const Conv& c = mConvs[size_t(mSel)];
        setText(mV.title, c.name.empty() ? std::string(" ") : c.name, "hTitle");
        setFlag(mV.friendMark, c.kind == sshist::Kind::Person && c.who.notNull() && ssnewui::avatarPresentationAllowed(c.who) && LLAvatarActions::isFriend(c.who), "friendMark");
        setFlag(mV.headButtons, sshist::headButtons(c.kind) && c.canAct, "headButtons");
        setFlag(mV.groupSel, c.kind == sshist::Kind::Group, "groupSel");
        const bool stepping = searching() && c.count > 0;
        setFlag(mV.stepping, stepping, "stepping");
        if (stepping)
            setText(mV.hitText, sshist::hitLabel(c.count - std::max(mHitN, 1), c.count), "hitText");
        const sshist::Day day = mTopDay.valid() ? mTopDay : newestDay();
        setText(mV.chip, day.valid() ? sshist::chipLabel(day, mToday) : std::string(), "chip");
        const sshist::Stamp oldest = oldestKnown();
        setText(mV.since, oldest.day.valid() ? LLTrans::getString("NewUIHistoryKeptSince", LLStringUtil::format_map_t{ { "[WHEN]", sshist::monthYear(oldest.day) } })
                                              : word("NewUIHistoryKept"), "since");
        setFlag(mV.loading, mLoading, "loading");
        setFlag(mV.emptyLog, !mLoading && mHeld.empty(), "emptyLog");
    }
    sshist::Day newestDay() const
    {
        for (size_t i = mHeld.size(); i-- > 0;)
        {
            const sshist::Stamp s = stampOfEntry(mHeld[i]);
            if (s.day.valid())
                return s.day;
        }
        return sshist::Day();
    }
    sshist::Stamp oldestKnown() const
    {
        if (mAtStart && !mHeld.empty())
        {
            const sshist::Stamp s = stampOfEntry(mHeld.front());
            if (s.day.valid())
                return s;
        }
        return mOldest;
    }
    static sshist::Stamp stampOfEntry(const LLChatLogEntry& e) { return sshist::parseStamp(e.mDateTime.empty() ? e.mTime : e.mDateTime); }

    // ---- the transcript ----
    void rebuildLines()
    {
        const std::u32string needle = searching() ? ssfind::query(ssfind::fromUtf8(mActive)) : std::u32string();
        std::vector<sshistv::LineV> lines;
        mLineMsg.clear();
        sshist::Day prev;
        for (size_t i = 0; i < mHeld.size(); ++i)
        {
            const LLChatLogEntry& e  = mHeld[i];
            const sshist::Stamp   at = stampOfEntry(e);
            if (at.day.valid() && !(at.day == prev))
            {
                sshistv::LineV d;
                d.day     = true;
                d.dayText = sshist::dayLine(at.day, mToday);
                lines.push_back(std::move(d));
                mLineMsg.push_back(-1);
                prev = at.day;
            }
            sshistv::LineV l;
            l.time = at.hh >= 0 ? sshist::timeLabel(at.hh, at.mm) : e.mTime;
            l.sys  = e.mFrom.empty() || (e.mFrom == SYSTEM_FROM && e.mFromID.isNull());
            l.me   = !l.sys && isYou(e);
            l.who  = l.sys ? std::string() : (l.me ? word("NewUIHistoryYou") : e.mFrom) + ":";
            l.rich = sshist::markRich(ssnewui::chatMarkup(e.mText), mActive); // (its links as the chat draws them)
            if (l.rich.empty())
                l.rich = " ";
            l.hit = !needle.empty() && ssfind::lineHits(ssfind::fold(ssfind::fromUtf8(e.mFrom)), ssfind::fold(ssfind::fromUtf8(e.mText)), needle) > 0;
            l.cur = mHasCur && e.mBegin == mCur;
            if (l.time.empty())
                l.time = " ";
            lines.push_back(std::move(l));
            mLineMsg.push_back(int(i));
        }
        mV.lines = std::move(lines);
        dirty("lines");
        mSettle = kSettleFrames;
        setFlag(mV.loading, mLoading, "loading");
        setFlag(mV.emptyLog, mSel >= 0 && !mLoading && mHeld.empty(), "emptyLog");
        rebuildHead();
    }

    // ---- where the transcript is scrolled ----
    enum class Pin { None, Bottom, Top, Hit, Anchor };
    void setPin(Pin p)
    {
        mPin = p;
        mSettle = kSettleFrames;
    }
    Rml::Element* logBox() const { return doc ? doc->GetElementById("hlog") : nullptr; }
    Rml::Element* msgsBox() const { return doc ? doc->GetElementById("hmsgs") : nullptr; }

    // Before older or newer messages come in: the message at the view's top, and how far down it sits.
    void keepPlace()
    {
        Rml::Element* box  = logBox();
        Rml::Element* msgs = msgsBox();
        mAnchorValid       = false;
        if (!box || !msgs)
            return;
        const int at = topLine();
        if (at < 0 || size_t(at) >= mLineMsg.size())
            return;
        // the first message at or after the top line
        for (size_t i = size_t(at); i < mLineMsg.size(); ++i)
            if (mLineMsg[i] >= 0)
            {
                Rml::Element* el = msgs->GetChild(int(i));
                if (!el)
                    return;
                mAnchor      = mHeld[size_t(mLineMsg[i])].mBegin;
                mAnchorAt    = el->GetAbsoluteTop() - box->GetAbsoluteTop();
                mAnchorValid = true;
                setPin(Pin::Anchor);
                return;
            }
    }
    // The first line whose bottom is below the view's top (-1: none laid out).
    int topLine() const
    {
        Rml::Element* box  = logBox();
        Rml::Element* msgs = msgsBox();
        if (!box || !msgs)
            return -1;
        const float top = box->GetAbsoluteTop();
        const int   n   = msgs->GetNumChildren();
        for (int i = 0; i < n; ++i)
        {
            Rml::Element* el = msgs->GetChild(i);
            if (el && el->GetAbsoluteTop() + el->GetBox().GetSize(Rml::BoxArea::Border).y > top + 1.f)
                return i;
        }
        return n > 0 ? n - 1 : -1;
    }
    int bottomLine() const
    {
        Rml::Element* box  = logBox();
        Rml::Element* msgs = msgsBox();
        if (!box || !msgs)
            return -1;
        const float bottom = box->GetAbsoluteTop() + box->GetClientHeight();
        for (int i = msgs->GetNumChildren() - 1; i >= 0; --i)
            if (Rml::Element* el = msgs->GetChild(i); el && el->GetAbsoluteTop() < bottom)
                return i;
        return -1;
    }

    // Each frame: a new transcript's place kept while its layout settles; then the date chip and the paging follow the
    // scroll.
    void watchTranscript()
    {
        if (mRowsStale)
        {
            mRowsStale = false;
            collectSorted();
            rebuildRows();
        }
        Rml::Element* box  = logBox();
        Rml::Element* msgs = msgsBox();
        if (!box || !msgs || mSel < 0)
            return;
        if (mSettle > 0)
        {
            --mSettle;
            if (mSettle <= kSettleFrames - 2)
                applyPin(box, msgs);
            if (mSettle == 0)
                mPin = Pin::None;
            return;
        }
        const float top = box->GetScrollTop(), height = box->GetScrollHeight();
        if (top == mLastTop && height == mLastHeight)
            return;
        mLastTop    = top;
        mLastHeight = height;
        const int first = topLine();
        if (first < 0 || size_t(first) >= mLineMsg.size())
            return;
        // the date chip: the day of the topmost message
        for (size_t i = size_t(first); i < mLineMsg.size(); ++i)
            if (mLineMsg[i] >= 0)
            {
                const sshist::Day day = stampOfEntry(mHeld[size_t(mLineMsg[i])]).day;
                if (day.valid() && !(day == mTopDay))
                {
                    mTopDay = day;
                    setText(mV.chip, sshist::chipLabel(day, mToday), "chip");
                }
                break;
            }
        // paging: within kAhead messages of an end of what is held
        size_t firstMsg = 0;
        for (size_t i = size_t(first); i < mLineMsg.size(); ++i)
            if (mLineMsg[i] >= 0)
            {
                firstMsg = size_t(mLineMsg[i]);
                break;
            }
        if (firstMsg < kAhead)
            loadOlder();
        const int last = bottomLine();
        if (last >= 0 && size_t(last) < mLineMsg.size())
        {
            size_t lastMsg = firstMsg;
            for (size_t i = size_t(last) + 1; i-- > 0;)
                if (mLineMsg[i] >= 0)
                {
                    lastMsg = size_t(mLineMsg[i]);
                    break;
                }
            if (mHeld.size() - 1 - lastMsg < kAhead)
                loadNewer();
        }
    }

    void applyPin(Rml::Element* box, Rml::Element* msgs)
    {
        switch (mPin)
        {
            case Pin::Bottom:
                box->SetScrollTop(box->GetScrollHeight());
                break;
            case Pin::Top:
                box->SetScrollTop(0.f);
                break;
            case Pin::Hit:
                for (size_t i = 0; i < mLineMsg.size(); ++i)
                    if (mLineMsg[i] >= 0 && mHeld[size_t(mLineMsg[i])].mBegin == mCur)
                        if (Rml::Element* el = msgs->GetChild(int(i)))
                        {
                            const float inside = el->GetAbsoluteTop() - box->GetAbsoluteTop();
                            const float h      = el->GetBox().GetSize(Rml::BoxArea::Border).y;
                            box->SetScrollTop(box->GetScrollTop() + inside - (box->GetClientHeight() - h) * 0.5f);
                        }
                break;
            case Pin::Anchor:
                if (mAnchorValid)
                    for (size_t i = 0; i < mLineMsg.size(); ++i)
                        if (mLineMsg[i] >= 0 && mHeld[size_t(mLineMsg[i])].mBegin == mAnchor)
                            if (Rml::Element* el = msgs->GetChild(int(i)))
                                box->SetScrollTop(box->GetScrollTop() + (el->GetAbsoluteTop() - box->GetAbsoluteTop()) - mAnchorAt);
                break;
            case Pin::None:
                break;
        }
        mLastTop    = box->GetScrollTop();
        mLastHeight = box->GetScrollHeight();
    }

    // The list's order (newest first; it changes when Nearby chat's last line came in) and where the open one now is.
    void collectSorted()
    {
        std::stable_sort(mConvs.begin(), mConvs.end(), [](const Conv& a, const Conv& b) { return keyOf(a.last) > keyOf(b.last); });
        mSel = -1;
        for (size_t i = 0; i < mConvs.size(); ++i)
            if (mConvs[i].file == mSelFile)
                mSel = int(i);
    }

    // ---- stepping through the matches ----
    void step(bool older)
    {
        if (!searching() || mSel < 0 || size_t(mSel) >= mConvs.size() || !mSrc)
            return;
        const Conv& c = mConvs[size_t(mSel)];
        if (c.count <= 0)
            return;
        const int idx  = mHitN > 0 ? c.count - mHitN : -1;
        const int next = sshist::stepHit(idx, c.count, older);
        if (next < 0)
            return;
        const int nextN = c.count - next;
        const std::weak_ptr<char> life  = mLife;
        const U32                 epoch = mTrEpoch;
        const auto found = [this, life, epoch, nextN](bool ok, const LLChatLogCursor& where)
        {
            if (life.expired() || epoch != mTrEpoch || !ok)
                return;
            mHitN = nextN;
            goToCursor(where);
        };
        if (nextN == 1 || mHitN <= 0)
            mSrc->find(mActive, true, true, LLChatLogCursor::end(), found);         // the newest
        else if (!older && nextN == c.count)
            mSrc->find(mActive, true, false, LLChatLogCursor::oldest(), found);     // wrapped to the oldest
        else if (older)
            mSrc->find(mActive, true, true, mCur, found);                           // the next older
        else
            mSrc->find(mActive, true, false, mCurEnd, found);                       // the next newer
    }

    // ---- the list's keys, rows and menus ----
    void moveSelection(int dir)
    {
        if (mRowConv.empty())
            return;
        int row = mSelRow;
        for (;;)
        {
            row += dir;
            if (row < 0 || size_t(row) >= mRowConv.size())
                return;
            if (mRowConv[size_t(row)] >= 0)
                break;
        }
        select(size_t(mRowConv[size_t(row)]));
    }

    void rowPressed(int row, const Rml::Event& e)
    {
        if (row < 0 || size_t(row) >= mRowConv.size() || mRowConv[size_t(row)] < 0)
            return;
        const size_t conv = size_t(mRowConv[size_t(row)]);
        if (buttonOf(e) == 0)
        {
            select(conv);
            return;
        }
        if (buttonOf(e) != 1)
            return;
        openRowMenu(conv, &e);
    }

    void openRowMenu(size_t conv, const Rml::Event* e)
    {
        if (conv >= mConvs.size() || !doc)
            return;
        const Conv& c = mConvs[conv];
        std::vector<ssparts::MenuRow> rows;
        const std::weak_ptr<char>     life = mLife;
        const std::string             file = c.file;
        for (sshist::Act act : sshist::menuActs(c.kind, !c.session.isNull()))
        {
            if (act != sshist::Act::Remove && !c.canAct)
                continue;
            ssparts::MenuRow r;
            switch (act)
            {
                case sshist::Act::Message:       r.label = word("NewUIHistoryMessage"); break;
                case sshist::Act::Profile:       r.label = word("NewUIHistoryProfile"); break;
                case sshist::Act::GroupProfile:  r.label = word("NewUIHistoryGroupProfile"); break;
                case sshist::Act::OfferTeleport: r.label = word("NewUIHistoryOfferTeleport"); break;
                case sshist::Act::Remove:        r.label = word("NewUIHistoryRemove"); r.sep = false; break;
            }
            r.run = [this, life, file, act]()
            {
                if (life.expired())
                    return;
                if (Conv* v = byFile(file))
                    act == sshist::Act::Remove ? remove(*v) : run(*v, act);
            };
            rows.push_back(std::move(r));
        }
        if (rows.empty())
            return;
        float x = 40.f, y = 60.f, w = 0.f, h = 0.f;
        if (e)
            pointerIn(*e, "hlist", x, y, w, h);
        if (Rml::Element* list = doc->GetElementById("hlist"))
        {
            x += (list->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / ratio();
            y += (list->GetAbsoluteTop() - doc->GetAbsoluteTop()) / ratio();
        }
        showMenu(std::move(rows), x, y, {}, 190.f, e == nullptr);
    }

    float ratio() const
    {
        const float r = doc && doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        return r > 0.f ? r : 1.f;
    }

    // What the classic Conversation log's menu does.
    void run(const Conv& c, sshist::Act act)
    {
        switch (act)
        {
            case sshist::Act::Message:
                if (c.kind == sshist::Kind::Person)
                    LLAvatarActions::startIM(c.who);
                else if (c.isGroup)
                    LLGroupActions::startIM(c.session);
                break;
            case sshist::Act::Profile:
                LLAvatarActions::showProfile(c.who);
                break;
            case sshist::Act::GroupProfile:
                LLGroupActions::show(c.session);
                break;
            case sshist::Act::OfferTeleport:
                LLAvatarActions::offerTeleport(c.who);
                break;
            case sshist::Act::Remove:
                break;
        }
    }
    // Remove from history: the conversation leaves the log's list (its transcript file stays, as classic's Remove).
    void remove(const Conv& c)
    {
        std::vector<LLConversation> entries;
        for (const LLConversation& e : LLConversationLog::instance().getConversations())
            if (e.getSessionID() == c.session)
                entries.push_back(e);
        const bool wasOpen = c.file == mSelFile;
        for (const LLConversation& e : entries)
            LLConversationLog::instance().removeConversation(e);
        if (wasOpen)
        {
            mSel = -1;
            mSelFile.clear();
            ++mSelEpoch;
            ++mTrEpoch;
            mHeld.clear();
            mSrc.reset();
            mLoading = false;
            rebuildLines();
        }
        mStale = true;
    }

    // ---- the date chip's calendar ----
    bool popoverOpen() const override { return mV.calOn; }
    void closePopover() override { setFlag(mV.calOn, false, "calOn"); }

    void openCalendar()
    {
        if (mSel < 0 || !mSrc)
            return;
        if (mV.calOn)
        {
            closePopover();
            return;
        }
        const sshist::Day at = mTopDay.valid() ? mTopDay : newestDay().valid() ? newestDay() : mToday;
        mCalY = at.y;
        mCalM = at.m;
        askDates();
        buildCalendar();
        setFlag(mV.calOn, true, "calOn");
    }

    // The days with messages, read once per conversation when its calendar first opens.
    void askDates()
    {
        if (mDatesAsked.count(mSelFile))
            return;
        mDatesAsked.insert(mSelFile);
        const std::weak_ptr<char> life = mLife;
        const std::string         file = mSelFile;
        mSrc->collectDates([this, life, file](const std::vector<std::string>& days)
            {
                if (life.expired())
                    return;
                mDates[file] = days;
                if (file == mSelFile)
                    buildCalendar(); // (the grid quietly updates)
            });
    }

    void buildCalendar()
    {
        const sshist::Month g = sshist::monthGrid(mCalY, mCalM);
        const auto known      = mDates.find(mSelFile);
        std::vector<sshistv::CellV> cells;
        for (int i = 0; i < g.blanks; ++i)
        {
            sshistv::CellV c;
            c.blank = true;
            cells.push_back(c);
        }
        for (int d = 1; d <= g.days; ++d)
        {
            const sshist::Day day{ mCalY, mCalM, d };
            sshistv::CellV    c;
            c.label = std::to_string(d);
            c.off   = known != mDates.end() && !std::binary_search(known->second.begin(), known->second.end(), sshist::logDate(day));
            c.cur   = day == mTopDay;
            c.today = day == mToday;
            cells.push_back(std::move(c));
        }
        for (int i = sshist::trailingBlanks(g); i > 0; --i)
        {
            sshistv::CellV c;
            c.blank = true;
            cells.push_back(c);
        }
        mV.cal = std::move(cells);
        dirty("cal");
        setText(mV.calTitle, sshist::monthTitle(mCalY, mCalM), "calTitle");
    }

    void stepCalendar(int delta)
    {
        const sshist::Day next = sshist::stepMonth(mCalY, mCalM, delta);
        mCalY = next.y;
        mCalM = next.m;
        buildCalendar();
    }

    // A day was picked: the transcript starts at its first message.
    void pickDay(int cell)
    {
        if (cell < 0 || size_t(cell) >= mV.cal.size() || mV.cal[size_t(cell)].blank || mV.cal[size_t(cell)].off)
            return;
        const int day = std::atoi(mV.cal[size_t(cell)].label.c_str());
        closePopover();
        jumpToDate(sshist::Day{ mCalY, mCalM, day });
    }

    void after(const LLChatLogCursor& from, bool toStart)
    {
        const std::weak_ptr<char> life  = mLife;
        const U32                 epoch = mTrEpoch;
        mLoading = true;
        mSrc->loadPageAfter(from, kPage, [this, life, epoch, toStart](const LLChatLogPage& page)
            {
                if (life.expired() || epoch != mTrEpoch)
                    return;
                mHeld    = page.mMessages;
                mAtStart = toStart;
                mAtEnd   = page.mMessages.size() < size_t(kPage);
                mLoading = false;
                mHasCur  = false;
                setPin(Pin::Top);
                rebuildLines();
            });
    }

    void jumpToNewest()
    {
        if (!mSrc)
            return;
        ++mTrEpoch;
        mHeld.clear();
        mLoading = true;
        closePopover();
        loadTail();
    }
    void jumpToBeginning()
    {
        if (!mSrc)
            return;
        ++mTrEpoch;
        closePopover();
        after(LLChatLogCursor::oldest(), true);
    }
    void jumpToDate(const sshist::Day& day)
    {
        if (!mSrc)
            return;
        const std::weak_ptr<char> life  = mLife;
        const U32                 epoch = ++mTrEpoch;
        mSrc->findDate(sshist::logDate(day), [this, life, epoch](bool found, const LLChatLogCursor& where)
            {
                if (life.expired() || epoch != mTrEpoch)
                    return;
                if (found)
                    after(where, false);
                else
                    loadTail(); // (nothing on or after that day: the newest)
            });
    }

    // ---- the events ----
    void addEvents()
    {
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
        mEvents.on("body", [this](Rml::Event&, const ssparts::EvArgs&) { closePopover(); }); // (a press anywhere else closes the calendar; the frame closes an open menu)
        mEvents.on("row", [this](Rml::Event& e, const ssparts::EvArgs& a) { rowPressed(a.num(0), e); });
        mEvents.onLeft("seg", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int at = a.num(0);
            if (at < 0 || size_t(at) >= mV.segs.size())
                return;
            for (size_t i = 0; i < mV.segs.size(); ++i)
                mV.segs[i].on = int(i) == at;
            dirty("segs");
            rebuildRows();
        });
        mEvents.onLeft("clear", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (doc)
                SSNewUIWindows::instance().clearSearchField(doc->GetElementById("hsearch"));
        });
        mEvents.onLeft("step", [this](Rml::Event&, const ssparts::EvArgs& a) { step(a.num(0) == 1); });
        mEvents.on("chip", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            if (buttonOf(e) == 0)
                openCalendar();
        });
        mEvents.on("calpress", [](Rml::Event& e, const ssparts::EvArgs&) { e.StopPropagation(); }); // (a press in it keeps it open)
        mEvents.onLeft("month", [this](Rml::Event&, const ssparts::EvArgs& a) { stepCalendar(a.num(0) < 0 ? -1 : 1); });
        mEvents.onLeft("day", [this](Rml::Event&, const ssparts::EvArgs& a) { pickDay(a.num(0)); });
        mEvents.onLeft("newest", [this](Rml::Event&, const ssparts::EvArgs&) { jumpToNewest(); });
        mEvents.onLeft("beginning", [this](Rml::Event&, const ssparts::EvArgs&) { jumpToBeginning(); });
        mEvents.onLeft("profile", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mSel >= 0 && size_t(mSel) < mConvs.size())
                run(mConvs[size_t(mSel)], mConvs[size_t(mSel)].kind == sshist::Kind::Group ? sshist::Act::GroupProfile : sshist::Act::Profile);
        });
        mEvents.onLeft("message", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mSel >= 0 && size_t(mSel) < mConvs.size())
                run(mConvs[size_t(mSel)], sshist::Act::Message);
        });
        // a link in a message: a person's opens their card (as in the chat), any other its classic action
        mEvents.onLeft("link", [](Rml::Event& e, const ssparts::EvArgs&)
        {
            for (Rml::Element* t = e.GetTargetElement(); t; t = t->GetParentNode())
            {
                const std::string url = t->GetAttribute<Rml::String>("chat-url", "");
                if (url.empty())
                    continue;
                const auto ref = ssnewui::chatCardRef(url);
                if (!(ref.kind == ssnewui::ChatCardKind::Avatar && SSNewUIPerson::instance().openCard(ref.id, t, false, 0.f, ssperson::List::Chat)))
                    LLUrlAction::clickAction(url, false);
                e.StopPropagation();
                break;
            }
        });
        mEvents.onLeft("folder", [](Rml::Event&, const ssparts::EvArgs&)
        {
            if (gViewerWindow)
                gViewerWindow->openFolder(gDirUtilp->getPerAccountChatLogsDir());
        });
    }

    void cancelAll()
    {
        for (Conv& c : mConvs)
            if (c.src)
                c.src->cancelSearch();
        if (mSrc)
            mSrc->cancelFind();
    }

    // ---- state ----
    std::shared_ptr<char> mLife;
    sshistv::View         mV;
    ssparts::Events       mEvents;
    bool                  mClosed = false, mStale = true, mRowsStale = false;
    // the list
    std::vector<Conv>     mConvs;
    std::vector<int>      mRowConv; // each row's conversation (-1 a section heading)
    int                   mSel = -1, mSelRow = -1;
    std::string           mSelFile, mWant, mWantFile, mWantName;
    size_t                mSig = 0;
    uint64_t              mNames = 0;
    sshist::Day           mToday;
    F64                   mTodayAt = 0.0;
    // the search
    std::string           mTyped, mActive;
    F64                   mTypedAt = 0.0;
    U32                   mEpoch = 0;
    int                   mSearchFlight = 0, mLineFlight = 0;
    // the open conversation's log
    LLChatLogSource::ptr_t        mSrc;
    std::vector<LLChatLogEntry>   mHeld; // oldest first
    std::vector<int>              mLineMsg; // each shown line's message in mHeld (-1 a day line)
    bool                          mAtStart = false, mAtEnd = true, mLoading = false, mLoadingOlder = false, mLoadingNewer = false;
    std::map<std::string, std::vector<std::string>> mDates; // the days with messages, per conversation (sorted)
    std::set<std::string>         mDatesAsked;
    int                           mCalY = 0, mCalM = 0;
    U32                           mTrEpoch = 0, mSelEpoch = 0; // each read of the transcript; each conversation opened
    LLChatLogCursor               mCur, mCurEnd, mAnchor;
    bool                          mHasCur = false, mAnchorValid = false;
    int                           mHitN = 0; // the current match's place from the newest (1 the newest), 0 none
    sshist::Stamp                 mOldest;
    sshist::Day                   mTopDay;
    // where it is scrolled
    Pin                           mPin = Pin::None;
    int                           mSettle = 0;
    float                         mAnchorAt = 0.f, mLastTop = -1.f, mLastHeight = -1.f;
};

HistoryWindow* find()
{
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (w && w->kind == kKind)
            if (HistoryWindow* h = dynamic_cast<HistoryWindow*>(w))
                return h;
    return nullptr;
}
} // namespace

// "session:<id>" (null: Nearby chat) or "file:<account>\n<name>": the conversation a classic request names (the history
// viewer's key: a session id, or the account and complete names of a person with a transcript and no log entry).
static std::string historyArgOf(const LLSD& key)
{
    if (key.has("account_name") && !key["account_name"].asString().empty())
        return "file:" + key["account_name"].asString() + "\n" + (key.has("complete_name") ? key["complete_name"].asString() : std::string());
    return "session:" + key.asUUID().asString();
}

bool ssNewUIShowHistory(const std::string& floater, const LLSD& key, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!windows.active())
        return false;
    const std::string arg = floater == "preview_conversation" ? historyArgOf(key) : std::string();
    doOnIdleOneTime([arg, toggle]() {
        SSNewUIWindows& all = SSNewUIWindows::instance();
        if (!all.active())
            return;
        HistoryWindow* open = find();
        if (toggle && arg.empty() && open && all.activeWindow() == open && !open->mMinimised)
        {
            all.close(open);
            return;
        }
        if (SSNewUIWindow* w = all.open(kKind, arg))
            if (!arg.empty())
                w->reveal(arg);
    });
    return true;
}

void ssNewUIRegisterHistory(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind  = kKind;
    k.title = "Chat history";
    k.place = { 120.f, 70.f, 880.f, 600.f };
    k.minW  = 640.f;
    k.minH  = 420.f;
    k.make  = [](const std::string& arg) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<HistoryWindow>(arg); };
    windows.registerKind(k);
}
