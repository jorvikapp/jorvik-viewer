// #703 The object model (slobjectedit.h): the classic Object panel's reads and sends, shared with the new Edit window.
#include "llviewerprecompiledheaders.h"

#include "slobjectedit.h"

#include "llagent.h"
#include "llfloatertools.h"
#include "llfocusmgr.h"
#include "llmanip.h"
#include "llmanipscale.h"
#include "llprimitive.h"
#include "llselectmgr.h"
#include "lltoolface.h"
#include "lltoolmgr.h"
#include "llviewercontrol.h"
#include "llviewerobject.h"
#include "llviewerregion.h"
#include "llvovolume.h"
#include "llvoavatarself.h"
#include "llworld.h"
#include "rlvhandler.h"

#include <algorithm>

namespace
{
constexpr F32 MAX_ATTACHMENT_DIST = 3.5f; // meters, as the classic Object panel
U32                      gVersion = 0;
std::vector<LLUUID>      gSeen;
slbuild::Snapshot        gSnapshot;
std::vector<LLUUID>      gSnapshotIds;
std::vector<SLObjectEdit::ShapeEdit> gSnapshotShapes;


bool roundish(slbuild::Shape s)
{
    return s == slbuild::Shape::Sphere || s == slbuild::Shape::Torus || s == slbuild::Shape::Tube || s == slbuild::Shape::Ring;
}

// The objects the Object tab edits: each selected part with Edit linked on, else each selected object's root.
std::vector<LLViewerObject*> targets()
{
    std::vector<LLViewerObject*> out;
    LLObjectSelectionHandle sel = LLSelectMgr::getInstance()->getSelection();
    if (gSavedSettings.getBOOL("EditLinkedParts"))
    {
        for (LLObjectSelection::iterator it = sel->begin(); it != sel->end(); ++it)
            if (LLViewerObject* o = (*it)->getObject())
                out.push_back(o);
    }
    else
    {
        for (LLObjectSelection::root_iterator it = sel->root_begin(); it != sel->root_end(); ++it)
            if (LLViewerObject* o = (*it)->getObject())
                out.push_back(o);
    }
    return out;
}

LLViewerObject* rootOf(LLViewerObject* o)
{
    LLViewerObject* r = o ? o->getRootEdit() : nullptr;
    return r ? r : o;
}

LLVector3 eulerDegrees(LLViewerObject* o)
{
    LLVector3 e;
    o->getRotationEdit().getEulerAngles(&e.mV[VX], &e.mV[VY], &e.mV[VZ]);
    e *= RAD_TO_DEG;
    for (int i = 0; i < 3; ++i)
        e.mV[i] = fmod(ll_round(e.mV[i], OBJECT_ROTATION_PRECISION) + 360.f, 360.f);
    return e;
}

slbuild::Vec3 vec(const LLVector3& v) { return { v.mV[VX], v.mV[VY], v.mV[VZ] }; }
LLVector3     vec(const slbuild::Vec3& v) { return LLVector3((F32)v.x, (F32)v.y, (F32)v.z); }

// The Shape group's values from an object's volume (classic getState).
bool readShape(LLViewerObject* o, SLObjectEdit::ShapeEdit& e, bool& mesh)
{
    mesh = false;
    if (!o || !o->getVolume())
        return false;
    const LLVolumeParams& vp = o->getVolume()->getParams();
    const bool sculpt = o->getParameterEntryInUse(LLNetworkData::PARAMS_SCULPT);
    e.type    = SLObjectEdit::shapeOf(vp, sculpt);
    e.wasType = e.type;
    if (sculpt)
    {
        if (LLSculptParams* sp = (LLSculptParams*)o->getParameterEntry(LLNetworkData::PARAMS_SCULPT))
            mesh = (sp->getSculptType() & LL_SCULPT_TYPE_MASK) == LL_SCULPT_TYPE_MESH;
        if (mesh)
            e.type = e.wasType = slbuild::Shape::Mesh;
    }
    const U8 path = vp.getPathParams().getCurveType();
    const U8 hole = vp.getProfileParams().getCurveType() & LL_PCODE_HOLE_MASK;
    e.hollow      = 100.f * vp.getHollow();
    e.hole        = slbuild::Hole::Same;
    if (e.hollow > 0.f)
    {
        if (hole == LL_PCODE_HOLE_CIRCLE)
            e.hole = slbuild::Hole::Circle;
        else if (hole == LL_PCODE_HOLE_SQUARE)
            e.hole = slbuild::Hole::Square;
        else if (hole == LL_PCODE_HOLE_TRIANGLE)
            e.hole = slbuild::Hole::Triangle;
    }
    if (roundish(e.type))
    {
        e.cutBegin = vp.getBeginT(); e.cutEnd = vp.getEndT();
        e.advCutBegin = vp.getBeginS(); e.advCutEnd = vp.getEndS();
    }
    else
    {
        e.cutBegin = vp.getBeginS(); e.cutEnd = vp.getEndS();
        e.advCutBegin = vp.getBeginT(); e.advCutEnd = vp.getEndT();
    }
    const bool linear = path == LL_PCODE_PATH_LINE || path == LL_PCODE_PATH_FLEXIBLE;
    const F32  tmax   = linear ? OBJECT_TWIST_LINEAR_MAX : OBJECT_TWIST_MAX;
    e.twist       = vp.getTwist() * tmax;
    e.twistBegin  = vp.getTwistBegin() * tmax;
    e.shearX      = vp.getShearX();
    e.shearY      = vp.getShearY();
    e.taperX      = vp.getTaperX();
    e.taperY      = vp.getTaperY();
    e.radiusOffset = vp.getRadiusOffset();
    e.revolutions = vp.getRevolutions();
    e.skew        = vp.getSkew();
    const F32 rx = vp.getRatioX(), ry = vp.getRatioY();
    if (e.type == slbuild::Shape::Sphere || roundish(e.type))
    {
        e.scaleX = rx;
        e.scaleY = ry;
    }
    else
    {
        e.scaleX = 1.f - rx;
        e.scaleY = 1.f - ry;
    }
    return true;
}

std::vector<double> shapeValues(const SLObjectEdit::ShapeEdit& e)
{
    return { (double)e.type, (double)e.hole, e.cutBegin, e.cutEnd, e.advCutBegin, e.advCutEnd, e.hollow, e.twistBegin, e.twist,
             e.scaleX, e.scaleY, e.skew, e.taperX, e.taperY, e.radiusOffset, e.revolutions, e.shearX, e.shearY };
}

slbuild::ObjectValues valuesOf(LLViewerObject* o)
{
    slbuild::ObjectValues v;
    v.position  = vec(o->getPositionEdit());
    v.size      = vec(o->getScale());
    v.rotation  = vec(eulerDegrees(o));
    LLViewerObject* r = rootOf(o);
    v.locked    = r->permMove() ? false : r->permYouOwner();
    v.physical  = r->flagUsePhysics();
    v.temporary = r->flagTemporaryOnRez();
    v.phantom   = r->flagPhantom();
    SLObjectEdit::ShapeEdit e;
    bool mesh = false;
    if (readShape(o, e, mesh))
        v.shape = shapeValues(e);
    return v;
}

void takeSnapshot(const std::vector<LLViewerObject*>& objs)
{
    gSnapshot.objects.clear();
    gSnapshotIds.clear();
    gSnapshotShapes.clear();
    for (LLViewerObject* o : objs)
    {
        gSnapshot.objects.push_back(valuesOf(o));
        gSnapshotIds.push_back(o->getID());
        SLObjectEdit::ShapeEdit e;
        bool mesh = false;
        readShape(o, e, mesh);
        gSnapshotShapes.push_back(e);
    }
}

void sendUpdate(U32 what) { LLSelectMgr::getInstance()->sendMultipleUpdate(what); }

// Leaves a typed field in the classic floater before the selection changes, as classic's part stepping did.
void commitClassicFields()
{
    if (gFloaterTools && gFocusMgr.childHasKeyboardFocus(gFloaterTools))
        gFocusMgr.setKeyboardFocus(nullptr);
}
} // namespace

