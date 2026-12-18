// #265 How an animated chat image (GIF / WebP) plays: the frame for a play time, the play clock, and when a chat
// card plays (ChatImageAnimate). std only: LLChatImageAnim::frameAt, the new interface's image window and chat
// cards, and the RmlUi lab all use this one copy.
#pragma once

#include <cmath>
#include <cstddef>
#include <vector>

namespace sschatimg
{
// The frame shown after `playTime` seconds of playing frames lasting `delays` seconds each (`duration` their sum),
// `loops` times (0: forever). `finished` once every loop has played: the last frame then stays up. A still (fewer
// than two frames, or no time) is its first frame, finished.
inline size_t frameAt(const std::vector<float>& delays, size_t frames, double duration, unsigned loops, double playTime,
                      bool& finished)
{
    finished = false;
    if (frames < 2 || delays.size() != frames || !(duration > 0.0))
    {
        finished = true;
        return 0;
    }
    double t = playTime > 0.0 ? playTime : 0.0;
    if (loops > 0 && t >= duration * double(loops))
    {
        finished = true;
        return frames - 1;
    }
    t = std::fmod(t, duration);
    for (size_t i = 0; i < delays.size(); ++i)
    {
        if (t < double(delays[i]))
            return i;
        t -= double(delays[i]);
    }
    return frames - 1; // (rounding at the very end of a loop)
}

// Play time advances only across consecutive shown frames (as the classic preview's draw): one not shown for a
// while (scrolled away, its window hidden) goes on where it was; a gap of half a second or more is not played.
struct Clock
{
    double playTime = 0.0, last = 0.0;
    void   advance(double now)
    {
        if (last > 0.0 && now - last > 0.0 && now - last < 0.5)
            playTime += now - last;
        last = now;
    }
    void pause() { last = 0.0; }
    void rest() { playTime = last = 0.0; } // from the first frame at the next play
};

// ChatImageAnimate: 0 never (the first frame), 1 while the pointer is on it, 2 always (as the classic chat preview).
inline bool cardPlays(int animateSetting, bool hovered) { return animateSetting >= 2 || (animateSetting == 1 && hovered); }

// The chat cards' budget: at most this many animations play at once (the newest cards in view win), and one that
// stopped (scrolled away, unhovered, its window hidden) keeps its place in the animation this long before it is let go.
constexpr size_t kMaxPlayingCards = 4;
constexpr double kCardRestGrace   = 3.0;
} // namespace sschatimg
