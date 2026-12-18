/**
 * @file slplacepreview.cpp
 * @brief #703 placement previews (decision 29, boards 33g / 33i). See slplacepreview.h.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"
#include "slplacepreview.h"

#include "llagent.h"
#include "llagentcamera.h"
#include "llappviewer.h"            // gFrameCount
#include "llcleaninstancestore.h"
#include "llcleanmeshasset.h"
#include "llcleanphysshapemesh.h"   // LLPhysShapeMesh (welds and chunks triangles for the mesh store)
#include "llparcel.h"
#include "llprimitive.h"
#include "llselectmgr.h"
#include "lltimer.h"
#include "lltoolplacer.h"
#include "lltrans.h"
#include "llviewercamera.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "llviewerobject.h"
#include "llviewerparcelmgr.h"
#include "llviewerregion.h"
#include "llviewerwindow.h"
#include "llvolumemgr.h"
#include "llworld.h"
#include "roles_constants.h"
#include "rlvactions.h"
#include "rlvcommon.h"
#include "rlvhandler.h"
#include "ssnewui.h"

#include <cmath>
#include <cstring>

namespace
{
constexpr S32 kShapeDetail = 2;   // the ghost's tessellation (LLVolume detail): edges readable, not a mesh of lines
constexpr U32 kRingSegments = 64;

LLVector3 agentOf(const F64 g[3])
{
    return gAgent.getPosAgentFromGlobal(LLVector3d(g[0], g[1], g[2]));
}

void putColour(float out[4], const slplace::Colour& c)
{
    out[0] = c.r; out[1] = c.g; out[2] = c.b; out[3] = c.a;
}

// The parcel at `hit` lets the agent build, by LLViewerParcelMgr::allowAgentBuild's rule: the agent's own
// parcel as it knows it, else the parcel under the pointer once classic's hover request (setHoverParcel, as
// the pie tool's) has it; unknown counts as allowed (the region decides on the drop, as in classic).
bool buildAllowedAt(const LLVector3d& hit, S32& parcel_seen)
{
    LLViewerParcelMgr* vpm = LLViewerParcelMgr::getInstance();
    parcel_seen = -1;
    if (gAgent.isGodlike())
        return true;
    if (vpm->inAgentParcel(hit))
        return vpm->allowAgentBuild();
    vpm->setHoverParcel(hit);
    const LLParcel* parcel = vpm->getHoverParcel();
    LLViewerRegion* region = LLWorld::getInstance()->getRegionFromPosGlobal(hit);
    if (!parcel || !region)
        return true;
    parcel_seen = parcel->getLocalID();
    const LLVector3 at = region->getPosRegionFromGlobal(hit);
    const LLVector3& lo = parcel->getAABBMin();
    const LLVector3& hi = parcel->getAABBMax();
    if (at.mV[VX] < lo.mV[VX] || at.mV[VY] < lo.mV[VY] || at.mV[VX] > hi.mV[VX] || at.mV[VY] > hi.mV[VY])
        return true;   // (an answer for another parcel: the one under the pointer is still on its way)
    return parcel->allowModifyBy(gAgent.getID(), gAgent.getGroupID())
        || LLViewerParcelMgr::isParcelOwnedByAgent(parcel, GP_LAND_ALLOW_CREATE);
}

// A unit vector at right angles to n.
LLVector3 perpendicular(const LLVector3& n)
{
    LLVector3 u = fabsf(n.mV[VZ]) < 0.9f ? LLVector3::z_axis % n : LLVector3::x_axis % n;
    u.normalize();
    return u;
}

// The rotation taking +Z to n (shortest arc), as a matrix's columns.
void zTo(const LLVector3& n, LLVector3 cols[3])
{
    LLQuaternion q;
    q.shortestArc(LLVector3::z_axis, n);
    cols[0] = LLVector3::x_axis * q;
    cols[1] = LLVector3::y_axis * q;
    cols[2] = LLVector3::z_axis * q;
}
} // namespace

SLPlacePreview& SLPlacePreview::instance()
{
    static SLPlacePreview s;
    return s;
}

// ---- the sources --------------------------------------------------------------------------------

void SLPlacePreview::createHover(S32 x, S32 y)
{
    if (!SSNewUI::instance().active())   // (classic stays classic)
    {
        mSource = slplace::Source::None;
        return;
    }
    mHoverFrame = gFrameCount;
    if (mDismissed && (x != mDismissX || y != mDismissY))
        mDismissed = false;   // the pointer moved since Esc or the placement
    const slplace::Source source = gSavedSettings.getBOOL("CreateToolCopySelection") ? slplace::Source::Copy : slplace::Source::Shape;
    const LLVector3d cam = gAgentCamera.getCameraPositionGlobal();
    const LLVector3  at  = LLViewerCamera::getInstance()->getAtAxis();
    slplace::HoverKey key;
    key.x = x;
    key.y = y;
    for (int i = 0; i < 3; ++i) { key.cam[i] = cam.mdV[i]; key.at[i] = at.mV[i]; }
    // (the parcel answer arriving is a change too: the checks run again for it)
    const LLParcel* hover_parcel = LLViewerParcelMgr::getInstance()->getHoverParcel();
    key.parcel = hover_parcel ? hover_parcel->getLocalID() : -1;
    const S32 pcode = (S32)LLToolPlacer::getObjectType();
    const bool changed = !(source == mSource && key == mKey && pcode == mPcode);
    if (changed)
    {
        mChangeFrame = gFrameCount;
        mSource = source;
        mKey = key;
        mPcode = pcode;
        mItem.setNull();
    }
    // The pick answers from the newest GPU answer, a few frames behind the cursor: picked each frame
    // until the answers catch up with the pointer, so the ghost does not stop on a stale point.
    if (!slplace::pickDue(changed, mChangeFrame, gFrameCount))
        return;   // nothing changed: no pick, no checks
    LLPickInfo pick = gViewerWindow->pickImmediate(x, y, false, false);
    checkPlace(true, pick, false, false, std::string());
}

void SLPlacePreview::dragHover(const LLPickInfo& pick, bool placing, EAcceptance acceptance, const std::string& classic_text,
                               S32 cargo_count, const LLViewerInventoryItem* item)
{
    if (!SSNewUI::instance().active() || !placing || !item)
    {
        if (mSource == slplace::Source::Item)
            mSource = slplace::Source::None;
        return;
    }
    mHoverFrame = gFrameCount;
    mDismissed = false;
    const bool refused = slplace::dragRefused((int)acceptance, (int)ACCEPT_YES_COPY_SINGLE, (int)ACCEPT_YES_COPY_MULTI, cargo_count);
    const bool locked = acceptance == ACCEPT_NO_LOCKED;
    // Once per hover change: where it lands, classic's verdict, and the parcel answer arriving.
    const LLParcel* hover_parcel = LLViewerParcelMgr::getInstance()->getHoverParcel();
    const std::string key = llformat("%.3f %.3f %.3f %d %d %d ", pick.mPosGlobal.mdV[0], pick.mPosGlobal.mdV[1], pick.mPosGlobal.mdV[2],
                                     (int)acceptance, cargo_count, hover_parcel ? hover_parcel->getLocalID() : -1)
                            + classic_text + item->getUUID().asString();
    if (mSource == slplace::Source::Item && key == mDragKey)
        return;
    mSource = slplace::Source::Item;
    mDragKey = key;
    mItem = item->getUUID();
    mItemName = item->getName();
    mThumb = item->getThumbnailUUID();
    checkPlace(false, pick, refused, locked, refused ? classic_text : std::string());
}

void SLPlacePreview::checkPlace(bool create, const LLPickInfo& pick, bool refused, bool locked, const std::string& classic_text)
{
    // Where it lands: the surface under the pointer (LLToolPlacer::raycastForNewObjPos's choice: flora
    // is passed through to the land; land picks are fudged 0.1 m up, the surface is below that).
    LLViewerObject* hit_obj = pick.mPickType == LLPickInfo::PICK_FLORA ? nullptr : pick.getObject().get();
    const bool land = !hit_obj && pick.mPickType == LLPickInfo::PICK_LAND && !pick.mPosGlobal.isExactlyZero();
    mHit = land || hit_obj;
    if (!mHit)
        return;
    LLVector3d hit = pick.mPosGlobal;
    LLVector3 normal(0.f, 0.f, 1.f);
    if (land)
    {
        hit.mdV[VZ] -= 0.1;
        normal = LLWorld::getInstance()->resolveLandNormalGlobal(hit);
    }
    else if (pick.mNormal.magVecSquared() > 0.5f)
    {
        normal = pick.mNormal;
    }
    if (normal.magVecSquared() < 0.5f)
        normal = LLVector3::z_axis;
    normal.normalize();
    for (int i = 0; i < 3; ++i) { mHitGlobal[i] = hit.mdV[i]; mNormal[i] = normal.mV[i]; }

    slplace::Check c;
    c.refused = refused;
    c.classicText = classic_text;
    c.locked = locked;
    if (create)
    {
        // The Create tool's own refusals (LLToolPlacer::placeObject / raycastForNewObjPos / addObject).
        c.locked = RlvActions::isRlvEnabled()
                   && (gRlvHandler.hasBehaviour(RLV_BHVR_REZ) || gRlvHandler.hasBehaviour(RLV_BHVR_INTERACT));
        const LLVector3d surface = land ? pick.mPosGlobal : hit_obj->getPositionGlobal();
        const F32 max_dist = gSavedSettings.getF32("MaxSelectDistance") - 1.f;
        c.tooFar = (surface - gAgentCamera.getCameraPositionGlobal()).magVecSquared() > (F64)(max_dist * max_dist);
        c.onAvatar = hit_obj && (hit_obj->isAvatar() || hit_obj->isAttachment());
    }
    c.noBuild = !buildAllowedAt(hit, mParcelSeen);
    const std::string locked_text = RlvStrings::getString(RlvStringKeys::Blocked::Generic);
    mLine = slplace::lineFor(c, locked_text, LLTrans::getString("LocationCtrlBuildTooltip"));
}

void SLPlacePreview::dismiss()
{
    mDismissed = true;
    mDismissX = gViewerWindow ? gViewerWindow->getCurrentMouseX() : 0;
    mDismissY = gViewerWindow ? gViewerWindow->getCurrentMouseY() : 0;
}

void SLPlacePreview::end()
{
    mSource = slplace::Source::None;
    mKey = slplace::HoverKey();
    mDragKey.clear();
    mHit = false;
    mItem.setNull();
}

bool SLPlacePreview::shown() const
{
    return mSource != slplace::Source::None && mHit && !mDismissed && slplace::hoverLive(mHoverFrame, gFrameCount)
           && SSNewUI::instance().active();
}

SLPlacePreview::Card SLPlacePreview::card() const
{
    Card c;
    if (!shown() || !slplace::showsCard(mSource))
        return c;
    c.shown = true;
    c.bad = mLine.bad;
    c.name = mItemName;
    c.line = mLine.text;
    c.thumb = mThumb;
    return c;
}

// ---- geometry and rows --------------------------------------------------------------------------

U32 SLPlacePreview::poseRow()
{
    LLCleanInstanceStore& store = LLCleanInstanceStore::instance();
    U32 id = 0;
    if (mPoseRow != 0xFFFFFFFFu && store.findInstanceId(gAgent.getID(), kPlaceFace, id) && id == mPoseRow)
        return mPoseRow;
    // (Made, or made again after the store let it go.) A row on the pose-only LOD group draws nowhere
    // (cull, shadows, pick, RT): only the previews' rows name it. It never moves; the folds place.
    const U32 gid = LLCleanMeshAsset::instance().poseOnlyLodGroup();
    if (gid == 0xFFFFFFFFu)
        return 0xFFFFFFFFu;
    const LLVector3 at = gAgent.getPositionAgent();
    LLCleanInstanceStore::Instance row{};
    row.model_matrix[0] = row.model_matrix[5] = row.model_matrix[10] = row.model_matrix[15] = 1.f;
    for (int k = 0; k < 3; ++k) row.model_matrix[12 + k] = row.aabb_min[k] = row.aabb_max[k] = at.mV[k];
    for (int k = 0; k < 4; ++k) row.tint[k] = 1.f;
    row.uv_matrix[0] = row.uv_matrix[5] = row.uv_matrix[10] = row.uv_matrix[15] = 1.f;
    row.lod_group_id = gid;
    row.material_id = 0;   // the pinned default
    row.flags = 0;         // a world row: shifted and re-anchored with the agent frame
    row.skin_id = 0;
    mPoseRow = store.upsert(gAgent.getID(), kPlaceFace, row, /*is_active=*/false);
    const LLVector3d g = gAgent.getPosGlobalFromAgent(at);
    for (int i = 0; i < 3; ++i) mPoseGlobal[i] = g.mdV[i];
    mHeld = true;
    return mPoseRow;
}