slbuild::Shape SLObjectEdit::shapeOf(const LLVolumeParams& vp, bool sculpt)
{
    if (sculpt)
        return slbuild::Shape::Sculpt;
    const U8 path    = vp.getPathParams().getCurveType();
    const U8 profile = vp.getProfileParams().getCurveType() & LL_PCODE_PROFILE_MASK;
    const F32 scale_y = vp.getRatioY();
    const bool linear = path == LL_PCODE_PATH_LINE || path == LL_PCODE_PATH_FLEXIBLE;
    if (linear && profile == LL_PCODE_PROFILE_CIRCLE)
        return slbuild::Shape::Cylinder;
    if (linear && profile == LL_PCODE_PROFILE_SQUARE)
        return slbuild::Shape::Box;
    if (linear && (profile == LL_PCODE_PROFILE_ISOTRI || profile == LL_PCODE_PROFILE_EQUALTRI || profile == LL_PCODE_PROFILE_RIGHTTRI))
        return slbuild::Shape::Prism;
    if (path == LL_PCODE_PATH_FLEXIBLE)
        return slbuild::Shape::Cylinder;
    if (path == LL_PCODE_PATH_CIRCLE && profile == LL_PCODE_PROFILE_CIRCLE)
        return scale_y > 0.75f ? slbuild::Shape::Sphere : slbuild::Shape::Torus;
    if (path == LL_PCODE_PATH_CIRCLE && profile == LL_PCODE_PROFILE_CIRCLE_HALF)
        return slbuild::Shape::Sphere;
    if (path == LL_PCODE_PATH_CIRCLE2 && profile == LL_PCODE_PROFILE_CIRCLE)
        return slbuild::Shape::Sphere;
    if (path == LL_PCODE_PATH_CIRCLE && profile == LL_PCODE_PROFILE_EQUALTRI)
        return slbuild::Shape::Ring;
    if (path == LL_PCODE_PATH_CIRCLE && profile == LL_PCODE_PROFILE_SQUARE && scale_y <= 0.75f)
        return slbuild::Shape::Tube;
    return slbuild::Shape::Box;
}

