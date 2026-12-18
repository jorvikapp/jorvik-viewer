// Fixture for #1387 (scripts/check/checks/lod_empty_face.py): a mesh face EMPTY at the drawn LOD draws nothing there.
//   GPU   the cull's static LOD select (clean_cull.comp, glslc -E of each cull variant: from the drawn level's slot
//         to the end of the static branch, with the slot helpers it calls) over a stand-in LOD group / slot table:
//         an empty-by-content level (the emptyFaceSlot mark) draws nothing even with other levels resident; a level
//         that is not resident falls back to the highest resident one; a resident level draws itself.
//   CPU   llvovolume.cpp's structural-gap fallback (from groupBestSlot to the end of its branch) over a stand-in
//         LLCleanMeshAsset: a mesh face that decoded empty at the level publishes the shared empty slot, never the
//         best resident level's; a face merely missing (and a prim) borrows the best resident level.
#include <cstdio>
#include <vector>

static int fails = 0;
#define EXPECT(cond, ...) do { if (!(cond)) { std::printf(__VA_ARGS__); std::printf("\n"); ++fails; } } while (0)

// ---- GPU: the cull's static branch ----
struct SlotInfo { uint index_count = 0; uint has_weights = 0; };
struct LodGroup { uint slot[4]; };
template <class T> struct RuntimeArray
{
    std::vector<T> v;
    T& operator[](uint i) { return v[i]; }
    int length() const { return (int)v.size(); }
};
static RuntimeArray<SlotInfo> slots;
static RuntimeArray<LodGroup> lod_groups;
struct PushConst { uint u_hud_pass = 0u; uint u_flags = 0u; };
static PushConst cull_params[1];   // (the shader's pc: cull_params[g_slot])
static uint g_slot = 0u;
static PushConst& pc = cull_params[0];
static void dbgAdd(uint, uint) {}
#include GPU_FN_FILE
static uint gpuSelect(uint group_id, uint _level)
{
    uint slot_id = 0xFFFFFFFFu;
#include GPU_BLOCK_FILE
    return slot_id;
}

// (the branch returns 0xFF for "no draw", or leaves the sentinel for the select's "truly empty group" exit after it)
static bool drawsNothing(uint r) { return r == 0xFFu || r == 0xFFFFFFFFu; }

static void gpu()
{
    const uint EMPTY = 0x454D5054u;   // (LLCleanMeshAsset::emptyFaceSlot's mark: index_count 0, has_weights mark)
    slots.v.assign(8, SlotInfo());
    slots.v[1].index_count = 300;     // level 3 (near model)
    slots.v[2].index_count = 0;       // level 2: not resident
    slots.v[3].has_weights = EMPTY;   // level 1: EMPTY by content (the far box lives on another face)
    slots.v[4].index_count = 12;      // level 0
    lod_groups.v.assign(1, LodGroup{{4u, 3u, 2u, 1u}});
    for (uint hud : {0u, 2u})
    {
        pc.u_hud_pass = hud;
        pc.u_flags = hud == 2u ? 8192u : 0u;
        EXPECT(drawsNothing(gpuSelect(0u, 1u)), "GPU: the empty-by-content level drew slot %u (want nothing; hud pass %u)",
               gpuSelect(0u, 1u), hud);
        EXPECT(gpuSelect(0u, 3u) == 1u, "GPU: the resident level 3 drew slot %u (want 1)", gpuSelect(0u, 3u));
        EXPECT(gpuSelect(0u, 0u) == 4u, "GPU: the resident level 0 drew slot %u (want 4)", gpuSelect(0u, 0u));
        const uint fb = gpuSelect(0u, 2u);
        EXPECT(fb == 1u || fb == 4u, "GPU: the non-resident level 2 drew slot %u (want a resident level's)", fb);
    }
    lod_groups.v[0] = LodGroup{{0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu}};
    EXPECT(drawsNothing(gpuSelect(0u, 2u)), "GPU: a group with nothing resident drew slot %u", gpuSelect(0u, 2u));
}

// ---- CPU: the structural-gap fallback ----
typedef uint32_t U32;
typedef int32_t S32;
struct LLCleanMeshAsset
{
    enum Action { CONV_NONE = 0, CONV_EMPTY_LEVEL, CONV_FALLBACK };
    U32 best = 0xFFFFFFFFu;
    bool empty = false;
    U32 published = 0xFFFFFFFFu;
    static LLCleanMeshAsset& instance() { static LLCleanMeshAsset a; return a; }
    U32 groupBestSlot(U32, U32) const { return best; }
    bool faceEmptyAt(U32, S32, U32) const { return empty; }
    U32 emptyFaceSlot() const { return 77u; }
    void registerLodSlot(U32, U32, S32, U32 slot) { published = slot; }
};
struct Obj { bool mesh = true; bool isMesh() const { return mesh; } };
struct ConvTr { int action = LLCleanMeshAsset::CONV_NONE; };

static void cpuGap(bool is_prim, bool is_local_mesh, Obj* pObj)
{
    const U32 mesh_id = 5u, face_idx = 1u;
    const S32 desired = 1, fetch_lod = 1;
    ConvTr conv_tr;
    (void)mesh_id; (void)face_idx; (void)desired; (void)fetch_lod;
#include CPU_BLOCK_FILE
}

static void cpu()
{
    LLCleanMeshAsset& a = LLCleanMeshAsset::instance();
    Obj mesh;
    a.best = 9u;
    a.empty = true;
    a.published = 0xFFFFFFFFu;
    cpuGap(false, false, &mesh);
    EXPECT(a.published == 77u, "CPU: a mesh face empty at the level published slot %u (want the empty slot 77, never "
                               "the best resident level 9)", a.published);
    a.empty = false;
    a.published = 0xFFFFFFFFu;
    cpuGap(false, false, &mesh);
    EXPECT(a.published == 9u, "CPU: a face missing at the level published slot %u (want the best resident 9)",
           a.published);
    Obj prim;
    prim.mesh = false;
    a.empty = true;
    a.published = 0xFFFFFFFFu;
    cpuGap(true, false, &prim);
    EXPECT(a.published == 9u, "CPU: a prim (never empty by content) published slot %u (want the best resident 9)",
           a.published);
}

int main()
{
    gpu();
    cpu();
    std::printf("%d failures\n", fails);
    return fails ? 1 : 0;
}
