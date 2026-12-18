// #703 Tests for indra/newview/ssnewuihistoryrules.h: the Chat history window's rules (board 36): the list's sections and
// row times, the day line and date chip, the "N of M" stepping, the "999+" count, the snippet with the match marked and the
// calendar of the date chip. Built by scripts/check/checks/newui_chat_history.py, with and without -ffast-math.
#include "ssnewuihistoryrules.h"

#include <cstdio>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

using namespace sshist;

static const Day kToday{ 2025, 12, 8 }; // a Monday

static void dates()
{
    CHECK(weekday({ 2025, 12, 8 }) == 1);
    CHECK(weekday({ 2025, 12, 2 }) == 2);
    CHECK(weekday({ 1970, 1, 1 }) == 4);
    CHECK(weekday({ 1969, 12, 31 }) == 3);
    CHECK(civilFromDays(daysFromCivil(2024, 2, 29)) == (Day{ 2024, 2, 29 }));
    CHECK(daysAgo({ 2025, 12, 1 }, kToday) == 7);
    CHECK(daysAgo({ 2025, 12, 9 }, kToday) == -1);
    // stamps: a full date-time, one with seconds, a time alone, garbage
    const Stamp a = parseStamp("2025/11/28 18:20");
    CHECK(a.day == (Day{ 2025, 11, 28 }) && a.hh == 18 && a.mm == 20);
    const Stamp b = parseStamp("2024/02/29 07:05:33");
    CHECK(b.day == (Day{ 2024, 2, 29 }) && b.hh == 7 && b.mm == 5);
    const Stamp c = parseStamp("18:20");
    CHECK(!c.day.valid() && c.hh == 18 && c.mm == 20);
    CHECK(!parseStamp("2025/13/40 99:99").day.valid());
    CHECK(!parseStamp("2025/02/30 10:00").day.valid()); // no such day
    CHECK(parseStamp("hello").hh < 0 && !parseStamp("").day.valid());
    CHECK(timeLabel(16, 58) == "4:58 PM" && timeLabel(0, 5) == "12:05 AM" && timeLabel(12, 0) == "12:00 PM" && timeLabel(-1, 0).empty());
}

static void sections()
{
    CHECK(section({ 2025, 12, 8 }, kToday) == "Today");
    CHECK(section({ 2025, 12, 9 }, kToday) == "Today"); // a clock ahead of ours
    CHECK(section({ 2025, 12, 7 }, kToday) == "Yesterday");
    CHECK(section({ 2025, 12, 2 }, kToday) == "Earlier this week");
    CHECK(section({ 2025, 12, 1 }, kToday) == "December"); // a week ago: the month
    CHECK(section({ 2025, 11, 28 }, kToday) == "November");
    CHECK(section({ 2024, 11, 28 }, kToday) == "November 2024");
    // a few days ago in the last month is still this week
    CHECK(section({ 2025, 11, 30 }, { 2025, 12, 2 }) == "Earlier this week");
    CHECK(section(Day(), kToday).empty());
}

static void times()
{
    CHECK(rowTime(parseStamp("2025/12/08 16:58"), kToday) == "4:58 PM");
    CHECK(rowTime(parseStamp("2025/12/04 16:58"), kToday) == "Thursday");
    CHECK(rowTime(parseStamp("2025/11/28 16:58"), kToday) == "Nov 28");
    CHECK(rowTime(parseStamp("2024/11/28 16:58"), kToday) == "Nov 28, 2024");
    CHECK(rowTime(Stamp(), kToday).empty());
    CHECK(dayLine({ 2025, 12, 8 }, kToday) == "Today" && dayLine({ 2025, 12, 7 }, kToday) == "Yesterday");
    CHECK(dayLine({ 2025, 12, 2 }, kToday) == "Tuesday, December 2");
    CHECK(dayLine({ 2024, 12, 2 }, kToday) == "Monday, December 2, 2024");
    CHECK(chipLabel({ 2025, 12, 2 }, kToday) == "Dec 2");
    CHECK(chipLabel({ 2024, 12, 2 }, kToday) == "Dec 2, 2024");
    CHECK(chipLabel(Day(), kToday).empty());
    CHECK(monthYear({ 2024, 3, 9 }) == "March 2024");
}