// ---- The classic panel's sends ----

SLObjectEdit::Shown SLObjectEdit::sendPosition(LLViewerObject* object, LLViewerObject* root, LLVector3 newpos, bool btnDown, bool sendNow)
{
    Shown shown;
    if (!object)
        return shown;
    LLViewerRegion* regionp = object->getRegion();
    if (!regionp)
        return shown;
    if (!root)
        root = object;

    if (!object->isAttachment())
    {
        // Clamp the Z height
        const F32 height = newpos.mV[VZ];
        const F32 min_height = LLWorld::getInstance()->getMinAllowedZ(object, object->getPositionGlobal());
        const F32 max_height = LLWorld::getInstance()->getRegionMaxHeight();

        if (height < min_height)
        {
            newpos.mV[VZ] = min_height;
            shown.z = true;
            shown.v.mV[VZ] = min_height;
        }
        else if (height > max_height)
        {
            newpos.mV[VZ] = max_height;
            shown.z = true;
            shown.v.mV[VZ] = max_height;
        }

        // Grass is always drawn on the ground, so clamp its position to the ground
        if (object->getPCode() == LL_PCODE_LEGACY_GRASS)
        {
            shown.z = true;
            shown.v.mV[VZ] = LLWorld::getInstance()->resolveLandHeightAgent(newpos) + 1.f;
        }
    }
    else
    {
        if (newpos.length() > MAX_ATTACHMENT_DIST)
        {
            newpos.clampLength(MAX_ATTACHMENT_DIST);
            shown.x = shown.y = shown.z = true;
            shown.v = newpos;
        }
    }

    // Make sure new position is in a valid region, so the object
    // won't get dumped by the simulator.
    LLVector3d new_pos_global = regionp->getPosGlobalFromRegion(newpos);
    bool is_valid_pos = true;
    if (object->isAttachment())
    {
        LLVector3 delta_pos = object->getPositionEdit() - newpos;
        LLVector3d attachment_pos = regionp->getPosGlobalFromRegion(object->getPositionRegion() + delta_pos);
        is_valid_pos = LLWorld::getInstance()->positionRegionValidGlobal(attachment_pos);
    }
    else
    {
        is_valid_pos = LLWorld::getInstance()->positionRegionValidGlobal(new_pos_global);
    }

    if (is_valid_pos)
    {
        // send only if the position is changed, that is, the delta vector is not zero
        LLVector3d old_pos_global = object->getPositionGlobal();
        LLVector3d delta = new_pos_global - old_pos_global;
        // moved more than 1/2 millimeter
        if (delta.magVec() >= 0.0005f)
        {
            if (root != object)
            {
                newpos = newpos - root->getPositionRegion();
                newpos = newpos * ~root->getRotationRegion();
                object->setPositionParent(newpos);
            }
            else
            {
                object->setPositionEdit(newpos);
            }

            LLManip::rebuild(object);

            // for individually selected roots, we need to counter-translate all unselected children
            if (object->isRootEdit())
            {
                // only offset by parent's translation
                object->resetChildrenPosition(LLVector3(-delta), true, true);
            }

            if (!btnDown && sendNow)
            {
                sendUpdate(UPD_POSITION);
            }

            LLSelectMgr::getInstance()->updateSelectionCenter();
        }
    }
    else
    {
        // move failed, so we update the UI with the correct values
        shown.x = shown.y = shown.z = true;
        shown.v = root->getPositionRegion();
    }
    return shown;
}

bool SLObjectEdit::sendScale(LLViewerObject* object, const LLVector3& newscale, bool btnDown, bool& sizeChanged, bool sendNow)
{
    if (!object)
        return false;
    LLVector3 delta = newscale - object->getScale();
    if (delta.magVec() >= 0.0005f || (sizeChanged && !btnDown))
    {
        // scale changed by more than 1/2 millimeter
        sizeChanged = btnDown;

        // check to see if we aren't scaling the textures
        // (in which case the tex coord's need to be recomputed)
        bool dont_stretch_textures = !LLManipScale::getStretchTextures();
        if (dont_stretch_textures)
        {
            LLSelectMgr::getInstance()->saveSelectedObjectTransform(SELECT_ACTION_TYPE_SCALE);
        }

        object->setScale(newscale, true);

        if (!btnDown && sendNow)
        {
            sendUpdate(UPD_SCALE | UPD_POSITION);
        }

        LLSelectMgr::getInstance()->adjustTexturesByScale(true, !dont_stretch_textures);
        return true;
    }
    return false;
}