SLPlacePreview::Shape* SLPlacePreview::shapeFor(const std::string& name, F64 now)
{
    auto it = mShapes.find(name);
    if (it != mShapes.end() && !it->second.slots.empty())
        return &it->second;
    Shape& s = mShapes[name];
    if (now < s.retry_at)
        return nullptr;
    LLPhysShapeMesh mesh;
    if (name == "ring" || name == "disc")
    {
        // In the XY plane, unit radius: the band from kRingInner out, the disc inside it.
        const bool ring = name == "ring";
        const F32 inner = (F32)slplace::kRingInner;
        for (U32 i = 0; i < kRingSegments; ++i)
        {
            const F32 a0 = F_TWO_PI * i / kRingSegments, a1 = F_TWO_PI * (i + 1) / kRingSegments;
            const LLVector3 d0(cosf(a0), sinf(a0), 0.f), d1(cosf(a1), sinf(a1), 0.f);
            if (ring)
            {
                mesh.addTriangle(d0 * inner, d0, d1);
                mesh.addTriangle(d0 * inner, d1, d1 * inner);
            }
            else
            {
                mesh.addTriangle(LLVector3::zero, d0 * inner, d1 * inner);
            }
        }
    }
    else
    {
        LLVolumeParams params;
        LLQuaternion rotation;
        LLVolumeMgr* vm = LLPrimitive::getVolumeManager();
        if (!vm || !LLToolPlacer::volumeFor((LLPCode)mPcode, params, rotation))
        {
            s.retry_at = now + 1.e9;   // (a tree or grass: no volume to show)
            return nullptr;
        }
        LLVolume* vol = vm->refVolume(params, kShapeDetail);
        std::vector<LLVector3> pts;
        for (S32 f = 0; vol && f < vol->getNumVolumeFaces(); ++f)
        {
            const LLVolumeFace& face = vol->getVolumeFace(f);
            pts.resize(face.mNumVertices);
            for (S32 i = 0; i < face.mNumVertices; ++i) pts[i].set(face.mPositions[i].getF32ptr());
            mesh.addIndexed(pts.data(), (U32)pts.size(), face.mIndices, (U32)face.mNumIndices);
        }
        if (vol) vm->unrefVolume(vol);
    }
    const std::vector<LLPhysShapeMesh::Chunk> chunks = mesh.build();
    if (chunks.empty())
    {
        s.retry_at = now + kRetrySec;
        return nullptr;
    }
    s.key.generate("slipstream-placepreview:" + name);
    LLCleanMeshAsset& ms = LLCleanMeshAsset::instance();
    std::vector<LLCleanMeshAsset::MirrorVertex> verts;
    for (size_t c = 0; c < chunks.size(); ++c)
    {
        const LLPhysShapeMesh::Chunk& ch = chunks[c];
        verts.resize(ch.pos.size());
        for (size_t i = 0; i < ch.pos.size(); ++i)
        {
            LLCleanMeshAsset::MirrorVertex& v = verts[i];
            std::memcpy(v.pos, ch.pos[i].mV, sizeof(v.pos));
            v.uv[0] = v.uv[1] = 0.f;
            std::memcpy(v.normal, ch.normal[i].mV, sizeof(v.normal));
            v.tangent[0] = 1.f; v.tangent[1] = 0.f; v.tangent[2] = 0.f; v.tangent[3] = 1.f;
        }
        const U32 slot = ms.captureRawSlot(s.key, 0, (S32)c, verts.data(), nullptr, ch.idx.data(),
                                           (U32)ch.pos.size(), (U32)ch.idx.size(), false);
        if (slot == 0xFFFFFFFFu)
        {
            if (!s.slots.empty()) ms.freeAsset(s.key);
            s.slots.clear();
            s.retry_at = now + kRetrySec;   // (the store refused: tried again, never fatal)
            LL_WARNS_ONCE("PlacePreview") << "the mesh store refused the placement preview's '" << name
                                          << "' geometry; retrying every " << kRetrySec << " s" << LL_ENDL;
            return nullptr;
        }
        s.slots.push_back(slot);
    }
    mHeld = true;
    publishLive();
    return &s;
}

