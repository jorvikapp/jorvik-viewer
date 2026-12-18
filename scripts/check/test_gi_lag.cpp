// Fixture for THE LATE GI (RenderVKGILatencyFrame; scripts/check/checks/gi_lag_edge.py, gi_lag_mover.py): BASE's own
// deferGiFetchLag with everything it calls (glslc -E of each pass-7 variant that compiles it; cut, turned into C++)
// over a stand-in of last frame's GI image (depth in alpha, the texel's coordinates and plane in rgb), its normal
// guide, the motion target and the radiance cache. The shader's own g_gi_lag_src names the rung it took:
// 0 last frame's taps / ring, 1 the reveal march, 2 a cache cell, 3 nothing (the probes), 4 a mover's stand-in.
//
// edge   (#1561 GI_LAG_EDGE) a scene of planes seen by last frame's camera and this frame's: a yaw turn onto a floor and
//        onto a wall, a zoom out, a dolly back and a slow turn (< 1.5 GI texels / frame) -- a pixel this frame brings in
//        at the screen's edge, OFF last frame's screen, takes a texel of its own plane inside last frame's screen near
//        its edge through the march (1), the outermost and the innermost such pixel; a plane hidden at last frame's
//        edge by an occluder takes none (3); and the on-screen march keeps its 1.5-texel minimum.
// mover  (GI_LAG_MOVER) one receiver, the taps / ring around its last-frame point built texel by texel: a strict tap
//        is taken by a static receiver and a mover alike (0); a static disocclusion takes the cache (2); a mover's
//        self-disocclusion takes its own nearby texel (4) from the taps or the ring; a mover over the background, or
//        over another face only, takes the probes (3) -- never a cache cell; a STANDING avatar (skinned class, no
//        measured motion) keeps the static ladder (2).
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

// ---- the shader's inputs ----
static const int kViewCount = 1;
static const uvec3 gl_WorkGroupID(0u);
struct GiInfo { uvec4 xcfg, cfg, sph_n, stat5, stat6, stat7; vec4 prm4, prm7; };
struct ViewInfo { mat4 taa_prev_vp, taa_cur_vp; };
struct FrameInfo { ViewInfo views[1]; vec4 cam_origin, taa_params, taa_jitter; };
struct DrawView { vec4 u_cam_time; };
struct LightInfo { vec4 cam_fwd, cam_pos; };
struct DrawPush { uint width, height; };
static GiInfo gi;
static FrameInfo ssr;
static DrawView draw_view_main[1];
static LightInfo linfo;
static DrawPush g_draw_push;
static vec2 g_frag_xy;
static uint g_gi_lag_src = 0u;
// BASE's cooperative 8x8 staging of the late GI (clean_deferred_light.comp, shared memory + per-invocation flags):
// the fixture runs one pixel at a time, so staging and the precomputed reprojection stay off and the
// per-pixel path is what is tested.
static ivec4 s_giSgBnd[8];
static vec4  s_giC[64];
static uvec2 s_giVG[64];
static ivec2 g_gi_smin = ivec2(0);
static bool  g_gi_staged = false;
static bool  g_gi_lag_precomp = false;
static vec2  g_gi_lag_puv = vec2(-1.0f);
static float g_gi_lag_pz = 0.0f;
static bool  g_gi_lag_mover = false;
static vec4  g_gi_lag_c0 = vec4(0.0f);

struct Image
{
    int w = 0, h = 0;
    std::vector<vec4> l0, l1;   // layer 0: rgb + view depth in alpha; layer 1: sky visibility in r
};
static Image uGiIn, uGiOut;
static std::vector<vec3> g_normals;   // the texels' normals (the GEOM guide), by texel index
static ivec3 imageSize(const Image& im) { return ivec3(im.w, im.h, 2); }
static vec4 imageLoad(const Image& im, ivec3 p)
{
    const size_t i = size_t(p.y) * size_t(im.w) + size_t(p.x);
    return p.z == 0 ? im.l0[i] : im.l1[i];
}
static uint deferGiGuideY(ivec2 q, int) { return uint(q.y * uGiOut.w + q.x); }   // (the texel's index)
static vec3 pdnUnpackN(uint v) { return g_normals[v]; }

struct MotionTarget {} uReuseMotion;
static vec4 g_motion(0.0f);
static vec4 texelFetch(const MotionTarget&, ivec3, int) { return g_motion; }