bool SLObjectEdit::sendRotation(LLViewerObject* object, LLViewerObject* root, LLVector3 new_rot, LLVector3& curEulerDegrees, bool btnDown,
                                bool sendNow)
{
    if (!object)
        return false;
    if (!root)
        root = object;
    new_rot.mV[VX] = ll_round(new_rot.mV[VX], OBJECT_ROTATION_PRECISION);
    new_rot.mV[VY] = ll_round(new_rot.mV[VY], OBJECT_ROTATION_PRECISION);
    new_rot.mV[VZ] = ll_round(new_rot.mV[VZ], OBJECT_ROTATION_PRECISION);

    // Note: must compare before conversion to radians
    LLVector3 delta = new_rot - curEulerDegrees;

    if (delta.magVec() < 0.0005f)
        return false;

    curEulerDegrees = new_rot;
    new_rot *= DEG_TO_RAD;

    LLQuaternion rotation;
    rotation.setQuat(new_rot.mV[VX], new_rot.mV[VY], new_rot.mV[VZ]);

    if (root != object)
    {
        rotation = rotation * ~root->getRotationRegion();
    }

    // To include avatars into movements and rotation
    // If false, all children are selected anyway - move avatar
    // If true, not all children are selected - save positions
    bool individual_selection = gSavedSettings.getBOOL("EditLinkedParts");
    std::vector<LLVector3>& child_positions = object->mUnselectedChildrenPositions;
    std::vector<LLQuaternion> child_rotations;
    if (object->isRootEdit() && individual_selection)
    {
        object->saveUnselectedChildrenRotation(child_rotations);
        object->saveUnselectedChildrenPosition(child_positions);
    }

    object->setRotation(rotation);
    LLManip::rebuild(object);

    // for individually selected roots, we need to counterrotate all the children
    if (object->isRootEdit() && individual_selection)
    {
        object->resetChildrenRotationAndPosition(child_rotations, child_positions);
    }

    if (!btnDown)
    {
        child_positions.clear();
        if (sendNow)
            sendUpdate(UPD_ROTATION | UPD_POSITION);
    }
    return true;
}

void SLObjectEdit::sendFlag(Flag flag, bool value)
{
    switch (flag)
    {
    case Flag::Locked:
        LLSelectMgr::getInstance()->selectionSetObjectPermissions(PERM_OWNER, !value, PERM_MOVE | PERM_MODIFY);
        break;
    case Flag::Physical:
        LLSelectMgr::getInstance()->selectionUpdatePhysics(value);
        break;
    case Flag::Temporary:
        LLSelectMgr::getInstance()->selectionUpdateTemporary(value);
        break;
    case Flag::Phantom:
        LLSelectMgr::getInstance()->selectionUpdatePhantom(value);
        break;
    }
}