// The pivot and box of the selection, as it is now (the rows read live transforms, so a selection that moved
// needs only these again, not new rows).
void SLPlacePreview::updateCopyBox()
{
    const LLBBox box = LLSelectMgr::getInstance()->getBBoxOfSelection();
    const LLVector3d c = gAgent.getPosGlobalFromAgent(box.getCenterAgent());
    for (int i = 0; i < 3; ++i) mCopyCenter[i] = c.mdV[i];
    const LLVector3 half = box.getExtentLocal() * 0.5f;
    const LLQuaternion q = box.getRotation();
    const LLVector3 ax[3] = {LLVector3::x_axis * q, LLVector3::y_axis * q, LLVector3::z_axis * q};
    for (int a = 0; a < 3; ++a)
    {
        mCopyHalf[a] = half.mV[a];
        for (int k = 0; k < 3; ++k) mCopyAxes[a * 3 + k] = ax[a].mV[k];
    }
    mSelBoxKey[0] = c;
    mSelBoxKey[1] = LLVector3d(box.getExtentLocal());
}

void SLPlacePreview::buildCopy()
{
    // The selection's rows: every face of every selected object, at its own most detailed level (the
    // GPU resolves it each frame). Listed when the selection changes, not per frame.
    LLObjectSelectionHandle sel = LLSelectMgr::getInstance()->getSelection();
    mSelPtr = sel.get();
    mSelNodes = sel.notNull() ? sel->getNumNodes() : -1;
    {
        LLViewerObject* first = sel.notNull() ? sel->getFirstObject() : nullptr;
        mSelFirst = first ? first->getID() : LLUUID::null;
    }
    mCopyMissing = false;
    auto set = std::make_shared<LLVKPlacePreview::Set>();
    if (sel.notNull() && !sel->isEmpty() && sel->getSelectType() != SELECT_TYPE_HUD)
    {
        LLCleanInstanceStore& store = LLCleanInstanceStore::instance();
        for (LLObjectSelection::iterator it = sel->begin(); it != sel->end(); ++it)
        {
            LLViewerObject* o = (*it) ? (*it)->getObject() : nullptr;
            if (!o || o->isDead() || o->isAttachment() || o->isAvatar())
                continue;
            for (S32 te = 0; te < (S32)o->getNumTEs(); ++te)
            {
                U32 id = 0;
                if (!store.findInstanceId(o->getID(), te, id))
                {
                    mCopyMissing = true;
                    continue;
                }
                if (set->rows.size() >= LLVKPlacePreview::kRowCap)
                    break;   // (the first kRowCap faces)
                LLVKPhysShapeRow row;
                row.instance_id = id;
                row.slot_id = LLVKPlacePreview::kResolveLod;
                set->rows.push_back(row);
            }
        }
        updateCopyBox();
    }
    set->first[LLVKPlacePreview::PART_GHOST] = 0;
    set->n[LLVKPlacePreview::PART_GHOST] = (U32)set->rows.size();
    mSet = set;
    ++mGen;
}

