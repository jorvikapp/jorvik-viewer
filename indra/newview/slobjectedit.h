// #703 The object model (decision 29, one model for classic Edit's Object panel and the new interface's Edit window):
// reading the selection and sending placement, flags and shape the classic panel's way. The classic panel calls the
// per-object sends with its one object; the native window calls the selection setters, which run the same sends on
// every selected object and then send once.
#pragma once

#include "llvolume.h"
#include "slbuildrules.h"
#include "v3math.h"

#include <string>
#include <vector>

class LLViewerObject;

class SLObjectEdit
{
public:
    // The Shape group's values as the fields show them (classic LLPanelObject's spinners).
    struct ShapeEdit
    {
        slbuild::Shape type    = slbuild::Shape::Box;
        slbuild::Shape wasType = slbuild::Shape::Box; // the type the scale fields were shown for (taper reads 1 - ratio)
        slbuild::Hole  hole    = slbuild::Hole::Same;
        float cutBegin = 0.f, cutEnd = 1.f, advCutBegin = 0.f, advCutEnd = 1.f;
        float hollow = 0.f; // %
        float twistBegin = 0.f, twist = 0.f;
        float scaleX = 0.f, scaleY = 0.f; // taper (box, cylinder, prism) or hole size (torus, tube, ring), as shown
        float skew = 0.f, taperX = 0.f, taperY = 0.f, radiusOffset = 0.f, revolutions = 1.f, shearX = 0.f, shearY = 0.f;
    };

    enum class Flag { Locked, Physical, Temporary, Phantom };
    enum class Tri { Off, On, Mixed };

    struct State
    {
        bool                      any   = false;
        std::string               name;
        int                       links = 0;
        slbuild::SelectKind       kind  = slbuild::SelectKind::World;
        std::vector<slbuild::Vec3> position, size, rotation; // per edited object; rotation in degrees
        bool                      canMove = false, canScale = false, canRotate = false;
        Tri                       locked = Tri::Off, physical = Tri::Off, temporary = Tri::Off, phantom = Tri::Off;
        bool                      canLock = false, canPhysical = false, canTemporary = false, canPhantom = false;
        bool                      volume = false;      // one volume whose shape can be shown
        bool                      shapeEditable = false;
        bool                      mesh = false;
        ShapeEdit                 shape;
        slbuild::FieldLocks       locks;
        float                     landImpact = 0.f;
        bool                      landImpactPending = false;
        int                       changed = 0;
    };

    // ---- The classic panel's sends, for one object (mObject, its root mRootObject) ----

    // What the fields should show after a send clamped or refused a value (classic set its spinners).
    struct Shown
    {
        bool      x = false, y = false, z = false;
        LLVector3 v;
    };
    // sendNow: send the update when the mouse is up (classic); false while several objects are set, then sendUpdate().
    static Shown sendPosition(LLViewerObject* object, LLViewerObject* root, LLVector3 newpos, bool btnDown, bool sendNow = true);
    static bool  sendScale(LLViewerObject* object, const LLVector3& newscale, bool btnDown, bool& sizeChanged, bool sendNow = true);
    static bool  sendRotation(LLViewerObject* object, LLViewerObject* root, LLVector3 newRotDegrees, LLVector3& curEulerDegrees,
                              bool btnDown, bool sendNow = true);
    static void  sendFlag(Flag flag, bool value);
    // The shape's volume params from the fields (classic getVolumeParams); a cut the fields allow but the object cannot
    // (begin past end) comes back corrected in `edit`.
    static void  volumeParams(LLViewerObject* object, ShapeEdit& edit, LLVolumeParams& params);
    // The rest of classic onCommitParametric: sculpt on or off, then the volume.
    static void  applyVolume(LLViewerObject* object, LLVolumeParams& params, bool sculpt);

    // ---- The selection (the native window) ----
    static State read();
    static void  setPosition(int axis, double value);
    static void  setSize(int axis, double value);
    static void  setRotation(int axis, double value);
    static void  setFlag(Flag flag, bool value);
    static void  setShape(const ShapeEdit& edit);
    static void  resetChanged();
    // Moves whenever the set of selected objects changes (a typed value is committed only to the selection it was typed for).
    static U32   selectionVersion();
    static void  stepSelection(slbuild::StepMode mode, slbuild::StepDir dir, bool include);
    // The selection stepping makes (classic's part stepping): a typed classic field left first, the rest deselected
    // unless `add`, then `part` alone, or its `face` alone (-1: the whole part). The Links tab selects through it too.
    static void  selectPart(LLViewerObject* part, int face, bool add, bool faces = false); // faces: a Face tool selection, even with no face (-1)

    static slbuild::Shape shapeOf(const LLVolumeParams& params, bool sculpt);
};
