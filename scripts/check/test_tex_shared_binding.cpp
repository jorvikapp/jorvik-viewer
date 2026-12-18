// Fixture for indra/newview/llcleantexbinding.h (texture loading phase 3: faces that share a
// texture switch to it in the same frame). Run by scripts/check/checks/tex_shared_binding.py.
#include "llcleantexbinding.h"

#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

using namespace LLCleanTexBinding;

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static void testWaiters()
{
    SlotWaiters w;
    CHECK(w.add(7, 100));
    CHECK(w.add(7, 101));
    CHECK(w.add(9, 102));
    CHECK(w.size() == 3 && w.slots() == 2);
    std::vector<uint32_t> out;
    w.take(7, out);   // the slot's first image landed: both its materials, at once
    CHECK(out.size() == 2 && out[0] == 100 && out[1] == 101);
    CHECK(w.size() == 1 && !w.has(7) && w.has(9));
    w.take(7, out);   // nothing left for it
    CHECK(out.size() == 2);
    // bounded
    SlotWaiters full;
    std::size_t added = 0;
    for (std::size_t i = 0; i < SlotWaiters::kCapacity + 10; ++i) added += full.add((uint32_t)(i % 97), (uint32_t)i) ? 1 : 0;
    CHECK(added == SlotWaiters::kCapacity);
    CHECK(full.size() == SlotWaiters::kCapacity);
}

static void testAwait()
{
    AwaitList a;
    for (uint64_t k = 1; k <= 10; ++k) CHECK(a.push(k));
    // drop the even keys, keep the odd ones; every key visited once in one walk
    std::set<uint64_t> seen;
    const std::size_t v = a.walk(100, [&](uint64_t k) { seen.insert(k); return (k % 2 == 0) ? 1 : 0; });
    CHECK(v == 10 && seen.size() == 10);
    CHECK(a.size() == 5);
    // budget stop keeps the key and resumes there
    std::vector<uint64_t> order;
    a.walk(2, [&](uint64_t k) { order.push_back(k); return 0; });
    a.walk(100, [&](uint64_t k) { order.push_back(k); return 0; });
    CHECK(order.size() == 7);   // 2, then one full lap of the 5 (no key twice in a lap)
    std::set<uint64_t> lap(order.begin() + 2, order.end());
    CHECK(lap.size() == 5);
    // a stop (2) visits nothing more
    const std::size_t s = a.walk(100, [&](uint64_t) { return 2; });
    CHECK(s == 0 && a.size() == 5);
    // bounded
    AwaitList big;
    std::size_t pushed = 0;
    for (std::size_t i = 0; i < AwaitList::kCapacity + 5; ++i) pushed += big.push(i) ? 1 : 0;
    CHECK(pushed == AwaitList::kCapacity);
}

struct World
{
    // texture -> (prio objects, other objects)
    std::vector<std::pair<std::vector<int>, std::vector<int>>> faces;
};