bool SLPlacePreview::ensureSet(F64 now)
{
    std::string key;
    switch (mSource)
    {
    case slplace::Source::Shape: key = llformat("shape:%d", mPcode); break;
    case slplace::Source::Copy:  key = "copy"; break;
    case slplace::Source::Item:  key = "item"; break;
    default: return false;
    }
    if (mSource == slplace::Source::Copy)
    {
        LLObjectSelectionHandle sel = LLSelectMgr::getInstance()->getSelection();
        const bool changed = key != mSetKey || sel.get() != mSelPtr || (sel.notNull() ? sel->getNumNodes() : -1) != mSelNodes
                             || (sel.notNull() && sel->getFirstObject() ? sel->getFirstObject()->getID() : LLUUID::null) != mSelFirst
                             || (mCopyMissing && now >= mCopyPoll);
        if (changed)
        {
            buildCopy();
            mSetKey = key;
            mCopyPoll = now + 0.5;   // (faces still registering: looked for again)
        }
        else if (sel.notNull() && !sel->isEmpty())
        {
            // The rows read live transforms; a selection that moved needs its pivot and box again, nothing more.
            const LLBBox box = LLSelectMgr::getInstance()->getBBoxOfSelection();
            const LLVector3d c = gAgent.getPosGlobalFromAgent(box.getCenterAgent());
            if (dist_vec(c, mSelBoxKey[0]) > 0.001 || dist_vec(LLVector3d(box.getExtentLocal()), mSelBoxKey[1]) > 0.001)
                updateCopyBox();
        }
        return mSet && !mSet->rows.empty();
    }
    const U32 pose = poseRow();
    if (pose == 0xFFFFFFFFu)
        return false;
    // The pose row was made again (the store let it go): new rows.
    const bool pose_changed = mSet && !mSet->rows.empty() && mSet->rows[0].instance_id != pose;
    if (key == mSetKey && mSet && !pose_changed)
        return true;
    auto set = std::make_shared<LLVKPlacePreview::Set>();
    auto add = [&](U32 part, const Shape& s)
    {
        set->first[part] = (U32)set->rows.size();
        for (U32 slot : s.slots)
        {
            LLVKPhysShapeRow row;
            row.instance_id = pose;
            row.slot_id = slot;
            set->rows.push_back(row);
        }
        set->n[part] = (U32)set->rows.size() - set->first[part];
    };
    if (mSource == slplace::Source::Shape)
    {
        Shape* shape = shapeFor(key, now);
        if (!shape)
            return false;
        add(LLVKPlacePreview::PART_GHOST, *shape);
    }
    else
    {
        Shape* ring = shapeFor("ring", now);
        Shape* disc = ring ? shapeFor("disc", now) : nullptr;
        if (!ring || !disc)
            return false;
        add(LLVKPlacePreview::PART_RING, *ring);
        add(LLVKPlacePreview::PART_DISC, *disc);
    }
    mSet = set;
    mSetKey = key;
    ++mGen;
    return true;
}