static void rows()
{
    CHECK(inFilter(Kind::Person, Filter::All) && inFilter(Kind::Nearby, Filter::All));
    CHECK(inFilter(Kind::Person, Filter::People) && !inFilter(Kind::Group, Filter::People));
    CHECK(inFilter(Kind::Group, Filter::Groups) && !inFilter(Kind::Nearby, Filter::Groups));
    CHECK(inFilter(Kind::Nearby, Filter::Nearby) && !inFilter(Kind::Person, Filter::Nearby));
    CHECK(lastLine("Wren", "hi", false, "You") == "Wren: hi");
    CHECK(lastLine("Wren", "hi", true, "You") == "You: hi");
    CHECK(lastLine("", "Wren offered a teleport", false, "You") == "Wren offered a teleport");
    CHECK((menuActs(Kind::Person, true) == std::vector<Act>{ Act::Message, Act::Profile, Act::OfferTeleport, Act::Remove }));
    CHECK((menuActs(Kind::Group, true) == std::vector<Act>{ Act::Message, Act::GroupProfile, Act::Remove }));
    CHECK((menuActs(Kind::Person, false) == std::vector<Act>{ Act::Message, Act::Profile, Act::OfferTeleport }));
    CHECK(menuActs(Kind::Nearby, true).empty());
    CHECK(headButtons(Kind::Person) && headButtons(Kind::Group) && !headButtons(Kind::Nearby));
}

static void counting()
{
    CHECK(countLabel(0).empty() && countLabel(1) == "1" && countLabel(14) == "14" && countLabel(998) == "998");
    CHECK(countLabel(999) == "999+" && countLabel(1000) == "999+");
    CHECK(hitLabel(0, 0) == "No matches");
    CHECK(hitLabel(11, 14) == "3 of 14"); // index 13 is the newest: 1
    CHECK(hitLabel(-1, 14) == "1 of 14");
    CHECK(hitLabel(500, 1000) == "500 of 999+");
    CHECK(stepHit(-1, 5, true) == 4 && stepHit(4, 5, true) == 3 && stepHit(0, 5, true) == 4 && stepHit(4, 5, false) == 0);
    CHECK(stepHit(0, 0, true) == -1);
    CHECK(!debounceDue(1000, 1299) && debounceDue(1000, 1300));
    CHECK(mayStartSearch(3) && !mayStartSearch(4));
}

static void marking()
{
    CHECK(snippet("are you coming to the lantern walk?", "lantern") == "are you coming to the <span class=\"hit\">lantern</span> walk?");
    // case-insensitive, the text's own case kept
    CHECK(snippet("Lantern LANTERN", "lantern") == "<span class=\"hit\">Lantern</span> <span class=\"hit\">LANTERN</span>");
    CHECK(snippet("\xC3\x89t\xC3\xA9", "\xC3\xA9t") == "<span class=\"hit\">\xC3\x89t</span>\xC3\xA9"); // É folds to é
    // RML is escaped, in and out of a match
    CHECK(snippet("a <b> & \"c\"", "b") == "a &lt;<span class=\"hit\">b</span>&gt; &amp; &quot;c&quot;");
    CHECK(snippet("x<script>", "<script>") == "x<span class=\"hit\">&lt;script&gt;</span>");
    // nothing typed, or nothing found: only escaped
    CHECK(snippet("a&b", "") == "a&amp;b" && snippet("a&b", "zzz") == "a&amp;b");
    // a row is one line; the transcript keeps its breaks
    CHECK(snippet("one\ntwo", "two") == "one <span class=\"hit\">two</span>");
    CHECK(mark("one\ntwo", "two", 0) == "one<br/><span class=\"hit\">two</span>");
    // a long text is cut around the first match with an ellipsis, only whole matches marked
    std::string far(100, 'a');
    far += "lantern" + std::string(100, 'b');
    const std::string cut = snippet(far, "lantern");
    CHECK(cut.compare(0, 3, "\xE2\x80\xA6") == 0 && cut.compare(cut.size() - 3, 3, "\xE2\x80\xA6") == 0);
    CHECK(cut.find("<span class=\"hit\">lantern</span>") != std::string::npos);
    CHECK(ssfind::fromUtf8(snippet(std::string(200, 'x'), "")).size() == kSnippetMax + 1); // the end cut: 80 and the ellipsis
    // a match at the very end is not cut off
    const std::string tail = snippet(std::string(150, 'a') + "lantern", "lantern");
    CHECK(tail.compare(0, 3, "\xE2\x80\xA6") == 0 && tail.size() >= 3 + 40 && tail.find("lantern</span>") == tail.size() - 14);
    // a match near the start of a long text stays marked
    CHECK(snippet(std::string(20, 'a') + "lantern" + std::string(100, 'b'), "lantern").find("hit") != std::string::npos);
}