static bool g_cache_cell = false;
static uint giCacheSlots() { return g_cache_cell ? 1024u : 0u; }
static int giCellLevel(vec3, vec3, float& edge) { edge = 0.25f; return 0; }
static uint giCellAxis(vec3) { return 2u; }
static uint giCellBucket(vec3, uint) { return 0u; }
static uint giCellKeyQ(ivec3, int, uint) { return 1u; }
static uint giCacheFind(uint key) { return key; }
static bool giCacheReadLag(uint, vec3& E) { E = vec3(7.0f); return g_cache_cell; }

#include FN_FILE

static int fails = 0;
#define FAIL(...) do { std::printf(__VA_ARGS__); std::printf("\n"); ++fails; } while (0)

static const uint F_FINAL_IN = 2u, F_CACHE = 16u, F_UPS_NORMAL = 1048576u;

static void resetInputs(int w, int h)
{
    gi = GiInfo();
    gi.cfg = uvec4(F_UPS_NORMAL, 0u, 0u, 0u);   // (not FINAL_IN: the trace's output image; normals on)
    gi.prm4 = vec4(0.0f, 0.0f, 0.0f, 2.0f);       // (bit 1: RenderVKGILagRevealSearch on; bit 0: GEOM parity 0)
    ssr = FrameInfo();
    linfo = LightInfo();
    draw_view_main[0].u_cam_time = vec4(0.0f);
    g_draw_push = DrawPush{uint(w), uint(h)};
    g_motion = vec4(0.0f);
    g_cache_cell = false;
    for (Image* im : {&uGiIn, &uGiOut})
    {
        im->w = w;
        im->h = h;
        im->l0.assign(size_t(w) * h, vec4(0.0f));
        im->l1.assign(size_t(w) * h, vec4(1.0f));
    }
    g_normals.assign(size_t(w) * h, vec3(0.0f, 0.0f, 1.0f));
}

static void setTexel(ivec2 q, vec3 rgb, float depth, vec3 n)
{
    const size_t i = size_t(q.y) * uGiOut.w + q.x;
    uGiOut.l0[i] = uGiIn.l0[i] = vec4(rgb, depth);
    g_normals[i] = n;
}

// ---------------------------------------------------------------------------------------------------------------
// edge: a pinhole camera -- clip = (x / tan(fx/2), y / tan(fy/2), -, w = view depth), uv = clip.xy / w * 0.5 + 0.5
struct Cam
{
    vec3 c, f, r, u;
    float tx, ty;
    Cam(vec3 pos, float yaw_deg, float pitch_deg, float fovy_deg, float aspect)
    {
        const float y = radians(yaw_deg), p = radians(pitch_deg);
        c = pos;
        f = vec3(cos(p) * cos(y), cos(p) * sin(y), sin(p));
        r = normalize(cross(f, vec3(0.0f, 0.0f, 1.0f)));
        u = cross(r, f);
        ty = tan(radians(fovy_deg) * 0.5f);
        tx = ty * aspect;
    }
    mat4 vp() const   // (camera-relative to ssr.cam_origin = 0)
    {
        const vec3 rx = r / tx, uy = u / ty;
        mat4 m(0.0f);
        // column-major: m[col][row]; rows: x = rx.(P - c), y = uy.(P - c), z = f.(P - c), w = f.(P - c)
        for (int k = 0; k < 3; ++k)
        {
            m[k][0] = rx[k];
            m[k][1] = uy[k];
            m[k][2] = f[k];
            m[k][3] = f[k];
        }
        m[3][0] = -dot(rx, c);
        m[3][1] = -dot(uy, c);
        m[3][2] = -dot(f, c);
        m[3][3] = -dot(f, c);
        return m;
    }
    bool uv(vec3 P, vec2& out, float& w) const
    {
        const vec3 d = P - c;
        w = dot(d, f);
        if (!(w > 1e-4f)) return false;
        out = vec2(dot(d, r) / tx / w * 0.5f + 0.5f, dot(d, u) / ty / w * 0.5f + 0.5f);
        return true;
    }
    vec3 ray(vec2 uv) const
    {
        return normalize(f + r * ((2.0f * uv.x - 1.0f) * tx) + u * ((2.0f * uv.y - 1.0f) * ty));
    }
};
struct Plane { vec3 p0, n; std::function<bool(vec3)> bound; };