void SLObjectEdit::volumeParams(LLViewerObject* object, ShapeEdit& e, LLVolumeParams& volume_params)
{
    slbuild::Shape type = e.type;
    U8 profile;
    U8 path;
    switch (type)
    {
    case slbuild::Shape::Cylinder: profile = LL_PCODE_PROFILE_CIRCLE;      path = LL_PCODE_PATH_LINE;   break;
    case slbuild::Shape::Box:      profile = LL_PCODE_PROFILE_SQUARE;      path = LL_PCODE_PATH_LINE;   break;
    case slbuild::Shape::Prism:    profile = LL_PCODE_PROFILE_EQUALTRI;    path = LL_PCODE_PATH_LINE;   break;
    case slbuild::Shape::Sphere:   profile = LL_PCODE_PROFILE_CIRCLE_HALF; path = LL_PCODE_PATH_CIRCLE; break;
    case slbuild::Shape::Torus:    profile = LL_PCODE_PROFILE_CIRCLE;      path = LL_PCODE_PATH_CIRCLE; break;
    case slbuild::Shape::Tube:     profile = LL_PCODE_PROFILE_SQUARE;      path = LL_PCODE_PATH_CIRCLE; break;
    case slbuild::Shape::Ring:     profile = LL_PCODE_PROFILE_EQUALTRI;    path = LL_PCODE_PATH_CIRCLE; break;
    case slbuild::Shape::Sculpt:   profile = LL_PCODE_PROFILE_CIRCLE;      path = LL_PCODE_PATH_CIRCLE; break;
    default:
        LL_WARNS("FloaterTools") << "Unknown base type " << (S32)type << " in getVolumeParams()" << LL_ENDL;
        // assume a box
        type    = slbuild::Shape::Box;
        e.type  = type;
        profile = LL_PCODE_PROFILE_SQUARE;
        path    = LL_PCODE_PATH_LINE;
        break;
    }

    if (path == LL_PCODE_PATH_LINE && object && object->getPCode() == LL_PCODE_VOLUME)
    {
        LLVOVolume* volobjp = (LLVOVolume*)object;
        if (volobjp->isFlexible())
        {
            path = LL_PCODE_PATH_FLEXIBLE;
        }
    }

    U8 hole;
    switch (e.hole)
    {
    case slbuild::Hole::Circle:   hole = LL_PCODE_HOLE_CIRCLE;   break;
    case slbuild::Hole::Square:   hole = LL_PCODE_HOLE_SQUARE;   break;
    case slbuild::Hole::Triangle: hole = LL_PCODE_HOLE_TRIANGLE; break;
    default:                      hole = LL_PCODE_HOLE_SAME;     break;
    }

    volume_params.setType(profile | hole, path);

    // Make sure at least OBJECT_CUT_INC of the object survives
    if (e.cutBegin > e.cutEnd - OBJECT_MIN_CUT_INC)
    {
        e.cutBegin = e.cutEnd - OBJECT_MIN_CUT_INC;
    }
    if (e.advCutBegin > e.advCutEnd - OBJECT_MIN_CUT_INC)
    {
        e.advCutBegin = e.advCutEnd - OBJECT_MIN_CUT_INC;
    }

    F32 begin_s, end_s;
    F32 begin_t, end_t;
    if (roundish(type))
    {
        begin_s = e.advCutBegin;
        end_s   = e.advCutEnd;
        begin_t = e.cutBegin;
        end_t   = e.cutEnd;
    }
    else
    {
        begin_s = e.cutBegin;
        end_s   = e.cutEnd;
        begin_t = e.advCutBegin;
        end_t   = e.advCutEnd;
    }
    volume_params.setBeginAndEndS(begin_s, end_s);
    volume_params.setBeginAndEndT(begin_t, end_t);

    // Hollowness: a square hole in a round profile stops at 70 % (the field's own range otherwise)
    F32 hollow = e.hollow / 100.f;
    const F32 hollow_max = slbuild::shapeFields(type, e.hole).hollowMax / 100.f;
    if (hollow_max < 0.9f && hollow > hollow_max)
        hollow = hollow_max;
    volume_params.setHollow(hollow);

    // Twist Begin,End
    F32 twist_begin = e.twistBegin;
    F32 twist       = e.twist;
    if (path == LL_PCODE_PATH_LINE || path == LL_PCODE_PATH_FLEXIBLE)
    {
        twist_begin /= OBJECT_TWIST_LINEAR_MAX;
        twist       /= OBJECT_TWIST_LINEAR_MAX;
    }
    else
    {
        twist_begin /= OBJECT_TWIST_MAX;
        twist       /= OBJECT_TWIST_MAX;
    }
    volume_params.setTwistBegin(twist_begin);
    volume_params.setTwist(twist);

    // Scale X,Y
    F32 scale_x = e.scaleX;
    F32 scale_y = e.scaleY;
    if (e.wasType == slbuild::Shape::Box || e.wasType == slbuild::Shape::Cylinder || e.wasType == slbuild::Shape::Prism)
    {
        scale_x = 1.f - scale_x;
        scale_y = 1.f - scale_y;
    }

    F32 skew          = e.skew;
    F32 taper_x       = e.taperX;
    F32 taper_y       = e.taperY;
    F32 radius_offset = e.radiusOffset;
    F32 revolutions   = e.revolutions;

    if (type == slbuild::Shape::Sphere)
    {
        // Snap values to valid sphere parameters.
        scale_x       = 1.0f;
        scale_y       = 1.0f;
        skew          = 0.0f;
        taper_x       = 0.0f;
        taper_y       = 0.0f;
        radius_offset = 0.0f;
        revolutions   = 1.0f;
    }
    else if (type == slbuild::Shape::Torus || type == slbuild::Shape::Tube || type == slbuild::Shape::Ring)
    {
        scale_x = llclamp(scale_x, OBJECT_MIN_HOLE_SIZE, OBJECT_MAX_HOLE_SIZE_X);
        scale_y = llclamp(scale_y, OBJECT_MIN_HOLE_SIZE, OBJECT_MAX_HOLE_SIZE_Y);

        // Limit radius offset, based on taper and hole size y.
        F32 radius_mag  = fabs(radius_offset);
        F32 hole_y_mag  = fabs(scale_y);
        F32 taper_y_mag = fabs(taper_y);
        // Check to see if the taper effects us.
        if ((radius_offset > 0.f && taper_y < 0.f) || (radius_offset < 0.f && taper_y > 0.f))
        {
            // The taper does not help increase the radius offset range.
            taper_y_mag = 0.f;
        }
        F32 max_radius_mag = 1.f - hole_y_mag * (1.f - taper_y_mag) / (1.f - hole_y_mag);
        // Enforce the maximum magnitude.
        if (radius_mag > max_radius_mag)
        {
            radius_offset = radius_offset < 0.f ? -max_radius_mag : max_radius_mag;
        }

        // Check the skew value against the revolutions.
        F32 skew_mag     = fabs(skew);
        F32 min_skew_mag = 1.0f - 1.0f / (revolutions * scale_x + 1.0f);
        // Discontinuity; A revolution of 1 allows skews below 0.5.
        if (fabs(revolutions - 1.0f) < 0.001)
            min_skew_mag = 0.0f;

        // Clip skew.
        if (skew_mag < min_skew_mag)
        {
            skew = skew < 0.0f ? -min_skew_mag : min_skew_mag;
        }
    }

    volume_params.setRatio(scale_x, scale_y);
    volume_params.setSkew(skew);
    volume_params.setTaper(taper_x, taper_y);
    volume_params.setRadiusOffset(radius_offset);
    volume_params.setRevolutions(revolutions);

    // Shear X,Y
    volume_params.setShear(e.shearX, e.shearY);

    if (type == slbuild::Shape::Sculpt)
    {
        volume_params.setSculptID(LLUUID::null, 0);
        volume_params.setBeginAndEndT(0, 1);
        volume_params.setBeginAndEndS(0, 1);
        volume_params.setHollow(0);
        volume_params.setTwistBegin(0);
        volume_params.setTwistEnd(0);
        volume_params.setRatio(1, 0.5);
        volume_params.setShear(0, 0);
        volume_params.setTaper(0, 0);
        volume_params.setRevolutions(1);
        volume_params.setRadiusOffset(0);
        volume_params.setSkew(0);
    }
}