static void testBatches()
{
    World w;
    w.faces.resize(4);
    w.faces[1] = {{900, 901}, {1, 2, 3, 4, 5}};   // a body bake: self pieces + others
    w.faces[2] = {{}, {10, 11}};
    w.faces[3] = {{}, {}};
    FaceBatchQueue<int> q;
    CHECK(q.note(2, false));
    CHECK(q.note(1, true));    // self texture: to the front
    CHECK(q.note(2, false));   // already queued
    CHECK(q.size() == 2);
    std::vector<int> visited;
    auto collect = [&](int tex, std::vector<int>& pri, std::vector<int>& rest)
    { pri = w.faces[tex].first; rest = w.faces[tex].second; };
    auto visit = [&](int obj) { visited.push_back(obj); };
    // budget 1 object: the first batch still runs WHOLE (one texture never splits under the budget)
    auto st = q.drain(collect, visit, 1, 512, 512, [] { return true; });
    CHECK(st.textures == 1 && st.objects == 7 && st.left == 1);
    CHECK(visited.size() == 7 && visited[0] == 900 && visited[1] == 901);   // self first
    visited.clear();
    st = q.drain(collect, visit, 100, 512, 512, [] { return true; });
    CHECK(st.textures == 1 && visited.size() == 2 && q.empty());

    // per-texture cap: spill keeps the rest at the front for next frame, self first
    w.faces[3] = {{50}, {}};
    for (int i = 0; i < 10; ++i) w.faces[3].second.push_back(100 + i);
    CHECK(q.note(2, false));
    CHECK(q.note(3, false));
    visited.clear();
    st = q.drain(collect, visit, 1000, 2, 2, [] { return true; });   // texture 2 (2 objs) then 3 spills
    CHECK(st.textures == 1 && st.spilled == 1 && visited.size() == 4 && visited[2] == 50);
    visited.clear();
    st = q.drain(collect, visit, 1000, 100, 100, [] { return true; });
    CHECK(st.textures == 1 && visited.size() == 9 && q.empty());   // the remaining 9 of texture 3

    // out of time: only the first batch
    CHECK(q.note(1, false));
    CHECK(q.note(2, false));
    visited.clear();
    st = q.drain(collect, visit, 1000, 512, 512, [] { return false; });
    CHECK(st.textures == 1 && st.left == 1);
    st = q.drain(collect, visit, 1000, 512, 512, [] { return true; });
    CHECK(q.empty());

    // re-note while its batch is being visited: queued again afterwards
    FaceBatchQueue<int> r;
    CHECK(r.note(1, false));
    int renotes = 0;
    auto visit_renote = [&](int) { if (renotes++ == 0) r.note(1, false); };
    r.drain(collect, visit_renote, 1000, 512, 512, [] { return true; });
    CHECK(r.size() == 1);

    // promotion: a world batch becomes self -> front
    FaceBatchQueue<int> p;
    CHECK(p.note(2, false));
    CHECK(p.note(3, false));
    CHECK(p.note(3, true));
    visited.clear();
    p.drain(collect, visit, 0, 512, 512, [] { return true; });
    CHECK(!visited.empty() && visited[0] == 50);

    // world batches split at the small cap; a batch showing on self objects flips whole
    World w2;
    w2.faces.resize(3);
    for (int i = 0; i < 6; ++i) w2.faces[1].second.push_back(200 + i);   // world only
    w2.faces[2] = {{300}, {301, 302, 303, 304, 305}};                     // self + world
    auto collect2 = [&](int tex, std::vector<int>& pri, std::vector<int>& rest)
    { pri = w2.faces[tex].first; rest = w2.faces[tex].second; };
    FaceBatchQueue<int> c;
    CHECK(c.note(1, false));
    visited.clear();
    st = c.drain(collect2, visit, 1000, 2, 512, [] { return true; });
    CHECK(st.spilled == 1 && visited.size() == 2);   // world: 2 a frame
    FaceBatchQueue<int> d;
    CHECK(d.note(2, false));   // noted as world, but its objects include self
    visited.clear();
    st = d.drain(collect2, visit, 1000, 2, 512, [] { return true; });
    CHECK(st.textures == 1 && visited.size() == 6 && visited[0] == 300);

    // bounded
    FaceBatchQueue<int> big;
    std::size_t ok = 0;
    for (std::size_t i = 0; i < FaceBatchQueue<int>::kCapacity + 3; ++i) ok += big.note((int)i, false) ? 1 : 0;
    CHECK(ok == FaceBatchQueue<int>::kCapacity);
}

static void testLogGate()
{
    LogGate g(2, 3, 10.0);
    CHECK(g.allow(0.0, false));
    CHECK(g.allow(1.0, false));
    CHECK(!g.allow(2.0, false));   // world lines capped
    CHECK(g.allow(2.0, true));     // bakes / self have their own allowance
    CHECK(g.allow(2.0, true));
    CHECK(g.allow(2.0, true));
    CHECK(!g.allow(2.0, true));
    CHECK(g.takeFolded() == 2 && g.takeFolded() == 0);
    CHECK(g.allow(11.0, false));   // new window
    CHECK(bindStagger(100, 90) == 0 && bindStagger(100, 100) == 0 && bindStagger(100, 104) == 4);
}

int main()
{
    testWaiters();
    testAwait();
    testBatches();
    testLogGate();
    if (g_fail) { std::printf("%d failure(s)\n", g_fail); return 1; }
    std::printf("tex shared binding: ok\n");
    return 0;
}
