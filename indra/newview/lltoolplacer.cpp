/**
 * @file lltoolplacer.cpp
 * @brief Tool for placing new objects into the world
 *
 * $LicenseInfo:firstyear=2001&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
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
 *
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

// self header
#include "lltoolplacer.h"

// viewer headers
#include "llbutton.h"
#include "llviewercontrol.h"
//#include "llfirstuse.h"
#include "llfloatertools.h"
#include "llselectmgr.h"
#include "llstatusbar.h"
#include "lltoolcomp.h"
#include "lltoolmgr.h"
#include "llviewerobject.h"
#include "llviewerregion.h"
#include "llviewerwindow.h"
#include "llworld.h"
#include "llui.h"
// [RLVa:KB] - Checked: 2010-03-23 (RLVa-1.2.0a)
#include "rlvhandler.h"
#include "rlvmodifiers.h"
// [/RLVa:KB]

//Headers added for functions moved from viewer.cpp
#include "llvograss.h"
#include "llvotree.h"
#include "llvolumemessage.h"
#include "llhudmanager.h"
#include "llagent.h"
#include "llagentcamera.h"
#include "llaudioengine.h"
#include "llhudeffecttrail.h"
#include "llviewerobjectlist.h"
#include "llviewercamera.h"
#include "llviewerstats.h"
#include "llvoavatarself.h"

// linden library headers
#include "llprimitive.h"
#include "llwindow.h"           // incBusyCount()
#include "material_codes.h"
#include "lluiusage.h"
#include "slprimdefaults.h"
#include "slplacepreview.h"

const LLVector3 DEFAULT_OBJECT_SCALE(0.5f, 0.5f, 0.5f);

//static
LLPCode LLToolPlacer::sObjectType = LL_PCODE_CUBE;

LLToolPlacer::LLToolPlacer()
:   LLTool( "Create" )
{
}

bool LLToolPlacer::raycastForNewObjPos( S32 x, S32 y, LLViewerObject** hit_obj, S32* hit_face,
                             bool* b_hit_land, LLVector3* ray_start_region, LLVector3* ray_end_region, LLViewerRegion** region )
{
    F32 max_dist_from_camera = gSavedSettings.getF32( "MaxSelectDistance" ) - 1.f;

    // Viewer-side pick to find the right sim to create the object on.
    // First find the surface the object will be created on.
    LLPickInfo pick = gViewerWindow->pickImmediate(x, y, false, false);

    // Note: use the frontmost non-flora version because (a) plants usually have lots of alpha and (b) pants' Havok
    // representations (if any) are NOT the same as their viewer representation.
    if (pick.mPickType == LLPickInfo::PICK_FLORA)
    {
        *hit_obj = NULL;
        *hit_face = -1;
    }
    else
    {
        *hit_obj = pick.getObject();
        *hit_face = pick.mObjectFace;
    }
    *b_hit_land = !(*hit_obj) && !pick.mPosGlobal.isExactlyZero();
    LLVector3d land_pos_global = pick.mPosGlobal;

    // Make sure there's a surface to place the new object on.
    bool bypass_sim_raycast = false;
    LLVector3d  surface_pos_global;
    if (*b_hit_land)
    {
        surface_pos_global = land_pos_global;
        bypass_sim_raycast = true;
    }
    else
    if (*hit_obj)
    {
        surface_pos_global = (*hit_obj)->getPositionGlobal();
    }
    else
    {
        return false;
    }

    // Make sure the surface isn't too far away.
    LLVector3d ray_start_global = gAgentCamera.getCameraPositionGlobal();
    F32 dist_to_surface_sq = (F32)((surface_pos_global - ray_start_global).magVecSquared());
    if( dist_to_surface_sq > (max_dist_from_camera * max_dist_from_camera) )
    {
        return false;
    }

// [RLVa:KB] - Checked: 2010-04-11 (RLVa-1.2.0e) | Modified: RLVa-0.2.0f
    // NOTE: don't use surface_pos_global since for prims it will be the center of the prim while we need center + offset
    if (gRlvHandler.hasBehaviour(RLV_BHVR_FARTOUCH))
    {
        static RlvCachedBehaviourModifier<float> s_nFartouchDist(RLV_MODIFIER_FARTOUCHDIST);
        if (dist_vec_squared(gAgent.getPositionGlobal(), pick.mPosGlobal) > s_nFartouchDist * s_nFartouchDist)
            return false;
    }
// [/RLVa:KB]

    // Find the sim where the surface lives.
    LLViewerRegion *regionp = LLWorld::getInstance()->getRegionFromPosGlobal(surface_pos_global);
    if (!regionp)
    {
        LL_WARNS() << "Trying to add object outside of all known regions!" << LL_ENDL;
        return false;
    }

    // Find the simulator-side ray that will be used to place the object accurately
    LLVector3d      mouse_direction;
    mouse_direction.setVec( gViewerWindow->mouseDirectionGlobal( x, y ) );

    *region = regionp;
    *ray_start_region = regionp->getPosRegionFromGlobal( ray_start_global );
    F32 near_clip = LLViewerCamera::getInstance()->getNear() + 0.01f;  // Include an epsilon to avoid rounding issues.
    *ray_start_region += LLViewerCamera::getInstance()->getAtAxis() * near_clip;

    if( bypass_sim_raycast )
    {
        // Hack to work around Havok's inability to ray cast onto height fields
        *ray_end_region = regionp->getPosRegionFromGlobal( surface_pos_global );  // ray end is the viewer's intersection point
    }
    else
    {
        LLVector3d      ray_end_global = ray_start_global + (1.f + max_dist_from_camera) * mouse_direction;  // add an epsilon to the sim version of the ray to avoid rounding problems.
        *ray_end_region = regionp->getPosRegionFromGlobal( ray_end_global );
    }

    return true;
}


// static
// Classic's ObjectAdd shape for a Create button's pcode: its volume parameters and the rotation it is
// created with (the spheres and tori turned on their side). False: not a volume (a tree, grass).
// The placement previews draw the same shape (#703, slplacepreview.cpp).
bool LLToolPlacer::volumeFor(LLPCode pcode, LLVolumeParams& params, LLQuaternion& rotation)
{
    switch (pcode)
    {
    case LL_PCODE_SPHERE:
        rotation.setQuat(90.f * DEG_TO_RAD, LLVector3::y_axis);

        params.setType( LL_PCODE_PROFILE_CIRCLE_HALF, LL_PCODE_PATH_CIRCLE );
        params.setBeginAndEndS( 0.f, 1.f );
        params.setBeginAndEndT( 0.f, 1.f );
        params.setRatio  ( 1, 1 );
        params.setShear  ( 0, 0 );
        return true;

    case LL_PCODE_TORUS:
        rotation.setQuat(90.f * DEG_TO_RAD, LLVector3::y_axis);

        params.setType( LL_PCODE_PROFILE_CIRCLE, LL_PCODE_PATH_CIRCLE );
        params.setBeginAndEndS( 0.f, 1.f );
        params.setBeginAndEndT( 0.f, 1.f );
        params.setRatio  ( 1.f, 0.25f ); // "top size"
        params.setShear  ( 0, 0 );
        return true;

    case LLViewerObject::LL_VO_SQUARE_TORUS:
        rotation.setQuat(90.f * DEG_TO_RAD, LLVector3::y_axis);

        params.setType( LL_PCODE_PROFILE_SQUARE, LL_PCODE_PATH_CIRCLE );
        params.setBeginAndEndS( 0.f, 1.f );
        params.setBeginAndEndT( 0.f, 1.f );
        params.setRatio  ( 1.f, 0.25f ); // "top size"
        params.setShear  ( 0, 0 );
        return true;

    case LLViewerObject::LL_VO_TRIANGLE_TORUS:
        rotation.setQuat(90.f * DEG_TO_RAD, LLVector3::y_axis);

        params.setType( LL_PCODE_PROFILE_EQUALTRI, LL_PCODE_PATH_CIRCLE );
        params.setBeginAndEndS( 0.f, 1.f );
        params.setBeginAndEndT( 0.f, 1.f );
        params.setRatio  ( 1.f, 0.25f ); // "top size"
        params.setShear  ( 0, 0 );
        return true;

    case LL_PCODE_SPHERE_HEMI:
        params.setType( LL_PCODE_PROFILE_CIRCLE_HALF, LL_PCODE_PATH_CIRCLE );
        //params.setBeginAndEndS( 0.5f, 1.f );
        params.setBeginAndEndT( 0.f, 0.5f );
        params.setRatio  ( 1, 1 );
        params.setShear  ( 0, 0 );
        return true;

    case LL_PCODE_CUBE:
        params.setType( LL_PCODE_PROFILE_SQUARE, LL_PCODE_PATH_LINE );
        params.setBeginAndEndS( 0.f, 1.f );
        params.setBeginAndEndT( 0.f, 1.f );
        params.setRatio  ( 1, 1 );
        params.setShear  ( 0, 0 );
        return true;

    case LL_PCODE_PRISM:
        params.setType( LL_PCODE_PROFILE_SQUARE, LL_PCODE_PATH_LINE );
        params.setBeginAndEndS( 0.f, 1.f );
        params.setBeginAndEndT( 0.f, 1.f );
        params.setRatio  ( 0, 1 );
        params.setShear  ( -0.5f, 0 );
        return true;

    case LL_PCODE_PYRAMID:
        params.setType( LL_PCODE_PROFILE_SQUARE, LL_PCODE_PATH_LINE );
        params.setBeginAndEndS( 0.f, 1.f );
        params.setBeginAndEndT( 0.f, 1.f );
        params.setRatio  ( 0, 0 );
        params.setShear  ( 0, 0 );
        return true;

    case LL_PCODE_TETRAHEDRON:
        params.setType( LL_PCODE_PROFILE_EQUALTRI, LL_PCODE_PATH_LINE );
        params.setBeginAndEndS( 0.f, 1.f );
        params.setBeginAndEndT( 0.f, 1.f );
        params.setRatio  ( 0, 0 );
        params.setShear  ( 0, 0 );
        return true;

    case LL_PCODE_CYLINDER:
        params.setType( LL_PCODE_PROFILE_CIRCLE, LL_PCODE_PATH_LINE );
        params.setBeginAndEndS( 0.f, 1.f );
        params.setBeginAndEndT( 0.f, 1.f );
        params.setRatio  ( 1, 1 );
        params.setShear  ( 0, 0 );
        return true;

    case LL_PCODE_CYLINDER_HEMI:
        params.setType( LL_PCODE_PROFILE_CIRCLE, LL_PCODE_PATH_LINE );
        params.setBeginAndEndS( 0.25f, 0.75f );
        params.setBeginAndEndT( 0.f, 1.f );
        params.setRatio  ( 1, 1 );
        params.setShear  ( 0, 0 );
        return true;

    case LL_PCODE_CONE:
        params.setType( LL_PCODE_PROFILE_CIRCLE, LL_PCODE_PATH_LINE );
        params.setBeginAndEndS( 0.f, 1.f );
        params.setBeginAndEndT( 0.f, 1.f );
        params.setRatio  ( 0, 0 );
        params.setShear  ( 0, 0 );
        return true;

    case LL_PCODE_CONE_HEMI:
        params.setType( LL_PCODE_PROFILE_CIRCLE, LL_PCODE_PATH_LINE );
        params.setBeginAndEndS( 0.25f, 0.75f );
        params.setBeginAndEndT( 0.f, 1.f );
        params.setRatio  ( 0, 0 );
        params.setShear  ( 0, 0 );
        return true;

    default:
        return false;
    }
}

// static
// The size a new object of this pcode is created at: classic's 0.5 m, or Preferences > Building's (#466).
// Trees and grass have their own (grass is random): DEFAULT_OBJECT_SCALE.
LLVector3 LLToolPlacer::newObjectScale(LLPCode pcode)
{
    switch (pcode)
    {
    case LL_PCODE_LEGACY_GRASS:
    case LL_PCODE_LEGACY_TREE:
    case LL_PCODE_TREE_NEW:
        return DEFAULT_OBJECT_SCALE;
    default:
        return SLPrimDefaults::getNewPrimScale(DEFAULT_OBJECT_SCALE);
    }
}

bool LLToolPlacer::addObject( LLPCode pcode, S32 x, S32 y, U8 use_physics )
{
    LLVector3 ray_start_region;
    LLVector3 ray_end_region;
    LLViewerRegion* regionp = NULL;
    bool b_hit_land = false;
    S32 hit_face = -1;
    LLViewerObject* hit_obj = NULL;
    U8 state = 0;
    bool success = raycastForNewObjPos( x, y, &hit_obj, &hit_face, &b_hit_land, &ray_start_region, &ray_end_region, &regionp );
    if( !success )
    {
        return false;
    }

    if( hit_obj && (hit_obj->isAvatar() || hit_obj->isAttachment()) )
    {
        // Can't create objects on avatars or attachments
        return false;
    }

    if (NULL == regionp)
    {
        LL_WARNS() << "regionp was NULL; aborting function." << LL_ENDL;
        return false;
    }

    if (regionp->getRegionFlag(REGION_FLAGS_SANDBOX))
    {
        //LLFirstUse::useSandbox();
    }

    // Set params for new object based on its PCode.
    LLQuaternion    rotation;
    LLVector3       scale = DEFAULT_OBJECT_SCALE;
    U8              material = LL_MCODE_WOOD;
    bool            create_selected = false;
    LLVolumeParams  volume_params;

    switch (pcode)
    {
    case LL_PCODE_LEGACY_GRASS:
        //  Randomize size of grass patch
        scale.setVec(10.f + ll_frand(20.f), 10.f + ll_frand(20.f),  1.f + ll_frand(2.f));
        state = rand() % LLVOGrass::sMaxGrassSpecies;
        break;


    case LL_PCODE_LEGACY_TREE:
    case LL_PCODE_TREE_NEW:
        state = rand() % LLVOTree::sMaxTreeSpecies;
        break;

    case LL_PCODE_SPHERE:
    case LL_PCODE_CONE:
    case LL_PCODE_CUBE:
    case LL_PCODE_CYLINDER:
    case LL_PCODE_TORUS:
    case LLViewerObject::LL_VO_SQUARE_TORUS:
    case LLViewerObject::LL_VO_TRIANGLE_TORUS:
    default:
        create_selected = true;
        // Preferences > Building default size (#466)
        scale = SLPrimDefaults::getNewPrimScale(scale);
        break;
    }

    // Play creation sound, unless it is off or none (Sound & Media > UI Sounds, #1342)
    if (const LLUUID sound = find_ui_sound("UISndObjectCreate"); gAudiop && sound.notNull())
    {
        gAudiop->triggerSound(sound, gAgent.getID(), 1.0f, LLAudioEngine::AUDIO_TYPE_UI);
    }

    LLUIUsage::instance().logCommand("Build.ObjectAdd");
    gMessageSystem->newMessageFast(_PREHASH_ObjectAdd);
    gMessageSystem->nextBlockFast(_PREHASH_AgentData);
    gMessageSystem->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
    gMessageSystem->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
    gMessageSystem->addUUIDFast(_PREHASH_GroupID, gAgent.getGroupForRezzing());
    gMessageSystem->nextBlockFast(_PREHASH_ObjectData);
    gMessageSystem->addU8Fast(_PREHASH_Material,    material);

    U32 flags = 0;      // not selected
    if (use_physics || (create_selected && SLPrimDefaults::getNewPrimPhysical()))
    {
        flags |= FLAGS_USE_PHYSICS;
    }
//  if (create_selected)
// [RLVa:KB] - Checked: 2010-04-11 (RLVa-1.2.0e) | Added: RLVa-1.0.0b
    if ( (create_selected) && (!gRlvHandler.hasBehaviour(RLV_BHVR_EDIT)) )
// [/RLVa:KB]
    {
        flags |= FLAGS_CREATE_SELECTED;
    }
    gMessageSystem->addU32Fast(_PREHASH_AddFlags, flags );

    LLPCode volume_pcode;   // ...PCODE_VOLUME, or the original on error
    if (volumeFor(pcode, volume_params, rotation))
    {
        LLVolumeMessage::packVolumeParams(&volume_params, gMessageSystem);
        volume_pcode = LL_PCODE_VOLUME;
    }
    else
    {
        LLVolumeMessage::packVolumeParams(0, gMessageSystem);
        volume_pcode = pcode;
    }
    gMessageSystem->addU8Fast(_PREHASH_PCode, volume_pcode);

    gMessageSystem->addVector3Fast(_PREHASH_Scale,          scale );
    gMessageSystem->addQuatFast(_PREHASH_Rotation,          rotation );
    gMessageSystem->addVector3Fast(_PREHASH_RayStart,       ray_start_region );
    gMessageSystem->addVector3Fast(_PREHASH_RayEnd,         ray_end_region );
    gMessageSystem->addU8Fast(_PREHASH_BypassRaycast,       (U8)b_hit_land );
    gMessageSystem->addU8Fast(_PREHASH_RayEndIsIntersection, (U8)false );
    gMessageSystem->addU8Fast(_PREHASH_State, state);

    // Limit raycast to a single object.
    // Speeds up server raycast + avoid problems with server ray hitting objects
    // that were clipped by the near plane or culled on the viewer.
    LLUUID ray_target_id;
    if( hit_obj )
    {
        ray_target_id = hit_obj->getID();
    }
    else
    {
        ray_target_id.setNull();
    }
    gMessageSystem->addUUIDFast(_PREHASH_RayTargetID,           ray_target_id );

    // Pack in name value pairs
    gMessageSystem->sendReliable(regionp->getHost());

    // Phantom, Temporary, texture and embedded item are applied when the
    // sim reports the new prim (#466); only a create-selected prim can be
    // recognised then.
    if (flags & FLAGS_CREATE_SELECTED)
    {
        SLPrimDefaults::getInstance()->noteRezRequest(regionp, scale);
    }

    // Spawns a message, so must be after above send
    if (create_selected)
    {
        LLSelectMgr::getInstance()->deselectAll();
        gViewerWindow->getWindow()->incBusyCount();
    }

    if (gSavedSettings.getBOOL("EnableSelectionHints"))
    {
        // VEFFECT: AddObject
        LLHUDEffectSpiral *effectp = (LLHUDEffectSpiral *)LLHUDManager::getInstance()->createViewerEffect(LLHUDObject::LL_HUD_EFFECT_BEAM, true);
        effectp->setSourceObject((LLViewerObject*)gAgentAvatarp);
        effectp->setPositionGlobal(regionp->getPosGlobalFromRegion(ray_end_region));
        effectp->setDuration(LL_HUD_DUR_SHORT);
        effectp->setColor(LLColor4U(gAgent.getEffectColor()));
    }

    add(LLStatViewer::OBJECT_CREATE, 1);

    return true;
}

// Used by the placer tool to add copies of the current selection.
// Inspired by add_object().  JC
bool LLToolPlacer::addDuplicate(S32 x, S32 y)
{
    LLVector3 ray_start_region;
    LLVector3 ray_end_region;
    LLViewerRegion* regionp = NULL;
    bool b_hit_land = false;
    S32 hit_face = -1;
    LLViewerObject* hit_obj = NULL;
    bool success = raycastForNewObjPos( x, y, &hit_obj, &hit_face, &b_hit_land, &ray_start_region, &ray_end_region, &regionp );
    if( !success )
    {
        make_ui_sound("UISndInvalidOp");
        return false;
    }
    if( hit_obj && (hit_obj->isAvatar() || hit_obj->isAttachment()) )
    {
        // Can't create objects on avatars or attachments
        make_ui_sound("UISndInvalidOp");
        return false;
    }


    // Limit raycast to a single object.
    // Speeds up server raycast + avoid problems with server ray hitting objects
    // that were clipped by the near plane or culled on the viewer.
    LLUUID ray_target_id;
    if( hit_obj )
    {
        ray_target_id = hit_obj->getID();
    }
    else
    {
        ray_target_id.setNull();
    }

    LLSelectMgr::getInstance()->selectDuplicateOnRay(ray_start_region,
                                        ray_end_region,
                                        b_hit_land,         // suppress raycast
                                        false,              // intersection
                                        ray_target_id,
                                        gSavedSettings.getBOOL("CreateToolCopyCenters"),
                                        gSavedSettings.getBOOL("CreateToolCopyRotates"),
                                        false);             // select copy

    if (regionp
        && (regionp->getRegionFlag(REGION_FLAGS_SANDBOX)))
    {
        //LLFirstUse::useSandbox();
    }

    return true;
}


bool LLToolPlacer::placeObject(S32 x, S32 y, MASK mask)
{
    bool added = true;

// [RLVa:KB] - Checked: 2010-03-23 (RLVa-1.2.0e) | Modified: RLVa-1.1.0l
    if ( (rlv_handler_t::isEnabled()) && ((gRlvHandler.hasBehaviour(RLV_BHVR_REZ)) || (gRlvHandler.hasBehaviour(RLV_BHVR_INTERACT))) )
    {
        return true; // Callers seem to expect a "did you handle it?" so we return true rather than false
    }
// [/RLVa:KB]

    if (gSavedSettings.getBOOL("CreateToolCopySelection"))
    {
        added = addDuplicate(x, y);
    }
    else
    {
        added = addObject( sObjectType, x, y, false );
    }

    // #703: the placement preview ends with a placement (until the pointer moves again)
    if (added)
    {
        SLPlacePreview::instance().dismiss();
    }

    // ...and go back to the default tool
    if (added && !gSavedSettings.getBOOL("CreateToolKeepSelected"))
    {
        LLToolMgr::getInstance()->getCurrentToolset()->selectTool( LLToolCompTranslate::getInstance() );
    }

    return added;
}

bool LLToolPlacer::handleHover(S32 x, S32 y, MASK mask)
{
    LL_DEBUGS("UserInput") << "hover handled by LLToolPlacer" << LL_ENDL;
    gViewerWindow->setCursor(UI_CURSOR_TOOLCREATE);
    // #703 placement previews: the ghost of what a click here places (its checks once per hover change)
    SLPlacePreview::instance().createHover(x, y);
    return true;
}

bool LLToolPlacer::handleKey(KEY key, MASK mask)
{
    if (key == KEY_ESCAPE)
    {
        SLPlacePreview::instance().dismiss();   // #703 (the key goes on: what Esc did before)
    }
    return false;
}

void LLToolPlacer::handleSelect()
{
    if (gFloaterTools)
    {
        gFloaterTools->setStatusText("place");
    }
}

void LLToolPlacer::handleDeselect()
{
    SLPlacePreview::instance().end();   // #703
}

