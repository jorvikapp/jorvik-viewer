// Host test for the pure rules of materials that come with the model (ssuploadmaterialrules.h, namespace ssmat).
#include "ssnewuimodelrules.h"
#include "ssuploadmaterialrules.h"

#include <cstdio>

static int gFails = 0;
#define CHECK(c)                                                                  \
    do                                                                            \
    {                                                                             \
        if (!(c))                                                                 \
        {                                                                         \
            std::printf("FAIL line %d: %s\n", __LINE__, #c);                      \
            ++gFails;                                                             \
        }                                                                         \
    } while (0)

using namespace ssmat;

static TexKey key(int slot, int image, int image2 = -1, bool alpha = false)
{
    TexKey k;
    k.slot = slot;
    k.image = image;
    k.image2 = image2;
    k.alpha = alpha;
    return k;
}

static std::vector<MatIn> chair()
{
    MatIn wood;
    wood.name = "Wood";
    wood.keys[0] = key(0, 0);
    wood.has[0] = true;
    wood.cost[0] = 10;
    wood.keys[1] = key(1, 1);
    wood.has[1] = true;
    wood.cost[1] = 10;
    MatIn cushion;
    cushion.name = "Cushion";
    cushion.keys[1] = key(1, 1);
    cushion.has[1] = true;
    cushion.cost[1] = 10;
    return {wood, cushion};
}

static void faces()
{
    CHECK(faceMaterial("Wood", {"Wood", "Cushion"}) == 0);
    CHECK(faceMaterial("mat1", {"Wood", ""}) == 1);
    CHECK(faceMaterial("mat0", {"Wood", ""}) == -1);
    CHECK(faceMaterial("mat_default", {"Wood", ""}) == -1);
    CHECK(faceMaterial("mat_default_1", {"", ""}) == -1);
    CHECK(faceMaterial("Wood", {"Wood", "Wood"}) == 0);
    CHECK(faceMaterial("Nope", {"Wood"}) == -1);
}

static void fees()
{
    std::vector<MatIn> m = chair();
    FeePlan p = planFees(14, m);
    CHECK(p.total == 34);
    CHECK(p.items == 3);
    CHECK(p.textures.size() == 2);
    CHECK(p.materialFee.size() == 2 && p.materialFee[0] == 20 && p.materialFee[1] == 0);
    CHECK(p.borrowed.size() == 2 && p.borrowed[0].empty() && p.borrowed[1].size() == 1);
    CHECK(p.borrowed[1].size() == 1 && p.textures[p.borrowed[1][0]].key == key(1, 1));
    CHECK(p.textures[0].payer == 0 && p.textures[1].payer == 0);

    // the same image, kept with alpha in one material and not in the other: two textures
    std::vector<MatIn> a = chair();
    a[0].keys[0] = key(0, 3, -1, true);
    a[1].keys[0] = key(0, 3, -1, false);
    a[1].has[0] = true;
    a[1].cost[0] = 10;
    FeePlan q = planFees(14, a);
    CHECK(q.textures.size() == 3);
    CHECK(q.total == 14 + 30);

    std::set<TexKey> up;
    up.insert(key(1, 1));
    CHECK(planFees(14, m, up).total == 24);
    CHECK(planFees(14, m, up).textures.size() == 1);
    CHECK(planFees(-1, m).total == -1);

    std::vector<int> left = imagesLeftOutOfModel(m);
    CHECK(left.size() == 1 && left[0] == 0);
}

static void cells()
{
    // one link: the faces alone; several: each with its link
    std::vector<std::string> a = faceCells({{1, 0, -1, 1}}, {"Chair"}, 2);
    CHECK(a.size() == 2 && a[0] == "1" && a[1] == "0, 3");
    std::vector<std::string> b = faceCells({{1, 0}, {0}}, {"Chair", "Cushion"}, 2);
    CHECK(b.size() == 2 && b[0] == "Chair 1, Cushion 0" && b[1] == "Chair 0");
    CHECK(faceCells({{-1}}, {"Chair"}, 1)[0].empty());
}

static void order()
{
    std::vector<size_t> a = linkOrder({"cushion", "Chair", "arm"});
    CHECK(a.size() == 3 && a[0] == 1 && a[1] == 2 && a[2] == 0);
    std::vector<size_t> b = linkOrder({"cushion", "Chair", "arm"}, 0);
    CHECK(b.size() == 3 && b[0] == 0 && b[1] == 1 && b[2] == 2);
}

static void retry()
{
    std::vector<MatIn> m = chair();
    FeePlan p = planFees(14, m);
    RetryPlan r = retryPlan(p, {MatState::Failed, MatState::Done}, {TexState::Up, TexState::Waiting});
    CHECK(r.materials.size() == 1 && r.materials[0] == 0);
    CHECK(r.blocked.empty());
    CHECK(r.reuse.size() == 1 && r.reuse.count(key(0, 0)) == 1);
    CHECK(r.cost == 10);
    RetryPlan b = retryPlan(p, {MatState::Failed, MatState::Cancelled}, {TexState::Waiting, TexState::Unknown});
    CHECK(b.materials.empty() && b.blocked.size() == 2);
    RetryPlan c = retryPlan(p, {MatState::Failed, MatState::Done}, {TexState::Waiting, TexState::Unknown});
    CHECK(c.blocked.size() == 1 && c.blocked[0] == 0);
    CHECK(charged(p, true, {TexState::Up, TexState::Waiting}) == 14 + 10);
    CHECK(charged(p, false, {TexState::Waiting, TexState::Waiting}) == 0);
}

// A timed-out material item may exist: its retry would make a second one, so it is never retried (and says so).
static void unsureItem()
{
    std::vector<MatIn> m = chair();
    FeePlan p = planFees(14, m);
    RetryPlan r = retryPlan(p, {MatState::Unsure, MatState::Failed}, {TexState::Up, TexState::Up});
    CHECK(r.materials.size() == 1 && r.materials[0] == 1);
    CHECK(r.blocked.size() == 1 && r.blocked[0] == 0);
    CHECK(r.cost == 0);
}

// The key a texture is sent under and the key the plan quotes it under are one: the job records an upload by it, so
// the retry's reuse finds it (a base colour's alpha is only the scan's, a normal map has none).
static void sendKeys()
{
    CHECK(sendKey(0, 3, -1, true) == key(0, 3, -1, true));
    CHECK(sendKey(1, 4, -1, true) == key(1, 4, -1, false));
    CHECK(sendKey(2, 5, 6, true) == key(2, 5, 6, false));
    CHECK(sendKey(3, 7, 8, false) == key(3, 7, -1, false));
}

static Record chairRecord()
{
    Record r;
    r.item = "item1";
    r.model = "chair";
    r.materialNames = {"Wood", "Cushion"};
    r.materialAssets = {"aw", "ac"};
    RecordLink a;
    a.name = "Chair";
    a.faceMaterial = {1, 0};
    RecordLink b;
    b.name = "Cushion";
    b.faceMaterial = {-1};
    r.links = {a, b};
    return r;
}

// The classic list's retries of one file's failed materials: a texture two of them use is sent by one, paid once.
static void retryShare()
{
    RetryShare share;
    const std::vector<TexKey> wood = {key(0, 0), key(1, 1)}, cushion = {key(1, 1)}; // (the normal is shared)
    CHECK(share.claim(wood));
    CHECK(!share.claim(cushion)); // its texture is on its way with Wood's retry: it waits
    CHECK(!share.claim(cushion));
    share.end(wood, {key(0, 0), key(1, 1)});
    CHECK(share.up.count(key(1, 1)) == 1);
    CHECK(share.claim(cushion)); // now it is up: Cushion's retry reuses it
    MatIn c;
    c.name = "Cushion";
    c.keys[1] = key(1, 1);
    c.has[1] = true;
    c.cost[1] = 10;
    CHECK(planFees(0, {c}, share.up).total == 0); // ... and is quoted free
    // a retry that sent nothing (refused, failed) frees its textures for the other
    RetryShare other;
    CHECK(other.claim(wood));
    other.end(wood, {});
    CHECK(other.claim(cushion));
}

static void records()
{
    Records rs;
    rs.add(chairRecord());
    CHECK(rs.find("item1") != nullptr);
    CHECK(rs.find("asset1") == nullptr);
    rs.setAsset("item1", "asset1");
    CHECK(rs.find("asset1") != nullptr && rs.find("asset1")->item == "item1");
    CHECK(rs.offerable(*rs.find("item1")));
    rs.find("item1")->asked = true;
    CHECK(!rs.offerable(*rs.find("item1")));
    Record none = chairRecord();
    none.materialAssets = {"", ""};
    CHECK(!rs.offerable(none));
}

static void rez()
{
    Records rs;
    rs.add(chairRecord());
    PendingRez pr;
    pr.dropped("item1", "A", 0.0);
    RezShape s;
    s.root = true;
    s.mine = true;
    s.justCreated = true;
    s.region = "A";
    s.faces = {2, 1};
    CHECK(pr.arrived(s, rs, 29.9).value_or("") == "item1");
    CHECK(!pr.arrived(s, rs, 29.95).has_value()); // the drop is used up
    pr.dropped("item1", "A", 100.0);
    CHECK(!pr.arrived(s, rs, 130.1).has_value());
    pr.dropped("item1", "A", 200.0);
    RezShape t = s;
    t.mine = false;
    CHECK(!pr.arrived(t, rs, 201.0).has_value());
    t = s;
    t.region = "B";
    CHECK(!pr.arrived(t, rs, 201.0).has_value());
    t = s;
    t.faces = {2, 2};
    CHECK(!pr.arrived(t, rs, 201.0).has_value());
    t = s;
    t.faces = {2, -1};
    CHECK(!pr.arrived(t, rs, 201.0).has_value());
    t = s;
    t.root = false;
    CHECK(!pr.arrived(t, rs, 201.0).has_value());
    t = s;
    t.justCreated = false;
    CHECK(!pr.arrived(t, rs, 201.0).has_value());
    CHECK(pr.arrived(s, rs, 201.0).value_or("") == "item1"); // the drop was still there
    // the rezzed links come root first, then as they arrive: not the record's order, so the counts match as a set
    pr.dropped("item1", "A", 300.0);
    t = s;
    t.faces = {1, 2};
    CHECK(pr.arrived(t, rs, 301.0).value_or("") == "item1");

    std::vector<int> m = linkMap({{"Chair", 4}, {"Cushion", 1}}, {{"Cushion", 1}, {"Chair", 4}});
    CHECK(m.size() == 2 && m[0] == 1 && m[1] == 0);
    CHECK(linkMap({{"Chair", 4}, {"Cushion", 1}}, {{"Chair", 4}, {"Seat", 2}}).empty());
    std::vector<int> d = linkMap({{"A", 2}, {"A", 2}}, {{"A", 2}, {"A", 2}});
    CHECK(d.size() == 2 && d[0] == 0 && d[1] == 1);
    CHECK(linkMap({{"A", 2}}, {{"A", 2}, {"A", 2}}).empty());
    // an uploaded root is named after the model, not its node: the one link left over pairs by its face count
    std::vector<int> root = linkMap({{"Flower", 3}, {"Leaf", 2}}, {{"ChristmasFlowers_All", 3}, {"Leaf", 2}});
    CHECK(root.size() == 2 && root[0] == 0 && root[1] == 1);
    // ... but never when two leftovers have the same count (which is which is unknown)
    CHECK(linkMap({{"A", 2}, {"B", 2}}, {{"X", 2}, {"Y", 2}}).empty());
    // a name that pairs must have the same faces
    CHECK(linkMap({{"Leaf", 2}}, {{"Leaf", 3}}).empty());

    Record r = chairRecord();
    r.links.resize(1);
    std::vector<OfferLine> l = offerLines(r);
    CHECK(l.size() == 2);
    CHECK(l.size() == 2 && l[0].material == "Cushion" && l[0].face == 0 && l[1].material == "Wood" && l[1].face == 1);
}

static void settings()
{
    ssmodel::Settings a, b;
    CHECK(a == b);
    b.root = 1;
    CHECK(!(a == b)); // a root pick is quoted again
    b = a;
    b.materials = false;
    b.putOnFirstRez = false;
    CHECK(a == b); // the materials switch and Put them on change nothing that is quoted
    ssmodel::Settings from, target;
    from.root = 2;
    target.root = 0;
    CHECK(ssmodel::carried(from, target).root == 0); // a link of one model is not another's
}

// The account's records (Apply materials after a relog): a copy is known by any of its links' meshes, the newest
// record first.
static void stored()
{
    Records rs;
    Record a;
    a.item  = "a";
    a.links = {{"Chair", {0}, "mesh-chair"}, {"Cushion", {1}, ""}};
    Record b;
    b.item  = "b";
    b.links = {{"Chair", {0}, "mesh-chair"}};
    rs.add(a);
    rs.add(b);
    CHECK(rs.findByMesh("mesh-chair") && rs.findByMesh("mesh-chair")->item == "b");
    CHECK(!rs.findByMesh(""));
    CHECK(!rs.findByMesh("mesh-other"));
    // the first rez learns the meshes whose face count is held once on each side
    CHECK((uniqueFacePairs({4, 1}, {1, 4}) == std::vector<int>{1, 0}));
    CHECK((uniqueFacePairs({2, 2, 3}, {3, 2, 2}) == std::vector<int>{-1, -1, 0}));
    CHECK((uniqueFacePairs({5}, {4}) == std::vector<int>{-1}));
    CHECK((uniqueFacePairs({2}, {-1, 2}) == std::vector<int>{1}));
}

int main()
{
    faces();
    fees();
    order();
    cells();
    retry();
    unsureItem();
    sendKeys();
    retryShare();
    records();
    stored();
    rez();
    settings();
    if (gFails)
    {
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
