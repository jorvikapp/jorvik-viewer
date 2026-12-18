// #703 The Features model: classic LLPanelVolume's reads and sends, shared with the new Edit window (decision 29).
#include "llviewerprecompiledheaders.h"

#include "slobjectfeatures.h"

#include "llagent.h"
#include "llclickaction.h"
#include "llflexibleobject.h"
#include "llinventorymodel.h"
#include "llmaterialtable.h"
#include "llmeshrepository.h"
#include "llnotificationsutil.h"
#include "llselectmgr.h"
#include "lltooldraganddrop.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "llviewerobject.h"
#include "llvoavatarself.h"
#include "llvovolume.h"
#include "pipeline.h"

namespace
{
LLVOVolume* volumeOf(LLViewerObject* object)
{
    return object && object->getPCode() == LL_PCODE_VOLUME ? (LLVOVolume*)object : nullptr;
}

void refreshBakes(LLVOVolume* root)
{
    if (!root)
        return;
    root->refreshBakeTexture();
    for (LLViewerObject* child : root->getChildren())
        if (child)
            child->refreshBakeTexture();
    if (gAgentAvatarp)
        gAgentAvatarp->updateMeshVisibility();
}

void notifyCantSelectProbe()
{
    if (!gSavedSettings.getBOOL("SelectReflectionProbes"))
        LLNotificationsUtil::add("CantSelectReflectionProbe");
}

void sendFlexible(LLViewerObject* object, bool on)
{
    LLVOVolume* vol = volumeOf(object);
    if (!vol)
        return;
    if (on && object->getClickAction() == CLICK_ACTION_SIT)
        LLSelectMgr::getInstance()->selectionSetClickAction(CLICK_ACTION_NONE);
    if (vol->setIsFlexible(on))
    {
        object->sendShapeUpdate();
        LLSelectMgr::getInstance()->selectionUpdatePhantom(vol->flagPhantom());
    }
}

void makeProbe(LLViewerObject* object)
{
    LLVOVolume* vol = volumeOf(object);
    if (!vol)
        return;
    notifyCantSelectProbe();
    vol->setIsReflectionProbe(true);
    LLSelectMgr* mgr = LLSelectMgr::getInstance();
    mgr->selectionUpdatePhantom(true);
    mgr->selectionSetGLTFMaterial(LLUUID::null);
    mgr->selectionSetAlphaOnly(0.f);
    LLVolumeParams params;
    params.getPathParams().setCurveType(LL_PCODE_PATH_CIRCLE);
    params.getProfileParams().setCurveType(LL_PCODE_PROFILE_CIRCLE_HALF);
    object->updateVolume(params);
}
} // namespace

LLViewerObject* SLObjectFeatures::target(LLViewerObject** root)
{
    auto            sel    = LLSelectMgr::getInstance()->getSelection();
    LLViewerObject* object = sel->getFirstRootObject();
    LLViewerObject* top    = object;
    if (!object)
    {
        object = sel->getFirstObject();
        if (object)
            top = object->getRootEdit() ? object->getRootEdit() : object;
    }
    if (root)
        *root = top;
    return object;
}

