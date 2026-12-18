// #703 The maps (decision 38): run by scripts/check/checks/newui_maps.py.
#include "ssnewuimapscene.h"
#include "ssminimapmodel.h"
#include "ssworldmapmodel.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <cstdio>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const std::string& what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what.c_str());
        ++gFailures;
    }
}
} // namespace

int main()
{
    using namespace ssmap;
    // ---- the map element's scene and mesh ----
    {
        Scene a;
        Quad q;
        q.source = "llext:tile";
        q.corners[0] = { 0, 0 }; q.corners[1] = { 10, 0 }; q.corners[2] = { 10, 10 }; q.corners[3] = { 0, 10 };
        a.quads.push_back(q);
        Scene b = a;
        expect(a == b, "map_same_scene_no_rebuild: equal scenes compare equal (setScene returns false)");
        b.quads[0].tint.a = 128;
        expect(!(a == b), "a changed tint is a change");
        expect(vertexCount(a) == 4, "map_vertex_count: a quad is 4 vertices");
        const auto batches = build(a, 1.f);
        expect(batches.size() == 1 && batches[0].source == "llext:tile" && batches[0].indices.size() == 6, "a quad: one textured batch, two triangles");
    }
    {
        Scene s;
        Path p;
        p.pts = { { 0, 0 }, { 10, 0 }, { 10, 10 }, { 0, 10 } };
        p.closed = true;
        p.width = 2.f;
        s.paths.push_back(p);
        expect(vertexCount(s) == 16, "map_vertex_count: a closed 4-point path is 4 segments of 4");
        s.paths[0].filled = true;
        expect(vertexCount(s) == 16 + 4, "filled: the outline and its 4 corners");
    }
    {
        Scene s;
        Marker m;
        m.kind = Kind::Dot;
        s.markers.push_back(m);
        expect(vertexCount(s) == 25 + 48, "map_vertex_count: a dot is a 24-gon fan (25) and its edge ring (48)");
        s.markers[0].kind = Kind::Ring;
        expect(vertexCount(s) == 48, "a ring: the edge only");
        s.markers[0].kind = Kind::Arrow;
        expect(vertexCount(s) == 4, "the you-arrow: a dart of 4");
        s.markers[0].kind = Kind::Tick;
        expect(vertexCount(s) == 3, "a height tick: a triangle");
        s.markers[0].kind = Kind::Cone;
        expect(vertexCount(s) == 13, "the view cone: a fan of 12 steps");
    }
    {
        Scene s;
        Path p;
        p.pts = { { 0, 0 }, { 20, 0 } };
        p.width = 1.f;
        p.dotted = true;
        s.paths.push_back(p);
        expect(vertexCount(s) == 16, "map_dotted_path_segments: 20 dp at dash 3 gap 2 is 4 dashes");
    }
    {
        Scene s;
        expect(vertexCount(s) == 0 && build(s, 1.f).empty(), "an empty scene draws nothing");
        Marker m;
        s.markers.push_back(m);
        Quad q;
        q.source = "a";
        s.quads.push_back(q);
        q.source = "b";
        s.quads.push_back(q);
        q.source = "a";
        s.quads.push_back(q);
        const auto batches = build(s, 1.f);
        expect(batches.size() == 3 && batches[0].source == "a" && batches[0].vertices.size() == 8 && batches[1].source == "b" &&
                   batches[2].source.empty(),
               "quads batch by picture (in first-seen order), then the untextured lines and markers");
        expect(build(s, 2.f)[2].vertices[1].p.x == 2.f * build(s, 1.f)[2].vertices[1].p.x, "dp scales to pixels");
    }
    // ---- the mini map's rules (ssminimapmodel.h) ----
    {
        using namespace ssmm;
        expect(height(2.f, 20.f) == Height::Level && height(5.f, 20.f) == Height::Above && height(-5.f, 20.f) == Height::Below &&
                   height(-25.f, 20.f) == Height::FarBelow && height(25.f, 20.f) == Height::FarAbove,
               "mm_height_classes: level within 3 m, a tick past it, a ring past the far height");
        const V2 c{ 100, 100 };
        const V2 east = toMap({ 10, 0 }, 0.f, false, 2.f, c);
        expect(east.x == 120.f && east.y == 100.f, "mm_turn_north_up: east is right");
        const V2 north = toMap({ 0, 10 }, 0.f, false, 2.f, c);
        expect(north.x == 100.f && north.y == 80.f, "north is up");
        const V2 n90 = toMap({ 0, 10 }, 1.5707963f, true, 2.f, c), e90 = toMap({ 10, 0 }, 1.5707963f, true, 2.f, c);
        expect(std::fabs(n90.x - 80.f) < .01f && std::fabs(n90.y - 100.f) < .01f && std::fabs(e90.x - 100.f) < .01f && std::fabs(e90.y - 80.f) < .01f,
               "mm_turn_camera: facing east, east is up and north is left");
        std::vector<Person> crowd;
        for (int i = 0; i < 200; ++i)
            crowd.push_back({ std::to_string(i), { 50.f + float(i % 10), 50.f + float(i / 20) }, Height::Level, false, {}, 1.f });
        const auto cl = clusters(crowd, 6.f, 64);
        int sum = 0;
        for (const auto& k : cl)
            sum += k.count;
        expect(cl.size() <= 64 && sum == 200, "mm_cluster_caps: 200 people in 10 dp: at most 64 groups, everyone counted");
        std::vector<Person> spread;
        for (int i = 0; i < 100; ++i)
            spread.push_back({ std::to_string(i), { float(i * 20), 0.f }, Height::Level, false, {}, 1.f });
        const auto cl2 = clusters(spread, 6.f, 64);
        int sum2 = 0;
        for (const auto& k : cl2)
            sum2 += k.count;
        expect(cl2.size() == 64 && sum2 == 100, "100 apart: capped at 64, the rest join the nearest");
        V2 rim;
        float ang = 0.f;
        expect(!rimPoint({ 50, 50 }, { 200, 200 }, 6.f, rim, ang), "mm_rim: a point inside has no rim point");
        expect(rimPoint({ 500, 100 }, { 200, 200 }, 6.f, rim, ang) && std::fabs(rim.x - 194.f) < .01f && std::fabs(rim.y - 100.f) < .01f &&
                   std::fabs(ang - 1.5707963f) < .01f,
               "a point off to the east sits on the right edge, 6 in, pointing east");
        expect(scaleLabel(60.f) == "64 m" && scaleLabel(8.f) == "8 m" && scaleLabel(300.f) == "512 m" && scaleLabel(5000.f) == "1024 m",
               "mm_scale_label: the next nice step");
        expect(tipLine(14.4f) == "14 m away" && tipLine(0.4f) == "under 1 m away", "mm_tip: name and distance only");
        expect(zoomScale(128.f, 0) == 128.f && zoomScale(128.f, -1) > 128.f && zoomScale(4000.f, -50) == 4096.f && zoomScale(40.f, 50) == 32.f,
               "zoom: 4% a click, within the classic limits");
        // mm_wheel: a click toward you zooms out, away from you in (as the classic mini map)
        expect(wheelScale(128.f, 1.f) < 128.f && wheelScale(128.f, -1.f) > 128.f && wheelScale(128.f, 0.f) == 128.f, "mm_wheel: toward you, out");
        // mm_pan: a drag looks around: you and the ground move the other way, people stay where they are on the ground
        {
            Inputs in;
            in.region = true;
            in.size   = { kSizeDp, kSizeDp };
            in.pxPerM = 1.f;
            in.panM   = { 20.f, 0.f }; // looking 20 m east
            PersonIn p;
            p.id      = "a";
            p.offsetM = { 20.f, 0.f };
            in.people.push_back(p);
            const Composed out = compose(in);
            const ssmap::Marker& you = out.scene.markers.back();
            expect(you.kind == ssmap::Kind::Arrow && std::fabs(you.at.x - (kSizeDp * .5f - 20.f)) < .01f, "mm_pan: you 20 dp left of the centre");
            expect(!out.hits.empty() && std::fabs(out.hits[0].at.x - kSizeDp * .5f) < .01f && out.hits[0].distM == 20.f,
                   "mm_pan: the person 20 m east at the centre, still 20 m from you");
            const V2 back = fromMap({ kSizeDp * .5f, kSizeDp * .5f }, 0.f, false, 1.f, { kSizeDp * .5f, kSizeDp * .5f }, in.panM);
            expect(back.x == 20.f && back.y == 0.f, "mm_pan: the centre's spot is 20 m east of you");
        }
        // mm_edge: a press within 10 dp of its edge moves the mini map, inside it pans
        expect(onEdge({ 4.f, 100.f }, { kSizeDp, kSizeDp }, false) && !onEdge({ 40.f, 100.f }, { kSizeDp, kSizeDp }, false), "mm_edge: square");
        expect(onEdge({ 30.f, 30.f }, { kSizeDp, kSizeDp }, true) && !onEdge({ 108.f, 20.f }, { kSizeDp, kSizeDp }, true), "mm_edge: round, its corner outside");
        // mm_pan_back: held for 4 s after the last move, then back to you over 0.4 s
        // looking around stays until you move (owner, 2026-12-15: it came back after 4 s), then glides back
        expect(!panReturns(1.5f) && panReturns(2.5f), "mm_pan_returns: once you move 2 m");
        expect(panBack({ 10.f, 0.f }, -1.0).x == 10.f && panBack({ 10.f, 0.f }, 60.0).x == 0.f && panBack({ 10.f, 0.f }, .2).x == 5.f,
               "mm_pan_back: held until it returns, then over 0.4 s");
        // mm_corner: a press within 16 dp of a corner resizes it (any corner)
        expect(cornerAt({ 4.f, 4.f }, 216.f) == 1 && cornerAt({ 210.f, 6.f }, 216.f) == 2 && cornerAt({ 205.f, 205.f }, 216.f) == 3 &&
               cornerAt({ 3.f, 212.f }, 216.f) == 4 && cornerAt({ 108.f, 2.f }, 216.f) == 0 && cornerAt({ 100.f, 100.f }, 216.f) == 0, "mm_corner");
        // mm_resize: it stays square, the far corner stays put, between the smallest and the largest
        {
            V2    at;
            float size = 0.f;
            resized({ 100.f, 50.f }, 216.f, 3, { 20.f, 40.f }, at, size);
            expect(size == 246.f && at.x == 100.f && at.y == 50.f, "mm_resize: bottom right grows, the top left stays");
            resized({ 100.f, 50.f }, 216.f, 1, { -30.f, -10.f }, at, size);
            expect(size == 236.f && at.x == 80.f && at.y == 30.f, "mm_resize: top left grows, the bottom right stays");
            resized({ 100.f, 50.f }, 216.f, 2, { 10.f, -10.f }, at, size);
            expect(size == 226.f && at.x == 100.f && at.y == 40.f, "mm_resize: top right");
            resized({ 100.f, 50.f }, 216.f, 4, { 10.f, -10.f }, at, size);
            expect(size == 206.f && at.x == 110.f && at.y == 50.f, "mm_resize: bottom left shrinks");
            resized({ 100.f, 50.f }, 216.f, 3, { -500.f, -500.f }, at, size);
            expect(size == kMinSizeDp, "mm_resize: no smaller than the smallest");
            resized({ 100.f, 50.f }, 216.f, 3, { 900.f, 900.f }, at, size);
            expect(size == kMaxSizeDp, "mm_resize: no larger than the largest");
            expect(place(1280.f, 48.f, 0.f, 300.f).x == 12.f && place(200.f, 48.f, 0.f, 300.f).x == 0.f, "mm_place: its own size");
            expect(placeMoved(500.f, 400.f, 900.f, 900.f, 300.f).x == 200.f, "mm_moved: kept on the screen at its size");
        }
        // mm_shapes: zones, rings and the track line are drawn through the same turn and pan as the ground
        {
            Inputs in;
            in.region = true;
            in.size   = { kSizeDp, kSizeDp };
            in.pxPerM = 1.f;
            in.panM   = { 10.f, 0.f };
            Shape sh;
            sh.ptsM = { { 0.f, 0.f }, { 20.f, 20.f } };
            in.shapes.push_back(sh);
            MarkIn mk;
            mk.offsetM = { 10.f, 0.f };
            mk.name    = "Gate";
            in.marks.push_back(mk);
            const Composed out = compose(in);
            const float c = kSizeDp * .5f;
            expect(out.scene.paths.size() == 1 && std::fabs(out.scene.paths[0].pts[0].x - (c - 10.f)) < .01f &&
                       std::fabs(out.scene.paths[0].pts[1].y - (c - 20.f)) < .01f, "mm_shapes: through the pan, north up");
            bool markAt = false;
            for (const ssmap::Marker& m : out.scene.markers)
                markAt = markAt || (m.kind == ssmap::Kind::Dot && std::fabs(m.at.x - c) < .01f && std::fabs(m.at.y - c) < .01f);
            expect(markAt && out.names.size() == 1 && out.names[0].text == "Gate", "mm_marks: a dot and its name");
        }
        // mm_zone_outline: a rectangle's four corners, a circle's 64 points at its radius, a polygon as drawn
        {
            const std::vector<V2> r = zoneOutlineM(0, { { 0.f, 0.f }, { 4.f, 2.f } });
            expect(r.size() == 4 && r[1].x == 4.f && r[1].y == 0.f && r[3].x == 0.f && r[3].y == 2.f, "mm_zone_outline: rectangle");
            const std::vector<V2> c = zoneOutlineM(1, { { 1.f, 1.f }, { 4.f, 5.f } });
            expect(c.size() == 64 && std::fabs(std::hypot(c[7].x - 1.f, c[7].y - 1.f) - 5.f) < .001f, "mm_zone_outline: circle");
            expect(zoneOutlineM(2, { { 0.f, 0.f }, { 1.f, 0.f }, { 0.f, 1.f } }).size() == 3, "mm_zone_outline: polygon");
            expect(closesPolygon({ { 10.f, 10.f }, { 50.f, 10.f }, { 50.f, 50.f } }, { 14.f, 12.f }) &&
                       !closesPolygon({ { 10.f, 10.f }, { 50.f, 10.f } }, { 10.f, 10.f }) &&
                       !closesPolygon({ { 10.f, 10.f }, { 50.f, 10.f }, { 50.f, 50.f } }, { 30.f, 30.f }), "mm_zone_close");
        }
        // mm_layer_size: the objects' and parcels' picture, as the classic map sizes it
        expect(layerImageSize(305.f) == 256 && layerImageSize(2000.f) == 512 && layerImageSize(10.f) == 64, "mm_layer_size");
        // mm_layer_anchor: the objects' and parcels' pictures stay where they were drawn while the map moves a little (their
        // redraws then change only what is in them: a new place showed for a frame with the old picture, owner's clip
        // 2026-12-15), and still cover the map's corners
        expect(!layerReanchor(15.f, 100.f) && layerReanchor(25.f, 100.f), "mm_layer_anchor: re-drawn around the map's centre past a fifth of its diagonal");
        expect(kLayerMargin * .5f - kLayerSlack >= .5f, "mm_layer_anchor: the picture still covers the map's corners");
        // mm_moved: dragged, it keeps its place from the screen's left edge and its top, on the screen
        {
            float left = 0.f, top = 0.f;
            movedTo({ 600.f, 300.f }, left, top);
            expect(left == 600.f && top == 300.f, "mm_moved: kept from the left edge and the top");
            const V2 back = placeMoved(1280.f, 720.f, left, top);
            expect(back.x == 600.f && back.y == 300.f, "mm_moved: back where it was put");
            const V2 narrow = placeMoved(500.f, 400.f, left, top);
            expect(narrow.x == 500.f - kSizeDp && narrow.y == 400.f - kSizeDp, "mm_moved: kept on a smaller screen");
        }
        Inputs none;
        expect(compose(none).scene.empty(), "mm_no_region_draws_nothing: no region, nothing drawn");
        Inputs in;
        in.region = true;
        in.size = { 216, 216 };
        in.pxPerM = 1.f;
        in.people.push_back({ "a", { 10, 0 }, 0.f, false, {} });
        in.people.push_back({ "b", { -10, 0 }, -30.f, false, {} });
        in.people.push_back({ "f", { 900, 0 }, 0.f, true, {} });
        in.people.push_back({ "s", { 900, 50 }, 0.f, false, {} });
        const Composed out = compose(in);
        int dots = 0, rings = 0, arrows = 0, cones = 0;
        for (const auto& m : out.scene.markers)
        {
            dots += m.kind == ssmap::Kind::Dot;
            rings += m.kind == ssmap::Kind::Ring;
            arrows += m.kind == ssmap::Kind::Arrow;
            cones += m.kind == ssmap::Kind::Cone;
        }
        expect(dots == 2 && rings == 1 && arrows == 1 && cones == 1,
               "a level person is a dot, one far below a ring, a friend out of range a dot on the rim; a stranger out of range is not drawn; you are the arrow and cone");
        expect(out.hits.size() == 3, "three people can be pointed at (the rim friend too)");
    }
    {
        using namespace ssmm;
        const auto rows = menuRows();
        std::string top;
        for (const auto& r : rows)
            top += (r.head ? "[" + r.label + "]" : r.label) + (r.sub.empty() ? "" : ">") + (r.keys.empty() ? "" : "(" + r.keys + ")") + ";";
        expect(top == "[This spot];About this land;Copy link to this spot;Add a mark here;Draw a zone>;Zoom>;Turn>;Show>;Look>;Region map>;"
                      "Open the world map(Ctrl M);Hide the mini map(Ctrl Shift M);",
               "mm_menu_rows: the spot's actions, the five settings groups, the two keys (board 46b), got " + top);
        const MenuItem* show = nullptr;
        for (const auto& r : rows)
            if (r.label == "Show")
                show = &r;
        std::string shown;
        for (const auto& r : show ? show->sub : std::vector<MenuItem>{})
            shown += (r.lineAbove ? "|" : "") + r.label + ";";
        expect(shown == "People;Objects;Chat ranges;|Parcel lines;Land for sale;Who may enter;|Marks;Zones;Pointer coordinates;Line to what you track;",
               "Show's rows in three groups, got " + shown);
        const V2 at = place(1280.f, 48.f, 0.f), docked = place(1280.f, 48.f, 404.f);
        expect(at.x == 12.f && at.y == 60.f && docked.x == 416.f, "mm_place: 216 dp, 12 under the bar at the left, right of a left panel");
        expect(place(200.f, 48.f, 0.f).x == 0.f && place(500.f, 48.f, 404.f).x == 500.f - kSizeDp, "a window narrower than the map: it stays on the screen");
        for (bool turn : { false, true })
        {
            const V2 off{ 37.f, -12.5f }, c{ 108.f, 108.f };
            const V2 at   = toMap(off, 1.1f, turn, .5f, c);
            const V2 back = fromMap(at, 1.1f, turn, .5f, c);
            expect(std::fabs(back.x - off.x) < .01f && std::fabs(back.y - off.y) < .01f, "mm_from_map: a spot on the map back to meters");
        }
    }
    {
        using namespace sswm;
        // wm_zoom_keeps_point: the spot under the pointer stays under it
        const View v{ { 256000.0, 256000.0 }, 64.f };
        const P2   at{ 120.f, -80.f };
        const D2   before = spotAt(v, at);
        const View z      = zoom(v, 3, at);
        const D2   after  = spotAt(z, at);
        expect(z.pxPerRegion > v.pxPerRegion && std::fabs(before.x - after.x) < .01 && std::fabs(before.y - after.y) < .01,
               "wm_zoom_keeps_point");
        expect(zoom(v, 100, at).pxPerRegion == kMaxPx && zoom(v, -100, at).pxPerRegion == kMinPx, "zoom stays 16..512 px a region");
        // wm_glide: a pick glides the map there (owner, 2026-12-15): eased, from at most `reach` short of it
        {
            const D2 from{ 0.0, 0.0 }, to{ 1000.0, 0.0 };
            const D2 close = glideFrom(from, to, 2000.0), away = glideFrom(from, { 100000.0, 0.0 }, 2000.0);
            expect(close.x == 0.0 && close.y == 0.0, "wm_glide: a near pick glides from where the map is");
            expect(std::fabs(away.x - 98000.0) < .01 && away.y == 0.0, "wm_glide: a far one from `reach` short of it (no tiles loaded on the way)");
            expect(glideAt(from, to, 0.0).x == 0.0 && glideAt(from, to, 1.0).x == 1000.0 && glideAt(from, to, 2.0).x == 1000.0,
                   "wm_glide: starts where it was, ends on it");
            expect(glideAt(from, to, .5).x > 500.0, "wm_glide: eases out (more than half way at half time)");
        }
        // the mipmap levels as the map server's (LLWorldMipmap::scaleToLevel)
        expect(mipLevel(512.f) == 1 && mipLevel(256.f) == 1 && mipLevel(128.f) == 2 && mipLevel(16.f) == 5 && mipLevel(1.f) == 8,
               "mipLevel follows the map server's levels");
        // wm_tile_budget: far out, it steps to coarser tiles
        const auto far = tiles({ { 256000.0, 256000.0 }, 16.f }, { 1000.f, 600.f });
        expect(!far.empty() && far.size() <= 48 && far.front().level > mipLevel(16.f) - 1 && far.front().level >= 2,
               "wm_tile_budget: <= 48 tiles at 16 px a region");
        const auto near = tiles({ { 256000.0, 256000.0 }, 256.f }, { 1000.f, 600.f });
        bool       covers = !near.empty();
        for (const TileRef& t : near)
            covers = covers && t.level == 1 && t.size.x == 256.f && t.gx % 1 == 0;
        expect(covers && near.size() >= 12, "close in: level 1 tiles a region each");
        // wm_query_text: trimmed, at least 2 characters, sent 250 ms after the last key
        {
            std::string q;
            expect(!querySend("  m ", 0.0, 1.0, q), "wm_query_text: one character waits");
            expect(!querySend(" moon ", 1.0, 1.2, q), "wm_query_text: 200 ms after typing waits");
            expect(querySend(" moon ", 1.0, 1.25, q) && q == "moon", "wm_query_text: 250 ms after, trimmed");
            expect(nameMatches("Moon Harbor", "harb") && !nameMatches("Moonfall", "harb") && nameMatches("x", ""), "wm_name_matches");
        }
        // wm_groups: regions, then places, lettered
        std::vector<Result> mixed = { { Result::Place, "Tower Loft", "Starfall Isle", {} }, { Result::Region, "Starfall Isle", "", {} },
                                      { Result::Place, "Dock", "Bay", {} } };
        const auto g = group(mixed);
        expect(g.size() == 3 && g[0].kind == Result::Region && g[0].letter == 'R' && g[1].letter == 'P' && g[1].name == "Tower Loft" &&
                   g[2].name == "Dock",
               "wm_groups: Regions first then Places, in their order, lettered");
        expect(regionSub("Moderate", 4) == "Moderate \xc2\xb7 4 people" && regionSub("General", 1) == "General \xc2\xb7 1 person" &&
                   regionSub("Adult", 0) == "Adult",
               "a region's line: rating and people");
        // wm_stale_reply_ignored
        expect(newer(5, 5) && !newer(4, 5) && newer(0, 0xffffffffu), "wm_stale_reply_ignored: only the latest query's reply");
        // wm_card_coords
        expect(cardCoords(142.4f, 87.6f, 24.2f, "Moderate") == "Moderate \xc2\xb7 142, 88, 24", "wm_card_coords");
        // wm_stand_in_levels: coarser levels coarsest first, then one finer; wm_tiles_at: a level's tiles on its span
        // (every finer one too, finest on top: a zoom far out from close in had only the close tiles, the map went blank and
        // the wheel seemed to do nothing until the far ones came: owner, 2026-12-15)
        expect(standInLevels(3) == std::vector<int>({ 8, 7, 6, 5, 4, 2, 1 }) && standInLevels(1).front() == 8 && standInLevels(1).back() == 2 &&
                   standInLevels(8) == std::vector<int>({ 7, 6, 5, 4, 3, 2, 1 }),
               "wm_stand_in_levels: coarser levels, coarsest first, then the finer ones, finest last");
        {
            View v; v.centre = { 1000.5 * kRegionM, 1000.5 * kRegionM }; v.pxPerRegion = 64.f;
            const auto t2 = tilesAt(v, { 640.f, 480.f }, 2);
            expect(!t2.empty() && std::all_of(t2.begin(), t2.end(), [](const TileRef& t) { return t.gx % 2 == 0 && t.gy % 2 == 0 && t.size.x == 128.f; }),
                   "wm_tiles_at: a level's tiles start on its span and cover it");
        }
        const auto rows = friendRows({ { "b", "zed", true, "Bay", false }, { "a", "Ada", true, "Starfall Isle", true },
                                       { "c", "Cy", false, "", false } });
        expect(rows.size() == 3 && rows[0].name == "Ada" && rows[0].sub == "Starfall Isle, where you are" && rows[1].name == "Cy" &&
                   rows[1].sub.empty() && rows[2].sub == "Bay",
               "wm_friend_rows: every friend who shares, at once, by name (the region once it is known)");
    }
    {
        using namespace sswm;
        // fl_revoked_drops / fl_stale_expires: where friends are, kept only while it may be shown and is fresh
        std::map<std::string, Seen> seen = { { "a", { { 1.0, 2.0 }, 100.0 } }, { "b", { { 3.0, 4.0 }, 10.0 } }, { "c", { {}, 100.0 } } };
        keepOnly(seen, { "a", "b" });
        expect(seen.size() == 2 && !seen.count("c"), "fl_revoked_drops: a friend who stops sharing (or goes offline) drops");
        expire(seen, 101.0);
        expect(seen.size() == 1 && seen.count("a"), "fl_stale_expires: 90 s without a reply drops");
        // fl_due: each friend asked every 30 s, at most 20 asks at once
        std::vector<std::string> many;
        for (int i = 0; i < 30; ++i)
            many.push_back("f" + std::to_string(i));
        std::map<std::string, double> asked = { { "f0", 95.0 } };
        const auto now1 = due(many, asked, 100.0);
        expect(now1.size() == 20 && std::find(now1.begin(), now1.end(), "f0") == now1.end(), "fl_due: 20 at most, not one asked 5 s ago");
        asked["f1"] = 60.0;
        const auto now2 = due({ "f1" }, asked, 100.0);
        expect(now2.size() == 1, "fl_due: asked 40 s ago, asked again");
    }
    {
        using namespace sswm;
        // wm_card_buttons: Teleport (filled) and Show the way for all; a place adds the star; More by kind
        const Card f = card(Pick::Friend), p = card(Pick::Place), sp = card(Pick::Spot), lm = card(Pick::Landmark);
        expect(f.buttons == std::vector<std::string>{ "Teleport", "Show the way" } && !f.star, "wm_card_buttons: a friend");
        expect(f.more == std::vector<std::string>{ "Copy link", "Profile", "Send message" }, "wm_card_buttons: a friend's More");
        expect(p.star && p.more == std::vector<std::string>{ "Copy link", "About this place" }, "wm_card_buttons: a place has the star");
        expect(!sp.star && sp.more == std::vector<std::string>{ "Copy link", "About this land" }, "wm_card_buttons: a spot");
        expect(!lm.star && lm.buttons == f.buttons, "wm_card_buttons: a landmark");
        // wm_chips: the chips and More's rows are the classic map's settings
        const auto c = chips(), m = moreChips();
        expect(c.size() == 3 && c[0].label == "People" && c[0].setting == "MapShowPeople" && c[1].label == "Events" &&
                   c[1].setting == "MapShowEvents" && c[2].label == "Land for sale" && c[2].setting == "MapShowLandForSale",
               "wm_chips: People, Events, Land for sale");
        expect(m.size() == 3 && m[0].label == "Infohubs" && m[0].setting == "MapShowInfohubs" && m[1].label == "Moderate events" &&
                   m[1].setting == "ShowMatureEvents" && m[2].label == "Adult events" && m[2].setting == "ShowAdultEvents",
               "wm_chips: More holds infohubs and events by rating");
        // wm_initials: the first letters of the first two words (one word: its first letter)
        expect(initials("Ada Brightwater") == "AB" && initials("lumos") == "L" && initials("  Wren  van Halloway") == "WV" && initials("").empty(),
               "wm_initials");
        expect(initials("\xc3\x89lise Moreau") == "\xc3\x89M", "wm_initials: a letter of two bytes stays whole");
        // wm_names: region names from 64 px a region
        expect(!namesShown(63.f) && namesShown(64.f), "wm_names: names from 64 px a region");
        // wm_to_view: a spot's pixel is the inverse of spotAt
        View v{ { 1000.0 * 256.0, 1000.0 * 256.0 }, 92.f };
        const P2 at = toView(v, spotAt(v, { 40.f, -25.f }));
        expect(std::fabs(at.x - 40.f) < 0.01f && std::fabs(at.y + 25.f) < 0.01f, "wm_to_view: the inverse of spotAt");
    }
    if (gFailures)
        return 1;
    std::printf("newui map tests pass\n");
    return 0;
}