void SLObjectEdit::applyVolume(LLViewerObject* object, LLVolumeParams& volume_params, bool sculpt)
{
    if (!object)
        return;
    if (sculpt)
    {
        object->setParameterEntryInUse(LLNetworkData::PARAMS_SCULPT, true, true);
        LLSculptParams* sculpt_params = (LLSculptParams*)object->getParameterEntry(LLNetworkData::PARAMS_SCULPT);
        if (sculpt_params)
            volume_params.setSculptID(sculpt_params->getSculptTexture(), sculpt_params->getSculptType());
    }
    else
    {
        LLSculptParams* sculpt_params = (LLSculptParams*)object->getParameterEntry(LLNetworkData::PARAMS_SCULPT);
        if (sculpt_params)
            object->setParameterEntryInUse(LLNetworkData::PARAMS_SCULPT, false, true);
    }

    // Update the volume, if necessary.
    object->updateVolume(volume_params);
}

// ---- The selection ----

U32 SLObjectEdit::selectionVersion()
{
    std::vector<LLUUID> ids;
    for (LLViewerObject* o : targets())
        ids.push_back(o->getID());
    if (ids != gSeen)
    {
        gSeen = ids;
        ++gVersion;
        takeSnapshot(targets());
    }
    return gVersion;
}

SLObjectEdit::State SLObjectEdit::read()
{
    State s;
    selectionVersion();
    LLSelectMgr* mgr = LLSelectMgr::getInstance();
    LLObjectSelectionHandle sel = mgr->getSelection();
    const std::vector<LLViewerObject*> objs = targets();
    if (objs.empty())
        return s;
    s.any = true;

    LLViewerObject* first = objs.front();
    LLViewerObject* root  = rootOf(first);
    if (LLSelectNode* node = sel->getFirstRootNode())
        s.name = node->mName;
    if (s.name.empty())
        if (LLSelectNode* node = sel->getFirstNode())
            s.name = node->mName;
    s.links = root ? (S32)root->numChildren() + 1 : 1;
    switch (sel->getSelectType())
    {
    case SELECT_TYPE_HUD:        s.kind = slbuild::SelectKind::Hud; break;
    case SELECT_TYPE_ATTACHMENT: s.kind = slbuild::SelectKind::Attachment; break;
    default:                     s.kind = slbuild::SelectKind::World; break;
    }

    bool enable_move = false, enable_modify = false;
    mgr->selectGetEditMoveLinksetPermissions(enable_move, enable_modify);
    s.canMove   = enable_move;
    s.canScale  = enable_modify;
    s.canRotate = enable_move;
    // [RLVa:KB] as the classic panel: sitting on the object while @unsit / @sittp holds
    if (rlv_handler_t::isEnabled() && (gRlvHandler.hasBehaviour(RLV_BHVR_UNSIT) || gRlvHandler.hasBehaviour(RLV_BHVR_SITTP)))
    {
        if (isAgentAvatarValid() && gAgentAvatarp->isSitting() && gAgentAvatarp->getRoot() == first->getRootEdit())
            s.canMove = s.canScale = s.canRotate = false;
    }

    for (LLViewerObject* o : objs)
    {
        s.position.push_back(vec(o->getPositionEdit()));
        s.size.push_back(vec(o->getScale()));
        s.rotation.push_back(vec(eulerDegrees(o)));
    }

    LLUUID owner_id;
    std::string owner_name;
    mgr->selectGetOwner(owner_id, owner_name);
    const S32  roots      = sel->getRootObjectCount();
    const bool editable   = root->permModify();
    LLVOVolume* volobjp   = first->getPCode() == LL_PCODE_VOLUME ? (LLVOVolume*)first : nullptr;
    const bool flexible   = volobjp && volobjp->isFlexible();
    const bool permanent  = root->flagObjectPermanent();
    const bool enforced   = root->isPermanentEnforced();
    const bool character  = root->flagCharacter();
    const bool selfOwned  = gAgent.getID() == owner_id;

    U32 on = 0, off = 0;
    if (mgr->selectGetPerm(PERM_OWNER, &on, &off))
        s.locked = (on & PERM_MOVE) ? Tri::Off : ((off & PERM_MOVE) ? Tri::On : Tri::Mixed);
    s.canLock = roots > 0 && selfOwned && !enforced;

    auto tri = [&](bool (LLViewerObject::*flag)() const) {
        bool anyOn = false, anyOff = false;
        for (LLObjectSelection::root_iterator it = sel->root_begin(); it != sel->root_end(); ++it)
            if (LLViewerObject* o = (*it)->getObject())
                ((o->*flag)() ? anyOn : anyOff) = true;
        return anyOn && anyOff ? Tri::Mixed : (anyOn ? Tri::On : Tri::Off);
    };
    s.physical  = tri(&LLViewerObject::flagUsePhysics);
    s.temporary = tri(&LLViewerObject::flagTemporaryOnRez);
    s.phantom   = tri(&LLViewerObject::flagPhantom);
    s.canPhysical  = roots > 0 && (editable || gAgent.isGodlike()) && !flexible && !permanent;
    s.canTemporary = roots > 0 && editable && !permanent;
    s.canPhantom   = roots > 0 && editable && !flexible && !enforced && !character && !root->flagVolumeDetect();

    const bool single_volume = mgr->selectionAllPCode(LL_PCODE_VOLUME) && sel->getObjectCount() == 1;
    bool mesh = false;
    s.volume        = single_volume && readShape(first, s.shape, mesh);
    s.mesh          = mesh;
    s.shapeEditable = s.volume && editable && !enforced && !mesh;

    slbuild::Locks locks;
    locks.noModify = !enable_modify;
    locks.noMove   = !s.canMove;
    locks.locked   = s.locked == Tri::On;
    s.locks = slbuild::fieldsLocked(locks);

    s.landImpact        = sel->getSelectedLinksetCost();
    s.landImpactPending = sel->isSelectedLinksetCostPending();

    slbuild::Snapshot now;
    for (LLViewerObject* o : objs)
        now.objects.push_back(valuesOf(o));
    s.changed = slbuild::changedCount(gSnapshot, now);
    return s;
}