SLObjectFeatures::State SLObjectFeatures::read()
{
    State s;
    LLViewerObject* root   = nullptr;
    LLViewerObject* object = target(&root);
    if (!object || !root)
        return s;
    s.any = true;
    LLSelectMgr* mgr      = LLSelectMgr::getInstance();
    auto         sel      = mgr->getSelection();
    LLVOVolume*  vol      = volumeOf(object);
    LLVOVolume*  rootVol  = volumeOf(root);
    const bool   editable = root->permModify() && !root->isPermanentEnforced();
    const bool   allVolume = mgr->selectionAllPCode(LL_PCODE_VOLUME);
    const bool   single   = allVolume && sel->getObjectCount() == 1;
    const bool   singleRoot = allVolume && sel->getRootObjectCount() == 1;

    bool mesh = false, sculpt = false;
    if (LLSculptParams* sp = (LLSculptParams*)object->getParameterEntry(LLNetworkData::PARAMS_SCULPT))
    {
        const U8 stitch = sp->getSculptType() & LL_SCULPT_TYPE_MASK;
        mesh   = stitch == LL_SCULPT_TYPE_MESH;
        sculpt = object->isSculpted() && !mesh;
    }

    slbuild::FeatureInput in;
    in.isVolume     = vol != nullptr;
    in.singleVolume = single;
    in.isMesh       = mesh || (vol && vol->isMesh());
    in.isSculpt     = sculpt;
    in.pathLine     = vol && vol->canBeFlexible();
    in.flexibleOn   = vol && vol->isFlexible();
    in.isRoot       = rootVol && rootVol == vol;
    in.singleRoot   = singleRoot;
    in.isAttachment = object->isAttachment();
    in.canModify    = editable;
    s.shown         = slbuild::featuresShown(in);
    s.canModify     = editable && single && vol;

    if (vol)
    {
        s.light.on        = vol->getIsLight();
        s.light.colour    = vol->getLightSRGBBaseColor();
        s.light.intensity = vol->getLightIntensity();
        s.light.radius    = vol->getLightRadius();
        s.light.falloff   = vol->getLightFalloff();
        s.light.texture   = vol->getLightTextureID();
        const LLVector3 spot = vol->getSpotLightParams();
        s.light.fov       = spot.mV[0];
        s.light.focus     = spot.mV[1];
        s.light.ambiance  = spot.mV[2];

        s.probe.on       = vol->isReflectionProbe();
        s.probe.box      = vol->getReflectionProbeIsBox();
        s.probe.dynamic  = vol->getReflectionProbeIsDynamic();
        s.probe.mirror   = vol->getReflectionProbeIsMirror();
        s.probe.ambiance = vol->getReflectionProbeAmbiance();
        s.probe.nearClip = vol->getReflectionProbeNearClip();

        s.flex.on = vol->isFlexible();
        if (LLFlexibleObjectData* f = (LLFlexibleObjectData*)object->getParameterEntry(LLNetworkData::PARAMS_FLEXIBLE))
        {
            s.flex.softness = f->getSimulateLOD();
            s.flex.gravity  = f->getGravity();
            s.flex.drag     = f->getAirFriction();
            s.flex.wind     = f->getWindSensitivity();
            s.flex.tension  = f->getTension();
            for (int i = 0; i < 3; ++i)
                s.flex.force[i] = f->getUserForce().mV[i];
        }
    }
    s.mirrorsEnabled = LLPipeline::RenderMirrors;

    s.animated = singleRoot && rootVol && rootVol->isAnimatedObject();
    if (rootVol && rootVol == vol)
    {
        s.canAnimated = singleRoot && rootVol->canBeAnimatedObject() && editable;
        if (s.canAnimated && !s.animated && rootVol->isAttachment() && !gAgentAvatarp->canAttachMoreAnimatedObjects())
            s.canAnimated = false;
    }

    struct MaterialOf : public LLSelectedTEGetFunctor<U8>
    {
        U8 get(LLViewerObject* o, S32) override { return o->getMaterial(); }
    } materialOf;
    U8 code = 0;
    const bool same = sel->getSelectedTEValue(&materialOf, code);
    s.canMaterial = editable && allVolume;
    if (!s.canMaterial)
    {
        LLViewerObject* top = sel->getPrimaryObject();
        while (top && !top->isAvatar() && top->getParent() && !((LLViewerObject*)top->getParent())->isAvatar())
            top = (LLViewerObject*)top->getParent();
        if (top)
            code = top->getMaterial();
    }
    s.physics.material = (s.canMaterial && !same) ? -1 : (int)code;

    s.physics.gravity     = object->getPhysicsGravity();
    s.physics.friction    = object->getPhysicsFriction();
    s.physics.density     = object->getPhysicsDensity();
    s.physics.restitution = object->getPhysicsRestitution();
    s.physics.shape       = object->getPhysicsShapeType();
    const bool primAllowed = !mesh || (object->getVolume() && gMeshRepo.hasPhysicsShape(object->getVolume()->getParams().getSculptID()));
    if (primAllowed)
        s.physics.shapes.push_back(0);
    s.physics.shapes.push_back(2);
    s.physics.shapes.push_back(1);
    s.canShape = editable && !object->isPermanentEnforced() && !root->isPermanentEnforced();
    return s;
}

void SLObjectFeatures::setLight(LLViewerObject* object, bool on)
{
    if (LLVOVolume* vol = volumeOf(object))
        vol->setIsLight(on);
}

void SLObjectFeatures::setLightValue(LLViewerObject* object, LightField field, float value)
{
    LLVOVolume* vol = volumeOf(object);
    if (!vol)
        return;
    LLVector3 spot = vol->getSpotLightParams();
    switch (field)
    {
    case LightField::Intensity:
        vol->setLightIntensity(value);
        return;
    case LightField::Radius:
        vol->setLightRadius(value);
        return;
    case LightField::Falloff:
        vol->setLightFalloff(value);
        return;
    case LightField::FieldOfView:
        spot.mV[0] = value;
        break;
    case LightField::Focus:
        spot.mV[1] = value;
        break;
    case LightField::Ambiance:
        spot.mV[2] = value;
        break;
    }
    if (vol->isLightSpotlight())
        vol->setSpotLightParams(spot);
}

