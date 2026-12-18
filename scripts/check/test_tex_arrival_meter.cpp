// Fixture for indra/newview/lltexarrivalmeter.h (the "time to textured" report after an arrival).
#include "lltexarrivalmeter.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

static void require(bool ok, const char* what)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAIL: %s\n", what);
        std::exit(1);
    }
}

static bool approx(double a, double b) { return std::fabs(a - b) < 1e-6; }

int main()
{
    using M = LLTexArrivalMeter;
    std::string out;
    // A login: the set grows while objects arrive, then settles.
    {
        M m;
        require(!m.begin(100.0, "login", M::Totals{10, 5}, out), "first begin closes nothing");
        require(m.open(), "open after begin");
        M::Sample s;
        s.view = 100; s.view_ok = 50; s.all = 200; s.all_ok = 60;
        require(!m.sample(101.0, s, M::Totals{12, 6}, out), "half way: still open");
        require(approx(m.firstReached(true, 0), 1.0), "in view 50% first reached at 1 s");
        require(m.firstReached(true, 1) < 0.0, "90% not reached");
        // more objects: in view grows to 400, the 50% falls below again
        s.view = 400; s.view_ok = 150;
        require(!m.sample(102.0, s, M::Totals{12, 6}, out), "grown set: open");
        require(approx(m.firstReached(true, 0), 1.0), "first reached kept");
        require(m.stayed(true, 0) < 0.0, "below again: no stayed time");
        s.view_ok = 380;
        require(!m.sample(103.0, s, M::Totals{12, 6}, out), "95%: open");
        require(approx(m.stayed(true, 0), 3.0), "50% stayed from 3 s");
        require(approx(m.firstReached(true, 1), 3.0), "90% at 3 s");
        // rowless on-screen textures keep it from completing
        s.view_ok = 400; s.view_rowless = 2; s.all = 400; s.all_ok = 400;
        require(!m.sample(104.0, s, M::Totals{12, 6}, out), "rowless: open");
        require(m.firstReached(true, 3) < 0.0, "100% not reached while faces have no row");
        s.view_rowless = 0;
        require(!m.sample(105.0, s, M::Totals{20, 9}, out), "complete: held first");
        require(approx(m.firstReached(true, 3), 5.0) && approx(m.firstReached(false, 3), 4.0), "100% in view at 5 s, all live at 4 s");
        m.noteSource(M::SRC_CHAIN); m.noteSource(M::SRC_ENCODE); m.noteSource(M::SRC_ENCODE);
        require(!m.sample(109.0, s, M::Totals{20, 9}, out), "complete 4 s: still held");
        require(m.sample(110.0, s, M::Totals{21, 9}, out), "complete 5 s: closes");
        require(!m.open(), "closed");
        require(out.find("after login: complete at 10.0s, 7 laps") != std::string::npos, "report head");
        require(out.find("in view 400/400 (peak 402): 50% 1.0s (stayed 3.0s) 90% 3.0s 99% 4.0s 100% 5.0s")
                    != std::string::npos, "in-view percentiles");
        require(out.find("published: chain 1, decode+encode 2, pixels 0; texture HTTP 11, GPU encodes 4")
                    != std::string::npos, "source mix and deltas");
        require(!m.sample(111.0, s, M::Totals{}, out), "closed meter ignores samples");
    }
    // Never completes: closes at kMaxSec with what is missing.
    {
        M m;
        m.begin(0.0, "teleport", M::Totals{}, out);
        M::Sample s;
        s.view = 10; s.view_ok = 9; s.all = 10; s.all_ok = 9;
        bool closed = false;
        for (double t = 1.0; t <= M::kMaxSec + 1.0 && !closed; t += 1.0) closed = m.sample(t, s, M::Totals{}, out);
        require(closed && !m.open(), "closes at the maximum age");
        require(out.find("after teleport: incomplete at 180.0s") != std::string::npos, "incomplete head");
        require(out.find("99% -") != std::string::npos && out.find("90% 1.0s") != std::string::npos,
                "unreached percentiles shown as -");
    }
    // A new arrival supersedes an open report.
    {
        M m;
        m.begin(0.0, "login", M::Totals{}, out);
        out.clear();
        require(m.begin(3.0, "region change", M::Totals{}, out), "second arrival closes the first");
        require(out.find("after login: superseded at 3.0s") != std::string::npos, "superseded report");
        require(m.open() && std::string(m.why()) == "region change", "new report open");
    }
    // Empty view never completes by itself (nothing on screen is not "textured").
    {
        M m;
        m.begin(0.0, "login", M::Totals{}, out);
        M::Sample s;
        require(!m.sample(10.0, s, M::Totals{}, out) && !m.sample(20.0, s, M::Totals{}, out), "empty view: open");
    }
    std::printf("tex arrival meter: percentiles, stayed times, rowless faces, hold and max-age close passed\n");
    return 0;
}