// the nearest plane along the camera's ray through uv: (view depth, plane index) or (0, -1)
static std::pair<float, int> hitPlanes(const Cam& cam, vec2 uv, const std::vector<Plane>& planes, vec3* where = nullptr)
{
    const vec3 d = cam.ray(uv);
    float best = -1.0f;
    int bi = -1;
    for (size_t i = 0; i < planes.size(); ++i)
    {
        const float dn = dot(d, planes[i].n);
        if (std::fabs(dn) < 1e-9f) continue;
        const float t = dot(planes[i].p0 - cam.c, planes[i].n) / dn;
        if (t <= 1e-4f) continue;
        const vec3 P = cam.c + d * t;
        if (planes[i].bound && !planes[i].bound(P)) continue;
        if (bi < 0 || t < best) { best = t; bi = int(i); if (where) *where = P; }
    }
    if (bi < 0) return {0.0f, -1};
    return {dot(d * best, cam.f), bi};
}

static const int EW = 480, EH = 270;

static void bakeLastFrame(const Cam& prev, const std::vector<Plane>& planes)
{
    resetInputs(EW, EH);
    for (int y = 0; y < EH; ++y)
        for (int x = 0; x < EW; ++x)
        {
            const auto h = hitPlanes(prev, vec2((x + 0.5f) / EW, (y + 0.5f) / EH), planes);
            setTexel(ivec2(x, y), vec3(float(x), float(y), float(h.second)), h.first,
                     h.second >= 0 ? planes[h.second].n : vec3(0.0f, 0.0f, 1.0f));
        }
}

// this frame's pixels on `plane` that lay off last frame's screen, scanning inward from `side`: the outermost and the
// innermost the scan finds
static std::vector<vec3> edgePixels(const Cam& cur, const Cam& prev, const std::vector<Plane>& planes, int plane,
                                    const std::string& side)
{
    std::vector<vec3> found;
    for (int i = 0; i < 400; ++i)
    {
        const float s = (i + 0.5f) / 400.0f;
        for (float j : {0.25f, 0.5f, 0.75f})
        {
            const vec2 uv = side == "right" ? vec2(1.0f - s * 0.5f, j) : side == "left" ? vec2(s * 0.5f, j)
                          : side == "top" ? vec2(j, 1.0f - s * 0.5f) : vec2(j, s * 0.5f);
            vec3 P;
            if (hitPlanes(cur, uv, planes, &P).second != plane) continue;
            vec2 puv;
            float pw;
            if (!prev.uv(P, puv, pw)) continue;
            if (puv.x >= 0.0f && puv.x <= 1.0f && puv.y >= 0.0f && puv.y <= 1.0f) continue;
            if (found.size() < 2) found.push_back(P); else found[1] = P;
        }
    }
    return found;
}

static void edgeCase(const char* name, const Cam& prev, const Cam& cur, const std::vector<Plane>& planes, int plane,
                     const std::string& side, bool want)
{
    bakeLastFrame(prev, planes);
    ssr.views[0].taa_prev_vp = prev.vp();
    ssr.views[0].taa_cur_vp = cur.vp();
    const auto px = edgePixels(cur, prev, planes, plane, side);
    if (px.empty()) { FAIL("edge: %s -- no off-screen pixel in the scene setup", name); return; }
    const char* which[2] = {"outermost", "innermost"};
    for (size_t k = 0; k < px.size(); ++k)
    {
        bool ok = false;
        float sky = 0.0f;
        const vec3 c = deferGiFetchLag(px[k], planes[plane].n, ok, sky);
        if (!want)
        {
            if (g_gi_lag_src == 1u) FAIL("edge: %s, %s pixel -- the march took texel (%g, %g) of plane %g, off its plane",
                                         name, which[k], c.x, c.y, c.z);
            continue;
        }
        if (g_gi_lag_src != 1u || !ok) { FAIL("edge: %s, %s pixel -- took rung %u (want the march, 1)", name, which[k],
                                              g_gi_lag_src); continue; }
        if (int(c.z) != plane) { FAIL("edge: %s, %s pixel -- the march took a texel of plane %g (want %d)", name,
                                      which[k], c.z, plane); continue; }
        const int qx = int(c.x), qy = int(c.y);
        const int gap = side == "left" ? qx : side == "right" ? EW - 1 - qx : side == "bottom" ? qy : EH - 1 - qy;
        if (gap > 40) FAIL("edge: %s, %s pixel -- texel (%d, %d) is %d texels inside the edge (want its neighbourhood)",
                           name, which[k], qx, qy, gap);
    }
}

