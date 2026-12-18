// #703 Nearby chat as a model: the last lines said nearby this session, UI-independent.
// Fed where nearby chat arrives (LLFloaterIMNearbyChat::addMessage); read by the new interface's
// chat view. The session's lines up to kCapacity (as many as the classic window keeps), the oldest going
// first past it; a revision counter tells readers what changed.
#pragma once

#include "lluuid.h"
#include <boost/signals2/signal.hpp>
#include <array>
#include <cstdint>
#include <deque>
#include <string>

class LLNearbyChatLog
{
public:
    struct Presentation
    {
        std::string senderUrl;
        bool namesFiltered = false, locationsFiltered = false;
        std::array<F32, 3> position{};
        LLUUID ownerID;
    };
    struct Line
    {
        std::string from, text, time;
        LLUUID fromID;
        int source = 0, type = 0;
        Presentation presentation;
    };
    static constexpr size_t kCapacity = 20000; // (llfloaterimnearbychat.cpp MAX_WINDOWED_ARCHIVE; the log on disk
                                               //  stops at login, so a line dropped here is out of reach)

    static LLNearbyChatLog& instance();
    void add(const std::string& from, const LLUUID& fromID, const std::string& text,
             const std::string& time, int source = 0, int type = 0);
    void add(const std::string& from, const LLUUID& fromID, const std::string& text,
             const std::string& time, int source, int type, const Presentation& presentation);
    size_t   size() const { return mLines.size(); }
    // i = 0 is the oldest kept line.
    const Line& at(size_t i) const { return mLines[i]; }
    uint64_t revision() const { return mRevision; }
    using changed_signal_t = boost::signals2::signal<void()>;
    boost::signals2::connection addChangedCallback(const changed_signal_t::slot_type& slot) { return mChanged.connect(slot); }

private:
    changed_signal_t mChanged; // published only after the line and revision are visible
    std::deque<Line> mLines;
    uint64_t         mRevision = 0;
};