void SLObjectEdit::setPosition(int axis, double value)
{
    const std::vector<LLViewerObject*> objs = targets();
    std::vector<slbuild::Vec3> now;
    for (LLViewerObject* o : objs)
        now.push_back(vec(o->getPositionEdit()));
    const std::vector<slbuild::Vec3> want = slbuild::applyAxis(now, axis, value);
    for (size_t i = 0; i < objs.size(); ++i)
        sendPosition(objs[i], rootOf(objs[i]) == objs[i] ? objs[i] : rootOf(objs[i]), vec(want[i]), false, false);
    sendUpdate(UPD_POSITION);
}

void SLObjectEdit::setSize(int axis, double value)
{
    const std::vector<LLViewerObject*> objs = targets();
    std::vector<slbuild::Vec3> now;
    for (LLViewerObject* o : objs)
        now.push_back(vec(o->getScale()));
    const std::vector<slbuild::Vec3> want = slbuild::applyAxis(now, axis, value);
    for (size_t i = 0; i < objs.size(); ++i)
    {
        bool changed = false;
        sendScale(objs[i], vec(want[i]), false, changed, false);
    }
    sendUpdate(UPD_SCALE | UPD_POSITION);
}

void SLObjectEdit::setRotation(int axis, double value)
{
    const std::vector<LLViewerObject*> objs = targets();
    std::vector<slbuild::Vec3> now;
    for (LLViewerObject* o : objs)
        now.push_back(vec(eulerDegrees(o)));
    const std::vector<slbuild::Vec3> want = slbuild::applyAxis(now, axis, value);
    for (size_t i = 0; i < objs.size(); ++i)
    {
        LLVector3 cur = vec(now[i]);
        sendRotation(objs[i], rootOf(objs[i]), vec(want[i]), cur, false, false);
    }
    sendUpdate(UPD_ROTATION | UPD_POSITION);
}

void SLObjectEdit::setFlag(Flag flag, bool value) { sendFlag(flag, value); }

void SLObjectEdit::setShape(const ShapeEdit& edit)
{
    for (LLViewerObject* o : targets())
    {
        if (o->getPCode() != LL_PCODE_VOLUME || !o->getVolume() || !rootOf(o)->permModify())
            continue;
        ShapeEdit e = edit;
        LLVolumeParams params;
        volumeParams(o, e, params);
        applyVolume(o, params, e.type == slbuild::Shape::Sculpt);
    }
}