static void edge()
{
    const float asp = 16.0f / 9.0f;
    const Plane floorP{vec3(0.0f), vec3(0.0f, 0.0f, 1.0f), nullptr};
    const Plane wall{vec3(20.0f, 0.0f, 0.0f), vec3(-1.0f, 0.0f, 0.0f), nullptr};
    const vec3 eye(0.0f, 0.0f, 1.7f);
    edgeCase("yaw turn onto the floor", Cam(eye, 3.0f, -25.0f, 60.0f, asp), Cam(eye, 0.0f, -25.0f, 60.0f, asp),
             {floorP}, 0, "right", true);
    edgeCase("yaw turn onto a wall", Cam(eye, -3.0f, 0.0f, 60.0f, asp), Cam(eye, 0.0f, 0.0f, 60.0f, asp),
             {wall, floorP}, 0, "left", true);
    edgeCase("zoom out", Cam(eye, 0.0f, -20.0f, 55.0f, asp), Cam(eye, 0.0f, -20.0f, 60.0f, asp),
             {wall, floorP}, 1, "bottom", true);
    // fast zoom out (Ld > 64 GI texels at the outer border): edge mode must enter [0, 1]^2 at t_enter and march inward
    edgeCase("fast zoom out (Ld > 64 texels)", Cam(eye, 0.0f, -20.0f, 45.0f, asp), Cam(eye, 0.0f, -20.0f, 65.0f, asp),
             {wall, floorP}, 1, "bottom", true);
    // extreme corner zoom out (Ld > 130 GI texels, off both bottom and right): must land right inside the nearest edge
    {
        const Cam p(eye, 0.0f, -20.0f, 35.0f, asp), c(eye, 0.0f, -20.0f, 65.0f, asp);
        bakeLastFrame(p, {wall, floorP});
        ssr.views[0].taa_prev_vp = p.vp();
        ssr.views[0].taa_cur_vp = c.vp();
        vec3 P;
        hitPlanes(c, vec2(0.95f, 0.05f), {wall, floorP}, &P);
        bool ok = false;
        float sky = 0.0f;
        const vec3 col = deferGiFetchLag(P, floorP.n, ok, sky);
        const int qx = int(col.x), qy = int(col.y);
        const int gap = std::min(std::min(qx, EW - 1 - qx), std::min(qy, EH - 1 - qy));
        if (g_gi_lag_src != 1u || !ok || int(col.z) != 1 || gap > 4)
            FAIL("edge: extreme corner zoom out -> rung %u, ok %d, plane %g, gap %d (want 1, 1, 1, <=4)",
                 g_gi_lag_src, int(ok), col.z, gap);
    }
    edgeCase("dolly back", Cam(eye, 0.0f, -20.0f, 60.0f, asp), Cam(vec3(-0.2f, 0.0f, 1.7f), 0.0f, -20.0f, 60.0f, asp),
             {wall, floorP}, 1, "bottom", true);
    edgeCase("slow turn (< 1.5 GI texels / frame)", Cam(eye, 0.15f, -25.0f, 60.0f, asp),
             Cam(eye, 0.0f, -25.0f, 60.0f, asp), {floorP}, 0, "right", true);
    // an occluder panel 1.5 m from the eye over last frame's right fifth (ending at its edge) hides the floor there
    const Cam prev(eye, 3.0f, -25.0f, 60.0f, asp);
    const Plane panel{eye + prev.f * 1.5f, -prev.f, [prev](vec3 P) {
        vec2 uv; float w;
        return prev.uv(P, uv, w) && uv.x > 0.8f && uv.x <= 1.0f; }};
    edgeCase("the plane hidden at last frame's edge", prev, Cam(eye, 0.0f, -25.0f, 60.0f, asp), {panel, floorP}, 1,
             "right", false);
    // stationary camera (Ld == 0): moving avatar uncovers a static wall behind a 24-texel occluder (outside the ring)
    {
        const Cam cam(eye, 0.0f, 0.0f, 60.0f, asp);
        const Plane avatar{eye + cam.f * 2.0f, -cam.f, [cam](vec3 P) {
            vec2 uv; float w;
            return cam.uv(P, uv, w) && std::fabs(uv.x - 0.5f) < 12.0f / EW && std::fabs(uv.y - 0.5f) < 12.0f / EH; }};
        bakeLastFrame(cam, {avatar, wall});
        ssr.views[0].taa_prev_vp = ssr.views[0].taa_cur_vp = cam.vp();
        vec3 P;
        hitPlanes(cam, vec2(0.5f, 0.5f), {wall}, &P);
        bool ok = false;
        float sky = 0.0f;
        const vec3 c = deferGiFetchLag(P, wall.n, ok, sky);
        if (g_gi_lag_src != 1u || !ok || int(c.z) != 1)
            FAIL("edge: stationary camera moving-avatar reveal -> rung %u, ok %d, plane %g (want 1, 1, 1)",
                 g_gi_lag_src, int(ok), c.z);
    }
    // panning camera + wide horizontal occluder (camera-motion march along +/-X stays inside occluder; 8-dir finds +/-Y)
    {
        const Cam p(eye, -2.0f, 0.0f, 60.0f, asp), c(eye, 0.0f, 0.0f, 60.0f, asp);
        const Plane bar{eye + p.f * 2.0f, -p.f, [p](vec3 P) {
            vec2 uv; float w;
            return p.uv(P, uv, w) && std::fabs(uv.x - 0.5f) < 120.0f / EW && std::fabs(uv.y - 0.5f) < 10.0f / EH; }};
        bakeLastFrame(p, {bar, wall});
        ssr.views[0].taa_prev_vp = p.vp();
        ssr.views[0].taa_cur_vp = c.vp();
        vec3 P;
        hitPlanes(p, vec2(0.5f, 0.5f), {wall}, &P);
        bool ok = false;
        float sky = 0.0f;
        const vec3 col = deferGiFetchLag(P, wall.n, ok, sky);
        if (g_gi_lag_src != 1u || !ok || int(col.z) != 1)
            FAIL("edge: off-axis occluder reveal -> rung %u, ok %d, plane %g (want 1, 1, 1)",
                 g_gi_lag_src, int(ok), col.z);
    }
    // curved/tilted surface entering at the screen edge with no cache cell: plane march misses (normal < 0.9),
    // relaxed clamped-edge fallback recovers the adjacent same-facing border texel (4) instead of unoccluded sky (3)
    {
        const Cam p(eye, -2.0f, 0.0f, 60.0f, asp), c(eye, 0.0f, 0.0f, 60.0f, asp);
        bakeLastFrame(p, {wall});
        ssr.views[0].taa_prev_vp = p.vp();
        ssr.views[0].taa_cur_vp = c.vp();
        const auto px = edgePixels(c, p, {wall}, 0, "left");
        if (px.empty()) FAIL("edge: curved edge fallback has no off-screen pixel");
        else
        {
            // tilt receiver normal 30 deg from the wall (cos ~0.866: < 0.9 so plane march rejects, >= 0.75 so relaxed takes)
            const vec3 Ntilt = normalize(vec3(-0.8660254f, 0.5f, 0.0f));
            bool ok = false;
            float sky = 0.0f;
            deferGiFetchLag(px.back(), Ntilt, ok, sky);
            if (g_gi_lag_src != 4u || !ok)
                FAIL("edge: curved edge hard-miss fallback -> rung %u, ok %d (want 4, 1)", g_gi_lag_src, int(ok));
        }
    }
    // the ON-screen march keeps its 1.5-texel minimum (the ring covers smaller steps there)
    {
        const Cam p(eye, 0.15f, -25.0f, 60.0f, asp), c(eye, 0.0f, -25.0f, 60.0f, asp);
        bakeLastFrame(p, {floorP});
        ssr.views[0].taa_prev_vp = p.vp();
        ssr.views[0].taa_cur_vp = c.vp();
        const auto px = edgePixels(c, p, {floorP}, 0, "right");
        if (px.empty()) FAIL("edge: the slow-turn scene has no off-screen pixel");
        else
        {
            vec2 puv; float pw;
            p.uv(px.back(), puv, pw);
            const vec4 c0 = ssr.views[0].taa_prev_vp * vec4(px.back() - vec3(ssr.cam_origin), 1.0f);   // (the caller's previous-frame clip position, as deferGiFetchLag passes it)
            const ivec2 q = deferGiLagRevealMarch(px.back(), floorP.n, puv, c0, ivec2(EW, EH), false, true, 0, false);
            if (q.x >= 0) FAIL("edge: the on-screen march ran under its 1.5-texel minimum (took (%d, %d))", q.x, q.y);
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------
// mover: one receiver; last frame's point at texel coordinates F = (10.25, 10.25) + 0.5 of a 64 x 64 image
static const int MW = 64, MH = 64;
struct Tx { float err; float cosn; };   // depth error in tolerance units, cosine to the receiver's normal
static const Tx BG{40.0f, 1.0f}, ON{0.2f, 0.98f}, NEAR_{2.5f, 0.8f}, SIDE{0.5f, 0.2f};

static void moverCase(const char* name, const std::vector<Tx>& taps, const std::vector<Tx>& ring, bool moving,
                      bool skinned, uint want)
{
    resetInputs(MW, MH);
    const float pz = 10.0f, tol = std::max(pz * 0.03f, 0.05f);
    const vec3 N(0.0f, 0.0f, 1.0f);
    const auto put = [&](ivec2 q, Tx t) {
        const float s = std::sqrt(std::max(1.0f - t.cosn * t.cosn, 0.0f));
        setTexel(q, vec3(float(q.x), float(q.y), 0.0f), pz + t.err * tol, vec3(s, 0.0f, t.cosn));
    };
    for (int y = 0; y < MH; ++y)
        for (int x = 0; x < MW; ++x) put(ivec2(x, y), BG);
    const ivec2 b(10, 10);
    for (int k = 0; k < 4 && k < int(taps.size()); ++k) put(b + ivec2(k & 1, k >> 1), taps[k]);
    std::vector<ivec2> ringQ;
    for (int k = 0; k < 16; ++k)
    {
        const ivec2 o = ivec2(k & 3, k >> 2) - 1;
        if (o.x >= 0 && o.x <= 1 && o.y >= 0 && o.y <= 1) continue;
        ringQ.push_back(b + o);
    }
    for (ivec2 d : {ivec2(3, 0), ivec2(-3, 0), ivec2(0, 3), ivec2(0, -3)}) ringQ.push_back(ivec2(10, 10) + d);
    for (size_t k = 0; k < ringQ.size() && k < ring.size(); ++k) put(ringQ[k], ring[k]);
    // last frame's camera: a pinhole over the image; the receiver's camera-only point
    const Cam cam(vec3(0.0f), 0.0f, 0.0f, 60.0f, 1.0f);
    ssr.views[0].taa_prev_vp = ssr.views[0].taa_cur_vp = cam.vp();
    const vec2 puv = (vec2(10.25f, 10.25f) + 0.5f) / vec2(MW, MH);
    // a mover's camera-only point lies 6 px away (its motion vector brings it back to puv); a still one's is puv
    const vec2 camUv = moving ? puv + vec2(6.0f / MW, 0.0f) : puv;
    const vec3 d = cam.ray(camUv);
    const vec3 P = cam.c + d * (pz / dot(d, cam.f));
    ssr.taa_params = vec4(0.0f, 1.0f, 0.0f, 0.0f);   // (motion vectors on, no jitter, no reset)
    g_frag_xy = vec2(20.5f, 20.5f);
    if (skinned) g_motion = vec4(g_frag_xy / vec2(MW, MH) - puv, pz, 2.0f);   // (class 2: skinned; mv = puv)
    gi.cfg.x |= F_CACHE;
    g_cache_cell = true;   // (a world cell exists at P: only a static receiver may take it)
    bool ok = false;
    float sky = 0.0f;
    deferGiFetchLag(P, N, ok, sky);
    if (g_gi_lag_src != want) FAIL("mover: %s -> rung %u (want %u)", name, g_gi_lag_src, want);
}

static void mover()
{
    const std::vector<Tx> bg4(4, BG), bg16(16, BG);
    moverCase("strict tap, static", {ON, BG, BG, BG}, bg16, false, false, 0u);
    moverCase("strict tap, mover", {ON, BG, BG, BG}, bg16, true, true, 0u);
    moverCase("static disocclusion keeps the cache", bg4, bg16, false, false, 2u);
    moverCase("mover self-disocclusion: its own texel", {BG, BG, NEAR_, BG}, bg16, true, true, 4u);
    std::vector<Tx> ringNear = bg16;
    ringNear[11] = NEAR_;
    moverCase("mover: the ring's near texel", bg4, ringNear, true, true, 4u);
    moverCase("mover over background: probes, never the cell", bg4, bg16, true, true, 3u);
    moverCase("mover: another face is not a stand-in", std::vector<Tx>(4, SIDE), std::vector<Tx>(16, SIDE), true, true,
              3u);
    moverCase("standing avatar's reveal keeps the cache", bg4, bg16, false, true, 2u);
}

int main(int argc, char** argv)
{
    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "edge") edge();
    else if (mode == "mover") mover();
    else { std::printf("usage: t edge|mover\n"); return 2; }
    std::printf("%d failures\n", fails);
    return fails ? 1 : 0;
}
