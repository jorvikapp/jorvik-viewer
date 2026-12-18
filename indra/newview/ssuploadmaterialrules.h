/**
 * @file ssuploadmaterialrules.h
 * @brief Materials that come with the model (decision 27, stage 3): the pure rules. No viewer types, no English.
 *
 * Face to material mapping, texture identity and the fee sum, link order, the retry plan, the session record and
 * which rez is the uploaded one. Host-tested by scripts/check/test_upload_materials.cpp.
 */
#ifndef SS_UPLOADMATERIALRULES_H
#define SS_UPLOADMATERIALRULES_H

#include <algorithm>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ssmat
{
// The face's material: the glTF index the importer's name stands for. The importer names a face's material its
// own name, else "mat<index>", else "mat_default...". With duplicate names the first index wins.
inline int faceMaterial(const std::string& faceName, const std::vector<std::string>& gltfNames)
{
    for (size_t i = 0; i < gltfNames.size(); ++i)
    {
        if (!gltfNames[i].empty() && gltfNames[i] == faceName)
        {
            return int(i);
        }
    }
    for (size_t i = 0; i < gltfNames.size(); ++i)
    {
        if (gltfNames[i].empty() && faceName == "mat" + std::to_string(i))
        {
            return int(i);
        }
    }
    return -1;
}

enum class Slot { Base = 0, Normal = 1, Orm = 2, Emissive = 3 };

// What a texture is: the slot and its source images. Two materials with the same key send it once.
struct TexKey
{
    int slot = 0;
    int image = -1;
    int image2 = -1;   // the occlusion image, for Orm
    bool alpha = false; // the base colour keeps its alpha

    bool operator==(const TexKey& o) const
    {
        return slot == o.slot && image == o.image && image2 == o.image2 && alpha == o.alpha;
    }
    bool operator<(const TexKey& o) const
    {
        if (slot != o.slot) return slot < o.slot;
        if (image != o.image) return image < o.image;
        if (image2 != o.image2) return image2 < o.image2;
        return alpha < o.alpha;
    }
};

// The key a texture is quoted, sent and recorded under: one rule for the scan and for the job, so an upload the job
// records is the one the plan and a retry's reuse look for. Only a base colour has an alpha (the scan's prediction),
// only an ORM has a second image.
inline TexKey sendKey(int slot, int image, int occlusion, bool baseAlpha)
{
    TexKey k;
    k.slot = slot;
    k.image = image;
    k.image2 = slot == int(Slot::Orm) ? occlusion : -1;
    k.alpha = slot == int(Slot::Base) && baseAlpha;
    return k;
}

struct MatIn
{
    std::string name;
    TexKey keys[4];
    int cost[4] = {};
    bool has[4] = {};
};

struct TexUse
{
    TexKey key;
    int payer = 0; // the material that sends it and pays for it
    int slot = 0;
    int cost = 0;
};

struct FeePlan
{
    int model = 0;
    std::vector<TexUse> textures;              // unique, in the order sent
    std::vector<int> materialFee;              // what each material pays
    std::vector<std::vector<int>> borrowed;    // per material, indices into textures it uses but does not pay
    int total = 0;                             // -1 until the model has a quote
    int items = 0;                             // 1 + materials
};

// Each unique texture once, paid by the first material (file order) that uses it. A key already up costs 0 and is
// not sent. No quote yet (modelFee < 0) leaves total at -1.
inline FeePlan planFees(int modelFee, const std::vector<MatIn>& mats, const std::set<TexKey>& alreadyUp = {})
{
    FeePlan p;
    p.model = modelFee;
    p.materialFee.assign(mats.size(), 0);
    p.borrowed.assign(mats.size(), {});
    p.items = 1 + int(mats.size());
    std::map<TexKey, size_t> seen;
    int sum = 0;
    for (size_t m = 0; m < mats.size(); ++m)
    {
        for (int s = 0; s < 4; ++s)
        {
            if (!mats[m].has[s] || alreadyUp.count(mats[m].keys[s]))
            {
                continue;
            }
            auto it = seen.find(mats[m].keys[s]);
            if (it != seen.end())
            {
                p.borrowed[m].push_back(int(it->second));
                continue;
            }
            TexUse u;
            u.key = mats[m].keys[s];
            u.payer = int(m);
            u.slot = s;
            u.cost = mats[m].cost[s];
            seen[u.key] = p.textures.size();
            p.textures.push_back(u);
            p.materialFee[m] += u.cost;
            sum += u.cost;
        }
    }
    p.total = modelFee < 0 ? -1 : modelFee + sum;
    return p;
}

// The faces each material is on, for the window's Face column: "0, 2", or with several links "Chair 1, Cushion 0" (the
// link named only when there are several); "" for a material on no face. faceMat is per link, per face: the material
// (an index below `materials`) or -1.
inline std::vector<std::string> faceCells(const std::vector<std::vector<int>>& faceMat, const std::vector<std::string>& linkNames,
                                          size_t materials)
{
    std::vector<std::string> cells(materials);
    for (size_t l = 0; l < faceMat.size(); ++l)
    {
        for (size_t f = 0; f < faceMat[l].size(); ++f)
        {
            const int m = faceMat[l][f];
            if (m < 0 || size_t(m) >= materials)
            {
                continue;
            }
            std::string& cell = cells[size_t(m)];
            cell += (cell.empty() ? "" : ", ") + (faceMat.size() > 1 && l < linkNames.size() ? linkNames[l] + " " : std::string()) +
                    std::to_string(f);
        }
    }
    return cells;
}

// The base colour images a material uploads: the model leaves its flat texture for them out (the material sends it).
inline std::vector<int> imagesLeftOutOfModel(const std::vector<MatIn>& mats)
{
    std::vector<int> out;
    for (const MatIn& m : mats)
    {
        if (m.has[0] && m.keys[0].image >= 0 && std::find(out.begin(), out.end(), m.keys[0].image) == out.end())
        {
            out.push_back(m.keys[0].image);
        }
    }
    return out;
}

// The order links go up in: the root first, the rest in byte order (capitals first). -1 is plain byte order.
inline std::vector<size_t> linkOrder(const std::vector<std::string>& labels, int root = -1)
{
    std::vector<size_t> idx(labels.size());
    for (size_t i = 0; i < idx.size(); ++i)
    {
        idx[i] = i;
    }
    std::stable_sort(idx.begin(), idx.end(), [&](size_t a, size_t b) {
        if (root >= 0)
        {
            bool ra = int(a) == root, rb = int(b) == root;
            if (ra != rb) return ra;
        }
        return labels[a] < labels[b];
    });
    return idx;
}

// ---- the retry (Ruling 6) ----
enum class TexState { Waiting, Up, Failed, Unknown };
// Unsure: the item's creation got no answer from the server; it may exist (never made a second time).
enum class MatState { Waiting, Done, Failed, Cancelled, Unsure };

struct RetryPlan
{
    std::vector<int> materials;  // to send again
    std::vector<int> blocked;    // not Done, but use a texture whose outcome is unknown: no retry
    std::set<TexKey> reuse;      // textures already up
    int cost = 0;                // what the textures still to send cost
};

// The materials not Done are retried, except those that use a texture of unknown outcome (it may have been charged).
// A texture that is Up is reused; the rest of the retried materials' textures are sent, each at its own fee.
inline RetryPlan retryPlan(const FeePlan& p, const std::vector<MatState>& mats, const std::vector<TexState>& tex)
{
    RetryPlan r;
    auto state = [&](size_t t) { return t < tex.size() ? tex[t] : TexState::Waiting; };
    std::set<size_t> toSend;
    for (size_t m = 0; m < mats.size(); ++m)
    {
        if (mats[m] == MatState::Done)
        {
            continue;
        }
        if (mats[m] == MatState::Unsure)
        {
            r.blocked.push_back(int(m));
            continue;
        }
        std::vector<size_t> used;
        for (size_t t = 0; t < p.textures.size(); ++t)
        {
            if (p.textures[t].payer == int(m))
            {
                used.push_back(t);
            }
        }
        if (m < p.borrowed.size())
        {
            for (int t : p.borrowed[m])
            {
                used.push_back(size_t(t));
            }
        }
        bool unknown = false;
        for (size_t t : used)
        {
            unknown = unknown || state(t) == TexState::Unknown;
        }
        if (unknown)
        {
            r.blocked.push_back(int(m));
            continue;
        }
        r.materials.push_back(int(m));
        for (size_t t : used)
        {
            toSend.insert(t);
        }
    }
    for (size_t t = 0; t < p.textures.size(); ++t)
    {
        if (state(t) == TexState::Up)
        {
            r.reuse.insert(p.textures[t].key);
        }
        else if (toSend.count(t))
        {
            r.cost += p.textures[t].cost;
        }
    }
    return r;
}

// The classic list's retries of one file's failed materials (each its own upload). A texture two of them use goes with
// the first that runs; the other waits until it is up, then reuses it, so it is paid once.
struct RetryShare
{
    std::set<TexKey> up;       // textures now up (from the file's first run and from retries that ended)
    std::set<TexKey> inFlight; // textures a running retry is sending

    // false: one of these is being sent by another retry now (the caller waits: nothing is sent, nothing is used up)
    bool claim(const std::vector<TexKey>& keys)
    {
        for (const TexKey& k : keys)
        {
            if (!up.count(k) && inFlight.count(k))
            {
                return false;
            }
        }
        for (const TexKey& k : keys)
        {
            if (!up.count(k))
            {
                inFlight.insert(k);
            }
        }
        return true;
    }
    // The retry ended (or was refused): its textures are free again, and those it made are up.
    void end(const std::vector<TexKey>& keys, const std::set<TexKey>& nowUp)
    {
        for (const TexKey& k : keys)
        {
            inFlight.erase(k);
        }
        up.insert(nowUp.begin(), nowUp.end());
    }
};

// What has been charged: the model's fee when it went up, plus each texture that is Up.
inline int charged(const FeePlan& p, bool modelUp, const std::vector<TexState>& tex)
{
    int sum = modelUp && p.model > 0 ? p.model : 0;
    for (size_t t = 0; t < p.textures.size() && t < tex.size(); ++t)
    {
        if (tex[t] == TexState::Up)
        {
            sum += p.textures[t].cost;
        }
    }
    return sum;
}

// ---- the session record (Ruling 8) ----
struct RecordLink
{
    std::string name;
    std::vector<int> faceMaterial; // per face, an index into the record's materials, or -1
    std::string mesh;              // its mesh asset, learned when the materials first went on ("" until then)
};

struct Record
{
    std::string item, asset, model;
    std::vector<RecordLink> links;
    std::vector<std::string> materialNames;
    std::vector<std::string> materialAssets; // "" when that material did not upload
    bool asked = false;
};

class Records
{
public:
    void add(Record r) { mRecords.push_back(std::move(r)); }
    const std::vector<Record>& all() const { return mRecords; }
    void swap(Records& o) { mRecords.swap(o.mRecords); }
    // The record one of whose links is this mesh (a copy of the model rezzed again, after a relog too).
    const Record* findByMesh(const std::string& mesh) const
    {
        if (mesh.empty())
            return nullptr;
        for (auto it = mRecords.rbegin(); it != mRecords.rend(); ++it)
            for (const RecordLink& l : it->links)
                if (l.mesh == mesh)
                    return &*it;
        return nullptr;
    }
    Record* find(const std::string& itemOrAsset)
    {
        if (itemOrAsset.empty())
        {
            return nullptr;
        }
        for (Record& r : mRecords)
        {
            if (r.item == itemOrAsset || r.asset == itemOrAsset)
            {
                return &r;
            }
        }
        return nullptr;
    }
    const Record* find(const std::string& itemOrAsset) const { return const_cast<Records*>(this)->find(itemOrAsset); }
    void setAsset(const std::string& item, const std::string& asset)
    {
        if (Record* r = find(item))
        {
            r->asset = asset;
        }
    }
    bool offerable(const Record& r) const { return !r.asked && hasMaterials(r); }
    // Some face of it has a material that went up (what Apply materials puts on).
    bool hasMaterials(const Record& r) const
    {
        for (const RecordLink& l : r.links)
        {
            for (int m : l.faceMaterial)
            {
                if (m >= 0 && size_t(m) < r.materialAssets.size() && !r.materialAssets[size_t(m)].empty())
                {
                    return true;
                }
            }
        }
        return false;
    }
    size_t size() const { return mRecords.size(); }

private:
    std::vector<Record> mRecords;
};

// What a freshly created object looks like: faces per link, -1 for a link that is not a mesh.
struct RezShape
{
    bool root = false, mine = false, justCreated = false;
    std::string region;
    std::vector<int> faces;
};

// A record's links paired with a fresh rez's by face count alone (names come later, with the selection): for each record
// link, the rezzed link with its face count when that count is held by exactly one link on each side, else -1. Enough
// to learn a mesh or two at the first rez, so the copies are known by them (Apply materials) even if the card is declined.
// Not inlined: inlined into SSUploadMaterialRecord::poll, GCC 14 (CI) raises a false -Werror=free-nonheap-object on the
// returned vector's destructor, which failed Jetstream 1.7.0.45-48.
[[gnu::noinline]] inline std::vector<int> uniqueFacePairs(const std::vector<int>& record, const std::vector<int>& rezzed)
{
    std::vector<int> out(record.size(), -1);
    for (size_t i = 0; i < record.size(); ++i)
    {
        if (record[i] < 0 || std::count(record.begin(), record.end(), record[i]) != 1 ||
            std::count(rezzed.begin(), rezzed.end(), record[i]) != 1)
            continue;
        out[i] = int(std::find(rezzed.begin(), rezzed.end(), record[i]) - rezzed.begin());
    }
    return out;
}

// The drops of recorded items from Inventory, each matched at most once, for 30 s, in the region it was dropped in.
class PendingRez
{
public:
    static constexpr double kWindow = 30.0;

    void dropped(const std::string& key, const std::string& region, double now)
    {
        mDrops.push_back({key, region, now, false});
    }
    bool empty() const
    {
        for (const Drop& d : mDrops)
        {
            if (!d.used)
            {
                return false;
            }
        }
        return true;
    }
    // Drops that have run out of time are forgotten.
    void expire(double now)
    {
        mDrops.erase(std::remove_if(mDrops.begin(), mDrops.end(),
                                    [&](const Drop& d) { return d.used || now - d.at > kWindow; }),
                     mDrops.end());
    }
    std::optional<std::string> arrived(const RezShape& s, const Records& r, double now)
    {
        if (!s.root || !s.mine || !s.justCreated)
        {
            return std::nullopt;
        }
        for (Drop& d : mDrops)
        {
            if (d.used || now - d.at > kWindow || now < d.at || d.region != s.region)
            {
                continue;
            }
            const Record* rec = r.find(d.key);
            if (!rec || !r.hasMaterials(*rec) || rec->links.size() != s.faces.size())
            {
                continue;
            }
            // the rezzed links come root first, then as they arrived: not the record's order, so their face counts are
            // compared as a set (the pairing by name comes at Put them on)
            std::vector<int> want, got = s.faces;
            for (const RecordLink& l : rec->links)
            {
                want.push_back(int(l.faceMaterial.size()));
            }
            std::sort(want.begin(), want.end());
            std::sort(got.begin(), got.end());
            const bool same = got == want && (got.empty() || got.front() >= 0);
            if (same)
            {
                d.used = true;
                return d.key;
            }
        }
        return std::nullopt;
    }

private:
    struct Drop
    {
        std::string key, region;
        double at;
        bool used;
    };
    std::vector<Drop> mDrops;
};

// A link as it is paired at Put them on: its name and its face count (-1: not a mesh).
struct LinkShape
{
    std::string name;
    int faces = -1;
};

// Per record link, the rezzed link it is. Links pair by name first (duplicates in order), only with the same face count;
// the record links left over then pair with the rezzed links left over by face count, where that count is held by
// exactly one leftover on each side (an uploaded root is named after the model, not its node in the file). Empty unless
// every link pairs.
inline std::vector<int> linkMap(const std::vector<LinkShape>& record, const std::vector<LinkShape>& rezzed)
{
    if (record.size() != rezzed.size())
    {
        return {};
    }
    std::vector<int>  out(record.size(), -1);
    std::vector<bool> taken(rezzed.size(), false);
    for (size_t i = 0; i < record.size(); ++i)
    {
        for (size_t j = 0; j < rezzed.size(); ++j)
        {
            if (!taken[j] && rezzed[j].name == record[i].name && rezzed[j].faces == record[i].faces)
            {
                taken[j] = true;
                out[i]   = int(j);
                break;
            }
        }
    }
    auto leftWith = [&](int faces, bool onRecord)
    {
        int n = 0;
        for (size_t k = 0; k < record.size(); ++k)
        {
            n += onRecord ? (out[k] < 0 && record[k].faces == faces) : (!taken[k] && rezzed[k].faces == faces);
        }
        return n;
    };
    std::vector<int> pairs(out);
    for (size_t i = 0; i < record.size(); ++i)
    {
        if (out[i] >= 0)
        {
            continue;
        }
        if (leftWith(record[i].faces, true) != 1 || leftWith(record[i].faces, false) != 1)
        {
            return {};
        }
        for (size_t j = 0; j < rezzed.size(); ++j)
        {
            if (!taken[j] && rezzed[j].faces == record[i].faces)
            {
                pairs[i] = int(j);
            }
        }
    }
    return pairs;
}

struct OfferLine
{
    std::string material;
    int link = 0;
    int face = 0;
};

// The card's lines: each face that has a material that uploaded, in link then face order.
inline std::vector<OfferLine> offerLines(const Record& r)
{
    std::vector<OfferLine> out;
    for (size_t l = 0; l < r.links.size(); ++l)
    {
        for (size_t f = 0; f < r.links[l].faceMaterial.size(); ++f)
        {
            int m = r.links[l].faceMaterial[f];
            if (m >= 0 && size_t(m) < r.materialNames.size() && size_t(m) < r.materialAssets.size() &&
                !r.materialAssets[size_t(m)].empty())
            {
                out.push_back({r.materialNames[size_t(m)], int(l), int(f)});
            }
        }
    }
    return out;
}
} // namespace ssmat

#endif // SS_UPLOADMATERIALRULES_H