void SLPlacePreview::fillFrame(LLVKWorldFrame& wf)
{
    wf.place = LLVKPlacePreview();   // (every part off)
    const F64 now = LLTimer::getTotalSeconds();
    // The grace period counts time not previewed, not time not drawn: a preview that cannot build its set
    // (a Tree or Grass, a refused capture) stays held and quiet, its retry delay kept, not freed each frame.
    const bool is_shown = shown();
    if (is_shown)
        mIdleSince = now;
    if (!is_shown || !ensureSet(now))
    {
        if (mHeld && now - mIdleSince > kGraceSec)
            freeAll();   // liveness: nothing previewed for a while
        return;
    }
    mIdleSince = now;
    wf.place.set = mSet;
    wf.place.gen = mGen;

    const LLVector3 n(mNormal);
    const LLVector3 hit = agentOf(mHitGlobal);
    const bool bad = mLine.bad;
    if (slplace::showsGhost(mSource))
    {
        LLVKPlacePreview::Fold& f = wf.place.fold[LLVKPlacePreview::PART_GHOST];
        LLVector3 cols[3];
        double half[3];
        LLVector3 pivot;
        if (mSource == slplace::Source::Shape)
        {
            // Classic's ObjectAdd: the shape's rotation and size, resting on the surface.
            LLVolumeParams params;
            LLQuaternion rotation;
            LLToolPlacer::volumeFor((LLPCode)mPcode, params, rotation);
            const LLVector3 scale = LLToolPlacer::newObjectScale((LLPCode)mPcode);
            cols[0] = LLVector3::x_axis * rotation;
            cols[1] = LLVector3::y_axis * rotation;
            cols[2] = LLVector3::z_axis * rotation;
            for (int a = 0; a < 3; ++a) half[a] = 0.5 * scale.mV[a];
            for (int a = 0; a < 3; ++a)
                for (int k = 0; k < 3; ++k) f.linear[a * 3 + k] = cols[a].mV[k] * scale.mV[a];
            pivot = agentOf(mPoseGlobal);
        }
        else
        {
            // Copy selection: the selection as it is, moved to the surface; turned to it with
            // CreateToolCopyRotates, its centre on it with CreateToolCopyCenters.
            LLVector3 turn[3] = {LLVector3::x_axis, LLVector3::y_axis, LLVector3::z_axis};
            if (gSavedSettings.getBOOL("CreateToolCopyRotates"))
                zTo(n, turn);
            for (int a = 0; a < 3; ++a)
            {
                f.linear[a * 3 + 0] = turn[a].mV[0];
                f.linear[a * 3 + 1] = turn[a].mV[1];
                f.linear[a * 3 + 2] = turn[a].mV[2];
            }
            for (int a = 0; a < 3; ++a)
            {
                const LLVector3 axis(&mCopyAxes[a * 3]);
                cols[a] = turn[0] * axis.mV[0] + turn[1] * axis.mV[1] + turn[2] * axis.mV[2];
                half[a] = mCopyHalf[a];
            }
            if (gSavedSettings.getBOOL("CreateToolCopyCenters"))
                half[0] = half[1] = half[2] = 0.0;
            pivot = agentOf(mCopyCenter);
        }
        const double nd[3] = {n.mV[0], n.mV[1], n.mV[2]};
        const double ca[3] = {cols[0].mV[0], cols[0].mV[1], cols[0].mV[2]};
        const double cb[3] = {cols[1].mV[0], cols[1].mV[1], cols[1].mV[2]};
        const double cc[3] = {cols[2].mV[0], cols[2].mV[1], cols[2].mV[2]};
        const LLVector3 target = hit + n * (F32)slplace::restHeight(nd, ca, cb, cc, half);
        f.on = true;
        for (int k = 0; k < 3; ++k) { f.pivot[k] = pivot.mV[k]; f.target[k] = target.mV[k]; }
        putColour(f.fill, slplace::ghostFill(bad));
        putColour(f.edge, slplace::ghostEdge(bad, mSource));
    }
    if (slplace::showsRing(mSource))
    {
        const LLVector3 u = perpendicular(n);
        const LLVector3 v = n % u;
        const F32 r = (F32)slplace::kRingRadius;
        const LLVector3 pivot = agentOf(mPoseGlobal);
        const LLVector3 target = hit + n * (F32)slplace::kRingLift;
        for (U32 part : {(U32)LLVKPlacePreview::PART_RING, (U32)LLVKPlacePreview::PART_DISC})
        {
            LLVKPlacePreview::Fold& f = wf.place.fold[part];
            f.on = true;
            for (int k = 0; k < 3; ++k)
            {
                f.linear[0 + k] = u.mV[k] * r;
                f.linear[3 + k] = v.mV[k] * r;
                f.linear[6 + k] = n.mV[k] * r;
                f.pivot[k] = pivot.mV[k];
                f.target[k] = target.mV[k];
            }
            putColour(f.fill, part == LLVKPlacePreview::PART_RING ? slplace::ringColour(bad) : slplace::discColour(bad));
        }
    }
}