void SLObjectEdit::resetChanged()
{
    const std::vector<LLViewerObject*> objs = targets();
    if (objs.size() != gSnapshot.objects.size())
        return;
    for (size_t i = 0; i < objs.size(); ++i)
    {
        LLViewerObject* o = objs[i];
        if (o->getID() != gSnapshotIds[i])
            return;
    }
    slbuild::Snapshot now;
    for (LLViewerObject* o : objs)
        now.objects.push_back(valuesOf(o));
    U32 what = 0;
    for (size_t i = 0; i < objs.size(); ++i)
    {
        const slbuild::ObjectValues& at = gSnapshot.objects[i];
        if (slbuild::sameValues(at, now.objects[i]))
            continue;
        LLViewerObject* o = objs[i];
        sendPosition(o, rootOf(o), vec(at.position), false, false);
        bool changed = false;
        sendScale(o, vec(at.size), false, changed, false);
        LLVector3 cur = vec(now.objects[i].rotation);
        sendRotation(o, rootOf(o), vec(at.rotation), cur, false, false);
        what |= UPD_POSITION | UPD_SCALE | UPD_ROTATION;
        if (!at.shape.empty() && at.shape != now.objects[i].shape && o->getPCode() == LL_PCODE_VOLUME)
        {
            ShapeEdit e = gSnapshotShapes[i];
            if (e.type != slbuild::Shape::Mesh)
            {
                LLVolumeParams params;
                volumeParams(o, e, params);
                applyVolume(o, params, e.type == slbuild::Shape::Sculpt);
            }
        }
    }
    if (what)
        sendUpdate(what);
    const slbuild::FlagResets flags = slbuild::flagResets(gSnapshot, now);
    for (const slbuild::FlagReset& f : flags.flags)
    {
        LLViewerObject* o = objs[f.object];
        if (!o->permModify() || !o->isRoot()) // (as LLSelectMgrApplyFlags: a linkset's flags are its root's)
            continue;
        const U32 mask = f.flag == slbuild::FlagKind::Physical ? FLAGS_USE_PHYSICS
                         : (f.flag == slbuild::FlagKind::Temporary ? FLAGS_TEMPORARY_ON_REZ : FLAGS_PHANTOM);
        o->setFlags(mask, f.value);
    }
    if (flags.lockKnown)
        sendFlag(Flag::Locked, flags.lock);
}

void SLObjectEdit::stepSelection(slbuild::StepMode mode, slbuild::StepDir dir, bool include)
{
    slbuild::StepIn in;
    in.faceTool   = LLToolFace::getInstance() == LLToolMgr::getInstance()->getCurrentTool();
    in.editLinked = gSavedSettings.getBOOL("EditLinkedParts");
    in.mode       = mode;
    in.dir        = dir;
    in.include    = include;
    if (mode == slbuild::StepMode::Classic && !in.faceTool && !in.editLinked)
        return;

    LLObjectSelectionHandle selection = LLSelectMgr::getInstance()->getSelection();
    LLSelectNode* nodep = selection->getFirstNode();
    LLViewerObject* first = nodep ? nodep->getObject() : nullptr;
    const bool faces = mode == slbuild::StepMode::FaceOnly || (mode == slbuild::StepMode::Classic && in.faceTool);
    if (faces && !first)
        return;
    in.selectedCount = selection->getObjectCount();
    in.lastFace      = nodep ? nodep->getLastOperatedTE() : -1;

    std::vector<LLViewerObject*> parts;
    LLViewerObject* selected = selection->getFirstObject();
    if (selected && selected->getRootEdit())
    {
        LLViewerObject::child_list_t children = selected->getRootEdit()->getChildren();
        children.push_front(selected->getRootEdit()); // need root in the list too
        parts.assign(children.begin(), children.end());
    }
    if (first && std::find(parts.begin(), parts.end(), first) == parts.end())
        parts.push_back(first);
    for (LLViewerObject* part : parts)
        in.links.push_back({ part->isSelected(), part->isAvatar(), part->getNumTEs() });
    in.current = first ? (int)(std::find(parts.begin(), parts.end(), first) - parts.begin()) : -1;

    const slbuild::StepOut out = slbuild::step(in);
    if (!out.act)
        return;
    selectPart(parts[out.link], faces ? out.face : -1, out.add, faces);
}

void SLObjectEdit::selectPart(LLViewerObject* part, int face, bool add, bool faces)
{
    if (!part)
        return;
    commitClassicFields(); // force edit toolbox to commit any changes
    if (!add)
        LLSelectMgr::getInstance()->deselectAll();
    if (faces || face >= 0)
    {
        LLSelectMgr::getInstance()->selectObjectOnly(part, face);
        LLSelectMgr::getInstance()->addAsIndividual(part, face, false);
    }
    else
    {
        LLSelectMgr::getInstance()->selectObjectOnly(part);
    }
}
