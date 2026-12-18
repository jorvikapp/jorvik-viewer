// #703 The Features model (decision 29, one model for classic Edit's Features panel and the new interface's Edit window):
// light, reflection probe, flexible path, physics and animated mesh, read and sent the way classic's LLPanelVolume does.
// Light, probe, flexible path and animated mesh act on one object (classic's mObject, see target()); physics and the
// material act on the whole selection, as classic's selectionSet* calls do.
#pragma once

#include "llpointer.h"
#include "lluuid.h"
#include "slbuildrules.h"
#include "stdtypes.h"
#include "v4color.h"

#include <functional>
#include <string>
#include <vector>

class LLViewerObject;

class SLObjectFeatures
{
public:
    enum class LightField { Intensity, Radius, Falloff, FieldOfView, Focus, Ambiance };
    enum class PhysField { Gravity, Friction, Density, Restitution };

    struct Light
    {
        bool    on = false;
        LLColor4 colour;               // sRGB, as classic's swatch
        float   intensity = 0.f, radius = 0.f, falloff = 0.f;
        LLUUID  texture;               // the projector texture; null when it projects nothing
        float   fov = 0.f, focus = 0.f, ambiance = 0.f;
    };
    struct Probe
    {
        bool  on = false, box = false, dynamic = false, mirror = false;
        float ambiance = 0.f, nearClip = 0.f;
    };
    struct Flex
    {
        bool  on = false;
        int   softness = 0;            // classic's sections (SimulateLOD)
        float gravity = 0.f, drag = 0.f, wind = 0.f, tension = 0.f;
        float force[3] = { 0.f, 0.f, 0.f };
    };
    struct Physics
    {
        U8    shape = 0;               // 0 prim, 1 none, 2 convex hull (classic's combo values)
        std::vector<U8> shapes;        // the shapes this object allows, in classic's order
        int   material = 0;            // LL_MCODE_*; -1 when the selection differs, 7 for legacy Light (Fullbright)
        float gravity = 0.f, friction = 0.f, density = 0.f, restitution = 0.f;
    };

    struct State
    {
        bool    any = false;
        slbuild::FeatureShown shown;
        bool    canModify = false;     // light, probe, flexible (classic's editable && single_volume)
        bool    canMaterial = false;   // classic: editable && every selected prim a volume
        bool    canShape = false;
        bool    canAnimated = false;
        bool    mirrorsEnabled = false;
        Light   light;
        Probe   probe;
        Flex    flex;
        Physics physics;
        bool    animated = false;
    };

    // The object Light, Probe, Flexible and Animated mesh change: the first root, else the first object (classic getState).
    static LLViewerObject* target(LLViewerObject** root = nullptr);
    static State read();

    // ---- One object (classic passes its mObject; the native window passes target()) ----
    static void setLight(LLViewerObject* object, bool on);
    static void setLightValue(LLViewerObject* object, LightField field, float value);
    static void setLightColour(LLViewerObject* object, const LLColor4& colour);
    // Every light value at once (classic's onCommitLight); item is the texture's inventory item, if any.
    static void setLightValues(LLViewerObject* object, const Light& light, const LLUUID& item);
    // A texture turns the light into a projector with classic's default spot values; null turns it back.
    static void setLightTexture(LLViewerObject* object, const LLUUID& asset, const LLUUID& item);
    // Turning a probe on asks first (classic's ReflectionProbeApplied); onCancel runs when the answer is no.
    static void setProbe(LLViewerObject* object, bool on, std::function<void()> onCancel = nullptr);
    static void setProbeValues(LLViewerObject* object, const Probe& probe);
    // A pathfinding-permanent object asks first (classic's PathfindingLinksets_ChangeToFlexiblePath).
    static void setFlexible(LLViewerObject* object, bool on, std::function<void()> onCancel = nullptr);
    static void setFlexValues(LLViewerObject* object, const Flex& flex);
    static void setAnimatedMesh(LLViewerObject* object, bool on);

    // ---- The selection ----
    static void setPhysicsShape(U8 shape);
    static void setPhysicsValue(PhysField field, float value);
    // The material and the four numbers it brings (slbuild::materialPreset).
    static void setMaterial(U8 code);
    // The native window's material: classic's, then its four numbers sent (plan: "the material fills its four numbers").
    static void setMaterialWithPhysics(U8 code);
};
