// Host test: the model window's rules (ssmodel, ssnewuimodelrules.h): each link's distance track, the fee quote's
// timing, the settings carried between models, physics by what it does, the problems that stop an upload and the
// footer (decision 27, boards 31 to 31e).
#include "ssnewuimodelrules.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
unsigned failures = 0;
void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAILED: %s\n", what);
        ++failures;
    }
}
void near(double got, double want, double tol, const char* what)
{
    if (std::fabs(got - want) > tol)
    {
        std::fprintf(stderr, "FAILED: %s: got %.4f, want %.4f\n", what, got, want);
        ++failures;
    }
}
}

int main()
{
    using namespace ssmodel;

    // distance tracks (board 31): the chair and its cushion
    const double chair = lodRadius({ 0.62, 0.58, 1.04 });
    near(chair, 0.6712, 1e-3, "the chair's radius is half its diagonal");
    const Switches cs = switchesFor(chair);
    near(cs.high, 2.797, 1e-2, "the chair keeps full detail to radius / 0.24");
    near(cs.medium, 11.19, 1e-2, "medium to radius / 0.06");
    near(cs.low, 22.37, 1e-2, "low to radius / 0.03");
    expect(lodAt(8, chair) == 2, "at 8 m the chair is Medium");
    const double cushion = lodRadius({ 0.5, 0.5, 0.12 });
    near(cushion, 0.3586, 1e-3, "the cushion's radius");
    expect(lodAt(8, cushion) == 1, "at 8 m the cushion is Low");
    expect(lodAt(13, cushion) == 0, "at 13 m the cushion is Lowest");
    expect(lodAt(0, cushion) == 3 && lodAt(-1, chair) == 3, "at no distance, High");
    expect(lodAt(1, chair) == 3, "close up, High");

    expect(trackEnd({ chair, cushion }) == 32, "the track ends at 32 m");
    expect(trackEnd({}) == 10, "no links: 10 m");
    expect(trackEnd({ 100.0 }) == 1000, "a huge link: capped at 1000 m");
    expect(trackTicks(32) == std::vector<double>({ 0, 1, 3, 10, 32 }), "the ticks up to 32 m");
    double last = -1;
    for (double d : { 0.0, 1.0, 2.8, 22.4, 32.0 })
    {
        near(trackDistance(trackPos(d, 32), 32), d, 1e-6, "trackDistance undoes trackPos");
        expect(trackPos(d, 32) > last, "trackPos increases");
        last = trackPos(d, 32);
    }
    near(trackPos(0, 32), 0, 1e-9, "0 m at the start");
    near(trackPos(32, 32), 1, 1e-9, "the end at the end");
    near(trackPos(64, 32), 1, 1e-9, "past the end clamps");

    // the quote clock (decision 27, Answered)
    {
        QuoteClock c;
        expect(!c.due(0, true), "nothing due before the model is read");
        c.read(0);
        expect(c.due(0, true), "the first quote is due at once");
        expect(!c.due(0, false), "not while the model is still settling");
        const uint32_t g = c.send();
        expect(c.inFlight() && !c.due(0, true), "one at a time");
        c.answered(g, true);
        expect(c.fresh() && !c.inFlight(), "the answer is fresh");
        expect(!c.due(5, true), "a fresh quote is not asked again");
        c.changed(2.0);
        expect(!c.fresh(), "a change makes it stale");
        expect(!c.due(2.5, true), "half a second after the change: still quiet");
        expect(c.due(3.0, true), "a second after the change: due");
    }
    {
        QuoteClock c;
        c.read(0);
        c.answered(c.send(), true);
        c.changed(2.0);
        c.changed(2.6);
        expect(!c.due(3.5, true), "a second after the first change, but not the last");
        expect(c.due(3.6, true), "a second after the last change");
    }
    {
        QuoteClock c;
        c.read(0);
        const uint32_t g = c.send();
        c.changed(0.2);
        expect(!c.due(5, true), "a change while in flight waits for the answer");
        c.answered(g, true);
        expect(!c.fresh(), "the older answer is not fresh");
        expect(!c.due(1.1, true) && c.due(1.2, true), "the next quote a second after the last change");
        expect(c.generation() != g, "the change bumped the generation");
    }
    // final review 1: anything that changes what is uploaded (an analysis's hulls, a level's triangles) makes the
    // quote stale, through the key of what would be uploaded
    {
        QuoteClock c;
        c.read(0);
        c.content(11, 0);
        c.answered(c.send(), true);
        expect(c.fresh(), "quoted");
        c.content(11, 1);
        expect(c.fresh(), "the same content: still fresh");
        c.content(12, 2);
        expect(!c.fresh(), "new hulls: the quote is stale");
        expect(!c.due(2.5, true) && c.due(3.0, true), "asked again a second after the content changed");
    }
    {
        QuoteClock c;
        c.content(1, 0); // (while loading)
        c.read(5);
        c.content(2, 5); // (what was read)
        expect(c.due(5, true), "the first quote is asked as soon as it is read, not a second later");
    }
    // final review 3 and 5: a model let go forgets its quote; generations keep counting, so its late answer never
    // makes the next model fresh, and it does not end the next model's request
    {
        QuoteClock c;
        c.read(0);
        const uint32_t old = c.send();
        c.reset();
        expect(!c.inFlight() && !c.due(0, true), "forgotten: nothing in flight, nothing read");
        c.read(1);
        const uint32_t now = c.send();
        expect(now > old, "generations keep counting across models");
        c.answered(old, true);
        expect(!c.fresh() && c.inFlight(), "the old model's answer neither makes it fresh nor ends its request");
        c.answered(now, true);
        expect(c.fresh(), "its own answer does");
    }
    // final review 4: an upload attempt spends the quote; uploading again needs a new one
    {
        QuoteClock c;
        c.read(0);
        c.answered(c.send(), true);
        c.spent(5, false);
        expect(!c.fresh() && c.due(5, true), "spent on a failure known not charged: stale, and asked again at once");
    }
    // re-review 1 and 3: after an upload that may have been charged, or one that went, nothing is asked again by
    // itself; only the person's Upload again (resume) or a change to the settings asks
    {
        QuoteClock c;
        c.read(0);
        c.answered(c.send(), true);
        c.spent(5, true);
        expect(!c.fresh() && c.held() && !c.due(5, true) && !c.due(500, true), "held: no quote by itself");
        c.resume(6);
        expect(!c.held() && c.due(6, true), "Upload again: asked at once");
        c.answered(c.send(), true);
        c.spent(7, true);
        c.changed(8);
        expect(!c.held() && c.due(9, true), "a change to the settings asks again");
    }
    // final review 8: a link's size is its own scale, not the box of its rotated corners
    {
        const double s = std::sqrt(0.5);
        const double rotated[3][3] = { { 2 * s, 2 * s, 0 }, { -2 * s, 2 * s, 0 }, { 0, 0, 2 } }; // 45 degrees, scale 2
        const Extent e = ownExtent({ 1, 0.5, 0.25 }, rotated);
        near(e.x, 2, 1e-9, "x is scaled, not rotated");
        near(e.y, 1, 1e-9, "y is scaled, not rotated");
        near(e.z, 0.5, 1e-9, "z is scaled");
    }
    // final review 9: Convex hulls not analysed yet says what it uploads meanwhile
    {
        expect(hullsNoteKey(Collides::ConvexHulls, 0, false) != nullptr, "not analysed: said");
        expect(hullsNoteKey(Collides::ConvexHulls, 0, true) == nullptr, "while analysing: the analysis shows");
        expect(hullsNoteKey(Collides::ConvexHulls, 14, false) == nullptr, "analysed: the hulls show");
        expect(hullsNoteKey(Collides::Box, 0, false) == nullptr, "a box needs no analysis");
    }
    // final review 10: the facts are read again after a change, until settled for two pumps, not every frame
    {
        FactsGate g;
        expect(g.want(1, 0), "read at first");
        g.read(false, 0);
        expect(g.want(1, 0.5), "until settled");
        g.read(true, 0.5);
        g.read(true, 0.5);
        expect(!g.want(1, 0.6), "settled twice and nothing changed: not read");
        expect(g.want(2, 0.6), "the uploader's state changed: read");
        g.read(true, 0.6);
        g.read(true, 0.6);
        g.touch();
        expect(g.want(2, 0.7), "a settings change: read");
    }
    // re-review 7: never settling (textures not ready, a load error), the facts are read at most every half second
    {
        FactsGate g;
        expect(g.want(1, 0.0), "read at first");
        g.read(false, 0.0);
        expect(!g.want(1, 0.1) && !g.want(1, 0.4), "unsettled, nothing changed: not every frame");
        expect(g.want(1, 0.5), "half a second later: read again");
        g.read(false, 0.5);
        expect(g.want(2, 0.6), "a change is read at once");
    }
    {
        QuoteClock c;
        c.read(0);
        c.answered(c.send(), false);
        expect(c.failed() && !c.fresh(), "a failed answer");
        expect(!c.due(10, true), "a failed quote is not sent again on its own");
        c.retry(10);
        expect(!c.failed() && c.due(10, true), "Try again asks at once");
        c.answered(c.send(), false);
        c.changed(20);
        expect(!c.failed() && !c.due(20.5, true) && c.due(21, true), "a change after a failure asks again");
    }


    // settings carried to the other models (Same settings for the other N): each keeps its name, its own level files
    // and its physics file
    {
        Settings from;
        from.name = "chair";
        from.scale = 2.0;
        from.collides = Collides::ConvexHulls;
        from.levels[1].src = LevelChoice::Generated;
        from.levels[1].triangles = 300;
        Settings target;
        target.name = "table";
        target.levels[1].src = LevelChoice::OwnFile;
        target.levels[1].file = "table_LOD1.dae";
        target.physicsFile = "table_PHYS.dae";
        const Settings c = carried(from, target);
        expect(c.name == "table", "the target keeps its name");
        expect(c.levels[1].src == LevelChoice::OwnFile && c.levels[1].file == "table_LOD1.dae", "and its own Low file");
        expect(c.physicsFile == "table_PHYS.dae", "and its physics file");
        expect(c.scale == 2.0 && c.collides == Collides::ConvexHulls, "scale and Collides as come from the first");
        Settings renamed = from;
        renamed.name = "stool";
        expect(!(renamed == from) && from == from, "a name alone is a change");
    }

    // physics by what it does, onto the classic combo (Choose one, High, Medium, Low, Lowest, Cube, Hexagon,
    // User Defined, Bounding Box, From file)
    expect(classicPhysicsIndex(Collides::LowestDetail, 0, 10) == 4, "Lowest detail is the classic Lowest");
    expect(classicPhysicsIndex(Collides::Box, 0, 10) == 8, "A box is Bounding Box");
    expect(classicPhysicsIndex(Collides::File, 0, 10) == 9, "A file is From file");
    expect(classicPhysicsIndex(Collides::ConvexHulls, 1, 10) == 3, "hulls from Low");
    expect(needsAnalyse(Collides::ConvexHulls) && !needsAnalyse(Collides::LowestDetail) && !needsAnalyse(Collides::Box) &&
               !needsAnalyse(Collides::File), "Analyse only for hulls");
    {
        const std::vector<DecompParam> p = decompParams(Advanced{});
        expect(p.size() == 4, "four decomposition parameters");
        if (p.size() == 4)
        {
            expect(std::string(p[0].name) == "Fill Mode" && p[0].value == 0, "Close holes: Flood");
            expect(std::string(p[1].name) == "Voxel Resolution" && p[1].value == 400000, "Fit: Normal");
            expect(std::string(p[2].name) == "Num Hulls" && p[2].value == 8, "Hulls at most");
            expect(std::string(p[3].name) == "Num Vertices" && p[3].value == 32, "points per hull");
        }
        Advanced open;
        open.closeHoles = false;
        expect(decompParams(open)[0].value == 1, "holes left open: Surface Only");
        for (int row = 0; row < 5; ++row)
        {
            expect(classicNameKey(row) != nullptr, "each Advanced row has its classic name");
        }
        expect(simplifyStep(Advanced{}.pointsPerHull) == 3 && simplifyPoints(3) == 32, "Simplify: the classic 32 points");
        expect(simplifyPoints(0) == 256 && simplifyPoints(5) == 8, "Less keeps the most points, More the fewest");
        expect(simplifyPoints(-1) == 256 && simplifyPoints(9) == 8, "steps clamped");
        for (int step = 0; step < 6; ++step)
        {
            expect(simplifyStep(simplifyPoints(step)) == step, "Simplify steps round-trip");
        }
        expect(simplifyStep(40) == 3 && simplifyStep(3) == 5 && simplifyStep(1000) == 0, "the nearest step");
    }

    // problems
    {
        std::vector<Problem> raw;
        raw.push_back(fromLoaderMessage("UnrecognizedJoint", 3, "Tail_1", 0, 0));
        raw.push_back(fromLoaderMessage("UnrecognizedJoint", 3, "Tail_2", 0, 0));
        raw.push_back(fromLoaderMessage("UnrecognizedJoint", 3, "Tail_1", 0, 0));
        raw.push_back(fromLoaderMessage("UnknownJoints", 3, "", 2, 0));
        const std::vector<Problem> m = merged(raw);
        expect(m.size() == 1, "the unknown bones are one problem");
        if (m.size() == 1)
        {
            expect(m[0].what == What::UnknownBones, "unknown bones");
            expect(m[0].names == std::vector<std::string>({ "Tail_1", "Tail_2" }), "named in order, once each");
            expect(blocks(m[0], true) && !blocks(m[0], false), "they stop it rigged, not unrigged");
            expect(sectionOf(m[0].what) == Section::Rigging, "on Rigging");
        }
        expect(fromLoaderMessage("TooManyJoint", 3, "", 140, 110).what == What::TooManyBones, "too many bones");
        expect(fromLoaderMessage("ParsingErrorBadElement", 3, "", 0, 0).what == What::Unreadable, "a parse error");
        expect(fromLoaderMessage("UnknownException", 3, "", 0, 0).what == What::Unreadable, "an exception");
        expect(fromLoaderMessage("PositionNaN", 3, "", 0, 0).what == What::BadNumbers, "NaN positions");
        expect(fromLoaderMessage("NegativeScaleTrans", 3, "", 0, 0).what == What::NegativeScale, "a negative scale");
        expect(fromLoaderMessage("IncompleteTC", 3, "", 0, 0).what == What::IncompleteUV, "incomplete UVs");
        const Problem other = fromLoaderMessage("TextureFound", 3, "", 0, 0);
        expect(other.what == What::Other && other.raw == "TextureFound", "anything else keeps its key");

        const std::optional<Problem> lv = fromLoadState(LoadState::Materials, 2);
        expect(lv && lv->what == What::LevelsDiffer && lv->lod == 2, "levels that differ, on Medium");
        expect(lv && blocks(*lv, true) && sectionOf(lv->what) == Section::Detail, "they stop it, on Detail");
        expect(!fromLoadState(LoadState::Ok, 3), "a good load has no problem");
        expect(fromLoadState(LoadState::Parsing, 3) && fromLoadState(LoadState::Parsing, 3)->what == What::Unreadable,
               "a file that cannot be read");

        Problem empty;
        empty.what = What::EmptyLevel;
        Problem joints;
        joints.what = What::JointsInvalid;
        expect(blocks(empty, true) && sectionOf(empty.what) == Section::Detail, "an empty level stops it, on Detail");
        expect(blocks(joints, true) && !blocks(joints, false) && sectionOf(joints.what) == Section::Rigging,
               "joint positions that cannot be used stop it rigged, on Rigging");

        Problem ns;
        ns.what = What::NegativeScale;
        Problem uv;
        uv.what = What::IncompleteUV;
        expect(!blocks(ns, true) && !blocks(uv, true), "a negative scale or incomplete UVs do not stop it");
        for (int w = 0; w <= static_cast<int>(What::Other); ++w)
        {
            Problem p;
            p.what = static_cast<What>(w);
            expect(problemKey(p.what) != nullptr, "every problem has words");
            if (blocks(p, true))
            {
                expect(fixKey(p.what) != nullptr, "a problem that stops it says what to change");
            }
        }
    }

    // the footer
    {
        GateIn in{ true, true, false, false, true, 0, true, false, 14, 1250 };
        expect(gate(in) == Gate::Ready, "ready");
        GateIn b = in;
        b.blocking = 2;
        expect(gate(b) == Gate::Blocked, "a problem stops it even with a fresh quote");
        GateIn s = in;
        s.balance = 10;
        expect(gate(s) == Gate::Short, "short of L$");
        GateIn a = in;
        a.fresh = false;
        expect(gate(a) == Gate::Asking, "not fresh: asking");
        GateIn f = a;
        f.failed = true;
        expect(gate(f) == Gate::NoFee, "a failed quote");
        GateIn w = in;
        w.settled = false;
        expect(gate(w) == Gate::Working, "still working");
        GateIn h = in;
        h.held = true;
        expect(gate(h) == Gate::MaybeCharged, "may have been charged: Upload stays off, Upload again offered");
        GateIn r = in;
        r.read = false;
        expect(gate(r) == Gate::Reading, "still reading");
        GateIn u = b;
        u.uploading = true;
        u.read = false;
        expect(gate(u) == Gate::Uploading, "uploading beats everything");
    }
    expect(landImpactShown(2.6) == 3 && landImpactShown(2.4) == 2, "land impact rounded");
    expect(largestPart(2.6, 0.9, 0.5) == 0 && largestPart(0.2, 0.9, 0.5) == 1 && largestPart(0.2, 0.1, 0.5) == 2,
           "the largest part sets it");
    expect(share(1203, 4812) == "25%" && share(296, 4812) == "6%" && share(72, 4812) == "1.5%", "shares of High");
    expect(nameFromFile("C:/m/hoodie_LOD0.dae", { "_LOD0" }) == "hoodie", "the suffix goes");
    expect(nameFromFile("x/chair.glb", {}) == "chair", "the extension goes");
    expect(nameFromFile("C:\\m\\Chair_lod0.DAE", { "_LOD0" }) == "Chair", "case ignored, backslashes");
    expect(nameFromFile("_LOD0.dae", { "_LOD0" }) == "_LOD0", "never an empty name");
    expect(rootLink({ "cushion", "Chair" }) == 1, "capitals first");
    expect(rootLink({ "b", "a", "c" }) == 1, "byte order");

    if (failures)
    {
        std::fprintf(stderr, "%u failure(s)\n", failures);
        return 1;
    }
    return 0;
}