// a message's markup (its links as the chat draws them): matches marked in its text, never inside a tag
static void markingRich()
{
    const std::string link = "go to <span class=\"chatlink\" chat-url=\"http://x.com/lantern\">x.com/lantern</span> now";
    CHECK(markRich(link, "lantern") ==
          "go to <span class=\"chatlink\" chat-url=\"http://x.com/lantern\">x.com/<span class=\"hit\">lantern</span></span> now");
    CHECK(markRich(link, "") == link); // nothing typed: the markup as it was
    CHECK(markRich("a &amp; b &lt;c&gt; &quot;d&quot;", "") == "a &amp; b &lt;c&gt; &quot;d&quot;");
    CHECK(markRich("a &amp; b", "&") == "a <span class=\"hit\">&amp;</span> b"); // an escaped character matches as itself
    CHECK(markRich("one\ntwo", "") == "one<br/>two");                          // its breaks kept
    CHECK(markRich("&#123;&#123;x&#125;&#125;", "") == "&#123;&#123;x&#125;&#125;"); // braces stay escaped (no data binding)
    CHECK(markRich("<img src=\"lantern\"/>", "lantern") == "<img src=\"lantern\"/>");
}

static void calendar()
{
    // December 2025 starts on a Monday, 31 days: no blanks before, four after
    const Month dec = monthGrid(2025, 12);
    CHECK(dec.blanks == 0 && dec.days == 31 && trailingBlanks(dec) == 4);
    // March 2024 starts on a Friday (4 blanks), 31 days
    const Month mar = monthGrid(2024, 3);
    CHECK(mar.blanks == 4 && mar.days == 31 && trailingBlanks(mar) == 0);
    // a Sunday start has six blanks; leap years
    CHECK(monthGrid(2025, 6).blanks == 6 && monthGrid(2025, 6).days == 30);
    CHECK(monthGrid(2024, 2).days == 29 && monthGrid(2025, 2).days == 28 && monthGrid(2100, 2).days == 28 && monthGrid(2000, 2).days == 29);
    CHECK(monthGrid(2025, 13).days == 0);
    // every month's grid fills whole weeks
    for (int y = 2023; y <= 2026; ++y)
        for (int m = 1; m <= 12; ++m)
        {
            const Month g = monthGrid(y, m);
            CHECK((g.blanks + g.days + trailingBlanks(g)) % 7 == 0 && g.blanks < 7);
        }
    // stepping across years
    CHECK(stepMonth(2025, 12, 1) == (Day{ 2026, 1, 1 }) && stepMonth(2026, 1, -1) == (Day{ 2025, 12, 1 }));
    CHECK(stepMonth(2025, 3, -14) == (Day{ 2024, 1, 1 }) && stepMonth(2025, 3, 0) == (Day{ 2025, 3, 1 }));
    CHECK(monthTitle(2025, 12) == "December 2025" && monthTitle(2024, 3) == "March 2024");
    CHECK(logDate({ 2025, 9, 8 }) == "2025/09/08");
}

int main()
{
    dates();
    sections();
    times();
    rows();
    counting();
    marking();
    markingRich();
    calendar();
    if (failures) std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
