// #703 The Chat history window's rules (board 36): which section a conversation is in, the labels of its rows,
// day lines and date chip, the match count, the snippet with the match marked, and the calendar the date chip opens.
// Standard headers only (tested by scripts/check/test_newui_history.cpp).
#pragma once
#include <cstring>

#include "ssnewuichatfind.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace sshist
{
// ---- dates ----
struct Day
{
    int y = 0, m = 0, d = 0;
    bool valid() const { return y > 0 && m >= 1 && m <= 12 && d >= 1 && d <= 31; }
};
inline bool operator==(const Day& a, const Day& b) { return a.y == b.y && a.m == b.m && a.d == b.d; }

// A time stamp from a log: its day and the time of day (hh < 0: the stamp had none).
struct Stamp
{
    Day day;
    int hh = -1, mm = 0;
};

inline long daysFromCivil(int y, int m, int d)
{
    y -= m <= 2;
    const long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = unsigned(y - era * 400);
    const unsigned doy = (153 * unsigned(m + (m > 2 ? -3 : 9)) + 2) / 5 + unsigned(d) - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + long(doe) - 719468;
}
inline Day civilFromDays(long z)
{
    z += 719468;
    const long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = unsigned(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const long y = long(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;
    return { int(y + (m <= 2)), int(m), int(d) };
}
inline int daysInMonth(int y, int m)
{
    static const int n[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    return m == 2 && leap ? 29 : n[m - 1];
}
// Days from `then` to `today` (0 same day, 1 yesterday; negative: later than today).
inline long daysAgo(const Day& then, const Day& today)
{
    return daysFromCivil(today.y, today.m, today.d) - daysFromCivil(then.y, then.m, then.d);
}
// 0 Sunday .. 6 Saturday.
inline int weekday(const Day& d) { return int(((daysFromCivil(d.y, d.m, d.d) % 7) + 11) % 7); }

inline const char* monthName(int m)
{
    static const char* names[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September",
                                   "October", "November", "December" };
    return m >= 1 && m <= 12 ? names[m - 1] : "";
}
inline const char* monthShort(int m)
{
    static const char* names[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    return m >= 1 && m <= 12 ? names[m - 1] : "";
}
inline const char* weekdayName(int w)
{
    static const char* names[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
    return w >= 0 && w <= 6 ? names[w] : "";
}

// "2024/11/28 18:20[:05]" (a log's date-time) or "18:20" alone; day invalid / hh < 0 for what it lacks.
inline Stamp parseStamp(const std::string& s)
{
    Stamp out;
    size_t at = 0;
    auto number = [&](int digits, int& value) {
        if (at + size_t(digits) > s.size()) return false;
        int v = 0;
        for (int i = 0; i < digits; ++i)
        {
            const char c = s[at + size_t(i)];
            if (c < '0' || c > '9') return false;
            v = v * 10 + (c - '0');
        }
        value = v;
        at += size_t(digits);
        return true;
    };
    if (s.size() >= 10 && s[4] == '/' && s[7] == '/')
    {
        Day d;
        if (number(4, d.y) && (++at, number(2, d.m)) && (++at, number(2, d.d)) && d.valid() && d.d <= daysInMonth(d.y, d.m))
            out.day = d;
        if (at < s.size() && s[at] == ' ') ++at;
    }
    int hh = 0, mm = 0;
    if (number(2, hh) && at < s.size() && s[at] == ':' && (++at, number(2, mm)) && hh < 24 && mm < 60)
    {
        out.hh = hh;
        out.mm = mm;
    }
    return out;
}

// "4:58 PM"
inline std::string timeLabel(int hh, int mm)
{
    if (hh < 0) return std::string();
    const int h12 = hh % 12 == 0 ? 12 : hh % 12;
    std::string out = std::to_string(h12) + ":" + (mm < 10 ? "0" : "") + std::to_string(mm);
    return out + (hh < 12 ? " AM" : " PM");
}

// ---- the list ----
// The section a conversation that last spoke on `then` is in: Today, Yesterday, Earlier this week (within a week), then
// the month's name, and the month and year once the year is not this one. A later day than today is Today.
inline std::string section(const Day& then, const Day& today)
{
    if (!then.valid()) return std::string();
    const long ago = daysAgo(then, today);
    if (ago <= 0) return "Today";
    if (ago == 1) return "Yesterday";
    if (ago < 7) return "Earlier this week";
    std::string out = monthName(then.m);
    if (then.y != today.y) out += " " + std::to_string(then.y);
    return out;
}

// The right edge of a row: the time today, the weekday within the week, else "Nov 28" (with the year when not this one).
inline std::string rowTime(const Stamp& then, const Day& today)
{
    if (!then.day.valid()) return std::string();
    const long ago = daysAgo(then.day, today);
    if (ago <= 0) return timeLabel(then.hh, then.mm);
    if (ago < 7) return weekdayName(weekday(then.day));
    std::string out = std::string(monthShort(then.day.m)) + " " + std::to_string(then.day.d);
    if (then.day.y != today.y) out += ", " + std::to_string(then.day.y);
    return out;
}

enum class Kind { Person, Group, Nearby };
enum class Filter { All, People, Groups, Nearby };
inline bool inFilter(Kind k, Filter f)
{
    switch (f)
    {
        case Filter::All:    return true;
        case Filter::People: return k == Kind::Person;
        case Filter::Groups: return k == Kind::Group;
        case Filter::Nearby: return k == Kind::Nearby;
    }
    return true;
}

// A row's last line: "Name: text", or "You: text" for your own.
inline std::string lastLine(const std::string& from, const std::string& text, bool you, const std::string& youWord)
{
    const std::string& who = you ? youWord : from;
    return who.empty() ? text : who + ": " + text;
}

// What a right click on a row offers, in order.
enum class Act { Message, Profile, GroupProfile, OfferTeleport, Remove };
inline std::vector<Act> menuActs(Kind k, bool canRemove)
{
    std::vector<Act> out;
    if (k == Kind::Nearby) return out;
    out.push_back(Act::Message);
    out.push_back(k == Kind::Person ? Act::Profile : Act::GroupProfile);
    if (k == Kind::Person) out.push_back(Act::OfferTeleport);
    if (canRemove) out.push_back(Act::Remove);
    return out;
}
// The header's buttons: people have Profile and Message, groups Group profile and Message, nearby neither.
inline bool headButtons(Kind k) { return k != Kind::Nearby; }

// ---- searching ----
constexpr int kDebounceMs   = 300; // typing waits this long before a search runs
constexpr int kMaxInFlight  = 4;   // searches running at once
constexpr int kSearchCap    = 1000; // LLChatLogSource::kSearchMax: a count stops here

inline bool debounceDue(int64_t typedAtMs, int64_t nowMs) { return nowMs - typedAtMs >= kDebounceMs; }
inline bool mayStartSearch(int inFlight) { return inFlight < kMaxInFlight; }

// The match count in a row's chip: "999+" from 999 on.
inline std::string countLabel(int n)
{
    if (n < 1) return std::string();
    return n >= 999 ? std::string("999+") : std::to_string(n);
}

// "2 of 14": the header's place among the matches, the newest 1 (ssfind::label); a count that reached the cap says "999+".
inline std::string hitLabel(int current, int count)
{
    if (count <= 0) return "No matches";
    const std::string text = ssfind::label(current, size_t(count), true);
    if (count < 999) return text;
    const size_t of = text.rfind(' ');
    return text.substr(0, of + 1) + "999+";
}
// Enter (older) or Shift+Enter (newer) from `current`, wrapping (ssfind::step).
inline int stepHit(int current, int count, bool older) { return ssfind::step(current, size_t(count < 0 ? 0 : count), older); }

// ---- text with the match marked ----
inline std::string utf8(const std::u32string& s)
{
    std::string out;
    out.reserve(s.size());
    for (char32_t c : s)
    {
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xC0 | (c >> 6)); out += char(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { out += char(0xE0 | (c >> 12)); out += char(0x80 | ((c >> 6) & 0x3F)); out += char(0x80 | (c & 0x3F)); }
        else { out += char(0xF0 | (c >> 18)); out += char(0x80 | ((c >> 12) & 0x3F)); out += char(0x80 | ((c >> 6) & 0x3F)); out += char(0x80 | (c & 0x3F)); }
    }
    return out;
}

inline void escapeInto(std::string& out, char32_t c)
{
    switch (c)
    {
        case U'&':  out += "&amp;"; break;
        case U'<':  out += "&lt;"; break;
        case U'>':  out += "&gt;"; break;
        case U'"':  out += "&quot;"; break;
        case U'\'': out += "&#39;"; break;
        case U'{':  out += "&#123;"; break; // (an RML document reads "{{" as a data binding)
        case U'}':  out += "&#125;"; break;
        case U'\n': out += "<br/>"; break;
        case U'\r': break;
        default:    out += utf8(std::u32string(1, c));
    }
}

constexpr size_t kSnippetMax    = 80; // characters of a row's second line
constexpr size_t kSnippetBefore = 20; // ... kept before the first match

// `text` as RML, the matches of `typed` (case-insensitive) wrapped in <span class="hit">. `limit` > 0 cuts it to about that
// many characters around the first match, with an ellipsis where it was cut; line breaks become spaces then (a row is one
// line), else <br/>.
inline std::string mark(const std::string& text, const std::string& typed, size_t limit)
{
    std::u32string chars = ssfind::fromUtf8(text);
    const std::u32string needle = ssfind::query(ssfind::fromUtf8(typed));
    std::vector<int> at;
    ssfind::occurrences(ssfind::fold(chars), needle, at);
    size_t from = 0, to = chars.size();
    if (limit && chars.size() > limit)
    {
        const size_t first = at.empty() ? 0 : size_t(at[0]);
        from = first > kSnippetBefore ? first - kSnippetBefore : 0;
        to = from + limit;
        if (to > chars.size())
        {
            to = chars.size();
            from = to > limit ? to - limit : 0;
        }
    }
    std::string out;
    if (from > 0) out += "\xE2\x80\xA6";
    size_t next = 0; // the next match to open
    for (size_t i = from; i < to;)
    {
        while (next < at.size() && size_t(at[next]) < i) ++next;
        if (next < at.size() && size_t(at[next]) == i && i + needle.size() <= to)
        {
            out += "<span class=\"hit\">";
            for (size_t k = 0; k < needle.size(); ++k) escapeInto(out, limit && chars[i + k] == U'\n' ? U' ' : chars[i + k]);
            out += "</span>";
            i += needle.size();
            ++next;
            continue;
        }
        escapeInto(out, limit && chars[i] == U'\n' ? U' ' : chars[i]);
        ++i;
    }
    if (to < chars.size()) out += "\xE2\x80\xA6";
    return out;
}
inline std::string snippet(const std::string& text, const std::string& typed) { return mark(text, typed, kSnippetMax); }

// A message's markup (the chat's, with its links: ssnewui::chatMarkup) with the matches marked in its text, never inside
// a tag or its attributes, and its line breaks kept. Each run between tags is read back to plain text and marked as a
// whole (a match across a link's edge is not marked).
inline std::string markRich(const std::string& markup, const std::string& typed)
{
    static const std::pair<const char*, char> kEntities[] = { { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' },
                                                              { "&#39;", '\'' }, { "&#123;", '{' }, { "&#125;", '}' } };
    std::string out, run;
    auto flush = [&]
    {
        if (!run.empty())
            out += mark(run, typed, 0);
        run.clear();
    };
    for (size_t i = 0; i < markup.size();)
    {
        const char c = markup[i];
        if (c == '<')
        {
            flush();
            const size_t end = markup.find('>', i);
            const size_t stop = end == std::string::npos ? markup.size() : end + 1;
            out.append(markup, i, stop - i);
            i = stop;
            continue;
        }
        if (c == '&')
        {
            bool known = false;
            for (const auto& [name, ch] : kEntities)
                if (markup.compare(i, std::strlen(name), name) == 0)
                {
                    run += ch;
                    i += std::strlen(name);
                    known = true;
                    break;
                }
            if (known)
                continue;
        }
        run += c;
        ++i;
    }
    flush();
    return out;
}

// ---- the transcript ----
// The line between days: "Today", "Yesterday", else "Tuesday, December 2" (with the year when not this one).
inline std::string dayLine(const Day& d, const Day& today)
{
    if (!d.valid()) return std::string();
    const long ago = daysAgo(d, today);
    if (ago <= 0) return "Today";
    if (ago == 1) return "Yesterday";
    std::string out = std::string(weekdayName(weekday(d))) + ", " + monthName(d.m) + " " + std::to_string(d.d);
    if (d.y != today.y) out += ", " + std::to_string(d.y);
    return out;
}

// The date chip: "Dec 2", or "Dec 2, 2024" when it is not this year.
inline std::string chipLabel(const Day& d, const Day& today)
{
    if (!d.valid()) return std::string();
    std::string out = std::string(monthShort(d.m)) + " " + std::to_string(d.d);
    if (d.y != today.y) out += ", " + std::to_string(d.y);
    return out;
}

// "March 2024": the footer's "since".
inline std::string monthYear(const Day& d)
{
    return d.valid() ? std::string(monthName(d.m)) + " " + std::to_string(d.y) : std::string();
}

// ---- the calendar (the date chip's popover) ----
// The grid of a month, Monday first: blank cells before the 1st, then the days.
struct Month
{
    int blanks = 0; // cells before the 1st (0 when it is a Monday)
    int days   = 0;
};
inline Month monthGrid(int y, int m)
{
    Month out;
    if (m < 1 || m > 12 || y < 1) return out;
    out.days   = daysInMonth(y, m);
    out.blanks = (weekday({ y, m, 1 }) + 6) % 7;
    return out;
}
// The cells after the last day, to fill the grid's last row.
inline int trailingBlanks(const Month& g) { return (7 - (g.blanks + g.days) % 7) % 7; }

// The month `delta` months from (y, m), across years.
inline Day stepMonth(int y, int m, int delta)
{
    const int total = y * 12 + (m - 1) + delta;
    return { total / 12, total % 12 + 1, 1 };
}
// "December 2025": the calendar's title.
inline std::string monthTitle(int y, int m) { return std::string(monthName(m)) + " " + std::to_string(y); }

// A day as the log writes it ("2024/11/28"), what LLChatLogSource::findDate takes.
inline std::string logDate(const Day& d)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "%04d/%02d/%02d", d.y, d.m, d.d);
    return buf;
}
} // namespace sshist
