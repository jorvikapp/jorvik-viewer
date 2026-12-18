/**
 * @file slplacepreview.h
 * @brief #703 placement previews (decision 29, boards 33g / 33i): what a placement shows, by its source.
 *
 * The new interface only (classic stays classic). The rules are slplacerules.h's; this module runs them
 * on viewer state and hands the renderer its rows (LLVKWorldFrame::place, drawn by
 * vkgfx/llcleanplacepreviewvk.cpp):
 *
 *  - CREATE (LLToolPlacer's hover, every frame over the world): a translucent ghost at real size --
 *    the chosen shape as classic's ObjectAdd makes it (LLToolPlacer::volumeFor, Preferences > Building's
 *    size), resting on the surface under the pointer; with Copy selection, the selection itself, moved
 *    there (centred on it with Center the copy, turned to it with Turn it to the surface).
 *  - INVENTORY DRAG (LLToolDragAndDrop::pick over the world, an object to rez): the item's thumbnail
 *    (its kind's icon without one) and name by the pointer (the bar's card, SSNewUI) and a ring where it
 *    lands, in the error colour with classic's reason when it cannot (slplace::lineFor).
 *
 * Classic's checks run once per hover change (the pointer or the camera moved, classic's verdict
 * changed), never per frame. A preview ends on Esc (until the pointer moves again), on leaving the
 * world (the tool stops getting hovers), on a placement and when the tool or the drag ends.
 *
 * Nothing per object or per face runs per frame: the shape and ring geometry is captured ONCE as raw
 * slots of the clean mesh store; a ghost's and a ring's rows sit on one pose row (the agent's id, face
 * kPlaceFace, on the pose-only LOD group: drawn nowhere else) that never moves; a copy's rows are the
 * selected objects' own instance rows, listed when the selection changes. Each frame carries only one
 * rigid fold per part (LLVKPlacePreview::Fold). Geometry and the pose row are freed kGraceSec after the
 * last preview (liveness).
 *
 * Threading: main thread, except markLive (the store-fill worker; mLiveMutex).
 */

#pragma once

#include "stdtypes.h"
#include "lluuid.h"
#include "llui.h"            // EAcceptance
#include "slplacerules.h"
#include "vkgfx/llvulkancontext.h"   // LLVKPlacePreview

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

class LLPickInfo;
class LLViewerInventoryItem;
class LLViewerObject;

class SLPlacePreview
{
public:
    static SLPlacePreview& instance();

    static constexpr S32 kPlaceFace  = -2;     // the pose row's face (LLCleanInstanceStore::kPoseRowFace is -1)
    static constexpr F64 kGraceSec   = 10.0;   // geometry and the pose row are freed this long after the last preview
    static constexpr F64 kRetrySec   = 2.0;    // a refused capture is tried again after this

    // Create's hover over the world (LLToolPlacer::handleHover): the ghost of the shape or the copy.
    void createHover(S32 x, S32 y);
    // An Inventory drag over the world after classic's verdict (LLToolDragAndDrop::pick, not a drop):
    // `placing` false when the drop would not rez the item (Ctrl onto an object, an avatar, a folder).
    void dragHover(const LLPickInfo& pick, bool placing, EAcceptance acceptance, const std::string& classic_text,
                   S32 cargo_count, const LLViewerInventoryItem* item);
    // Esc or a placement: nothing shows until the pointer moves again.
    void dismiss();
    // The tool or the drag ended: nothing shows until the next hover.
    void end();

    // Main thread, from the world-frame build: this frame's preview into wf.place.
    void fillFrame(LLVKWorldFrame& wf);
    // Full geometry repack (the store-fill worker): our slots are no LOD group's, keep them.
    void markLive(std::vector<U8>& live) const;
    // The mesh store is shutting down: our slot ids mean nothing now (nothing is freed).
    void reset();

    // The bar's card by the pointer (an Inventory drag): its name, the line under it and the thumbnail.
    struct Card
    {
        bool        shown = false;
        bool        bad = false;
        std::string name, line;
        LLUUID      thumb;
    };
    Card card() const;

private:
    SLPlacePreview() = default;

    struct Shape
    {
        LLUUID           key;       // mesh-store key (captureRawSlot's mesh id)
        std::vector<U32> slots;     // one per chunk
        F64              retry_at = 0.0;
    };
    bool   shown() const;
    Shape* shapeFor(const std::string& name, F64 now);   // built on first use; nullptr while refused
    U32    poseRow();                                     // the pose row's instance id, or 0xFFFFFFFF
    bool   ensureSet(F64 now);
    void   buildCopy();
    void   updateCopyBox();
    void   freeAll();
    void   publishLive();
    void   checkPlace(bool create, const LLPickInfo& pick, bool refused, bool locked, const std::string& classic_text);

    // What shows (the source decides everything).
    slplace::Source mSource = slplace::Source::None;
    slplace::HoverKey mKey;
    bool        mDismissed = false;
    S32         mDismissX = 0, mDismissY = 0;
    U32         mHoverFrame = 0;
    U32         mChangeFrame = 0;   // the frame the hover last changed
    // The placement under the pointer (as of the last hover change).
    bool        mHit = false;
    F64         mHitGlobal[3] = {};
    F32         mNormal[3] = {0.f, 0.f, 1.f};
    slplace::Line mLine;
    S32         mPcode = 0;
    std::string mDragKey;       // classic's verdict as of the last check (a change re-runs the checks)
    S32         mParcelSeen = -1;
    LLUUID      mItem, mThumb;
    std::string mItemName;

    // Geometry and rows.
    std::unordered_map<std::string, Shape> mShapes;
    U32         mPoseRow = 0xFFFFFFFFu;
    F64         mPoseGlobal[3] = {};
    std::shared_ptr<const LLVKPlacePreview::Set> mSet;
    U64         mGen = 0;
    std::string mSetKey;
    F64         mIdleSince = 0.0;
    bool        mHeld = false;   // geometry or the pose row held
    // Copy selection: the selection as of the rows (a change rebuilds them) and its box.
    const void*     mSelPtr = nullptr;
    S32             mSelNodes = -1;
    LLUUID          mSelFirst;              // (an id: a freed object's address can be reused)
    LLVector3d      mSelBoxKey[2];          // the box the ghost was placed by: a moved selection refreshes it
    bool            mCopyMissing = false;   // faces not registered yet: polled
    F64             mCopyPoll = 0.0;
    F64             mCopyCenter[3] = {};    // global
    F32             mCopyAxes[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    F32             mCopyHalf[3] = {};

    mutable std::mutex mLiveMutex;
    std::vector<U32>   mLiveSlots;   // every slot we hold (markLive)
};