void SLObjectFeatures::setLightColour(LLViewerObject* object, const LLColor4& colour)
{
    if (LLVOVolume* vol = volumeOf(object))
        vol->setLightSRGBColor(LLColor3(colour));
}

void SLObjectFeatures::setLightValues(LLViewerObject* object, const Light& light, const LLUUID& item)
{
    LLVOVolume* vol = volumeOf(object);
    if (!vol)
        return;
    vol->setLightIntensity(light.intensity);
    vol->setLightRadius(light.radius);
    vol->setLightFalloff(light.falloff);
    vol->setLightSRGBColor(LLColor3(light.colour));
    if (light.texture.notNull())
    {
        if (!vol->isLightSpotlight())
            setLightTexture(object, light.texture, item);
        else
        {
            if (vol->getLightTextureID() != light.texture)
                setLightTexture(object, light.texture, item);
            vol->setSpotLightParams(LLVector3(light.fov, light.focus, light.ambiance));
        }
    }
    else if (vol->isLightSpotlight())
        setLightTexture(object, light.texture, item);
}

void SLObjectFeatures::setLightTexture(LLViewerObject* object, const LLUUID& asset, const LLUUID& item_id)
{
    LLVOVolume* vol = volumeOf(object);
    if (!vol)
        return;
    LLViewerInventoryItem* item = gInventory.getItem(item_id);
    if (item && vol->isAttachment())
    {
        const LLPermissions& perm = item->getPermissions();
        if ((perm.getMaskBase() & PERM_ITEM_UNRESTRICTED) != PERM_ITEM_UNRESTRICTED)
            return;
    }
    if (item && !item->getPermissions().allowOperationBy(PERM_COPY, gAgent.getID()))
        LLToolDragAndDrop::handleDropMaterialProtections(vol, item, LLToolDragAndDrop::SOURCE_AGENT, LLUUID::null);
    vol->setLightTextureID(asset);
}

void SLObjectFeatures::setProbe(LLViewerObject* object, bool on, std::function<void()> onCancel)
{
    LLVOVolume* vol = volumeOf(object);
    if (!vol)
        return;
    if (on && !vol->isReflectionProbe())
    {
        LLPointer<LLViewerObject> keep = object;
        LLNotificationsUtil::add("ReflectionProbeApplied", LLSD(), LLSD(),
                                 [keep, onCancel](const LLSD& notification, const LLSD& response) {
                                     if (LLNotificationsUtil::getSelectedOption(notification, response) == 0)
                                         makeProbe(keep.get());
                                     else if (onCancel)
                                         onCancel();
                                     return false;
                                 });
        return;
    }
    if (on)
        notifyCantSelectProbe();
    else if (object->flagPhantom())
    {
        LLViewerObject* root = object->getRootEdit();
        if (root != object || object->numChildren() > 0)
            object->setFlags(FLAGS_PHANTOM, false);
    }
    vol->setIsReflectionProbe(on);
}

void SLObjectFeatures::setProbeValues(LLViewerObject* object, const Probe& probe)
{
    LLVOVolume* vol = volumeOf(object);
    if (!vol)
        return;
    vol->setReflectionProbeAmbiance(probe.ambiance);
    vol->setReflectionProbeNearClip(probe.nearClip);
    vol->setReflectionProbeIsDynamic(probe.dynamic);
    if (LLPipeline::RenderMirrors)
        vol->setReflectionProbeIsMirror(probe.mirror);
    const bool mirror = vol->getReflectionProbeIsMirror();
    const bool box    = probe.box || mirror;
    if (vol->setReflectionProbeIsBox(box))
    {
        LLSelectMgr* mgr = LLSelectMgr::getInstance();
        mgr->selectionUpdatePhantom(true);
        mgr->selectionSetGLTFMaterial(LLUUID::null);
        mgr->selectionSetAlphaOnly(0.f);
        U8 profile = LL_PCODE_PROFILE_SQUARE, path = LL_PCODE_PATH_LINE;
        if (!box)
        {
            profile = LL_PCODE_PROFILE_CIRCLE_HALF;
            path    = LL_PCODE_PATH_CIRCLE;
            const F32 scale = vol->getScale().mV[0];
            vol->setScale(LLVector3(scale, scale, scale), false);
            mgr->sendMultipleUpdate(UPD_ROTATION | UPD_POSITION | UPD_SCALE);
        }
        LLVolumeParams params;
        params.getProfileParams().setCurveType(profile);
        params.getPathParams().setCurveType(path);
        object->updateVolume(params);
    }
}