// ---- liveness -----------------------------------------------------------------------------------

void SLPlacePreview::freeAll()
{
    LLCleanMeshAsset& ms = LLCleanMeshAsset::instance();
    for (auto& kv : mShapes)
        if (!kv.second.slots.empty())
            ms.freeAsset(kv.second.key);
    mShapes.clear();
    if (mPoseRow != 0xFFFFFFFFu)
        LLCleanInstanceStore::instance().release(gAgent.getID(), kPlaceFace);
    mPoseRow = 0xFFFFFFFFu;
    mSet.reset();
    mSetKey.clear();
    mSelPtr = nullptr;
    ++mGen;
    mHeld = false;
    publishLive();
}

void SLPlacePreview::publishLive()
{
    std::vector<U32> live;
    for (const auto& kv : mShapes) live.insert(live.end(), kv.second.slots.begin(), kv.second.slots.end());
    std::lock_guard<std::mutex> lk(mLiveMutex);
    mLiveSlots.swap(live);
}

void SLPlacePreview::markLive(std::vector<U8>& live) const
{
    std::lock_guard<std::mutex> lk(mLiveMutex);
    for (U32 sl : mLiveSlots)
        if (sl < live.size()) live[sl] = 1;
}

void SLPlacePreview::reset()
{
    // (the store's own shutdown: its slots and groups go with it; the pose row is released)
    if (mPoseRow != 0xFFFFFFFFu)
        LLCleanInstanceStore::instance().release(gAgent.getID(), kPlaceFace);
    mPoseRow = 0xFFFFFFFFu;
    mShapes.clear();
    mSet.reset();
    mSetKey.clear();
    mSelPtr = nullptr;
    ++mGen;
    mHeld = false;
    std::lock_guard<std::mutex> lk(mLiveMutex);
    mLiveSlots.clear();
}
