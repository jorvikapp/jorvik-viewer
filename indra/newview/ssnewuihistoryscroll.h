// Bounded Conversations history: the scrollbar addresses message offsets, not an
// ever-growing DOM. At most kShown messages are materialised by ssnewuichat.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
namespace sswin
{
struct HistoryThumb { float top = 0.f, height = 0.f; };
inline HistoryThumb historyThumb(size_t total, size_t back, float visible)
{
    if (total < 2 || !std::isfinite(visible) || visible <= 0.f || visible >= double(total)) return {};
    const double count = double(total);
    const double height = std::clamp(100.0 * visible / count, 8.0, 100.0);
    // back=0 always means the newest message, at the bottom of the track.
    const double fraction = 1.0 - double(std::min(back, total - 1)) / double(total - 1);
    return {float(fraction * (100.0 - height)), float(height)};
}
inline size_t historyDragBack(size_t start, float dyUp, float trackHeight, HistoryThumb thumb, size_t total)
{
    const double travel = double(trackHeight) * (1.0 - thumb.height / 100.0);
    if (total < 2 || !std::isfinite(dyUp) || !std::isfinite(travel) || travel <= 0.0) return std::min(start, total ? total - 1 : 0);
    return size_t(std::clamp(std::round(double(start) + double(dyUp) * double(total - 1) / travel), 0.0, double(total - 1)));
}
// A drag of the thumb: where it started (the place, the pointer, the thumb and the count it scales by).
struct HistoryDrag { size_t start = 0; float dy0 = 0.f; size_t total = 0; HistoryThumb thumb; };
inline HistoryDrag historyDragStart(size_t back, HistoryThumb thumb, size_t total) { return { back, 0.f, total, thumb }; }
// The place for the pointer `dyUp` from the press. Lines read in meanwhile (older pages, as the drag nears the
// top) re-anchor it where it is: the view stays and the pointer goes on at the new scale (scaled from the press,
// each page moved the view further back, which read the next, and the pointer then moved ten times as far).
inline size_t historyDragMove(HistoryDrag& d, float dyUp, float trackHeight, size_t back, HistoryThumb thumbNow, size_t totalNow)
{
    if (totalNow != d.total)
        d = { back, dyUp, totalNow, thumbNow };
    return historyDragBack(d.start, dyUp - d.dy0, trackHeight, d.thumb, d.total);
}
}