void SLObjectFeatures::setFlexible(LLViewerObject* object, bool on, std::function<void()> onCancel)
{
    if (!volumeOf(object))
        return;
    if (object->flagObjectPermanent())
    {
        LLPointer<LLViewerObject> keep = object;
        LLNotificationsUtil::add("PathfindingLinksets_ChangeToFlexiblePath", LLSD(), LLSD(),
                                 [keep, on, onCancel](const LLSD& notification, const LLSD& response) {
                                     if (LLNotificationsUtil::getSelectedOption(notification, response) == 0)
                                         sendFlexible(keep.get(), on);
                                     else if (onCancel)
                                         onCancel();
                                     return false;
                                 });
        return;
    }
    sendFlexible(object, on);
}

void SLObjectFeatures::setFlexValues(LLViewerObject* object, const Flex& flex)
{
    if (!volumeOf(object))
        return;
    LLFlexibleObjectData* current = (LLFlexibleObjectData*)object->getParameterEntry(LLNetworkData::PARAMS_FLEXIBLE);
    if (!current)
        return;
    LLFlexibleObjectData data = *current;
    data.setSimulateLOD(flex.softness);
    data.setGravity(flex.gravity);
    data.setTension(flex.tension);
    data.setAirFriction(flex.drag);
    data.setWindSensitivity(flex.wind);
    LLVector3 force(flex.force[0], flex.force[1], flex.force[2]);
    data.setUserForce(force);
    object->setParameterEntry(LLNetworkData::PARAMS_FLEXIBLE, data, true);
}

void SLObjectFeatures::setAnimatedMesh(LLViewerObject* object, bool on)
{
    LLVOVolume* vol = volumeOf(object);
    if (!vol)
        return;
    const U32 flags     = vol->getExtendedMeshFlags();
    const U32 new_flags = on ? (flags | LLExtendedMeshParams::ANIMATED_MESH_ENABLED_FLAG)
                             : (flags & ~LLExtendedMeshParams::ANIMATED_MESH_ENABLED_FLAG);
    if (new_flags != flags)
        vol->setExtendedMeshFlags(new_flags);
    refreshBakes(vol);
}

void SLObjectFeatures::setPhysicsShape(U8 shape)
{
    LLSelectMgr::getInstance()->selectionSetPhysicsType(shape);
    if (LLViewerObject* first = LLSelectMgr::getInstance()->getSelection()->getFirstObject())
        first->getObjectCost();
}

void SLObjectFeatures::setPhysicsValue(PhysField field, float value)
{
    LLSelectMgr* mgr = LLSelectMgr::getInstance();
    switch (field)
    {
    case PhysField::Gravity:
        mgr->selectionSetGravity(value);
        break;
    case PhysField::Friction:
        mgr->selectionSetFriction(value);
        break;
    case PhysField::Density:
        mgr->selectionSetDensity(value);
        break;
    case PhysField::Restitution:
        mgr->selectionSetRestitution(value);
        break;
    }
}

void SLObjectFeatures::setMaterial(U8 code)
{
    struct ApplyPreset : public LLSelectedObjectFunctor
    {
        slbuild::PhysicsPreset preset;
        bool apply(LLViewerObject* object) override
        {
            if (object->permModify())
            {
                object->setPhysicsGravity(preset.gravity);
                object->setPhysicsFriction(preset.friction);
                object->setPhysicsDensity(preset.density);
                object->setPhysicsRestitution(preset.restitution);
            }
            return true;
        }
    } apply;
    apply.preset = slbuild::materialPreset(code);
    LLSelectMgr::getInstance()->getSelection()->applyToObjects(&apply);
    LLSelectMgr::getInstance()->selectionSetMaterial(code);
}

void SLObjectFeatures::setMaterialWithPhysics(U8 code)
{
    setMaterial(code);
    const slbuild::PhysicsPreset preset = slbuild::materialPreset(code);
    LLSelectMgr* mgr = LLSelectMgr::getInstance();
    mgr->selectionSetGravity(preset.gravity);
    mgr->selectionSetFriction(preset.friction);
    mgr->selectionSetDensity(preset.density);
    mgr->selectionSetRestitution(preset.restitution);
}
