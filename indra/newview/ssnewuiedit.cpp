// #703 The Edit window (decision 29, board 33): classic Edit (LLFloaterTools) as a workbench on the window framework.
// Build mode stays one (SLBuildMode): opening this window begins it and closing it ends it, as the classic floater's
// onOpen / onClose. What the Object tab reads and sends is the shared object model (SLObjectEdit), the same calls the
// classic Object panel makes; the options and the selection line are the shared rules (slbuildrules.h). The document is
// SSNewUIEditDocs::kEditRml, its model ssnewuieditview.h.
#include "llviewerprecompiledheaders.h"

#include "ssnewuiwindow.h"
#include "jvcurrency.h"
#include "slstandardkeys.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuiwindowroute.h"
#include "ssnewuieditdocs.h"
#include "ssnewuieditview.h"
#include "ssnewui.h"
#include "ssnewuifieldfocus.h"
#include "ssnewuiinventoryrules.h"
#include "ssnewuitexpicker.h"
#include "ssnewuicolorpicker.h"
#include <RmlUi/Core/Elements/ElementFormControlInput.h>

#include "slbuildmode.h"
#include "slbuildrules.h"
#include "slfaceedit.h"
#include "sllandedit.h"
#include "sllinkset.h"
#include "slobjectcontents.h"
#include "slobjectedit.h"
#include "slobjectundo.h"
#include "slobjectfeatures.h"
#include "slobjectgeneral.h"
#include "ssrmluiatlas.h"
#include "sltoolalign.h"
#include "vkgfx/llvulkancontext.h" // probeAmbianceEffect: the probe Ambiance note

#include "llapp.h"
#include "llavatarappearancedefines.h"
#include "llavataractions.h"
#include "llcallbacklist.h"
#include "llagent.h"
#include "llcolorswatch.h"
#include "llfloatermediasettings.h"
#include "llgltfmaterial.h"
#include "llmaterialeditor.h"
#include "llmediaentry.h"
#include "llnotificationsutil.h"
#include "llpluginclassmedia.h"
#include "lltrans.h"
#include "llviewermedia.h"
#include "llviewerregion.h"
#include "llinventoryfunctions.h"
#include "llinventorymodel.h"
#include "llgroupactions.h"
#include "llaccountingcostmanager.h"
#include "llfloaterobjectweights.h" // LLCrossParcelFunctor
#include "llparcel.h"
#include "llviewerparcelmgr.h"
#include "llfloaterreg.h"
#include "llfloatertools.h"
#include "llselectmgr.h"
#include "lleditmenuhandler.h"
#include "lltexturectrl.h"
#include "lltimer.h"
#include "lltoolcomp.h"
#include "lltoolplacer.h"
#include "slprimdefaults.h"
#include "lltoolface.h"
#include "lltoolmgr.h"
#include "lltoolobjpicker.h"
#include "llviewercamera.h"
#include "llagentcamera.h"
#include "llviewerobjectlist.h"
#include "llkeyboard.h"
#include "llview.h"
#include "llviewercontrol.h"
#include "llviewerobject.h"
#include "llviewertexture.h"
#include "llrootview.h"
#include "llviewerwindow.h"
#include "llui.h"
#include "lluictrlfactory.h"
#include "llwindow.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Core/SystemInterface.h>

#include <algorithm>
#include <set>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <map>
#include <memory>

namespace ssedit
{
inline bool operator==(const Seg& a, const Seg& b) { return a.label == b.label && a.on == b.on; }
inline bool operator==(const Crumb& a, const Crumb& b)
{
    return a.label == b.label && a.tip == b.tip && a.level == b.level && a.cur == b.cur && a.sep == b.sep;
}
inline bool operator==(const Cell& a, const Cell& b) { return a.text == b.text && a.id == b.id; }
inline bool operator==(const PlaceRow& a, const PlaceRow& b)
{
    return a.label == b.label && a.unit == b.unit && a.cells == b.cells && a.changed == b.changed && a.locked == b.locked && a.why == b.why &&
           a.tip == b.tip && a.copyTip == b.copyTip && a.pasteTip == b.pasteTip;
}
inline bool operator==(const ShapeRow& a, const ShapeRow& b)
{
    return a.kind == b.kind && a.label == b.label && a.a == b.a && a.b == b.b && a.ida == b.ida && a.idb == b.idb &&
           a.readOnly == b.readOnly;
}
inline bool operator==(const Flag& a, const Flag& b)
{
    return a.label == b.label && a.on == b.on && a.mixed == b.mixed && a.enabled == b.enabled;
}
inline bool operator==(const PermCell& a, const PermCell& b)
{
    return a.show == b.show && a.on == b.on && a.mixed == b.mixed && a.enabled == b.enabled;
}
inline bool operator==(const Num& a, const Num& b) { return a.label == b.label && a.id == b.id && a.text == b.text && a.changed == b.changed; }
inline bool operator==(const TexMap& a, const TexMap& b)
{
    return a.label == b.label && a.name == b.name && a.id == b.id && a.pic == b.pic && a.tint == b.tint && a.menuLabel == b.menuLabel &&
           a.menu == b.menu && a.menuId == b.menuId && a.empty == b.empty && a.tintOn == b.tintOn && a.changed == b.changed &&
           a.metalRough == b.metalRough && a.picking == b.picking;
}
inline bool operator==(const ContentRow& a, const ContentRow& b)
{
    return a.name == b.name && a.kind == b.kind && a.deco == b.deco && a.selected == b.selected && a.renaming == b.renaming && a.noCopy == b.noCopy &&
           a.noModify == b.noModify && a.noTransfer == b.noTransfer;
}
inline bool operator==(const LinkRow& a, const LinkRow& b)
{
    return a.number == b.number && a.name == b.name && a.tip == b.tip && a.root == b.root && a.selected == b.selected && a.off == b.off;
}
inline bool operator==(const FaceRow& a, const FaceRow& b)
{
    return a.number == b.number && a.pic == b.pic && a.colour == b.colour && a.type == b.type && a.alpha == b.alpha &&
           a.texture == b.texture && a.empty == b.empty && a.selected == b.selected;
}
} // namespace ssedit

namespace
{
constexpr char kKind[]      = "edit";
constexpr F64  kReadPeriod  = 0.1; // values moved in the world (a drag, a script) show within this
constexpr F64  kScrubPeriod = 0.1; // a scrubbed value is sent at most this often, and once more at the end

// The tool row: what dragging does. Face is not here: it is a scope (Linkset | Link | Face), what a click selects.
const char* const  kToolLabels[] = { "Move", "Rotate", "Stretch", "Align" };
const slbuild::Tool kToolOf[]    = { slbuild::Tool::Move, slbuild::Tool::Rotate, slbuild::Tool::Stretch, slbuild::Tool::Align };
// their tip cards: classic's keys (Ctrl held on Move rotates, Ctrl+Shift stretches: LLToolCompTranslate::getOverrideTool)
struct ToolTip { const char* what; const char* key; const char* line; };
const ToolTip kToolTips[] = {
    { "Dragging an arrow or a plane moves the selection.", "Ctrl 3", "opens Edit on Move · Ctrl held rotates, Ctrl Shift held stretches" },
    { "Dragging a ring turns the selection around it.", "Ctrl", "hold while on Move" },
    { "Dragging a handle resizes the selection; a corner keeps its proportions.", "Ctrl Shift", "hold while on Move" },
    { "Lines up the selected objects' sides or centers.", "", "" },
};
static_assert(std::size(kToolTips) == std::size(kToolLabels), "a tip per tool");
const char* const kTabLabels[]  = { "General", "Object", "Features", "Texture", "Content", "Links" };
const char* const kRowLabels[]  = { "Position", "Size", "Rotation" };
const int         kRowDecimals[] = { 3, 3, 2 };
const char* const kAxisIds[]    = { "x", "y", "z" };
const char* const kFlagLabels[] = { "Locked", "Physical", "Temporary", "Phantom" };
const SLObjectEdit::Flag kFlags[] = { SLObjectEdit::Flag::Locked, SLObjectEdit::Flag::Physical, SLObjectEdit::Flag::Temporary,
                                      SLObjectEdit::Flag::Phantom };

struct TypeName
{
    slbuild::Shape shape;
    const char*    label;
};
const TypeName kTypes[] = { { slbuild::Shape::Box, "Box" },       { slbuild::Shape::Cylinder, "Cylinder" },
                            { slbuild::Shape::Prism, "Prism" },   { slbuild::Shape::Sphere, "Sphere" },
                            { slbuild::Shape::Torus, "Torus" },   { slbuild::Shape::Tube, "Tube" },
                            { slbuild::Shape::Ring, "Ring" },     { slbuild::Shape::Sculpt, "Sculpted" } };
const char* const kHoles[] = { "Default", "Circle", "Square", "Triangle" };

const char* typeLabel(slbuild::Shape s)
{
    if (s == slbuild::Shape::Mesh)
        return "Mesh";
    for (const TypeName& t : kTypes)
        if (t.shape == s)
            return t.label;
    return "";
}

// A Shape field: where its value lives in ShapeEdit, how it reads and the range classic's spinner allows.
struct ShapeField
{
    const char* id;
    float SLObjectEdit::ShapeEdit::*value;
    int         decimals;
    const char* unit;
    float       lo, hi, step;
};
const ShapeField kShapeFields[] = {
    { "es-hollow", &SLObjectEdit::ShapeEdit::hollow, 0, "%", 0.f, 95.f, 1.f },
    { "es-cutb", &SLObjectEdit::ShapeEdit::cutBegin, 3, "", 0.f, 0.98f, 0.025f },
    { "es-cute", &SLObjectEdit::ShapeEdit::cutEnd, 3, "", 0.02f, 1.f, 0.025f },
    { "es-advb", &SLObjectEdit::ShapeEdit::advCutBegin, 3, "", 0.f, 0.98f, 0.025f },
    { "es-adve", &SLObjectEdit::ShapeEdit::advCutEnd, 3, "", 0.02f, 1.f, 0.025f },
    { "es-twb", &SLObjectEdit::ShapeEdit::twistBegin, 0, "\xC2\xB0", -360.f, 360.f, 5.f },
    { "es-twe", &SLObjectEdit::ShapeEdit::twist, 0, "\xC2\xB0", -360.f, 360.f, 5.f },
    { "es-sx", &SLObjectEdit::ShapeEdit::scaleX, 2, "", -1.f, 1.f, 0.05f },
    { "es-sy", &SLObjectEdit::ShapeEdit::scaleY, 2, "", -1.f, 1.f, 0.05f },
    { "es-shx", &SLObjectEdit::ShapeEdit::shearX, 2, "", -0.5f, 0.5f, 0.05f },
    { "es-shy", &SLObjectEdit::ShapeEdit::shearY, 2, "", -0.5f, 0.5f, 0.05f },
    { "es-tpx", &SLObjectEdit::ShapeEdit::taperX, 2, "", -1.f, 1.f, 0.05f },
    { "es-tpy", &SLObjectEdit::ShapeEdit::taperY, 2, "", -1.f, 1.f, 0.05f },
    { "es-skew", &SLObjectEdit::ShapeEdit::skew, 2, "", -0.95f, 0.95f, 0.05f },
    { "es-rad", &SLObjectEdit::ShapeEdit::radiusOffset, 2, "", -1.f, 1.f, 0.05f },
    { "es-rev", &SLObjectEdit::ShapeEdit::revolutions, 2, "", 1.f, 4.f, 0.1f },
};
const ShapeField* shapeField(const std::string& id)
{
    for (const ShapeField& f : kShapeFields)
        if (id == f.id)
            return &f;
    return nullptr;
}

// A typed number: its digits, the unit and spaces around them ignored; false for anything else ("mixed", empty).
bool parseNumber(const std::string& text, double& out)
{
    std::string s;
    for (char c : text)
        if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == ',' || c == 'e' || c == 'E')
            s += c == ',' ? '.' : c;
    if (s.empty())
        return false;
    char* end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(v))
        return false;
    out = v;
    return true;
}

// Classic's clipboard text for a vector ("<x, y, z>", LLPanelObject::onCopyPos).
std::string vectorText(const slbuild::Vec3& v) { return llformat("<%g, %g, %g>", v.x, v.y, v.z); }
bool        parseVector(const std::string& text, slbuild::Vec3& out)
{
    double x = 0, y = 0, z = 0;
    const size_t open = text.find('<');
    const std::string body = open == std::string::npos ? text : text.substr(open + 1);
    if (std::sscanf(body.c_str(), " %lf , %lf , %lf", &x, &y, &z) != 3)
        return false;
    out.x = x;
    out.y = y;
    out.z = z;
    return true;
}

slbuild::Tool currentTool(bool& creating, bool& known)
{
    LLTool* t = LLToolMgr::getInstance()->getCurrentTool();
    creating  = t == LLToolCompCreate::getInstance();
    known     = true;
    if (t == LLToolCompRotate::getInstance())
        return slbuild::Tool::Rotate;
    if (t == LLToolCompScale::getInstance())
        return slbuild::Tool::Stretch;
    if (t == LLToolFace::getInstance())
        return slbuild::Tool::Face;
    if (t == SLToolAlign::getInstance())
        return slbuild::Tool::Align;
    known = t == LLToolCompTranslate::getInstance();
    return slbuild::Tool::Move;
}

// index: slbuild::Tool's order (Move, Rotate, Stretch, Face, Align)
void selectTool(int index)
{
    LLToolset* set = LLToolMgr::getInstance()->getCurrentToolset();
    if (!set)
        return;
    switch (index)
    {
    case 0: set->selectTool(LLToolCompTranslate::getInstance()); break;
    case 1: set->selectTool(LLToolCompRotate::getInstance()); break;
    case 2: set->selectTool(LLToolCompScale::getInstance()); break;
    case 3: set->selectTool(LLToolFace::getInstance()); break;
    case 4: set->selectTool(SLToolAlign::getInstance()); break;
    default: break;
    }
}

// Create's shapes (board 33g): classic's fifteen in its order, each with classic's picture and pcode.
struct Shape
{
    const char* label;
    const char* icon;
    LLPCode     pcode;
};
const Shape kShapes[] = {
    { "Cube", "Object_Cube", LL_PCODE_CUBE },
    { "Prism", "Object_Prism", LL_PCODE_PRISM },
    { "Pyramid", "Object_Pyramid", LL_PCODE_PYRAMID },
    { "Tetrahedron", "Object_Tetrahedron", LL_PCODE_TETRAHEDRON },
    { "Cylinder", "Object_Cylinder", LL_PCODE_CYLINDER },
    { "Half cylinder", "Object_Hemi_Cylinder", LL_PCODE_CYLINDER_HEMI },
    { "Cone", "Object_Cone", LL_PCODE_CONE },
    { "Half cone", "Object_Hemi_Cone", LL_PCODE_CONE_HEMI },
    { "Sphere", "Object_Sphere", LL_PCODE_SPHERE },
    { "Half sphere", "Object_Hemi_Sphere", LL_PCODE_SPHERE_HEMI },
    { "Torus", "Object_Torus", LL_PCODE_TORUS },
    { "Tube", "Object_Tube", LLViewerObject::LL_VO_SQUARE_TORUS },
    { "Ring", "Object_Ring", LLViewerObject::LL_VO_TRIANGLE_TORUS },
    { "Tree", "Object_Tree", LL_PCODE_LEGACY_TREE },
    { "Grass", "Object_Grass", LL_PCODE_LEGACY_GRASS },
};

// "0.5 m", or "0.5 × 1 × 0.25 m" (Preferences > Building's default size, as classic's placer reads it)
std::string newPrimSize()
{
    const LLVector3 s = SLPrimDefaults::getNewPrimScale(LLVector3(0.5f, 0.5f, 0.5f));
    if (s.mV[0] == s.mV[1] && s.mV[1] == s.mV[2])
        return llformat("%g m", s.mV[0]);
    return llformat("%g \xC3\x97 %g \xC3\x97 %g m", s.mV[0], s.mV[1], s.mV[2]);
}

// A folding group: where its open and pinned state live in the view. Object 0-2, General 3-5, Features 6-9, Texture
// 10-13; 14 the PBR material's maps (folded by the chevron left of the material, remembered as a pin is); Links 15-16.
struct Group
{
    bool ssedit::View::*open;
    const char*         openName;
};
const Group kGroups[] = {
    { &ssedit::View::placeOpen, "placeOpen" },
    { &ssedit::View::behaveOpen, "behaveOpen" },
    { &ssedit::View::shapeOpen, "shapeOpen" },
    { &ssedit::View::clickOpen, "clickOpen" },
    { &ssedit::View::permOpen, "permOpen" },
    { &ssedit::View::saleOpen, "saleOpen" },
    { &ssedit::View::lightOpen, "lightOpen" },
    { &ssedit::View::flexOpen, "flexOpen" },
    { &ssedit::View::probeOpen, "probeOpen" },
    { &ssedit::View::physOpen, "physOpen" },
    { &ssedit::View::surfOpen, "surfOpen" },
    { &ssedit::View::matOpen, "matOpen" },
    { &ssedit::View::tplOpen, "tplOpen" },
    { &ssedit::View::mediaOpen, "mediaOpen" },
    { &ssedit::View::mapsOpen, "mapsOpen" },
    { &ssedit::View::linksOpen, "linksOpen" },
    { &ssedit::View::facesOpen, "facesOpen" },
};
constexpr int kGroupCount = int(std::size(kGroups));

// The groups' folding, kept while the viewer runs (one Edit window at a time).
std::array<bool, kGroupCount> gOpen = [] { std::array<bool, kGroupCount> a; a.fill(true); return a; }();
int                 gTab = 1;

// A Features number: its input, label, the group it belongs to, how it reads (rule 4.6; -1: whole, thousands separated)
// and the range and step of classic's spinner (floater_tools.xml).
enum class FeatGroup { Light, Projector, Flex, Force, Probe, Physics };
struct FeatField
{
    const char* id;
    const char* label;
    FeatGroup   group;
    int         decimals;
    const char* unit;
    float       lo, hi, step;
};
const FeatField kFeatFields[] = {
    { "ef-li", "Intensity", FeatGroup::Light, 2, "", 0.f, 1.f, 0.05f },
    { "ef-lr", "Radius", FeatGroup::Light, 1, "m", 0.f, 20.f, 0.5f },
    { "ef-lf", "Falloff", FeatGroup::Light, 2, "", 0.f, 2.f, 0.25f },
    { "ef-fov", "Field of view", FeatGroup::Projector, 2, "", 0.f, 3.f, 0.1f },
    { "ef-foc", "Focus", FeatGroup::Projector, 2, "", -20.f, 20.f, 0.5f },
    { "ef-amb", "Ambiance", FeatGroup::Projector, 2, "", 0.f, 1.f, 0.05f },
    { "ef-fs", "Softness", FeatGroup::Flex, 0, "", 0.f, 3.f, 1.f },
    { "ef-fg", "Gravity", FeatGroup::Flex, 2, "", -10.f, 10.f, 0.5f },
    { "ef-fd", "Drag", FeatGroup::Flex, 2, "", 0.f, 10.f, 0.5f },
    { "ef-fw", "Wind", FeatGroup::Flex, 2, "", 0.f, 10.f, 0.5f },
    { "ef-ft", "Tension", FeatGroup::Flex, 2, "", 0.f, 10.f, 0.5f },
    { "ef-fx", "X", FeatGroup::Force, 2, "", -10.f, 10.f, 0.1f },
    { "ef-fy", "Y", FeatGroup::Force, 2, "", -10.f, 10.f, 0.1f },
    { "ef-fz", "Z", FeatGroup::Force, 2, "", -10.f, 10.f, 0.1f },
    { "ef-pa", "Ambiance", FeatGroup::Probe, 2, "", 0.f, 100.f, 0.05f },
    { "ef-pc", "Near clip", FeatGroup::Probe, 2, "", 0.f, 1024.f, 0.05f },
    { "ef-g", "Gravity", FeatGroup::Physics, 2, "", -1.f, 28.f, 0.1f },
    { "ef-f", "Friction", FeatGroup::Physics, 2, "", 0.f, 255.f, 0.1f },
    { "ef-d", "Density", FeatGroup::Physics, -1, "", 1.f, 22587.f, 10.f },
    { "ef-r", "Restitution", FeatGroup::Physics, 2, "", 0.f, 1.f, 0.01f },
};
int featIndex(const std::string& id)
{
    for (int i = 0; i < int(std::size(kFeatFields)); ++i)
        if (id == kFeatFields[i].id)
            return i;
    return -1;
}

// Classic's physics shapes (LLViewerObject::PHYSICS_SHAPE_*), as the list shows them.
std::string physShapeLabel(U8 shape)
{
    return shape == 0 ? "Prim" : (shape == 2 ? "Convex hull" : "None");
}

std::string hexColour(const LLColor4& c)
{
    return llformat("#%02x%02x%02x", int(llclamp(c.mV[VRED], 0.f, 1.f) * 255.f + .5f), int(llclamp(c.mV[VGREEN], 0.f, 1.f) * 255.f + .5f),
                    int(llclamp(c.mV[VBLUE], 0.f, 1.f) * 255.f + .5f));
}

// ---- Texture (boards 33c, 33j, 33k): the selected faces as classic's texture panel reads them (FSPanelFace::updateUI,
// updateUIGLTF), through the face model's readers (SLFaceEdit::SelectedTE, SelectedTEMaterial) ----

// A value of every selected face: true when they all hold the same (within `tolerance`).
template <typename T, typename F> bool teRead(T& out, F f, bool tolerant = false, T tolerance = T())
{
    struct Get : public LLSelectedTEGetFunctor<T>
    {
        explicit Get(F fn) : mFn(fn) {}
        T get(LLViewerObject* object, S32 te) override { return mFn(object, te); }
        F mFn;
    } get(f);
    return LLSelectMgr::getInstance()->getSelection()->getSelectedTEValue(&get, out, tolerant, tolerance);
}

// How many different PBR materials the selected faces carry (none counts as one of them).
int materialCount()
{
    struct Count : public LLSelectedTEFunctor
    {
        std::set<LLUUID> ids;
        bool apply(LLViewerObject* object, S32 te) override
        {
            ids.insert(object->getRenderMaterialID(te));
            return true;
        }
    } count;
    LLSelectMgr::getInstance()->getSelection()->applyToTEs(&count);
    return int(count.ids.size());
}

const LLGLTFMaterial& renderMaterial(LLViewerObject* object, S32 te)
{
    static const LLGLTFMaterial sDefault;
    const LLTextureEntry* tep = object ? object->getTE(te) : nullptr;
    const LLGLTFMaterial* m = tep ? tep->getGLTFRenderMaterial() : nullptr;
    return m ? *m : sDefault;
}

constexpr int kBpMaps  = 3; // Diffuse, Normal, Specular (placement ids et-p-0..2)
constexpr int kPbrMaps = 4; // Base colour, Normal, Metallic-roughness, Emissive (et-p-3..6)
constexpr S32 kBumpyTexture = 18; // classic's "Use texture" bumpiness (FSPanelFace::BUMPY_TEXTURE)
constexpr S32 kShinyTexture = 4;  // classic's "Use texture" shininess (FSPanelFace::SHINY_TEXTURE)

struct TexRead
{
    bool     any = false, canModify = false, attachment = false, hasPbr = false, pbrAll = false, hasMedia = false;
    bool     hidesWater = false, isAlpha = false, missingAsset = false, planar = false, texgenSame = true;
    int      objects = 0;
    LLColor4 colour = LLColor4::white;
    bool     colourSame = true;
    F32      alpha = 1.f, glow = 0.f;
    bool     alphaSame = true, glowSame = true;
    LLUUID   map[kBpMaps];
    bool     mapSame[kBpMaps] = { true, true, true };
    U8       bump = 0, shiny = 0, fullbright = 0, gloss = 0, env = 0, alphaMode = 0, cutoff = 0;
    bool     bumpSame = true, shinySame = true, fullbrightSame = true, glossSame = true, envSame = true, alphaModeSame = true, cutoffSame = true;
    LLColor4 specColour = LLColor4::white;
    int      texgen = 0;
    F32      place[kBpMaps + kPbrMaps][5] = {};
    bool     placeSame[kBpMaps + kPbrMaps][5] = {};
    F32      rpm = 1.f;
    bool     rpmSame = true;
    // PBR
    LLUUID   material;
    bool     materialSame = true;
    LLUUID   pmap[kPbrMaps];
    bool     pmapSame[kPbrMaps] = { true, true, true, true };
    LLColor4 base = LLColor4::white, emissive = LLColor4::black; // sRGB as the swatches show them
    F32      pAlpha = 1.f, metal = 0.f, rough = 0.f, pCutoff = 0.5f;
    bool     baseSame = true, emissiveSame = true, pAlphaSame = true, metalSame = true, roughSame = true, pCutoffSame = true;
    std::string pAlphaMode = "OPAQUE";
    bool     pAlphaModeSame = true, doubleSided = false, doubleSidedSame = true;
    // media
    bool        canMedia = false;
    std::string mediaTitle, mediaUrl, mediaHow;
    bool        syncAvailable = false; // classic's mCheckSyncMaterials->isAvailable() (set by the window)
};

bool nearly(F32 a, F32 b, F32 eps = 0.0005f) { return std::fabs(a - b) <= eps; }

// Align planar faces is the panel's own state, not a setting (classic's checkbox): kept while the viewer runs.
bool gAlignPlanar = false;

TexRead readTexture()
{
    TexRead r;
    LLObjectSelectionHandle sel = LLSelectMgr::getInstance()->getSelection();
    LLViewerObject* first = sel->getFirstObject();
    if (!first || first->getPCode() != LL_PCODE_VOLUME)
        return r;
    r.any        = true;
    r.attachment = first->isAttachment();
    r.canModify  = true;
    for (LLObjectSelection::iterator it = sel->begin(); it != sel->end(); ++it)
    {
        LLViewerObject* o = (*it)->getObject();
        if (!o)
            continue;
        ++r.objects;
        r.canModify &= o->permModify() && !o->isPermanentEnforced();
    }

    using TE  = SLFaceEdit::SelectedTE;
    using MAT = SLFaceEdit::SelectedTEMaterial;
    TE::getColor(r.colour, r.colourSame);
    r.alphaSame = teRead<F32>(r.alpha, [](LLViewerObject* o, S32 te) { return o->getTE(te) ? o->getTE(te)->getColor().mV[VALPHA] : 1.f; }, true, 0.001f);
    TE::getGlow(r.glow, r.glowSame);
    TE::getTexId(r.map[0], r.mapSame[0]);
    MAT::getNormalID(r.map[1], r.mapSame[1]);
    MAT::getSpecularID(r.map[2], r.mapSame[2]);
    TE::getBumpmap(r.bump, r.bumpSame);
    TE::getShiny(r.shiny, r.shinySame);
    TE::getFullbright(r.fullbright, r.fullbrightSame);
    r.isAlpha = SLFaceEdit::selectionIsAlpha(&r.missingAsset);
    r.alphaMode = r.isAlpha ? LLMaterial::DIFFUSE_ALPHA_MODE_BLEND : LLMaterial::DIFFUSE_ALPHA_MODE_NONE;
    MAT::getCurrentDiffuseAlphaMode(r.alphaMode, r.alphaModeSame);
    r.glossSame  = teRead<U8>(r.gloss, [](LLViewerObject* o, S32 te) -> U8 {
        LLMaterialPtr m = o->getTE(te) ? o->getTE(te)->getMaterialParams() : LLMaterialPtr();
        return m.notNull() ? m->getSpecularLightExponent() : LLMaterial::DEFAULT_SPECULAR_LIGHT_EXPONENT; });
    r.envSame    = teRead<U8>(r.env, [](LLViewerObject* o, S32 te) -> U8 {
        LLMaterialPtr m = o->getTE(te) ? o->getTE(te)->getMaterialParams() : LLMaterialPtr();
        return m.notNull() ? m->getEnvironmentIntensity() : 0; });
    r.cutoffSame = teRead<U8>(r.cutoff, [](LLViewerObject* o, S32 te) -> U8 {
        LLMaterialPtr m = o->getTE(te) ? o->getTE(te)->getMaterialParams() : LLMaterialPtr();
        return m.notNull() ? m->getAlphaMaskCutoff() : 0; });
    teRead<LLColor4>(r.specColour, [](LLViewerObject* o, S32 te) -> LLColor4 {
        LLMaterialPtr m = o->getTE(te) ? o->getTE(te)->getMaterialParams() : LLMaterialPtr();
        return m.notNull() ? LLColor4(m->getSpecularLightColor()) : LLColor4::white; });
    LLTextureEntry::e_texgen texgen = LLTextureEntry::TEX_GEN_DEFAULT;
    TE::getTexGen(texgen, r.texgenSame);
    r.texgen = texgen == LLTextureEntry::TEX_GEN_PLANAR ? 1 : 0;
    r.planar = r.texgenSame && texgen == LLTextureEntry::TEX_GEN_PLANAR;
    // Water exclusion, as classic reads it
    r.hidesWater = r.map[0] == IMG_ALPHA_GRAD && r.map[1].isNull() && r.map[2].isNull() && r.alpha >= 1.f;

    // Placement: classic shows planar scales doubled (they are sent halved)
    const F32 planarScale = r.planar ? 2.f : 1.f;
    F32 v = 0.f;
    TE::getScaleS(v, r.placeSame[0][0]); r.place[0][0] = v * planarScale;
    TE::getScaleT(v, r.placeSame[0][1]); r.place[0][1] = v * planarScale;
    TE::getOffsetS(r.place[0][2], r.placeSame[0][2]);
    TE::getOffsetT(r.place[0][3], r.placeSame[0][3]);
    TE::getRotation(v, r.placeSame[0][4]); r.place[0][4] = v * RAD_TO_DEG;
    MAT::getNormalRepeatX(v, r.placeSame[1][0]); r.place[1][0] = v * planarScale;
    MAT::getNormalRepeatY(v, r.placeSame[1][1]); r.place[1][1] = v * planarScale;
    MAT::getNormalOffsetX(r.place[1][2], r.placeSame[1][2]);
    MAT::getNormalOffsetY(r.place[1][3], r.placeSame[1][3]);
    MAT::getNormalRotation(v, r.placeSame[1][4]); r.place[1][4] = v * RAD_TO_DEG;
    MAT::getSpecularRepeatX(v, r.placeSame[2][0]); r.place[2][0] = v * planarScale;
    MAT::getSpecularRepeatY(v, r.placeSame[2][1]); r.place[2][1] = v * planarScale;
    MAT::getSpecularOffsetX(r.place[2][2], r.placeSame[2][2]);
    MAT::getSpecularOffsetY(r.place[2][3], r.placeSame[2][3]);
    MAT::getSpecularRotation(v, r.placeSame[2][4]); r.place[2][4] = v * RAD_TO_DEG;
    TE::getMaxDiffuseRepeats(r.rpm, r.rpmSame);

    // PBR (LLSelectedTEGetmatId's reading: the render material, the base with the faces' overrides)
    bool withPbr = false, withoutPbr = false;
    struct Has : public LLSelectedTEFunctor
    {
        bool &with, &without;
        Has(bool& w, bool& wo) : with(w), without(wo) {}
        bool apply(LLViewerObject* o, S32 te) override
        {
            (o->getRenderMaterialID(te).notNull() ? with : without) = true;
            return true;
        }
    } has(withPbr, withoutPbr);
    sel->applyToTEs(&has);
    r.hasPbr = withPbr;
    r.pbrAll = withPbr && !withoutPbr;
    r.materialSame = teRead<LLUUID>(r.material, [](LLViewerObject* o, S32 te) { return o->getRenderMaterialID(te); });
    for (int i = 0; i < kPbrMaps; ++i)
    {
        r.pmapSame[i] = teRead<LLUUID>(r.pmap[i], [i](LLViewerObject* o, S32 te) { return renderMaterial(o, te).mTextureId[i]; });
        const LLGLTFMaterial::TextureInfo info = LLGLTFMaterial::TextureInfo(i);
        r.placeSame[kBpMaps + i][0] = teRead<F32>(r.place[kBpMaps + i][0], [info](LLViewerObject* o, S32 te) { return renderMaterial(o, te).mTextureTransform[info].mScale.mV[VX]; }, true, 0.001f);
        r.placeSame[kBpMaps + i][1] = teRead<F32>(r.place[kBpMaps + i][1], [info](LLViewerObject* o, S32 te) { return renderMaterial(o, te).mTextureTransform[info].mScale.mV[VY]; }, true, 0.001f);
        r.placeSame[kBpMaps + i][2] = teRead<F32>(r.place[kBpMaps + i][2], [info](LLViewerObject* o, S32 te) { return renderMaterial(o, te).mTextureTransform[info].mOffset.mV[VX]; }, true, 0.001f);
        r.placeSame[kBpMaps + i][3] = teRead<F32>(r.place[kBpMaps + i][3], [info](LLViewerObject* o, S32 te) { return renderMaterial(o, te).mTextureTransform[info].mOffset.mV[VY]; }, true, 0.001f);
        r.placeSame[kBpMaps + i][4] = teRead<F32>(r.place[kBpMaps + i][4], [info](LLViewerObject* o, S32 te) { return renderMaterial(o, te).mTextureTransform[info].mRotation * RAD_TO_DEG; }, true, 0.01f);
    }
    LLColor4 base;
    r.baseSame = teRead<LLColor4>(base, [](LLViewerObject* o, S32 te) { return renderMaterial(o, te).mBaseColor; });
    r.base     = srgbColor4(base);
    r.pAlpha   = base.mV[VALPHA];
    r.pAlphaSame = teRead<F32>(r.pAlpha, [](LLViewerObject* o, S32 te) { return renderMaterial(o, te).mBaseColor.mV[VALPHA]; }, true, 0.001f);
    LLColor4 emissive;
    r.emissiveSame = teRead<LLColor4>(emissive, [](LLViewerObject* o, S32 te) { return LLColor4(renderMaterial(o, te).mEmissiveColor, 1.f); });
    r.emissive     = srgbColor4(emissive);
    r.metalSame   = teRead<F32>(r.metal, [](LLViewerObject* o, S32 te) { return renderMaterial(o, te).mMetallicFactor; }, true, 0.001f);
    r.roughSame   = teRead<F32>(r.rough, [](LLViewerObject* o, S32 te) { return renderMaterial(o, te).mRoughnessFactor; }, true, 0.001f);
    r.pCutoffSame = teRead<F32>(r.pCutoff, [](LLViewerObject* o, S32 te) { return renderMaterial(o, te).mAlphaCutoff; }, true, 0.001f);
    r.pAlphaModeSame  = teRead<std::string>(r.pAlphaMode, [](LLViewerObject* o, S32 te) { return std::string(renderMaterial(o, te).getAlphaMode()); });
    r.doubleSidedSame = teRead<bool>(r.doubleSided, [](LLViewerObject* o, S32 te) { return renderMaterial(o, te).mDoubleSided; });

    // Media (FSPanelFace::refreshMedia): the first face with media, how many play it
    LLViewerRegion* region = first->getRegion();
    r.canMedia = r.canModify && region && !region->getCapability("ObjectMedia").empty();
    int mediaFaces = 0, mediaFace = -1;
    const LLMediaEntry* entry = nullptr;
    for (LLObjectSelection::iterator it = sel->begin(); it != sel->end(); ++it)
    {
        LLSelectNode*   node = *it;
        LLViewerObject* o    = node->getObject();
        if (!o)
            continue;
        for (S32 te = 0; te < (S32)o->getNumTEs(); ++te)
        {
            const LLTextureEntry* tep = o->getTE(te);
            if (!node->isTESelected(te) || !tep || !tep->hasMedia() || !tep->getMediaData())
                continue;
            if (!entry)
            {
                entry     = tep->getMediaData();
                mediaFace = te;
            }
            ++mediaFaces;
        }
    }
    r.hasMedia = entry != nullptr;
    if (entry)
    {
        r.mediaUrl = entry->getCurrentURL().empty() ? entry->getHomeURL() : entry->getCurrentURL();
        if (LLViewerMediaImpl* impl = LLViewerMedia::getInstance()->getMediaImplFromTextureID(entry->getMediaID()))
            if (LLPluginClassMedia* plugin = impl->getMediaPlugin())
                r.mediaTitle = plugin->getMediaName();
        if (r.mediaTitle.empty())
            r.mediaTitle = "Media";
        r.mediaHow = (mediaFaces > 1 ? llformat("Plays on %d faces", mediaFaces) : llformat("Plays on face %d", mediaFace + 1)) +
                     (entry->getAutoPlay() ? " \xC2\xB7 auto play on" : " \xC2\xB7 auto play off");
    }
    return r;
}

// A texture field: its input, how it reads (rule 4.6) and the range and step of classic's spinner
// (panel_fs_tools_texture.xml).
struct TexField
{
    const char* id;
    int         decimals;
    float       lo, hi, step;
};
const TexField kTexFields[] = {
    { "et-glow", 2, 0.f, 1.f, 0.01f },     { "et-transp", 0, 0.f, 100.f, 1.f },  { "et-gloss", 0, 0.f, 255.f, 1.f },
    { "et-env", 0, 0.f, 255.f, 1.f },      { "et-cutoff", 0, 0.f, 255.f, 1.f },  { "et-ptransp", 0, 0.f, 100.f, 1.f },
    { "et-pcutoff", 2, 0.f, 1.f, 0.01f },  { "et-metal", 2, 0.f, 1.f, 0.01f },   { "et-rough", 2, 0.f, 1.f, 0.01f },
    { "et-rpm", 3, -100.f, 100.f, 0.1f },
};
const TexField* texField(const std::string& id)
{
    for (const TexField& f : kTexFields)
        if (id == f.id)
            return &f;
    return nullptr;
}
// A placement cell "et-p-<map>-<column>": map 0-2 Blinn-Phong's, 3-6 PBR's; column Scale H, Scale V, Offset H, Offset V,
// Rotation (classic's spinners: scale to 10000, offset to 1, rotation to 360 degrees).
bool placeCell(const std::string& id, int& map, int& col)
{
    return std::sscanf(id.c_str(), "et-p-%d-%d", &map, &col) == 2 && map >= 0 && map < kBpMaps + kPbrMaps && col >= 0 && col < 5;
}
const float kPlaceLo[]   = { -10000.f, -10000.f, -1.f, -1.f, -360.f };
const float kPlaceHi[]   = { 10000.f, 10000.f, 1.f, 1.f, 360.f };
const float kPlaceStep[] = { 0.05f, 0.05f, 0.01f, 0.01f, 1.f };

const char* const kBumpNames[] = { "None", "Brightness", "Darkness", "woodgrain", "bark", "bricks", "checker", "concrete", "crustytile",
                                   "cutstone", "discs", "gravel", "petridish", "siding", "stonetile", "stucco", "suction", "weave" };
const char* const kShinyNames[] = { "None", "Low", "Medium", "High" };
const char* const kPbrAlphaValues[] = { "OPAQUE", "BLEND", "MASK" };
const char* const kPbrAlphaLabels[] = { "Opaque", "Blend", "Mask" };
const char* const kBpMapLabels[]  = { "Diffuse", "Normal", "Specular" };
const char* const kPbrMapLabels[] = { "Base color", "Normal", "Metal-rough", "Emissive" };
const SLFaceEdit::PbrField kPbrMapFields[] = { SLFaceEdit::PbrBaseTexture, SLFaceEdit::PbrNormalTexture, SLFaceEdit::PbrMetalRoughTexture,
                                               SLFaceEdit::PbrEmissiveTexture };
const char* const kBlinnPhongTip = "Blinn-Phong\nEdit the fallback and preview it. Viewers without PBR see it.\nThe PBR material stays applied";

// Picks from the classic texture or material picker, and drops from Inventory, go to the map they were made for, on
// the selection they were made for (the window may have closed meanwhile: these never touch it).
// A pick of the diffuse texture also sets the alpha mode from the texture (classic's onSelectTexture); a drop does not.
void sendMap(bool pbr, int index, const LLUUID& asset, const LLUUID& item, bool picked = false)
{
    if (pbr)
    {
        if (index < 0)
            SLFaceEdit::setPbrMaterial(item.notNull() ? item : asset);
        else if (index < kPbrMaps)
            SLFaceEdit::setPbrOverride(kPbrMapFields[index], LLSD(asset));
        return;
    }
    const bool alpha = SLFaceEdit::selectionIsAlpha();
    if (index == 0 && picked)
        SLFaceEdit::setPickedDiffuse(item.notNull() ? item : asset);
    else if (index == 0)
        SLFaceEdit::setTexture(item.notNull() ? item : asset, false);
    else if (index == 1)
        SLFaceEdit::setBump(asset.isNull() ? 0 : kBumpyTexture, asset, item, alpha);
    else if (index == 2)
        SLFaceEdit::setShiny(kShinyTexture, asset, item, alpha);
}

// The classic colour and texture pickers' owners: one hidden view each in the root view for the session, so a picker left
// open after the window closed never points at a deleted one; the UI's teardown deletes them.
LLColorSwatchCtrl* lightSwatch()
{
    static LLHandle<LLView> sSwatch;
    if (LLColorSwatchCtrl* s = dynamic_cast<LLColorSwatchCtrl*>(sSwatch.get()))
        return s;
    LLColorSwatchCtrl::Params p;
    p.name("edit_light_colour");
    p.rect(LLRect(0, 1, 1, 0));
    p.can_apply_immediately(true);
    LLColorSwatchCtrl* s = LLUICtrlFactory::create<LLColorSwatchCtrl>(p);
    if (!s)
        return nullptr;
    s->setVisible(false);
    if (LLView* root = gViewerWindow ? gViewerWindow->getRootView() : nullptr)
        root->addChild(s);
    sSwatch = s->getHandle();
    return s;
}
LLPanel* pickerOwner()
{
    static LLHandle<LLPanel> sOwner;
    if (LLPanel* p = sOwner.get())
        return p;
    LLPanel::Params params;
    LLPanel*        p = LLUICtrlFactory::create<LLPanel>(params);
    p->setVisible(false);
    p->setEnabled(false);
    if (LLView* root = gViewerWindow ? gViewerWindow->getRootView() : nullptr)
        root->addChild(p);
    sOwner = p->getHandle();
    return p;
}
// The Texture tab's Tints: one hidden swatch per Tint (Blinn-Phong's, the specular one, PBR's base colour and emissive).
LLColorSwatchCtrl* hiddenSwatch(int slot)
{
    static LLHandle<LLView> sSwatch[4];
    if (slot < 0 || slot >= 4)
        return nullptr;
    if (LLColorSwatchCtrl* s = dynamic_cast<LLColorSwatchCtrl*>(sSwatch[slot].get()))
        return s;
    LLColorSwatchCtrl::Params p;
    p.name(llformat("edit_tint_%d", slot));
    p.rect(LLRect(0, 1, 1, 0));
    p.can_apply_immediately(true);
    LLColorSwatchCtrl* s = LLUICtrlFactory::create<LLColorSwatchCtrl>(p);
    if (!s)
        return nullptr;
    s->setVisible(false);
    if (LLView* root = gViewerWindow ? gViewerWindow->getRootView() : nullptr)
        root->addChild(s);
    sSwatch[slot] = s->getHandle();
    return s;
}

std::string clickLabel(const std::string& value)
{
    for (const slbuild::ClickAction& c : slbuild::clickActions())
        if (value == c.value)
            return c.label;
    return value;
}
bool                gPending = false; // an open is queued for the idle loop

class EditWindow;

// Name and Description take only what classic's fields take (validateASCIIPrintableNoPipe, on keystroke and paste): a
// bad character typed, or a paste holding one, is refused whole with classic's bad-keystroke sound. It listens on the
// document in the capture phase, before the field's own text widget.
class TextFieldGuard final : public Rml::EventListener
{
public:
    ~TextFieldGuard() override
    {
        const auto attached = mAttached;
        for (const auto& a : attached)
            if (a.element)
            {
                a.element->RemoveEventListener("textinput", this, true);
                a.element->RemoveEventListener("keydown", this, true);
            }
    }
    void OnAttach(Rml::Element* element) override
    {
        for (auto& a : mAttached)
            if (a.element == element)
            {
                ++a.count;
                return;
            }
        mAttached.push_back({ element->GetObserverPtr(), 1 });
    }
    void OnDetach(Rml::Element* element) override
    {
        for (auto it = mAttached.begin(); it != mAttached.end(); ++it)
            if (it->element == element)
            {
                if (--it->count == 0)
                    mAttached.erase(it);
                return;
            }
    }
    std::function<bool(Rml::Event&)> onKey; // the window's Up / Down in a number field (true: handled)

    void ProcessEvent(Rml::Event& event) override
    {
        if (event.GetId() == Rml::EventId::Keydown && onKey && onKey(event))
            return;
        Rml::Element* target = event.GetTargetElement();
        if (!target || (target->GetId() != "eg-name" && target->GetId() != "eg-desc"))
            return;
        std::string text;
        if (event.GetId() == Rml::EventId::Textinput)
            text = event.GetParameter("text", Rml::String());
        else if (event.GetId() == Rml::EventId::Keydown &&
                 Rml::Input::KeyIdentifier(event.GetParameter<int>("key_identifier", 0)) == Rml::Input::KI_V &&
                 event.GetParameter<int>("ctrl_key", 0) && !event.GetParameter<int>("alt_key", 0))
        {
            if (Rml::SystemInterface* system = Rml::GetSystemInterface())
                system->GetClipboardText(text);
        }
        else
            return;
        if (slbuild::printableNoPipeOk(text))
            return;
        event.StopImmediatePropagation();
        make_ui_sound("UISndBadKeystroke");
    }

private:
    struct Attachment
    {
        Rml::ObserverPtr<Rml::Element> element;
        size_t                         count;
    };
    std::vector<Attachment> mAttached;
};
EditWindow* findEdit();

// The window is the Edit menu's handler while a Content row is chosen, as classic's task inventory is while it has
// the focus: Delete (the Edit menu's, Del) removes that item, never the object the selection holds. While a Links row
// is chosen, Delete asks first: in a list, Del reads as "remove this row", not "delete this part of the object".
// The land impact card's weights: the region's download, physics and server weight for the selection
// (ResourceCostSelected), asked as the classic Object Weights floater asks -- here only while the card is pointed at.
class ImpactWeights final : public LLAccountingCostObserver
{
public:
    slbuild::Weights w;
    bool             changed = false;

    void onWeightsUpdate(const SelectionCost& c) override
    {
        w.state    = slbuild::Weights::Have;
        w.download = c.mNetworkCost;
        w.physics  = c.mPhysicsCost;
        w.server   = c.mSimulationCost;
        changed    = true;
    }
    void setErrorStatus(S32, const std::string&) override
    {
        w.state = slbuild::Weights::Failed;
        changed = true;
    }
    // Asks again when the selection's roots changed or the last answer is 5 s old.
    void ask(F64 now)
    {
        LLViewerRegion* region = gAgent.getRegion();
        if (!region || !region->capabilitiesReceived())
            return;
        std::vector<LLUUID> roots;
        LLObjectSelectionHandle sel = LLSelectMgr::getInstance()->getSelection();
        for (auto it = sel->valid_root_begin(); it != sel->valid_root_end(); ++it)
            if (LLViewerObject* o = (*it)->getObject(); o && !o->isLocalOnly())
                roots.push_back(o->getID());
        std::sort(roots.begin(), roots.end());
        const bool same = roots == mRoots;
        if (same && now - mAsked < 5.0)
            return;
        mRoots = roots;
        mAsked = now;
        if (!same)
        {
            w       = slbuild::Weights{};
            changed = true;
        }
        const std::string url = region->getCapability("ResourceCostSelected");
        if (roots.empty() || url.empty())
        {
            w.state = slbuild::Weights::Failed;
            changed = true;
            return;
        }
        for (const LLUUID& id : roots)
            LLAccountingCostManager::getInstance()->addObject(id);
        generateTransactionID();
        LLAccountingCostManager::getInstance()->fetchCosts(Roots, url, getObserverHandle());
    }

protected:
    void generateTransactionID() override { mTransactionID.generate(); }

private:
    std::vector<LLUUID> mRoots;
    F64                 mAsked = -1.e9;
};

class EditWindow final : public SSNewUIWindow, public LLEditMenuHandler
{
public:
    EditWindow()
    {
        SLBuildMode::setNativeOpen(true);
        SLBuildMode::begin();
        SLObjectUndo::setActive(true);
        for (size_t i = 0; i < std::size(kToolLabels); ++i)
            mV.tools.push_back({ kToolLabels[i], false, kToolTips[i].what, kToolTips[i].key, kToolTips[i].line });
        for (const char* t : kTabLabels)
            mV.tabs.push_back({ t, false });
        mV.tab = gTab;
        for (size_t i = 0; i < mV.tabs.size(); ++i)
            mV.tabs[i].on = int(i) == mV.tab;
        for (int g = 0; g < kGroupCount; ++g)
            mV.*(kGroups[g].open) = gOpen[g];
        mV.share.label   = "Share";
        mV.forSale.label = "For sale";
        mV.search.label  = "Show in search";
    }
    ~EditWindow() override
    {
        if (mClosed) // (onClosed ended the preview; classic Edit, if handed to, may have started its own since)
            return;
        SLFaceEdit::endPreview(); // (the Blinn-Phong preview never outlives the window)
        SLObjectUndo::setActive(false);
        SLBuildMode::setNativeOpen(false);
        if (!mHandoff && !LLApp::isExiting())
            SLBuildMode::end();
    }

    const char* rml() const override { return SSNewUIEditDocs::kEditRml; }
    const char* model() const override { return "edit"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return ssedit::bind(m, mV, mEvents.dispatcher());
    }

    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        SLObjectUndo::tick(now);
        if (!mHandoff && SLLandEdit::landToolCurrent() && SLBuildMode::landRoutes()) // (a land tool: the Land window's)
        {
            yieldToLand();
            return false;
        }
        if (doc && !mGuarded)
        {
            doc->AddEventListener("textinput", &mFieldGuard, true);
            doc->AddEventListener("keydown", &mFieldGuard, true);
            mFieldGuard.onKey = [this](Rml::Event& e) { return arrowKey(e); };
            mGuarded = true;
        }
        setTitle(mV.creating ? "Create" : "Edit");
        if (!mFlashes.empty())
            endFlashes(now);
        const U32 version = SLObjectEdit::selectionVersion();
        if (version != mVersion || now >= mNextRead || mRefresh)
        {
            if (version != mVersion)
                mBase.reset();
            const std::string faces = faceKey();
            if (faces != mFaceKey) // a new selection: its faces as they were (Reset changed), the preview ended
            {
                mFaceKey = faces;
                mTexBase.reset();
                mTexChanged = 0;
                mSideChosen = false;
                SLFaceEdit::endPreview();
                SLFaceEdit::snapshot();
            }
            mVersion  = version;
            mNextRead = now + kReadPeriod;
            mRefresh  = false;
            refresh();
        }
        renameStep(now);
        if (mV.contentQuery != mContentFilter) // (the Content filter: the rows again, nothing asked or sent)
        {
            mContentFilter    = mV.contentQuery;
            mContentRowsDirty = true;
            mRefresh          = true;
        }
        if (mV.linkQuery != mLinkFilter) // (the Links filter: the kept links again, nothing asked or sent)
        {
            mLinkFilter = mV.linkQuery;
            showLinks();
        }
        if (mScrub.on && mScrub.dirty && now >= mScrub.next)
            sendScrub(now);
        const bool tipMoved = syncTip(now);
        if (mTipOver && mTipOver->GetId() == "eimpact")
            mWeights.ask(now);   // (pointed at: the region is asked, its answer fills the card)
        if (mWeights.changed)
            fillImpactTip();
        placeBanner();
        return tipMoved;
    }

    // The land impact card: the region's weights, then the parcel's objects when the selection is on one parcel.
    void fillImpactTip()
    {
        mWeights.changed = false;
        int used = -1, capacity = -1;
        LLCrossParcelFunctor crosses;
        const LLParcel* parcel = LLViewerParcelMgr::getInstance()->getFloatingParcelSelection()->getParcel();
        if (parcel && !LLSelectMgr::getInstance()->getSelection()->applyToRootObjects(&crosses, true))
        {
            used     = parcel->getSimWidePrimCount();
            capacity = parcel->getSimWideMaxPrimCapacity();
            if (LLViewerRegion* region = LLViewerParcelMgr::getInstance()->getSelectionRegion())
                capacity = std::min(capacity, (int)region->getMaxTasks());
        }
        set(mV.impactTip, slbuild::impactCard(mWeights.w, used, capacity), "impactTip");
    }

    // The selected faces, as a key: a new one is a new selection for Texture (the object selection's version does
    // not move when another face of the same object is picked).
    static std::string faceKey()
    {
        std::string key;
        LLObjectSelectionHandle sel = LLSelectMgr::getInstance()->getSelection();
        for (LLObjectSelection::iterator it = sel->begin(); it != sel->end(); ++it)
        {
            LLSelectNode*   node = *it;
            LLViewerObject* o    = node ? node->getObject() : nullptr;
            if (!o)
                continue;
            key += o->getID().asString();
            for (S32 te = 0; te < (S32)o->getNumTEs(); ++te)
                if (node->isTESelected(te))
                    key += llformat(",%d", te);
            key += ';';
        }
        return key;
    }

    // The land tools belong to the Land window (decision 30): this one steps aside once it shows, build mode goes on
    // (classic's floater swaps its panels for them), and the Land window's ... menu brings Edit back.
    void yieldToLand()
    {
        mHandoff = true;
        SSNewUIWindows::instance().quietSwap(this); // (the Land window takes over: no close and open sounds)
        doOnIdleOneTime([]()
        {
            if (EditWindow* e = findEdit())
                SSNewUIWindows::instance().close(e);
        });
    }

    // The ... menu's own row: the land tools, in the Land window.
    std::vector<WhereRow> whereRows() override
    {
        std::vector<WhereRow> rows;
        if (!SLBuildMode::landRoutes())
            return rows;
        WhereRow r;
        r.label = "Land";
        r.run   = []() { SLLandEdit::selectTool(false); };
        rows.push_back(std::move(r));
        return rows;
    }

    void reveal(const std::string& arg) override
    {
        for (int i = 0; i < int(std::size(kTabLabels)); ++i)
            if (arg == kTabLabels[i])
                setTab(i);
    }

    // A field still focused when the window closes (the close button) is committed as its blur would.
    void commitFocused()
    {
        Rml::Context* context = doc ? doc->GetContext() : nullptr;
        Rml::Element* input   = context ? context->GetFocusElement() : nullptr;
        if (!input || input->GetOwnerDocument() != doc || input->GetTagName() != "input")
            return;
        const std::string id = input->GetId();
        if (id == "el-filter" || id == "ec-filter") // (the filters commit nothing)
            return;
        if (id == "ec-rename")
        {
            endRename(true);
            return;
        }
        if (id == "eg-name" || id == "eg-desc" || id == "eg-price")
            typedTextInput(input);
        else
            typedInput(input);
        mShownText = input->GetAttribute<Rml::String>("value", "");
        mArrowId.clear();
    }

    void onClosed() override
    {
        releaseEditMenu();
        commitFocused();
        ssNewUICloseColorPicker(key);
        ssNewUICloseTexPicker(key); // (its preview put back while the selection it was for still holds)
        SLFaceEdit::endPreview();
        mContents.watch(nullptr); // (the object's inventory listener goes with the window)
        mClosed = true;
        SLObjectUndo::setActive(false);
        SLBuildMode::setNativeOpen(false);
        if (!mHandoff)
            SLBuildMode::end();
    }

    bool wantsDrag(Rml::Element* hover) override
    {
        mScrub = Scrub{};
        for (Rml::Element* e = hover; e && e != doc; e = e->GetParentNode())
        {
            if (e->GetTagName() != "input")
                continue;
            const std::string id = e->GetId();
            if (focusedId() == id || !scrubbable(id))
                return false;
            mScrub.id = id;
            mScrub.start = valueOf(id);
            return true;
        }
        return false;
    }
    void dragMove(S32 dx, S32 dy) override
    {
        if (mScrub.id.empty())
            return;
        if (!mScrub.on)
        {
            if (std::abs(dx) < 4)
                return;
            mScrub.on = true;
            if (Rml::Element* f = doc ? doc->GetContext()->GetFocusElement() : nullptr)
                f->Blur();
            mScrub.version = SLObjectEdit::selectionVersion();
        }
        const int    px   = dx > 0 ? dx - 4 : dx + 4;
        const double step = scrubStep(mScrub.id) * ((gKeyboard && (gKeyboard->currentMask(true) & MASK_SHIFT)) ? 0.1 : 1.0);
        mScrub.value = mScrub.start + px * step;
        mScrub.dirty = true;
    }
    void dragEnd() override
    {
        if (mScrub.on && mScrub.dirty)
            sendScrub(LLTimer::getTotalSeconds());
        mScrub = Scrub{};
    }

    // Opens classic Edit in this window's place on `tab`, build mode carried over (no end, the floater's onOpen begins it).
    // At the next idle: the request may come from a click inside this window's own document.
    void handToClassic(const std::string& tab)
    {
        doOnIdleOneTime([tab]()
        {
            if (EditWindow* e = findEdit())
                e->handToClassicNow(tab);
        });
    }
    void handToClassicNow(const std::string& tab)
    {
        if (mClosed || !LLFloaterReg::canShowInstance("build", LLSD(tab)))
            return;
        mHandoff = true;
        SSNewUIWindows::instance().close(this);
        SSNewUIClassicWindow classic;
        LLFloaterReg::showInstance("build", LLSD(tab), true);
    }

    void setTab(int i)
    {
        if (i < 0 || i >= int(mV.tabs.size()) || i == mV.tab)
            return;
        if (mV.tab == 4 || mV.tab == 5)
            releaseEditMenu(); // (leaving Content or Links: the keys are the selection's again)
        if (mV.tab == 3) // (leaving Texture ends the Blinn-Phong preview)
        {
            mSideChosen = false;
            SLFaceEdit::endPreview();
            set(mV.bannerOn, false, "bannerOn");
        }
        mV.tab = gTab = i;
        for (size_t t = 0; t < mV.tabs.size(); ++t)
            mV.tabs[t].on = int(t) == i;
        dirty("tab");
        dirty("tabs");
        mRefresh = true;
    }

private:
    struct Scrub
    {
        std::string id;
        double      start = 0, value = 0;
        bool        on = false, dirty = false;
        F64         next = 0;
        U32         version = 0;
    };

    template <typename T> void set(T& field, const T& value, const char* name)
    {
        if (field == value)
            return;
        field = value;
        dirty(name);
    }

    std::string focusedId() const
    {
        Rml::Context* c = doc ? doc->GetContext() : nullptr;
        Rml::Element* f = c ? c->GetFocusElement() : nullptr;
        return f && f->GetTagName() == "input" ? f->GetId() : std::string();
    }

    float ratio() const
    {
        const float r = doc && doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        return r > 0.f ? r : 1.f;
    }
    void menuAt(std::vector<ssparts::MenuRow> rows, float width, Rml::Element* at, bool right)
    {
        if (!doc || !at || rows.empty())
            return;
        const float r    = ratio();
        const float left = (at->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / r;
        const float x    = right ? left + at->GetOffsetWidth() / r - width : left;
        const float y    = (at->GetAbsoluteTop() - doc->GetAbsoluteTop() + at->GetOffsetHeight()) / r + 4.f;
        showMenu(std::move(rows), x, y, {}, width);
    }
    static ssparts::MenuRow menuRow(const std::string& label, bool on, std::function<void()> run, bool check = false, bool sep = false)
    {
        ssparts::MenuRow r;
        r.label = label;
        r.off   = !on;
        r.check = check;
        r.on    = check;
        r.sep   = sep;
        r.run   = std::move(run);
        return r;
    }
    // A menu button (pressed: .wmenukeep): a second press closes its menu.
    template <typename Open> void menuButton(Rml::Event& e, int which, Open open)
    {
        e.StopPropagation();
        if (e.GetParameter<int>("button", 0) != 0)
            return;
        if (menuOpen() && mMenu == which)
        {
            closeMenu();
            return;
        }
        mMenu = which;
        open(e.GetCurrentElement());
    }

    // Create (board 33g): the chosen shape, the settings classic's Create panel sets, what a click places, and whose
    // the new object is
    void readCreate()
    {
        const LLPCode pcode = LLToolPlacer::getObjectType();
        const bool    copy  = gSavedSettings.getBOOL("CreateToolCopySelection");
        std::vector<ssedit::ShapeV> shapes;
        std::string chosen = "cube";
        bool sized = true;
        for (const Shape& sh : kShapes)
        {
            const bool on = !copy && sh.pcode == pcode;
            shapes.push_back({ sh.label, llformat("llimage(%s solid)", sh.icon), on });
            if (sh.pcode == pcode)
            {
                chosen = sh.label;
                LLStringUtil::toLower(chosen);
                sized = pcode != LL_PCODE_LEGACY_TREE && pcode != LL_PCODE_LEGACY_GRASS;
            }
        }
        set(mV.shapes, shapes, "shapes");
        set(mV.keepCreate, bool(gSavedSettings.getBOOL("CreateToolKeepSelected")), "keepCreate");
        set(mV.copySel, copy, "copySel");
        set(mV.copyCenter, bool(gSavedSettings.getBOOL("CreateToolCopyCenters")), "copyCenter");
        set(mV.copyRotate, bool(gSavedSettings.getBOOL("CreateToolCopyRotates")), "copyRotate");
        const std::string what = "a new " + chosen + (sized ? ", " + newPrimSize() : std::string());
        set(mV.createNote,
            copy ? "A click places a copy of what is selected on the surface clicked. Shift+drag with Move still copies as it does now."
                 : "A click places " + what + ". Shift+drag with Move still copies as it does now.",
            "createNote");
        const std::string group = gAgent.getGroupID().notNull() ? gAgent.getGroupName() : std::string();
        set(mV.createFoot, group.empty() ? std::string("New objects belong to you") : "New objects belong to the group " + group, "createFoot");
    }

    // ---- reading the selection into the view ----
    void refresh()
    {
        bool creating = false, known = false;
        const slbuild::Tool tool = currentTool(creating, known);
        std::vector<ssedit::Seg> tools = mV.tools;
        for (size_t i = 0; i < tools.size(); ++i)
            tools[i].on = known && !creating && kToolOf[i] == tool;
        set(mV.tools, tools, "tools");
        set(mV.creating, creating, "creating");
        if (creating)
            readCreate();

        const bool linked = gSavedSettings.getBOOL("EditLinkedParts");
        mTool = tool;
        const slbuild::Options o = slbuild::options(tool);
        const bool showOpts = !creating;
        set(mV.optGrid, showOpts && o.grid, "optGrid");
        set(mV.optGridLink, showOpts && o.gridLink, "optGridLink");
        set(mV.optBoth, showOpts && o.bothSides, "optBoth");
        set(mV.optStretch, showOpts && o.stretchTextures, "optStretch");
        set(mV.hint, showOpts ? o.hint : std::string(), "hint");
        if (mV.gridOpen)
            syncGrid();
        // (picking the grid's reference: the band's button and the banner over the world, band open or not)
        if (sGridPicking && (LLToolMgr::getInstance()->getCurrentTool() != LLToolObjPicker::getInstance()
                             || !LLToolObjPicker::getInstance()->hasExitCallback(&EditWindow::onGridPicked)))
            sGridPicking = false; // (the pick ended, or another feature's picker took the tool over: not ours any more)
        set(mV.gridPicking, sGridPicking && LLToolMgr::getInstance()->getCurrentTool() == LLToolObjPicker::getInstance(), "gridPicking");
        const slbuild::Scope scope = slbuild::scopeOf(tool == slbuild::Tool::Face && known && !creating, linked);
        set(mV.scope, int(scope), "scope");
        set(mV.scopeSteps, slbuild::scopeSteps(scope), "scopeSteps");
        if (known && !creating && tool != slbuild::Tool::Face)
            mLastTool = int(tool); // (Link or Linkset from Face goes back to it)
        set(mV.both, bool(gSavedSettings.getBOOL("ScaleUniform")), "both");
        set(mV.stretch, bool(gSavedSettings.getBOOL("ScaleStretchTextures")), "stretch");

        mState = SLObjectEdit::read();
        const SLObjectEdit::State& s = mState;
        const std::vector<std::string> modes = slbuild::gridModes(s.kind);
        const int mode = int(LLSelectMgr::getInstance()->getGridMode());
        set(mV.gridMode, mode >= 0 && mode < int(modes.size()) ? modes[mode] : modes.front(), "gridMode");

        set(mV.nothing, !s.any, "nothing");
        set(mV.canLink, s.any && SLLinkset::canLink(), "canLink");
        set(mV.canUnlink, s.any && SLLinkset::canUnlink(), "canUnlink");

        fillPath(scope, s);
        if (s.any && !mBase)
            mBase = std::make_unique<SLObjectEdit::State>(s);
        fillObject();
        if (mV.tab == 0)
            fillGeneral();
        else if (mV.tab == 2)
            fillFeatures();
        else if (mV.tab == 3)
            fillTexture();
        if (mV.tab == 4)
            fillContent();
        else
            mContents.watch(nullptr); // (no listener while another tab shows)

        std::string impact = "Land impact ";
        impact += s.landImpactPending ? std::string("\xE2\x80\xA6") : slbuild::number(s.landImpact, 0, "");
        const size_t many = s.position.size();
        if (many > 1)
            impact += llformat(" \xC2\xB7 %d objects", int(many));
        set(mV.impact, s.any ? impact : std::string(), "impact");
        fillImpactTip();
        set(mV.manyNote,
            many > 1 ? llformat("Typing a value sets it on all %s; a mixed value is left as it is until it is typed.",
                                many == 2 ? "two" : many == 3 ? "three" : many == 4 ? "four" : std::to_string(many).c_str())
                     : std::string(),
            "manyNote");
        if (mV.tab == 5)
            fillLinks();
        const int changed = s.changed + mTexChanged; // (Reset changed reverts both, whichever tab is open)
        set(mV.changedOn, s.any && changed > 0, "changedOn");
        set(mV.changedText, llformat(" \xC2\xB7 %d changed", changed), "changedText");
    }

    // The path to what is selected (boards 33, 33j, 33l): the linkset, then the link (Link, Face), then the faces
    // (Face); after it where that is ("4 links", "link 2 of 3", "of 6"). Several objects: their count only.
    void fillPath(slbuild::Scope scope, const SLObjectEdit::State& s)
    {
        std::vector<ssedit::Crumb> crumbs;
        std::string where;
        LLObjectSelectionHandle sel  = LLSelectMgr::getInstance()->getSelection();
        LLSelectNode*           node = sel->getFirstNode();
        LLViewerObject*         obj  = node ? node->getObject() : nullptr;
        LLViewerObject*         root = obj ? obj->getRootEdit() : nullptr;
        auto add = [&crumbs](const std::string& label, int level, const std::string& tip)
        {
            ssedit::Crumb c;
            c.label = label;
            c.level = level;
            c.tip   = tip;
            c.sep   = !crumbs.empty();
            crumbs.push_back(c);
        };
        if (s.any && root)
        {
            const int total = int(root->numChildren()) + 1;
            std::string rootName, desc;
            if (!SLLinkset::name(root->getID(), rootName, desc) || rootName.empty())
                rootName = s.name.empty() ? std::string("Object") : s.name;
            if (sel->getRootObjectCount() > 1 && scope == slbuild::Scope::Linkset)
                add(llformat("%d objects", sel->getRootObjectCount()), 0, std::string());
            else
            {
                add(rootName, 0, scope == slbuild::Scope::Linkset ? std::string() : std::string("Select the whole linkset"));
                if (scope == slbuild::Scope::Linkset)
                    where = total > 1 ? llformat("%d links", total) : std::string();
                else
                {
                    const int links = sel->getObjectCount();
                    std::string linkName = node->mName;
                    if (linkName.empty())
                        SLLinkset::name(obj->getID(), linkName, desc);
                    if (total > 1) // (one prim: the linkset is the link)
                        add(links > 1 ? llformat("%d links", links) : (linkName.empty() ? std::string("Link") : linkName), 1,
                            scope == slbuild::Scope::Face ? std::string("Select the link, not its faces") : std::string());
                    if (scope == slbuild::Scope::Face)
                    {
                        std::vector<int> faces;
                        int count = 0;
                        for (LLObjectSelection::iterator it = sel->begin(); it != sel->end(); ++it)
                            if (LLViewerObject* o = (*it)->getObject())
                            {
                                count += o->getNumTEs();
                                for (S32 te = 0; te < o->getNumTEs(); ++te)
                                    if ((*it)->isTESelected(te))
                                        faces.push_back(te + 1);
                            }
                        add(links > 1 ? llformat("%d faces", int(faces.size())) : slbuild::facesLabel(faces), 2, std::string());
                        where = llformat("of %d", count);
                    }
                    else if (total > 1)
                    {
                        int index = 1;
                        if (obj != root)
                        {
                            int i = 2;
                            for (LLViewerObject* child : root->getChildren())
                            {
                                if (child == obj)
                                    index = i;
                                ++i;
                            }
                        }
                        where = links > 1 ? llformat("of %d", total) : llformat("link %d of %d", index, total);
                    }
                }
            }
            crumbs.back().cur = true;
            if (crumbs.back().tip.empty())
                crumbs.back().tip = crumbs.back().label; // (a long name is cut short)
        }
        set(mV.crumbs, crumbs, "crumbs");
        set(mV.where, where, "where");
    }

    // Linkset | Link | Face: Edit linked off or on, the Face tool on or back to the last transform tool. Face is always
    // with Edit linked (one face is one link's: classic's stepping then goes on into the next link).
    void setScope(int scope)
    {
        if (scope < 0 || scope > 2)
            return;
        const bool individuals = scope != 0;
        if (bool(gSavedSettings.getBOOL("EditLinkedParts")) != individuals)
        {
            gSavedSettings.setBOOL("EditLinkedParts", individuals);
            if (individuals)
                LLSelectMgr::getInstance()->demoteSelectionToIndividuals();
            else
                LLSelectMgr::getInstance()->promoteSelectionToRoot();
        }
        const bool faceTool = LLToolMgr::getInstance()->getCurrentTool() == LLToolFace::getInstance();
        if (scope == 2 && !faceTool)
            selectTool(int(slbuild::Tool::Face));
        else if (scope != 2 && faceTool)
            selectTool(mLastTool);
        mRefresh = true;
    }

    static std::vector<double> axisOf(const std::vector<slbuild::Vec3>& vs, int axis)
    {
        std::vector<double> out;
        for (const slbuild::Vec3& v : vs)
            out.push_back(v[axis]);
        return out;
    }
    const std::vector<slbuild::Vec3>& rowValues(const SLObjectEdit::State& s, int row) const
    {
        return row == 0 ? s.position : (row == 1 ? s.size : s.rotation);
    }
    bool rowChanged(int row) const
    {
        if (!mBase)
            return false;
        const std::vector<slbuild::Vec3>& a = rowValues(*mBase, row);
        const std::vector<slbuild::Vec3>& b = rowValues(mState, row);
        if (a.size() != b.size())
            return false;
        const double eps = row == 2 ? 0.005 : 0.0005;
        for (size_t i = 0; i < a.size(); ++i)
            for (int k = 0; k < 3; ++k)
                if (std::fabs(a[i][k] - b[i][k]) > eps)
                    return true;
        return false;
    }

    void fillObject()
    {
        const SLObjectEdit::State& s = mState;
        const std::string focus = focusedId();

        std::vector<ssedit::PlaceRow> place;
        for (int row = 0; row < 3 && s.any; ++row)
        {
            ssedit::PlaceRow r;
            r.label   = kRowLabels[row];
            r.unit    = row == 2 ? "\xC2\xB0" : "m";
            r.changed = rowChanged(row);
            r.locked  = mState.locks.row[row];
            r.why     = mState.locks.rowWhy[row];
            const std::string lower = row == 0 ? "position" : row == 1 ? "size" : "rotation";
            r.copyTip  = "Copy " + lower;
            r.pasteTip = r.locked ? r.why : "Paste " + lower;
            for (int axis = 0; axis < 3; ++axis)
            {
                ssedit::Cell c;
                c.id   = llformat("ep-%d-%s", row, kAxisIds[axis]);
                c.text = slbuild::mixedOr(axisOf(rowValues(s, row), axis), kRowDecimals[row], "");
                if (c.id == focus && row < int(mV.place.size()))
                    c.text = mV.place[row].cells[axis].text;
                r.cells.push_back(c);
            }
            place.push_back(r);
        }
        set(mV.place, place, "place");
        set(mV.placeLocked, s.locks.placement, "placeLocked");
        set(mV.behaveLocked, s.locks.behaviour, "behaveLocked");
        set(mV.shapeLocked, s.locks.shape || !s.shapeEditable, "shapeLocked");
        set(mV.placeWhy, s.locks.placement ? s.locks.why : std::string(), "placeWhy");
        set(mV.behaveWhy, s.locks.behaviour ? s.locks.why : std::string(), "behaveWhy");
        set(mV.shapeWhy, s.locks.shape ? s.locks.why : (s.mesh ? std::string("A mesh's shape is its upload") : std::string()), "shapeWhy");

        const SLObjectEdit::Tri tris[] = { s.locked, s.physical, s.temporary, s.phantom };
        const bool can[] = { s.canLock, s.canPhysical && !s.locks.behaviour, s.canTemporary && !s.locks.behaviour,
                             s.canPhantom && !s.locks.behaviour };
        std::vector<ssedit::Flag> flags;
        for (int i = 0; i < 4; ++i)
        {
            ssedit::Flag f;
            f.label   = kFlagLabels[i];
            f.on      = tris[i] == SLObjectEdit::Tri::On;
            f.mixed   = tris[i] == SLObjectEdit::Tri::Mixed;
            f.enabled = can[i];
            flags.push_back(f);
        }
        set(mV.flags, flags, "flags");

        fillShape(focus);
    }

    std::string shapeText(const ShapeField& f) const
    {
        return slbuild::number(mState.shape.*(f.value), f.decimals, f.unit);
    }
    void addPair(std::vector<ssedit::ShapeRow>& rows, const char* label, const char* a, const char* b, const std::string& focus)
    {
        ssedit::ShapeRow r;
        r.kind  = ssedit::Pair;
        r.label = label;
        r.ida   = a;
        r.idb   = b;
        r.a     = keepFocused(a, shapeText(*shapeField(a)), focus);
        r.b     = keepFocused(b, shapeText(*shapeField(b)), focus);
        rows.push_back(r);
    }
    void addSingle(std::vector<ssedit::ShapeRow>& rows, const char* label, const char* a, const std::string& focus)
    {
        ssedit::ShapeRow r;
        r.kind  = ssedit::Single;
        r.label = label;
        r.ida   = a;
        r.a     = keepFocused(a, shapeText(*shapeField(a)), focus);
        rows.push_back(r);
    }
    void addHead(std::vector<ssedit::ShapeRow>& rows, const char* a, const char* b)
    {
        ssedit::ShapeRow r;
        r.kind = ssedit::Head;
        r.a    = a;
        r.b    = b;
        rows.push_back(r);
    }
    std::string keepFocused(const std::string& id, const std::string& text, const std::string& focus) const
    {
        if (id != focus)
            return text;
        if (id == "es-hollow")
            return mV.hollow;
        for (const ssedit::ShapeRow& r : mV.shape)
        {
            if (r.ida == id)
                return r.a;
            if (r.idb == id)
                return r.b;
        }
        return text;
    }

    void fillShape(const std::string& focus)
    {
        const SLObjectEdit::State& s = mState;
        const bool on = s.any && (s.volume || s.mesh);
        set(mV.shapeOn, on, "shapeOn");
        const slbuild::Shape type = s.mesh ? slbuild::Shape::Mesh : s.shape.type;
        const slbuild::ShapeFields f = slbuild::shapeFields(type, s.shape.hole);
        set(mV.mesh, on && s.mesh, "mesh");
        set(mV.sculpt, on && f.sculptMap, "sculpt");
        set(mV.shapeType, std::string(on ? typeLabel(type) : ""), "shapeType");
        set(mV.hollow, on && f.hollow ? keepFocused("es-hollow", shapeText(kShapeFields[0]), focus) : std::string(), "hollow");
        set(mV.holeOn, on && f.hollow && s.shape.hollow > 0.f, "holeOn");
        set(mV.hole, std::string(kHoles[int(s.shape.hole)]), "hole");

        std::vector<ssedit::ShapeRow> rows;
        if (on && !s.mesh && !f.sculptMap)
        {
            addHead(rows, "Begin", "End");
            if (f.cut)
                addPair(rows, "Path cut", "es-cutb", "es-cute", focus);
            if (f.advancedCut)
                addPair(rows, f.cutIsDimple ? "Dimple" : (f.cutIsSlice ? "Slice" : "Profile cut"), "es-advb", "es-adve", focus);
            if (f.twist)
                addPair(rows, "Twist", "es-twb", "es-twe", focus);
            if (f.topSize || f.topShear || f.taper)
                addHead(rows, "X", "Y");
            if (f.topSize)
                addPair(rows, f.sizeIsHole ? "Hole size" : "Taper", "es-sx", "es-sy", focus);
            if (f.topShear)
                addPair(rows, "Top shear", "es-shx", "es-shy", focus);
            if (f.taper)
                addPair(rows, "Profile taper", "es-tpx", "es-tpy", focus);
            if (f.skew)
                addSingle(rows, "Skew", "es-skew", focus);
            if (f.radiusOffset)
                addSingle(rows, "Radius offset", "es-rad", focus);
            if (f.revolutions)
                addSingle(rows, "Revolutions", "es-rev", focus);
        }
        set(mV.shape, rows, "shape");
    }

    // ---- General (SLObjectGeneral, the classic permissions panel's model) ----
    static ssedit::PermCell permCell(const slbuild::PermCell& c)
    {
        ssedit::PermCell p;
        p.show    = c.applies;
        p.on      = c.on;
        p.mixed   = c.mixed;
        p.enabled = c.settable;
        return p;
    }
    static ssedit::Flag flagOf(const char* label, bool on, bool mixed, bool enabled)
    {
        ssedit::Flag f;
        f.label   = label;
        f.on      = on;
        f.mixed   = mixed;
        f.enabled = enabled;
        return f;
    }
    void fillGeneral()
    {
        mGeneral = SLObjectGeneral::read();
        const SLObjectGeneral::State& g = mGeneral;
        const std::string focus = focusedId();
        if (focus != "eg-name")
            set(mV.gName, g.name, "gName");
        if (focus != "eg-desc")
            set(mV.gDesc, g.description, "gDesc");
        set(mV.gNameRO, !g.canEditName, "gNameRO");
        set(mV.gWhy, g.lockedWhy, "gWhy");

        const std::string waiting = "\xE2\x80\xA6";
        std::string creator = !g.creatorsSame ? std::string("mixed") : (g.creatorName.empty() ? waiting : g.creatorName);
        std::string owner   = !g.ownersSame ? std::string("mixed")
                              : g.publicOwned ? std::string("Nobody")
                                              : (g.ownerName.empty() ? waiting : g.ownerName);
        std::string group   = !g.groupsSame ? std::string("mixed")
                              : g.group.isNull() ? std::string("none")
                                                 : (g.groupName.empty() ? waiting : g.groupName);
        set(mV.creator, creator, "creator");
        set(mV.owner, owner, "owner");
        set(mV.group, group, "group");
        set(mV.creatorLink, g.creatorsSame && g.creator.notNull(), "creatorLink");
        set(mV.ownerLink, g.ownersSame && !g.publicOwned && g.owner.notNull(), "ownerLink");
        set(mV.groupLink, g.groupsSame && g.group.notNull(), "groupLink");
        set(mV.groupChange, g.canSetGroup, "groupChange");
        set(mV.deed, g.canDeed, "deed");
        set(mV.share, flagOf("Share", g.grid.groupShare.on, g.grid.groupShare.mixed, g.grid.groupShare.settable), "share");

        set(mV.clickTo, g.clickMixed ? std::string("mixed") : clickLabel(g.clickAction), "clickTo");
        set(mV.clickRO, !g.canSetClick, "clickRO");

        set(mV.permOwner, g.grid.owner, "permOwner");
        set(mV.permNext, g.grid.next, "permNext");
        const ssedit::PermCell none;
        set(mV.anyone, std::vector<ssedit::PermCell>{ permCell(g.grid.anyoneMove), permCell(g.grid.anyoneCopy), none, none }, "anyone");
        set(mV.nextOwner, std::vector<ssedit::PermCell>{ none, permCell(g.grid.nextCopy), permCell(g.grid.nextModify), permCell(g.grid.nextTransfer) },
            "nextOwner");

        set(mV.forSale, flagOf("For sale", g.forSale, g.forSaleMixed, g.canSetForSale), "forSale");
        set(mV.search, flagOf("Show in search", g.inSearch, g.searchMixed, g.canSetSearch), "search");
        if (focus != "eg-price")
            set(mV.price, g.priceText, "price");
        set(mV.priceRO, !g.canSetPrice, "priceRO");
        set(mV.saleKind, std::string(slbuild::saleKindName(g.saleKind)), "saleKind");
        set(mV.kindRO, !g.canSetKind, "kindRO");
        set(mV.saleWarn, JVCurrency::text(g.sale.warning), "saleWarn");
    }

    // The kind a sale is put on with: the one it has when that is still allowed, else Copy, else the first allowed.
    slbuild::SaleKind saleKind() const
    {
        const std::vector<slbuild::SaleKind>& kinds = mGeneral.sale.kinds;
        for (slbuild::SaleKind k : kinds)
            if (k == mGeneral.saleKind)
                return k;
        for (slbuild::SaleKind k : kinds)
            if (k == slbuild::SaleKind::Copy)
                return k;
        return kinds.empty() ? slbuild::SaleKind::Copy : kinds.front();
    }

    void setPermCell(int row, int col)
    {
        const std::vector<ssedit::PermCell>& cells = row == 0 ? mV.anyone : mV.nextOwner;
        if (col < 0 || col >= int(cells.size()) || !cells[col].show || !cells[col].enabled)
            return;
        static const SLObjectGeneral::PermField anyone[] = { SLObjectGeneral::PermField::AnyoneMove, SLObjectGeneral::PermField::AnyoneCopy };
        static const SLObjectGeneral::PermField next[]   = { SLObjectGeneral::PermField::NextCopy, SLObjectGeneral::PermField::NextModify,
                                                             SLObjectGeneral::PermField::NextTransfer };
        if (row == 0 && col > 1)
            return;
        if (row == 1 && col < 1)
            return;
        const SLObjectGeneral::PermField field = row == 0 ? anyone[col] : next[col - 1];
        SLObjectGeneral::setPerm(field, cells[col].mixed || !cells[col].on);
        mRefresh = true;
    }

    // A General text field left: Name, Description, or Price (whole L$), each only to the selection it was typed for.
    void typedText(Rml::Event& e) { typedTextInput(e.GetTargetElement()); }
    void typedTextInput(Rml::Element* input)
    {
        if (!input)
            return;
        const std::string id   = input->GetId();
        const std::string text = input->GetAttribute<Rml::String>("value", "");
        if (text != mShownText && sameSelection(mFocusVersion) && mGeneral.any)
        {
            if (id == "eg-name" && mGeneral.canEditName)
                SLObjectGeneral::setName(text);
            else if (id == "eg-desc" && mGeneral.canEditName)
                SLObjectGeneral::setDescription(text);
            else if (id == "eg-price" && mGeneral.canSetPrice)
            {
                long long value = 0;
                if (slbuild::parseWholeNumber(text, value) && value <= 999999999)
                    SLObjectGeneral::setSale(true, saleKind(), S32(value));
            }
        }
        mRefresh = true;
    }

    void openClick(Rml::Element* at)
    {
        if (!mGeneral.canSetClick)
            return;
        std::vector<ssparts::MenuRow> rows;
        for (const slbuild::ClickAction& c : slbuild::clickActions())
        {
            const std::string value = c.value;
            rows.push_back(menuRow(c.label, true, [this, value]()
            {
                SLObjectGeneral::setClickAction(value);
                mRefresh = true;
            }, !mGeneral.clickMixed && value == mGeneral.clickAction));
        }
        menuAt(std::move(rows), 180.f, at, false);
    }
    void openSaleKind(Rml::Element* at)
    {
        if (!mGeneral.canSetKind)
            return;
        std::vector<ssparts::MenuRow> rows;
        for (slbuild::SaleKind k : mGeneral.sale.kinds)
            rows.push_back(menuRow(slbuild::saleKindName(k), true, [this, k]()
            {
                SLObjectGeneral::setSale(true, k, mGeneral.price);
                mRefresh = true;
            }, k == mGeneral.saleKind));
        menuAt(std::move(rows), 160.f, at, false);
    }
    void openWho(int which)
    {
        const SLObjectGeneral::State& g = mGeneral;
        if (which == 0 && mV.creatorLink)
        {
            if (!ssNewUIShowProfile(g.creator))
                LLAvatarActions::showProfile(g.creator);
        }
        else if (which == 1 && mV.ownerLink)
        {
            if (g.groupOwned)
            {
                if (!ssNewUIShowGroup(g.owner))
                    LLGroupActions::show(g.owner);
            }
            else if (!ssNewUIShowProfile(g.owner))
                LLAvatarActions::showProfile(g.owner);
        }
        else if (which == 2 && mV.groupLink)
        {
            if (!ssNewUIShowGroup(g.group))
                LLGroupActions::show(g.group);
        }
    }

    // ---- Features (SLObjectFeatures, the classic Features panel's model) ----
    float featGet(int i) const
    {
        const SLObjectFeatures::State& s = mFeatures;
        switch (i)
        {
        case 0: return s.light.intensity;
        case 1: return s.light.radius;
        case 2: return s.light.falloff;
        case 3: return s.light.fov;
        case 4: return s.light.focus;
        case 5: return s.light.ambiance;
        case 6: return float(s.flex.softness);
        case 7: return s.flex.gravity;
        case 8: return s.flex.drag;
        case 9: return s.flex.wind;
        case 10: return s.flex.tension;
        case 11: case 12: case 13: return s.flex.force[i - 11];
        case 14: return s.probe.ambiance;
        case 15: return s.probe.nearClip;
        case 16: return s.physics.gravity;
        case 17: return s.physics.friction;
        case 18: return s.physics.density;
        case 19: return s.physics.restitution;
        default: return 0.f;
        }
    }
    bool featEditable(int i) const
    {
        if (i < 0 || !mFeatures.any)
            return false;
        switch (kFeatFields[i].group)
        {
        case FeatGroup::Physics: return mFeatures.shown.physics && mFeatures.shown.lockedWhy.empty();
        case FeatGroup::Probe: return mFeatures.canModify && mFeatures.probe.on && !mFeatures.probe.mirror;
        case FeatGroup::Light: return mFeatures.canModify && mFeatures.light.on;
        case FeatGroup::Projector: return mFeatures.canModify && mFeatures.light.on && mFeatures.light.texture.notNull();
        default: return mFeatures.canModify && mFeatures.flex.on;
        }
    }
    static std::string featText(int i, float v)
    {
        const FeatField& f = kFeatFields[i];
        return f.decimals < 0 ? slbuild::wholeNumber(v) : slbuild::number(v, f.decimals, f.unit);
    }
    std::vector<ssedit::Num> nums(int from, int to, const std::vector<ssedit::Num>& shown, const std::string& focus) const
    {
        std::vector<ssedit::Num> out;
        for (int i = from; i <= to; ++i)
        {
            ssedit::Num n;
            n.label = kFeatFields[i].label;
            n.id    = kFeatFields[i].id;
            n.text  = featText(i, featGet(i));
            if (std::string(n.id) == "ef-d")
                n.tip = "Density in kg/m\xC2\xB3"; // (the owner, 2026-12-13: on hover, not a line under the fields)
            if (n.id == focus)
                for (const ssedit::Num& o : shown)
                    if (o.id == n.id)
                        n.text = o.text;
            out.push_back(n);
        }
        return out;
    }
    // Under the probe's Ambiance (wanted: an editable probe that is not a mirror): why it shows nothing
    // now -- it scales only the probes' diffuse, which the ray-traced GI replaces and which needs the
    // probes on (LLVulkanContext::probeAmbianceEffect). "" while it shows. The field stays editable:
    // the value is saved on the object for other viewers and for when it shows again.
    static std::string probeAmbianceNote(bool wanted)
    {
        using Effect = LLVulkanContext::ProbeAmbianceEffect;
        const Effect effect = wanted ? LLVulkanContext::instance().probeAmbianceEffect() : Effect::Visible;
        if (effect == Effect::Visible)
            return std::string();
        return LLTrans::getString(effect == Effect::GiReplacesProbes ? "ProbeAmbianceNoEffectGI" : "ProbeAmbianceNoEffectProbesOff");
    }
    std::string projectorName(const LLUUID& id)
    {
        if (id.isNull())
            return "none";
        if (id != mProjId)
        {
            mProjId   = id;
            mProjName = "Texture";
            LLViewerInventoryCategory::cat_array_t cats;
            LLViewerInventoryItem::item_array_t    items;
            LLAssetIDMatches                       match(id);
            gInventory.collectDescendentsIf(gInventory.getRootFolderID(), cats, items, LLInventoryModel::EXCLUDE_TRASH, match);
            if (!items.empty())
                mProjName = items.front()->getName();
        }
        return mProjName;
    }
    // ---- Content (board 33e) ----
    // The selection's one object (classic's: the first root node, one root or one object selected), followed by the
    // Content model: it listens to the object's inventory and asks for it only when it changed. The rows are rebuilt
    // only when the model's version moved or another row was chosen; the rest is a few flags.
    void fillContent()
    {
        LLObjectSelectionHandle sel  = LLSelectMgr::getInstance()->getSelection();
        LLSelectNode*           node = sel->getFirstRootNode(NULL, true);
        LLViewerObject*         obj  = node ? node->getObject() : nullptr;
        const bool              one  = obj && (sel->getRootObjectCount() == 1 || sel->getObjectCount() == 1);
        mContents.watch(one && node->mValid ? obj : nullptr);

        slbuild::ContentInput in;
        in.selectedObjects = one ? 1 : (sel->getObjectCount() > 0 ? 2 : 0);
        in.canModify       = one && obj->permModify() && !obj->isPermanentEnforced(); // (classic disables the list then)
        in.isAttachment    = one && obj->isAttachment();
        in.inventoryKnown  = one && node->mValid && mContents.known();
        const slbuild::ContentLocks locks = slbuild::contentLocks(in);
        mContentAdd    = locks.canAdd;
        mContentDelete = locks.canDelete;

        ssedit::Content& c       = mV.content;
        bool             changed = false;
        auto put = [&changed](auto& field, const auto& value)
        {
            if (!(field == value))
            {
                field   = value;
                changed = true;
            }
        };
        const bool canNew = locks.canAdd && SLObjectContents::canNewScript();
        put(c.show, locks.show);
        put(c.line, locks.line);
        put(c.canNew, canNew);
        put(c.newWhy, canNew ? std::string()
                             : !locks.show    ? std::string("Select one object to add a script to")
                             : !locks.canAdd  ? locks.line
                                              : std::string("You can't add a script to this object"));
        put(c.canPerms, SLObjectContents::canPermissions());
        put(c.canReset, SLObjectContents::canResetScripts());
        // (a no-mod object that allows inventory drops takes them, as classic's willObjectAcceptInventory)
        const bool dropsAllowed = locks.canAdd || (one && obj->flagAllowInventoryAdd() && !obj->isPermanentEnforced());
        mContentDrop = dropsAllowed;
        put(c.canDrop, locks.show && dropsAllowed);
        put(c.dropWhy, locks.show && !dropsAllowed ? locks.line : std::string());
        const bool listed = locks.show && mContents.known();
        put(c.footer, listed ? slbuild::contentFooter(int(mContents.rows().size()), mContents.running()) : std::string());
        const U32 version = listed ? mContents.version() : 0;
        // (while a row is renamed the list holds still: a rebuild would take the field, and what was typed, away; the
        // rename's own end rebuilds it, and a renamed item that left the object ends the rename)
        if (mRenameStage != 0 && !mContents.canRename(mRenameId))
            endRename(false);
        const bool renameHolds = mRenameStage == kRenameTyping; // (the first rebuild shows the field)
        if (!renameHolds && (version != mContentVersion || mContentRowsDirty))
        {
            mContentVersion   = version;
            mContentRowsDirty = false;
            std::vector<ssedit::ContentRow> rows;
            mContentIds.clear();
            const std::string query = utf8str_tolower(mContentFilter);
            if (listed)
                for (const SLObjectContents::Row& r : mContents.rows())
                {
                    if (!query.empty() && utf8str_tolower(r.name).find(query) == std::string::npos)
                        continue;
                    if (!mContentKinds.empty() && !mContentKinds.count(r.kind))
                        continue;
                    ssedit::ContentRow row;
                    row.name       = r.name;
                    row.kind       = r.script && r.known ? (r.running ? "running" : "stopped") : r.kind;
                    row.deco       = r.icon.empty() ? std::string("none") : "llimage(" + r.icon + ")";
                    row.selected   = mContentSel.count(r.id) > 0;
                    row.renaming   = mRenameStage != 0 && r.id == mRenameId;
                    row.noCopy     = r.noCopy;
                    row.noModify   = r.noModify;
                    row.noTransfer = r.noTransfer;
                    rows.push_back(std::move(row));
                    mContentIds.push_back(r.id);
                }
            // (rows gone from the object leave the selection)
            for (auto it = mContentSel.begin(); it != mContentSel.end();)
                it = std::find(mContentIds.begin(), mContentIds.end(), *it) == mContentIds.end() ? mContentSel.erase(it) : std::next(it);
            put(c.rows, rows);
        }
        if (changed)
            dirty("content");
    }

    // The row under a press: chosen alone; Ctrl adds or removes it, Shift chooses the range from the last plain or Ctrl
    // press. The right button on a chosen row keeps the choice; on another row it chooses that row alone. The right button
    // opens the row menu.
    void pressContentRow(Rml::Event& e, int index)
    {
        if (index < 0 || index >= int(mContentIds.size()))
            return;
        const LLUUID& id    = mContentIds[size_t(index)];
        const bool    right = e.GetParameter<int>("button", 0) == 1;
        const bool    ctrl  = !right && e.GetParameter<int>("ctrl_key", 0) != 0;
        const bool    shift = !right && e.GetParameter<int>("shift_key", 0) != 0;
        std::set<LLUUID> sel = mContentSel;
        const auto anchor = std::find(mContentIds.begin(), mContentIds.end(), mContentAnchor);
        if (shift && anchor != mContentIds.end())
        {
            const int a = int(anchor - mContentIds.begin());
            if (!ctrl)
                sel.clear();
            for (int i = std::min(a, index); i <= std::max(a, index); ++i)
                sel.insert(mContentIds[size_t(i)]);
        }
        else if (ctrl)
        {
            if (!sel.erase(id))
                sel.insert(id);
            mContentAnchor = id;
        }
        else if (!(right && sel.count(id)))
        {
            sel = { id };
            mContentAnchor = id;
        }
        if (sel != mContentSel)
        {
            mContentSel       = std::move(sel);
            mContentRowsDirty = true;
            mRefresh          = true;
        }
        LLEditMenuHandler::gEditMenuHandler = this; // (Delete is the row's now; a click in the world takes it back)
        if (right)
            openContentMenu(e, id);
    }

    // ---- the inline rename (as Inventory's): Rename or F2 on one row; its name becomes a field with the whole name
    // selected; Enter or a press elsewhere keeps what was typed, Esc the old name; an empty or unchanged name renames
    // nothing. The item must be modifiable by you (SLObjectContents::canRename, classic's isItemRenameable). ----
    enum { kRenameNone = 0, kRenameShown, kRenameTyping };

    void beginRename(const LLUUID& id)
    {
        if (mRenameStage)
            endRename(true);
        if (!mContents.canRename(id))
            return;
        const auto at = std::find(mContentIds.begin(), mContentIds.end(), id);
        if (at == mContentIds.end())
            return;
        for (const SLObjectContents::Row& r : mContents.rows())
            if (r.id == id)
                mRenameFrom = r.name;
        mRenameId    = id;
        mRenameStage = kRenameShown;
        mRenameUntil = 0.0;
        mContentSel  = { id };
        mContentAnchor    = id;
        mContentRowsDirty = true;
        mRefresh          = true;
    }

    Rml::ElementFormControlInput* renameField() const
    {
        return doc ? dynamic_cast<Rml::ElementFormControlInput*>(doc->GetElementById("ec-rename")) : nullptr;
    }

    // Each frame while renaming: the field shown, then the caret in it with the name selected.
    void renameStep(F64 now)
    {
        if (mRenameStage != kRenameShown)
            return;
        if (mRenameUntil == 0.0)
            mRenameUntil = now + 2.0;
        Rml::ElementFormControlInput* field = renameField();
        if (field && field->IsVisible(true))
        {
            field->SetValue(mRenameFrom);
            if (SSNewUI::instance().takeKeyboard(field))
            {
                field->Select();
                mRenameStage = kRenameTyping;
                return;
            }
        }
        if (now > mRenameUntil)
            endRename(false);
    }

    void endRename(bool keep)
    {
        if (!mRenameStage)
            return;
        const bool        typing = mRenameStage == kRenameTyping;
        const LLUUID      id     = mRenameId;
        const std::string from   = mRenameFrom;
        Rml::ElementFormControlInput* field = renameField();
        const std::string typed  = field ? std::string(field->GetValue()) : std::string();
        mRenameStage = kRenameNone; // (before the blur below calls back)
        mRenameId.setNull();
        if (field && doc && doc->GetContext() && doc->GetContext()->GetFocusElement() == field)
        {
            ssnewui::leaveField(field);
            gFocusMgr.setKeyboardFocus(nullptr);
        }
        mContentRowsDirty = true;
        mRefresh          = true;
        const std::string name = keep && typing ? ssinv::renamedTo(from, typed) : std::string();
        if (!name.empty())
            mContents.rename(id, name);
    }

    bool onFieldKey(Rml::Element* field, KEY key, MASK mask) override
    {
        // Ctrl+Z / Ctrl+Y in a field with nothing typed in it: the Edit window's undo (typing: the field's own)
        if (field && field->GetTagName() == "input" && undoKey(key, mask) && field->GetAttribute<Rml::String>("value", "") == mShownText)
            return runUndoKey(key, mask, field);
        if (!mRenameStage || !field || field->GetId() != "ec-rename")
            return false;
        if (key == KEY_RETURN && mask == MASK_NONE) { endRename(true); return true; }
        if (key == KEY_ESCAPE && mask == MASK_NONE) { endRename(false); return true; }
        return false;
    }
    // Enter in a field sends it now, as leaving it does, and keeps it focused with its text selected for the next value
    // (a size typed and Enter: the object changes at once).
    bool onReturn(Rml::Element* field, MASK mask) override
    {
        if (!field || mask != MASK_NONE || field->GetTagName() != "input" || (mRenameStage && field->GetId() == "ec-rename"))
            return false;
        SLObjectUndo::mark();
        const std::string blur = field->GetAttribute<Rml::String>("data-event-blur", "");
        if (blur.find("'text'") != std::string::npos)
            typedTextInput(field);
        else if (blur.find("'cell'") != std::string::npos || blur.find("'feat'") != std::string::npos || blur.find("'shape'") != std::string::npos)
            typedInput(field);
        else
            return false;
        mShownText = field->GetAttribute<Rml::String>("value", ""); // (leaving it afterwards sends nothing again)
        if (auto* input = rmlui_dynamic_cast<Rml::ElementFormControlInput*>(field))
            input->Select();
        return true;
    }
    // F2 on the Content tab renames the one chosen row.
    // Undo / redo are the fixed standard keys (slstandardkeys.h), not key commands.
    static bool undoKey(KEY key, MASK mask) { return SLStandardKeys::isUndo(key, mask) || SLStandardKeys::isRedo(key, mask); }
    bool runUndoKey(KEY key, MASK mask, Rml::Element* field)
    {
        const bool back = SLStandardKeys::isUndo(key, mask);
        const bool done = back ? SLObjectUndo::undo() : SLObjectUndo::redo();
        if (done)
        {
            mRefresh = true;
            if (field) // (let go, so it shows the value put back; it had nothing typed, so leaving it sends nothing)
                field->Blur();
        }
        return true; // (nothing to undo: the key still stops here, never the world's)
    }
    // LLEditMenuHandler (a Content row chosen): the Edit menu's Undo / Redo are the window's
    bool canUndo() const override { return SLObjectUndo::canUndo(); }
    void undo() override { if (SLObjectUndo::undo()) mRefresh = true; }
    bool canRedo() const override { return SLObjectUndo::canRedo(); }
    void redo() override { if (SLObjectUndo::redo()) mRefresh = true; }

    bool onKey(KEY key, MASK mask) override
    {
        if (undoKey(key, mask))
            return runUndoKey(key, mask, nullptr);
        if (key != KEY_F2 || mask != MASK_NONE || mClosed || mV.tab != 4 || mContentSel.size() != 1)
            return false;
        beginRename(*mContentSel.begin());
        return true;
    }

    // Delete from the Edit menu (Del) while a Content row is chosen: that item, as the row menu's Delete. With no row
    // to remove the key does nothing here: it never falls through to deleting the object.
    bool contentDelete() const
    {
        if (mClosed || mV.tab != 4 || mContentSel.empty() || !mContentDelete)
            return false;
        for (const LLUUID& id : mContentSel)
            if (!mContents.canRemove(id))
                return false;
        return true;
    }
    bool linkDelete() const { return !mClosed && mV.tab == 5 && mLinkClicked.notNull() && LLSelectMgr::getInstance()->canDoDelete(); }
    bool canDoDelete() const override { return contentDelete() || linkDelete(); }
    void doDelete() override
    {
        if (linkDelete())
        {
            std::string name;
            int         links = 0;
            for (const SLLinkset::Link& l : mLinks)
                if (l.selected)
                {
                    ++links;
                    name = l.name;
                }
            LLSD args;
            args["MESSAGE"] = links == 1 ? llformat("Delete the link \"%s\"? It goes to your Trash.", name.empty() ? "Object" : name.c_str())
                                         : llformat("Delete these %d links? They go to your Trash.", links);
            const U32 version = SLObjectEdit::selectionVersion();
            // (no `this` in the reply: the window may be gone by then; the selection must still be the one asked about)
            LLNotificationsUtil::add("GenericAlertYesCancel", args, LLSD(), [version](const LLSD& n, const LLSD& r)
            {
                if (LLNotificationsUtil::getSelectedOption(n, r) == 0 && SLObjectEdit::selectionVersion() == version)
                    LLSelectMgr::getInstance()->doDelete(); // (classic's own questions, no-copy and the like, follow)
            });
            return;
        }
        if (!contentDelete())
            return;
        const std::vector<LLUUID> doomed(mContentSel.begin(), mContentSel.end());
        mContentSel.clear();
        mContents.remove(doomed);
        mContentRowsDirty = true;
        mRefresh          = true;
    }
    // Back to the selection (the world's Delete, Copy ...) once the Content row is no longer what the keys act on.
    void releaseEditMenu()
    {
        if (LLEditMenuHandler::gEditMenuHandler != this)
            return;
        LLSelectMgr* sel = LLSelectMgr::getInstance();
        LLEditMenuHandler::gEditMenuHandler = sel->getSelection()->getObjectCount() > 0 ? sel : nullptr;
    }

    // Inventory's row menu, with what classic's task-inventory bridge offers for the item (LLTaskInvFVBridge and its
    // subclasses' buildContextMenu): Open (or a sound's Play), Properties, then Delete. Each row acts only while the
    // object and the selection are the ones the menu was opened for.
    void openContentMenu(Rml::Event& e, const LLUUID& item)
    {
        if (!doc)
            return;
        closeMenu();
        const LLUUID task    = mContents.task();
        const U32    version = SLObjectEdit::selectionVersion();
        auto still = [this, task, version]() { return !mClosed && mContents.task() == task && sameSelection(version); };
        const std::vector<SLObjectContents::Row>& listed = mContents.rows();
        const auto row = std::find_if(listed.begin(), listed.end(), [&item](const SLObjectContents::Row& r) { return r.id == item; });
        if (row == listed.end() || row->folder) // (gone meanwhile; LLTaskCategoryBridge's menu is empty)
            return;
        std::vector<ssparts::MenuRow> rows;
        if (mContents.offersOpen(item))
            rows.push_back(menuRow("Open", mContents.canOpen(item), [this, still, item]() { if (still()) mContents.open(item); }));
        if (mContents.canPlay(item))
            rows.push_back(menuRow("Play", true, [this, still, item]() { if (still()) mContents.play(item); }));
        rows.push_back(menuRow("Properties", true, [this, still, item]() { if (still()) mContents.properties(item); }));
        if (mContents.canRename(item))
            rows.push_back(menuRow("Rename", mContentSel.size() <= 1 || !mContentSel.count(item), [this, still, item]()
            {
                if (still())
                    beginRename(item);
            }));
        // Delete takes every chosen row when the menu's row is one of them.
        std::vector<LLUUID> doomed;
        if (mContentSel.count(item))
            doomed.assign(mContentSel.begin(), mContentSel.end());
        else
            doomed.push_back(item);
        bool removable = true;
        for (const LLUUID& id : doomed)
            removable = removable && mContents.canRemove(id);
        if (removable)
        {
            ssparts::MenuRow del = menuRow(doomed.size() > 1 ? llformat("Delete %d items", int(doomed.size())) : std::string("Delete"), mContentDelete,
                                           [this, still, doomed]()
            {
                if (still() && mContentDelete)
                    mContents.remove(doomed);
            }, false, true);
            del.bad = true;
            rows.push_back(std::move(del));
        }
        const float r = ratio();
        const float x = (e.GetParameter<float>("mouse_x", 0.f) - doc->GetAbsoluteLeft()) / r;
        const float y = (e.GetParameter<float>("mouse_y", 0.f) - doc->GetAbsoluteTop()) / r;
        showMenu(std::move(rows), x, y, {}, ssparts::kMenuWidthDp);
    }

    // An item from Inventory over the Content page: classic's drop (SLObjectContents::drop), refused with the reason
    // while the object cannot take it.
    void dropContent(Rml::Element* hover, MASK mask, bool drop, EDragAndDropType type, void* cargo, EAcceptance* accept,
                     std::string& tooltip)
    {
        bool onPage = false;
        for (Rml::Element* e = hover; e && e != doc && !onPage; e = e->GetParentNode())
            onPage = e->GetId() == "ep";
        if (!onPage || !cargo || mV.nothing || !mV.content.show)
            return;
        if (!mContentDrop)
        {
            tooltip = mV.content.dropWhy;
            return;
        }
        if (mContents.drop(type, cargo, mask, drop))
        {
            *accept = ACCEPT_YES_MULTI;
            if (drop)
                mRefresh = true;
        }
    }

    // ---- Links (board 33f) ----
    // The selection's linkset from the links model (root first; names kept and asked for there), filtered here by the
    // field's words; under it the faces of one link: the one clicked while it stays selected, else the selection's part,
    // else the root. Faces are numbered as the selection line says them ("Face 1" is the first).
    void fillLinks()
    {
        mLinks = SLLinkset::links();
        showLinks();

        mFaceLink = SLLinkset::facesLink(mLinkClicked);
        mFaces    = SLLinkset::faces(mFaceLink);
        const SLLinkset::Link* link = nullptr;
        for (const SLLinkset::Link& l : mLinks)
            if (l.id == mFaceLink)
                link = &l;
        const bool editable = link && link->editable; // (a no-modify link's textures are not shown, as Texture's)
        std::vector<ssedit::FaceRow> rows;
        for (const SLLinkset::Face& f : mFaces)
        {
            ssedit::FaceRow r;
            r.number   = llformat("%d", f.index + 1);
            r.pic      = pictureIf(editable, llformat("elf-%s-%d", mFaceLink.asString().c_str(), f.index), f.texture, 18.f);
            r.empty    = r.pic == "none";
            r.colour   = hexColour(f.colour);
            r.type     = f.pbr ? "PBR" : "Blinn-Phong";
            r.alpha    = f.pending ? std::string("\xE2\x80\xA6") : slbuild::alphaWord(f.alpha);
            r.texture  = !editable ? std::string()
                         : f.pbr   ? (f.material.isNull() ? std::string("none") : materialName(f.material))
                                   : textureName(f.texture);
            r.selected = f.selected;
            rows.push_back(std::move(r));
        }
        ssedit::Links& v       = mV.linkset;
        bool           changed = false;
        auto put = [&changed](auto& field, const auto& value)
        {
            if (!(field == value))
            {
                field   = value;
                changed = true;
            }
        };
        put(v.faces, rows);
        put(v.facesOn, link != nullptr);
        put(v.faceLink, linkName(link));
        put(v.faceCount, llformat("%d", int(rows.size())));
        const int count = int(mLinks.size());
        put(v.footer, count == 0 ? mV.impact
                                 : mV.impact + (count == 1 ? std::string(" \xC2\xB7 1 link") : llformat(" \xC2\xB7 %d links", count)));
        if (changed)
            dirty("linkset");
    }
    static std::string linkName(const SLLinkset::Link* l)
    {
        if (!l || !l->known)
            return "\xE2\x80\xA6"; // (until the name arrives)
        return l->name.empty() ? std::string("Object") : l->name;
    }

    // The kept links through the filter (a link number, or words of the name or description: slbuild::linkFilter).
    void showLinks()
    {
        std::string query = mLinkFilter;
        LLStringUtil::trim(query);
        std::vector<ssedit::LinkRow> rows;
        mLinkIds.clear();
        for (const SLLinkset::Link& l : mLinks)
        {
            if (!slbuild::linkFilter(query, l.number, l.name, l.desc))
                continue;
            ssedit::LinkRow r;
            r.number   = llformat("%d", l.number);
            r.name     = linkName(&l);
            r.tip      = l.editable ? l.desc : (l.desc.empty() ? std::string("You can't modify this link") : l.desc + "\n" + "You can't modify this link");
            r.root     = l.root;
            r.selected = l.selected;
            r.off      = !l.editable;
            rows.push_back(std::move(r));
            mLinkIds.push_back(l.id);
        }
        ssedit::Links& v       = mV.linkset;
        bool           changed = false;
        auto put = [&changed](auto& field, const auto& value)
        {
            if (!(field == value))
            {
                field   = value;
                changed = true;
            }
        };
        put(v.show, !mLinks.empty());
        put(v.count, llformat("%d", int(rows.size())));
        put(v.rows, rows);
        if (changed)
            dirty("linkset");
    }

    // A link row: that link alone in the world (as the selection line's arrows select it), unless it already is.
    void pressLink(int index)
    {
        if (index < 0 || index >= int(mLinkIds.size()))
            return;
        const LLUUID id = mLinkIds[size_t(index)];
        mLinkClicked    = id;
        mRefresh        = true;
        LLSelectMgr* mgr = LLSelectMgr::getInstance();
        for (const SLLinkset::Link& l : mLinks)
            if (l.id == id && l.selected && mgr->getSelection()->getObjectCount() == 1 && !mgr->getTEMode())
                return;
        SLLinkset::selectLink(id);
        LLEditMenuHandler::gEditMenuHandler = this; // (after the select, which takes it: Del asks first, see doDelete)
    }
    // A face row: that face alone (the Face tool's selection), unless it already is.
    void pressFace(int index)
    {
        if (index < 0 || index >= int(mFaces.size()) || mFaceLink.isNull())
            return;
        const SLLinkset::Face& f = mFaces[size_t(index)];
        mLinkClicked = mFaceLink;
        mRefresh     = true;
        int picked = 0;
        for (const SLLinkset::Face& o : mFaces)
            picked += o.selected ? 1 : 0;
        if (f.selected && picked == 1 && LLSelectMgr::getInstance()->getSelection()->getObjectCount() == 1)
            return;
        SLLinkset::selectFace(mFaceLink, f.index);
    }

    void fillFeatures()
    {
        mFeatures = SLObjectFeatures::read();
        const SLObjectFeatures::State& s = mFeatures;
        const std::string focus = focusedId();
        set(mV.featWhy, s.shown.lockedWhy, "featWhy");
        set(mV.featRO, !s.canModify, "featRO");
        set(mV.physRO, !s.shown.lockedWhy.empty(), "physRO");

        set(mV.lightShown, s.any && s.shown.light, "lightShown");
        set(mV.lightOn, s.light.on, "lightOn");
        set(mV.lightColour, hexColour(s.light.colour), "lightColour");
        set(mV.lightNums, nums(0, 2, mV.lightNums, focus), "lightNums");
        set(mV.projOn, s.light.texture.notNull(), "projOn");
        set(mV.projText, projectorName(s.light.texture), "projText");
        std::string pic;
        if (s.light.texture.notNull())
        {
            const F32 area = 34.f * 34.f * ratio() * ratio();
            pic = SSRmlUiAtlas::instance().viewerImageSource(
                LLViewerTextureManager::getFetchedTexture(s.light.texture, FTT_DEFAULT, true, LLGLTexture::BOOST_UI), area);
            if (pic.empty() && !mProjKeep.empty() && SSRmlUiAtlas::instance().touchViewerImageSource(mProjKeep, area))
                pic = mProjKeep;
            mProjKeep = pic;
        }
        set(mV.projPic, pic.empty() ? std::string("none") : "llphoto('" + pic + "')", "projPic");
        set(mV.projNums, nums(3, 5, mV.projNums, focus), "projNums");

        set(mV.flexShown, s.any && s.shown.flexible, "flexShown");
        set(mV.flexOn, s.flex.on, "flexOn");
        set(mV.flexNums, nums(6, 10, mV.flexNums, focus), "flexNums");
        set(mV.forceNums, nums(11, 13, mV.forceNums, focus), "forceNums");

        set(mV.probeShown, s.any && s.shown.probe, "probeShown");
        set(mV.probeOn, s.probe.on, "probeOn");
        set(mV.probeBox, s.probe.box, "probeBox");
        set(mV.mirrors, s.mirrorsEnabled, "mirrors");
        set(mV.probeNums, nums(14, 15, mV.probeNums, focus), "probeNums");
        set(mV.probeDynamic, flagOf("Dynamic", s.probe.dynamic, false, s.canModify), "probeDynamic");
        set(mV.probeMirror, flagOf("Mirror", s.probe.mirror, false, s.canModify && s.mirrorsEnabled), "probeMirror");
        set(mV.probeAmbNote, probeAmbianceNote(s.probe.on && !s.probe.mirror && s.canModify), "probeAmbNote");

        set(mV.physShown, s.any && s.shown.physics, "physShown");
        set(mV.physView, gSavedSettings.getBOOL("ShowPhysicsShapeInEdit"), "physView");
        set(mV.physShape, physShapeLabel(s.physics.shape), "physShape");
        const std::vector<std::string> materials = slbuild::materialNames();
        const int code = s.physics.material;
        set(mV.material, code < 0 ? std::string("mixed") : (code < int(materials.size()) ? materials[code] : std::string("Fullbright")), "material");
        set(mV.physNums, nums(16, 19, mV.physNums, focus), "physNums");

        set(mV.animShown, s.any && s.shown.animatedMesh, "animShown");
        set(mV.animated, flagOf("Animated mesh", s.animated, false, s.canAnimated), "animated");
    }

    // ---- Texture (SLFaceEdit, the classic texture panel's model; boards 33c, 33j, 33k) ----
    std::string textureName(const LLUUID& id)
    {
        if (id.isNull())
            return "none";
        auto it = mNames.find(id);
        if (it != mNames.end())
            return it->second;
        std::string name;
        LLViewerInventoryCategory::cat_array_t cats;
        LLViewerInventoryItem::item_array_t    items;
        LLAssetIDMatches                       match(id);
        gInventory.collectDescendentsIf(gInventory.getRootFolderID(), cats, items, LLInventoryModel::EXCLUDE_TRASH, match);
        if (!items.empty())
            name = items.front()->getName();
        if (name.empty())
            name = "Texture";
        mNames[id] = name;
        return name;
    }
    // A thumbnail's decorator, or "none" (the last one kept while the texture loads again).
    std::string picture(const std::string& key, const LLUUID& id, float sizeDp) { return pictureIf(mTex.canModify, key, id, sizeDp); }
    std::string pictureIf(bool shown, const std::string& key, const LLUUID& id, float sizeDp)
    {
        if (id.isNull() || !shown) // (a no-modify object's textures are never shown, as classic's locked swatches)
            return "none";
        const F32 area = sizeDp * sizeDp * ratio() * ratio();
        std::string pic = SSRmlUiAtlas::instance().viewerImageSource(
            LLViewerTextureManager::getFetchedTexture(id, FTT_DEFAULT, true, LLGLTexture::BOOST_UI), area);
        std::string& keep = mPicKeep[key];
        if (pic.empty() && !keep.empty() && SSRmlUiAtlas::instance().touchViewerImageSource(keep, area))
            pic = keep;
        keep = pic;
        return pic.empty() ? std::string("none") : "llphoto('" + pic + "')";
    }
    std::string mapName(const LLUUID& id, bool same)
    {
        if (!same)
            return "mixed";
        if (id.isNull())
            return "No texture";
        return mTex.canModify ? textureName(id) : std::string();
    }
    slbuild::FaceInput faceInput() const
    {
        slbuild::FaceInput in;
        in.canModify   = mTex.canModify;
        in.hasMedia    = mTex.hasMedia;
        in.hasPbr      = mTex.hasPbr;
        in.hidesWater  = mTex.hidesWater;
        in.hasNormal   = mTex.map[1].notNull();
        in.hasSpecular = mTex.map[2].notNull();
        return in;
    }
    // The faces' own material picks the side: PBR when they have one, Blinn-Phong when they have Blinn-Phong maps or
    // settings; a face with neither keeps the side last shown (PBR at first), so stepping onto it, or blanking its last
    // map, does not flip it.
    slbuild::Side side() const
    {
        if (mSideChosen)
            return mSide;
        if (mTex.hasPbr)
            return slbuild::Side::PBR;
        return blinnPhongSet(mTex) ? slbuild::Side::BlinnPhong : mBlankSide;
    }
    static bool blinnPhongSet(const TexRead& r)
    {
        static const LLUUID plywood(gSavedSettings.getString("DefaultObjectTexture"));
        const LLUUID& diffuse = r.map[0];
        const bool    plain   = diffuse.isNull() || diffuse == plywood || diffuse == IMG_WHITE;
        return !plain || !r.mapSame[0] || r.map[1].notNull() || r.map[2].notNull() || r.bump || r.shiny;
    }
    static std::string numText(double v, bool same, int decimals, const char* unit = "")
    {
        return same ? slbuild::number(v, decimals, unit) : std::string("mixed");
    }
    ssedit::Num texNum(const char* label, const char* id, const std::string& text, bool changed, const std::string& focus,
                       const ssedit::Num& shown) const
    {
        ssedit::Num n;
        n.label   = label;
        n.id      = id;
        n.text    = id == focus && shown.id == id ? shown.text : text;
        n.changed = changed;
        return n;
    }
    const ssedit::Num& shownNum(const std::vector<ssedit::Num>& nums, const char* id) const
    {
        static const ssedit::Num sNone;
        for (const ssedit::Num& n : nums)
            if (n.id == id)
                return n;
        return sNone;
    }
    bool texChanged(int what) const
    {
        if (!mTexBase)
            return false;
        // While Blinn-Phong is previewed the faces read as having no PBR material (the material is hidden, not
        // changed): its fields don't count then.
        const bool pbrField = (what >= 6 && what <= 8) || (what >= 10 && what < 10 + kPbrMaps) || what >= 20 + kBpMaps;
        if (pbrField && SLFaceEdit::previewing() == slbuild::Side::BlinnPhong)
            return false;
        const TexRead& a = *mTexBase;
        const TexRead& b = mTex;
        switch (what)
        {
        case 0: return !nearly(a.glow, b.glow);
        case 1: return a.map[0] != b.map[0] || a.colour != b.colour;
        case 2: return a.map[1] != b.map[1] || a.bump != b.bump;
        case 3: return a.map[2] != b.map[2] || a.shiny != b.shiny || a.specColour != b.specColour || a.gloss != b.gloss || a.env != b.env;
        case 4: return !nearly(a.alpha, b.alpha) || a.alphaMode != b.alphaMode || a.fullbright != b.fullbright;
        case 5: return a.material != b.material;
        case 6: return !nearly(a.pAlpha, b.pAlpha) || a.pAlphaMode != b.pAlphaMode || a.doubleSided != b.doubleSided;
        case 7: return !nearly(a.metal, b.metal);
        case 8: return !nearly(a.rough, b.rough);
        default: break;
        }
        if (what >= 10 && what < 10 + kPbrMaps) // a PBR map, its tint
        {
            const int i = what - 10;
            return a.pmap[i] != b.pmap[i] || (i == 0 && a.base != b.base) || (i == 3 && a.emissive != b.emissive);
        }
        if (what >= 20 && what < 20 + kBpMaps + kPbrMaps) // a placement row
        {
            const int m = what - 20;
            for (int c = 0; c < 5; ++c)
                if (!nearly(a.place[m][c], b.place[m][c], c == 4 ? 0.005f : 0.0005f))
                    return true;
        }
        return false;
    }

    void fillTexture()
    {
        mTex = readTexture();
        const TexRead& r = mTex;
        if (r.any && !mTexBase)
            mTexBase = std::make_unique<TexRead>(r);
        const std::string focus = focusedId();
        const slbuild::FaceInput      in     = faceInput();
        const slbuild::TextureLocks   locks  = slbuild::textureLocks(in);
        const slbuild::BlinnPhongExtras extra = slbuild::blinnPhongExtras(in);
        const slbuild::Side shown = side();
        mBlankSide = shown; // (a face left with neither, e.g. its last map set to Blank, stays on the side it showed)
        const bool pbr = shown == slbuild::Side::PBR;
        mTexRO = !r.any || locks.all;
        int changed = 0;
        auto dot = [this, &changed](int what) { const bool c = texChanged(what); changed += c ? 1 : 0; return c; };

        set(mV.texRO, mTexRO, "texRO");
        set(mV.texWhy, locks.all ? locks.why : std::string(), "texWhy");
        set(mV.glow, texNum("Glow", "et-glow", numText(r.glow, r.glowSame, 2), dot(0), focus, mV.glow), "glow");
        set(mV.hideWater, flagOf("Hide water", r.hidesWater, false, r.any && !locks.hideWater), "hideWater");
        set(mV.hideWaterWhy, locks.hideWaterWhy, "hideWaterWhy");
        set(mV.pbr, pbr, "pbr");
        set(mV.bpTip, r.hasPbr ? std::string(kBlinnPhongTip) : std::string(), "bpTip");

        // Blinn-Phong: the three maps, each colour square a Tint (the specular one only with a specular map)
        std::vector<ssedit::TexMap> bp;
        for (int i = 0; i < kBpMaps; ++i)
        {
            ssedit::TexMap m;
            m.label   = kBpMapLabels[i];
            m.id      = llformat("etm-b-%d", i);
            m.name    = mapName(r.map[i], r.mapSame[i]);
            m.pic     = picture(m.id, r.map[i], 34.f);
            m.empty   = m.pic == "none";
            m.changed = dot(1 + i);
            m.picking = asking(false, i);
            if (i == 0)
            {
                m.tintOn = true;
                m.tint   = hexColour(r.colour);
            }
            else if (i == 1)
            {
                m.menuLabel = "Bumpiness";
                m.menuId    = "etbump";
                m.menu      = !r.bumpSame || !r.mapSame[1] ? std::string("mixed")
                              : extra.bumpUseTexture       ? std::string("Use texture")
                                                           : std::string(kBumpNames[std::min<int>(r.bump & TEM_BUMP_MASK, 17)]);
            }
            else
            {
                m.tintOn    = extra.specularShown;
                m.tint      = hexColour(r.specColour);
                m.menuLabel = "Shininess";
                m.menuId    = "etshiny";
                m.menu      = !r.shinySame || !r.mapSame[2] ? std::string("mixed")
                              : extra.shinyUseTexture        ? std::string("Use texture")
                                                             : std::string(kShinyNames[std::min<int>(r.shiny & TEM_SHINY_MASK, 3)]);
            }
            bp.push_back(m);
        }
        set(mV.bpMaps, bp, "bpMaps");
        std::vector<ssedit::Num> bpNums;
        if (extra.specularShown) // Glossiness and Environment act only through a specular map (rule 2.10)
        {
            bpNums.push_back(texNum("Glossiness", "et-gloss", numText(r.gloss, r.glossSame, 0), false, focus, shownNum(mV.bpNums, "et-gloss")));
            bpNums.push_back(texNum("Environment", "et-env", numText(r.env, r.envSame, 0), false, focus, shownNum(mV.bpNums, "et-env")));
        }
        set(mV.bpNums, bpNums, "bpNums");

        // PBR: the material as a picker, its maps under it
        std::vector<ssedit::TexMap> maps;
        for (int i = 0; i < kPbrMaps; ++i)
        {
            ssedit::TexMap m;
            m.label      = kPbrMapLabels[i];
            m.id         = llformat("etm-p-%d", i);
            m.name       = mapName(r.pmap[i], r.pmapSame[i]);
            m.pic        = picture(m.id, r.pmap[i], 22.f);
            m.empty      = m.pic == "none";
            m.changed    = dot(10 + i);
            m.tintOn     = i == 0 || i == 3;
            m.tint       = hexColour(i == 0 ? r.base : r.emissive);
            m.metalRough = i == 2;
            m.picking    = asking(true, i);
            maps.push_back(m);
        }
        set(mV.pbrMaps, maps, "pbrMaps");
        set(mV.metalNums, std::vector<ssedit::Num>{ texNum("Metallic", "et-metal", numText(r.metal, r.metalSame, 2), dot(7), focus, shownNum(mV.metalNums, "et-metal")),
                                                    texNum("Roughness", "et-rough", numText(r.rough, r.roughSame, 2), dot(8), focus, shownNum(mV.metalNums, "et-rough")) },
            "metalNums");
        dot(5); // (the material itself: counted in the footer)
        // Several materials: how many, and one line on why and how to see one (board 33l), instead of a bare "mixed"
        const int materials = r.materialSame ? 1 : materialCount();
        set(mV.matName, r.materialSame ? (r.material.isNull() ? std::string("none") : materialName(r.material))
                                       : llformat("%d materials", std::max(materials, 2)), "matName");
        set(mV.matMixed, !r.materialSame, "matMixed");
        std::string matWhy;
        if (!r.materialSame)
            matWhy = !gSavedSettings.getBOOL("EditLinkedParts") && LLSelectMgr::getInstance()->getSelection()->getObjectCount() > 1
                         ? "The links have different materials. Turn on Edit linked and pick a link to see one; a material chosen here goes on every face."
                         : "The selected faces have different materials. Select one face to see its material; a material chosen here goes on every selected face.";
        set(mV.matWhy, matWhy, "matWhy");
        set(mV.mapsShown, r.pbrAll && r.materialSame, "mapsShown");
        const std::string matPic = r.pbrAll && r.pmapSame[0] ? picture("etmat", r.pmap[0], 28.f) : std::string("none");
        set(mV.matPic, matPic, "matPic");
        set(mV.matEmpty, matPic == "none", "matEmpty");
        set(mV.matPicking, asking(true, -1), "matPicking");
        set(mV.matRO, mTexRO || !LLMaterialEditor::capabilitiesAvailable(), "matRO");
        // the material's own values: classic enables them only where the material may be modified
        mPbrRO = mTexRO || !r.pbrAll || !LLMaterialEditor::canModifyObjectsMaterial();
        set(mV.pbrRO, mPbrRO, "pbrRO");
        set(mV.pbrWhy, mTexRO ? mV.texWhy : (mPbrRO && r.pbrAll ? std::string("You can't modify this material") : std::string()), "pbrWhy");
        set(mV.pbrMapsOn, r.pbrAll, "pbrMapsOn");
        set(mV.canSave, r.pbrAll && LLMaterialEditor::canSaveObjectsMaterial(), "canSave");
        set(mV.canEditMat, r.pbrAll && LLMaterialEditor::canModifyObjectsMaterial(), "canEditMat");

        // the side's transparency, alpha mode and cutoff
        if (pbr)
        {
            set(mV.transp, texNum("Transparency", "et-ptransp", numText((1.0 - r.pAlpha) * 100.0, r.pAlphaSame, 0), dot(6), focus, mV.transp), "transp");
            int mode = 0;
            for (int i = 0; i < 3; ++i)
                if (r.pAlphaMode == kPbrAlphaValues[i])
                    mode = i;
            set(mV.alphaMode, r.pAlphaModeSame ? std::string(kPbrAlphaLabels[mode]) : std::string("mixed"), "alphaMode");
            set(mV.alphaRO, mPbrRO, "alphaRO");
            set(mV.alphaWhy, mV.pbrWhy, "alphaWhy");
            set(mV.cutoffOn, r.pAlphaModeSame && mode == 2, "cutoffOn");
            set(mV.cutoff, texNum("Alpha cutoff", "et-pcutoff", numText(r.pCutoff, r.pCutoffSame, 2), false, focus, mV.cutoff), "cutoff");
        }
        else
        {
            const double pct = (1.0 - r.alpha) * 100.0;
            set(mV.transp, texNum("Transparency", "et-transp", numText(pct, r.alphaSame, 0), dot(4), focus, mV.transp), "transp");
            const slbuild::AlphaView av = slbuild::alphaView(r.alphaMode, r.isAlpha, r.missingAsset, pct);
            const std::vector<std::string> names = slbuild::alphaModeNames();
            set(mV.alphaMode, r.alphaModeSame ? names[std::min<size_t>(av.mode, names.size() - 1)] : std::string("mixed"), "alphaMode");
            set(mV.alphaRO, mTexRO || !av.editable, "alphaRO");
            set(mV.alphaWhy, mTexRO ? mV.texWhy : av.why, "alphaWhy");
            set(mV.cutoffOn, av.cutoffShown, "cutoffOn");
            set(mV.cutoff, texNum("Alpha cutoff", "et-cutoff", numText(r.cutoff, r.cutoffSame, 0), false, focus, mV.cutoff), "cutoff");
        }
        set(mV.fullbright, flagOf("Full Bright", r.fullbright != 0, !r.fullbrightSame, !mTexRO), "fullbright");
        set(mV.doubleSided, flagOf("Double sided", r.doubleSided, !r.doubleSidedSame, !mPbrRO), "doubleSided");

        // Placement: one table, a row per map that has one (Blinn-Phong) or the four PBR maps
        const std::vector<std::string> rows = slbuild::placementRows(pbr ? slbuild::Side::PBR : slbuild::Side::BlinnPhong, in);
        std::vector<ssedit::PlaceRow> place;
        if (!pbr || r.pbrAll)
            for (size_t i = 0; i < rows.size(); ++i)
            {
                int map = 0;
                for (int k = 0; k < (pbr ? kPbrMaps : kBpMaps); ++k)
                    if (rows[i] == (pbr ? kPbrMapLabels[k] : kBpMapLabels[k]))
                        map = (pbr ? kBpMaps : 0) + k;
                ssedit::PlaceRow p;
                p.label   = rows[i];
                p.tip     = slbuild::placementRowTip(i, r.hasMedia && !pbr); // (media is drawn through the diffuse row)
                p.changed = dot(20 + map);
                p.locked  = pbr ? mPbrRO : mTexRO;
                p.why     = pbr ? mV.pbrWhy : mV.texWhy;
                for (int c = 0; c < 5; ++c)
                {
                    ssedit::Cell cell;
                    cell.id   = llformat("et-p-%d-%d", map, c);
                    cell.text = numText(r.place[map][c], r.placeSame[map][c], c == 4 ? 2 : 3, c == 4 ? "\xC2\xB0" : "");
                    if (cell.id == focus)
                        for (const ssedit::PlaceRow& o : mV.tplace)
                            for (const ssedit::Cell& oc : o.cells)
                                if (oc.id == cell.id)
                                    cell.text = oc.text;
                    p.cells.push_back(cell);
                }
                place.push_back(p);
            }
        set(mV.tplace, place, "tplace");
        set(mV.tplOn, !place.empty(), "tplOn");
        set(mV.mappingOn, !pbr, "mappingOn");
        set(mV.mapping, r.texgenSame ? std::string(r.texgen == 1 ? "Planar" : "Default") : std::string("mixed"), "mapping");
        // classic's mCheckSyncMaterials: shown with a normal or specular map, available unless Align planar faces is on
        mTex.syncAvailable = !mTexRO && (in.hasNormal || in.hasSpecular) && !(gAlignPlanar && r.planar);
        set(mV.syncOn, !pbr && (in.hasNormal || in.hasSpecular), "syncOn");
        set(mV.sync, flagOf("Synchronize materials", SLFaceEdit::synchronized(), false, mTex.syncAvailable), "sync");
        set(mV.rpmOn, !pbr, "rpmOn");
        set(mV.rpm, texNum("Repeats per meter", "et-rpm", numText(r.rpm, r.rpmSame, 3), false, focus, mV.rpm), "rpm");
        set(mV.planarOn, !pbr && r.planar, "planarOn");
        set(mV.planar, flagOf("Align planar faces", gAlignPlanar, false, !mTexRO), "planar");
        set(mV.alignOn, !pbr && r.planar && r.objects > 1 && !mTexRO, "alignOn");

        // Media
        set(mV.hasMedia, r.hasMedia, "hasMedia");
        set(mV.mediaTitle, r.mediaTitle, "mediaTitle");
        set(mV.mediaUrl, r.mediaUrl, "mediaUrl");
        set(mV.mediaHow, r.mediaHow, "mediaHow");
        set(mV.canAddMedia, r.canMedia, "canAddMedia");
        set(mV.mediaRO, !r.canMedia, "mediaRO");
        set(mV.mediaWhy, r.canModify ? std::string() : std::string("You can't modify this object"), "mediaWhy");

        set(mV.bannerOn, !pbr && r.hasPbr && SLFaceEdit::previewing() == slbuild::Side::BlinnPhong, "bannerOn");
        mTexChanged = changed;
    }
    std::string materialName(const LLUUID& id)
    {
        const std::string name = textureName(id);
        return name == "Texture" ? std::string("Material") : name;
    }

    // The banner sits top centre of the screen, under the top bar, wherever the window is.
    void placeBanner()
    {
        if (!(mV.bannerOn || mV.gridPicking) || !doc || !doc->GetContext())
            return;
        // (the Blinn-Phong preview's, else the grid reference pick's: one shows at a time, at the same place)
        Rml::Element* banner = doc->GetElementById(mV.bannerOn ? "ebanner" : "egbanner");
        const float   r      = ratio();
        const float   width  = banner && banner->GetOffsetWidth() > 0.f ? banner->GetOffsetWidth() : 420.f * r;
        const float   screen = float(doc->GetContext()->GetDimensions().x);
        const float   x      = screen / 2.f - width / 2.f - doc->GetAbsoluteLeft();
        const float   y      = 48.f * r - doc->GetAbsoluteTop();
        set(mV.bannerX, llformat("%dpx", int(std::lround(x))), "bannerX");
        set(mV.bannerY, llformat("%dpx", int(std::lround(y))), "bannerY");
    }

    void setSide(slbuild::Side s)
    {
        if (mTexRO && s != slbuild::Side::PBR)
            return;
        mSide       = s;
        mSideChosen = true;
        mBlankSide  = s;
        SLFaceEdit::setPreview(s); // (classic's updateGLTFMaterialPreview: Blinn-Phong previews the fallback)
        mRefresh = true;
    }
    void endTexturePreview()
    {
        mSideChosen = false;
        SLFaceEdit::endPreview();
    }

    // Hide water: classic asks first (WaterExclusionSurfacesWarning) and sends nothing if the answer is no.
    void setHideWater(bool on)
    {
        if (!mV.hideWater.enabled)
            return;
        if (!on)
        {
            SLFaceEdit::setHideWater(false, mTex.isAlpha);
            mRefresh = true;
            return;
        }
        const U32 version = SLObjectEdit::selectionVersion();
        LLNotificationsUtil::add("WaterExclusionSurfacesWarning", LLSD(), LLSD(), [version](const LLSD& notification, const LLSD& response)
        {
            if (LLNotificationsUtil::getSelectedOption(notification, response) == 1 || SLObjectEdit::selectionVersion() != version)
                return;
            SLFaceEdit::setHideWater(true, SLFaceEdit::selectionIsAlpha());
        });
    }

    // A placement typed on one map. Blinn-Phong: with Synchronize materials on (and available) it goes to every map,
    // as classic's sync* functions; the diffuse through the panel's placement send, the normal and specular maps
    // through their material. PBR: that map only.
    void commitPlacement(int map, int col, double value)
    {
        const F32 v = llclamp(F32(value), kPlaceLo[col], kPlaceHi[col]);
        if (map >= kBpMaps)
        {
            if (mPbrRO)
                return;
            SLFaceEdit::setPbrPlacement(LLGLTFMaterial::TextureInfo(map - kBpMaps), SLFaceEdit::PlacementField(col), v);
            mRefresh = true;
            return;
        }
        // (placementApply's rule: synchronized, the value goes to every row)
        const bool sync = mTex.syncAvailable && SLFaceEdit::synchronized();
        if (!sync)
            sendBlinnPhongPlacement(map, col, v);
        else
            for (int m = 0; m < kBpMaps; ++m)
                if (m == 0 || mTex.map[m].notNull())
                    sendBlinnPhongPlacement(m, col, v);
        mRefresh = true;
    }
    void sendBlinnPhongPlacement(int map, int col, F32 v)
    {
        using MAT = SLFaceEdit::SelectedTEMaterial;
        const bool alpha = mTex.isAlpha;
        const F32  scale = mTex.planar ? 0.5f : 1.f;
        if (map == 0)
        {
            SLFaceEdit::Placement p;
            p.set[col]   = true;
            p.value[col] = v;
            SLFaceEdit::applyPlacement(p, mTex.planar, gAlignPlanar && mTex.planar, alpha);
            return;
        }
        const bool normal = map == 1;
        switch (col)
        {
        case 0: normal ? MAT::setNormalRepeatX(alpha, v * scale) : MAT::setSpecularRepeatX(alpha, v * scale); break;
        case 1: normal ? MAT::setNormalRepeatY(alpha, v * scale) : MAT::setSpecularRepeatY(alpha, v * scale); break;
        case 2: normal ? MAT::setNormalOffsetX(alpha, v) : MAT::setSpecularOffsetX(alpha, v); break;
        case 3: normal ? MAT::setNormalOffsetY(alpha, v) : MAT::setSpecularOffsetY(alpha, v); break;
        default: normal ? MAT::setNormalRotation(alpha, v * DEG_TO_RAD) : MAT::setSpecularRotation(alpha, v * DEG_TO_RAD); break;
        }
    }
    // Align planar faces turned on: the diffuse placement sent again, aligned (classic's onCommitPlanarAlign).
    void sendAlignedPlacement()
    {
        SLFaceEdit::Placement p;
        for (int c = 0; c < SLFaceEdit::PlacementFieldCount; ++c)
        {
            p.set[c]       = true;
            p.tentative[c] = !mTex.placeSame[0][c];
            p.value[c]     = mTex.place[0][c];
        }
        SLFaceEdit::applyPlacement(p, mTex.planar, true, mTex.isAlpha);
    }

    void commitTex(const std::string& id, double value)
    {
        const TexField* f = texField(id);
        if (!f || mTexRO)
            return;
        if (mPbrRO && (id == "et-ptransp" || id == "et-pcutoff" || id == "et-metal" || id == "et-rough"))
            return;
        const F32  v     = llclamp(F32(value), f->lo, f->hi);
        const bool alpha = mTex.isAlpha;
        using MAT = SLFaceEdit::SelectedTEMaterial;
        if (id == "et-glow")
            SLFaceEdit::setGlow(v);
        else if (id == "et-transp")
            SLFaceEdit::setTransparency(v);
        else if (id == "et-gloss")
            MAT::setSpecularLightExponent(alpha, U8(std::lround(v)));
        else if (id == "et-env")
            MAT::setEnvironmentIntensity(alpha, U8(std::lround(v)));
        else if (id == "et-cutoff")
            MAT::setAlphaMaskCutoff(alpha, U8(std::lround(v)));
        else if (id == "et-ptransp")
        {
            SLFaceEdit::setPbrOverride(SLFaceEdit::PbrBaseColour, LLColor4(mTex.base.mV[VRED], mTex.base.mV[VGREEN], mTex.base.mV[VBLUE], 1.f - v / 100.f).getValue());
            if (v > 0.f && mTex.pAlphaModeSame && mTex.pAlphaMode == "OPAQUE")
                SLFaceEdit::setPbrOverride(SLFaceEdit::PbrAlphaMode, LLSD("BLEND")); // (Opaque ignores it; Mask keeps its cut)
        }
        else if (id == "et-pcutoff")
            SLFaceEdit::setPbrOverride(SLFaceEdit::PbrAlphaCutoff, LLSD(F64(v)));
        else if (id == "et-metal")
            SLFaceEdit::setPbrOverride(SLFaceEdit::PbrMetallic, LLSD(F64(v)));
        else if (id == "et-rough")
            SLFaceEdit::setPbrOverride(SLFaceEdit::PbrRoughness, LLSD(F64(v)));
        else if (id == "et-rpm")
            SLFaceEdit::setRepeatsPerMeter(LLRender::DIFFUSE_MAP, v, mTex.syncAvailable && SLFaceEdit::synchronized(), alpha);
        mRefresh = true;
    }
    bool texKnown(const std::string& id) const
    {
        int map = 0, col = 0;
        if (placeCell(id, map, col))
            return mTex.placeSame[map][col] && !(map >= kBpMaps && mPbrRO);
        if (mPbrRO && (id == "et-ptransp" || id == "et-pcutoff" || id == "et-metal" || id == "et-rough"))
            return false;
        for (const ssedit::Num* n : { &mV.glow, &mV.transp, &mV.cutoff, &mV.rpm })
            if (n->id == id)
                return n->text != "mixed";
        for (const std::vector<ssedit::Num>* v : { &mV.bpNums, &mV.metalNums })
            for (const ssedit::Num& n : *v)
                if (n.id == id)
                    return n.text != "mixed";
        return false;
    }
    double texValue(const std::string& id) const
    {
        int map = 0, col = 0;
        if (placeCell(id, map, col))
            return mTex.place[map][col];
        const TexRead& r = mTex;
        if (id == "et-glow") return r.glow;
        if (id == "et-transp") return (1.0 - r.alpha) * 100.0;
        if (id == "et-gloss") return r.gloss;
        if (id == "et-env") return r.env;
        if (id == "et-cutoff") return r.cutoff;
        if (id == "et-ptransp") return (1.0 - r.pAlpha) * 100.0;
        if (id == "et-pcutoff") return r.pCutoff;
        if (id == "et-metal") return r.metal;
        if (id == "et-rough") return r.rough;
        if (id == "et-rpm") return r.rpm;
        return 0.0;
    }
    double texStep(const std::string& id) const
    {
        int map = 0, col = 0;
        if (placeCell(id, map, col))
            return kPlaceStep[col];
        const TexField* f = texField(id);
        return f ? f->step : 0.0;
    }

    // The classic texture or material picker for a map (side 0 PBR, 1 Blinn-Phong; index -1 the PBR material).
    // What a texture needs to go on a map: copy and transfer on an attachment, and always on a PBR map (an override
    // needs them: classic's PBR map controls and LLToolDragAndDrop::dropTextureOneFace), except for a god.
    PermissionMask mapMask(bool pbr, int index) const
    {
        return sstexpick::needsCopyTransfer(slotOf(pbr, index), mTex.attachment, gAgent.isGodlike()) ? PERM_COPY | PERM_TRANSFER : PERM_NONE;
    }
    static sstexpick::Slot slotOf(bool pbr, int index)
    {
        if (pbr)
            return index < 0 ? sstexpick::Slot::Material : sstexpick::Slot(int(sstexpick::Slot::PbrBase) + std::clamp(index, 0, kPbrMaps - 1));
        return sstexpick::Slot(int(sstexpick::Slot::Diffuse) + std::clamp(index, 0, kBpMaps - 1));
    }
    bool mapLocked(bool pbr, int index) const { return mTexRO || (pbr && index < 0 && mV.matRO) || (pbr && index >= 0 && mPbrRO); }

    // Where the picker's choice goes, as its header says it: the link (or the object) and the faces ("Headboard, faces 2, 4").
    std::string pickSubject() const
    {
        if (mV.crumbs.empty())
            return std::string();
        std::string last = mV.crumbs.back().label;
        if (mV.crumbs.size() < 2)
            return last;
        if (!last.empty() && last[0] >= 'A' && last[0] <= 'Z' && mV.crumbs.back().level == 2)
            last[0] = char(last[0] - 'A' + 'a');
        return mV.crumbs[mV.crumbs.size() - 2].label + ", " + last;
    }

    // A map's or the material's picker (proposal 32): the native one (boards 38, 38b) when it can open, else classic's. It
    // previews on the faces as classic's live preview does and Cancel puts them back (classic's onCancel*): the diffuse
    // texture and the material each face as it was (the selection's saved textures and materials), a PBR map by the
    // override saved now, a Blinn-Phong normal or specular map by sending the one map again.
    void pickMap(bool pbr, int index)
    {
        if (mapLocked(pbr, index))
            return;
        if (ssNewUITexPickerOn())
        {
            if (LLFloater* open = mPicker.get())
                open->closeFloater();
            const sstexpick::Slot slot = slotOf(pbr, index);
            SSTexPickRequest r;
            r.slot        = slot;
            r.owner       = key;
            r.subject     = pickSubject();
            r.attachment  = mTex.attachment;
            r.current     = pbr ? (index < 0 ? mTex.material : mTex.pmap[index]) : mTex.map[index];
            r.currentSame = pbr ? (index < 0 ? mTex.materialSame : mTex.pmapSame[index]) : mTex.mapSame[index];
            if (slot == sstexpick::Slot::Diffuse) // (every face on a Bake channel: it opens on Bake)
            {
                bool baked = false;
                r.allBaked = teRead<bool>(baked, [](LLViewerObject* o, S32 te)
                {
                    const LLTextureEntry* e = o->getTE(te);
                    return e && LLAvatarAppearanceDefines::LLAvatarAppearanceDictionary::isBakedImageId(e->getID());
                }) && baked;
            }
            const bool normal = slot == sstexpick::Slot::Normal || slot == sstexpick::Slot::PbrNormal;
            r.defaultId       = slot == sstexpick::Slot::Normal     ? DEFAULT_OBJECT_NORMAL
                              : slot == sstexpick::Slot::Specular   ? DEFAULT_OBJECT_SPECULAR
                              : slot == sstexpick::Slot::Material   ? LLUUID::null
                                                                    : LLUUID(gSavedSettings.getString("DefaultObjectTexture"));
            r.blankId       = slot == sstexpick::Slot::Material ? BLANK_MATERIAL_ASSET_ID : (normal ? BLANK_OBJECT_NORMAL : IMG_WHITE);
            r.transparentId = IMG_INVISIBLE;
            const U32         version = SLObjectEdit::selectionVersion();
            const std::string faces   = faceKey();
            auto valid = [version, faces]() { return SLObjectEdit::selectionVersion() == version && faceKey() == faces; };
            r.valid    = valid;
            r.preview  = [pbr, index](const LLUUID& asset, const LLUUID& item) { sendMap(pbr, index, asset, item); };
            r.choose   = [pbr, index, valid](const LLUUID& asset, const LLUUID& item)
            {
                if (!valid())
                    return;
                if (pbr && index < 0)
                    SLFaceEdit::saveTextures(); // (classic's onSelectPbr: Cancel's saved materials are these from now)
                sendMap(pbr, index, asset, item, true);
            };
            if (pbr && index < 0)
                r.revert = []() { SLFaceEdit::revertPbrMaterial(); };
            else if (pbr)
            {
                const SLFaceEdit::PbrField field = kPbrMapFields[index];
                if (r.currentSame) // (what Cancel puts back on every face: the map as it is now)
                    SLFaceEdit::savePbrOverride(field, LLSD(r.current));
                r.revert = [field]() { SLFaceEdit::revertPbrOverride(field); };
            }
            else if (index == 0)
                r.revert = []() { SLFaceEdit::revertTextures(); };
            else
            {
                // classic's onCancelNormalTexture / onCancelSpecularTexture: the map sent again, "Use texture" with it
                const LLUUID map  = r.current;
                const U8     was  = index == 1 ? mTex.bump : mTex.shiny;
                r.revert = [index, map, was]()
                {
                    const bool alpha = SLFaceEdit::selectionIsAlpha();
                    if (index == 1)
                        SLFaceEdit::setBump(map.isNull() ? (was & TEM_BUMP_MASK) : kBumpyTexture, map, LLUUID::null, alpha);
                    else
                        SLFaceEdit::setShiny(map.isNull() ? (was & TEM_SHINY_MASK) : kShinyTexture, map, LLUUID::null, alpha);
                };
            }
            r.fallback    = [pbr, index]()
            {
                if (EditWindow* e = findEdit())
                    e->pickMapClassic(pbr, index);
            };
            r.asking = [pbr, index](bool on)
            {
                if (EditWindow* e = findEdit())
                    e->setAsking(on, pbr, index);
            };
            if (ssNewUIOpenTexPicker(std::move(r)))
                return;
        }
        pickMapClassic(pbr, index);
    }

    // The slot the native picker is open for: outlined (decision 32).
    void setAsking(bool on, bool pbr, int index)
    {
        mAsking    = on;
        mAskingPbr = pbr;
        mAskingMap = index;
        mRefresh   = true;
    }
    bool asking(bool pbr, int index) const { return mAsking && mAskingPbr == pbr && mAskingMap == index; }

    void pickMapClassic(bool pbr, int index)
    {
        if (mapLocked(pbr, index))
            return;
        if (LLFloater* open = mPicker.get())
            open->closeFloater();
        LLUUID current;
        if (pbr)
            current = index < 0 ? mTex.material : mTex.pmap[index];
        else
            current = mTex.map[index];
        const PermissionMask mask = mapMask(pbr, index);
        const bool material = pbr && index < 0;
        LLFloaterTexturePicker* picker = new LLFloaterTexturePicker(
            pickerOwner(), current, material ? LLUUID::null : LLUUID(gSavedSettings.getString("DefaultObjectTexture")), IMG_INVISIBLE, IMG_WHITE,
            false, true, material ? "SELECT MATERIAL" : "SELECT TEXTURE", mask, mask, false, nullptr, material ? PICK_MATERIAL : PICK_TEXTURE);
        mPicker = picker->getHandle();
        const U32 version = SLObjectEdit::selectionVersion();
        picker->setOnFloaterCommitCallback(
            [pbr, index, version](LLTextureCtrl::ETexturePickOp op, LLPickerSource, const LLUUID& asset, const LLUUID& item, const LLUUID&)
            {
                if (op == LLTextureCtrl::TEXTURE_SELECT && SLObjectEdit::selectionVersion() == version)
                    sendMap(pbr, index, asset, item, true);
            });
        picker->setLocalTextureEnabled(false);
        picker->setBakeTextureEnabled(false);
        picker->setCanApply(false, true, false);
        gFloaterView->addChild(picker);
        picker->openFloater();
        picker->setFocus(true);
    }

    // A Tint: the color picker (the new interface's, proposal 35; classic's while it cannot open); Cancel puts back what
    // each face had (the saved colours / override).
    void pickTint(bool pbr, int index)
    {
        if (mTexRO)
            return;
        const int slot = pbr ? (index == 0 ? 2 : 3) : (index == 0 ? 0 : 1);
        if ((pbr && (mPbrRO || (index != 0 && index != 3))) || (!pbr && index != 0 && !(index == 2 && mTex.map[2].notNull())))
            return;
        const bool native = ssNewUIColorPickerOn() && !mClassicTint;
        LLColorSwatchCtrl* swatch = native ? nullptr : hiddenSwatch(slot);
        if (!swatch && !native)
            return;
        const U32      version = SLObjectEdit::selectionVersion();
        const LLColor4 was     = pbr ? (index == 0 ? mTex.base : mTex.emissive) : (index == 0 ? mTex.colour : mTex.specColour);
        const F32      pAlpha  = mTex.pAlpha, bpAlpha = mTex.alpha;
        const bool     hasPbr  = mTex.hasPbr; // (classic syncs onto the faces that have PBR in a mixed selection too)
        auto same = [version]() { return SLObjectEdit::selectionVersion() == version; };
        std::function<void(const LLColor4&)> send;
        std::function<void()> cancel;
        if (!pbr && index == 0)
        {
            SLFaceEdit::saveColours();
            send = [same, hasPbr, pAlpha](const LLColor4& c)
            {
                if (!same())
                    return;
                SLFaceEdit::setColour(c);
                if (SLFaceEdit::syncTints() && hasPbr) // #516 Sync tints, as classic's panel
                    SLFaceEdit::setPbrOverride(SLFaceEdit::PbrBaseColour, LLColor4(c.mV[VRED], c.mV[VGREEN], c.mV[VBLUE], pAlpha).getValue());
            };
            cancel = [same]() { if (same()) SLFaceEdit::revertColours(); };
        }
        else if (!pbr)
        {
            SLFaceEdit::saveShinyColours();
            send   = [same](const LLColor4& c) { if (same()) SLFaceEdit::SelectedTEMaterial::setSpecularLightColor(SLFaceEdit::selectionIsAlpha(), LLColor4U(c)); };
            cancel = [same]() { if (same()) SLFaceEdit::revertShinyColours(); };
        }
        else
        {
            const SLFaceEdit::PbrField field = index == 0 ? SLFaceEdit::PbrBaseColour : SLFaceEdit::PbrEmissive;
            SLFaceEdit::savePbrOverride(field, LLColor4(was.mV[VRED], was.mV[VGREEN], was.mV[VBLUE], index == 0 ? pAlpha : 1.f).getValue());
            if (index == 0 && SLFaceEdit::syncTints())
                SLFaceEdit::saveColours();
            send = [same, field, pAlpha, bpAlpha](const LLColor4& c)
            {
                if (!same())
                    return;
                SLFaceEdit::setPbrOverride(field, LLColor4(c.mV[VRED], c.mV[VGREEN], c.mV[VBLUE], field == SLFaceEdit::PbrBaseColour ? pAlpha : 1.f).getValue());
                if (field == SLFaceEdit::PbrBaseColour && SLFaceEdit::syncTints())
                    SLFaceEdit::setColour(LLColor4(c.mV[VRED], c.mV[VGREEN], c.mV[VBLUE], bpAlpha));
            };
            cancel = [same, field]()
            {
                if (!same())
                    return;
                SLFaceEdit::revertPbrOverride(field);
                if (field == SLFaceEdit::PbrBaseColour && SLFaceEdit::syncTints())
                    SLFaceEdit::revertColours();
            };
        }
        if (!swatch)
        {
            static const char* const kTitles[4] = { "Diffuse tint", "Specular tint", "Base color tint", "Emissive tint" };
            SSColorPickRequest r;
            r.owner   = key;
            r.title   = kTitles[slot];
            r.subject = pickSubject();
            r.current = LLColor4(was.mV[VRED], was.mV[VGREEN], was.mV[VBLUE], 1.f);
            r.faces   = true;
            r.valid   = same;
            r.preview = [send](const LLColor4& c, float) { send(c); };
            r.choose  = r.preview;
            r.revert  = cancel;
            r.fallback = [pbr, index]()
            {
                if (EditWindow* e = findEdit())
                    e->pickTintClassic(pbr, index);
            };
            if (ssNewUIOpenColorPicker(std::move(r)))
                return;
            pickTintClassic(pbr, index);
            return;
        }
        auto apply = [send, swatch](LLUICtrl*, const LLSD&) { send(swatch->get()); };
        swatch->setCommitCallback(apply);
        swatch->setOnSelectCallback(apply);
        swatch->setOnCancelCallback([cancel](LLUICtrl*, const LLSD&) { cancel(); });
        swatch->set(LLColor4(was.mV[VRED], was.mV[VGREEN], was.mV[VBLUE], 1.f));
        swatch->showPicker(true);
    }
    // The fallback: classic's picker for the Tint (its own hidden swatch).
    void pickTintClassic(bool pbr, int index)
    {
        mClassicTint = true;
        pickTint(pbr, index);
        mClassicTint = false;
    }
    bool mClassicTint = false;

    void openMapMenu(int index, Rml::Element* at)
    {
        if (mTexRO || (index != 1 && index != 2))
            return;
        const bool alpha = mTex.isAlpha;
        std::vector<ssparts::MenuRow> rows;
        if (index == 1)
        {
            const int now = mTex.map[1].notNull() ? kBumpyTexture : (mTex.bump & TEM_BUMP_MASK);
            for (int b = 0; b < int(std::size(kBumpNames)); ++b)
                rows.push_back(menuRow(kBumpNames[b], true, [this, b, alpha]() { SLFaceEdit::setBump(U32(b), LLUUID::null, LLUUID::null, alpha); mRefresh = true; },
                                       mTex.bumpSame && b == now));
            if (mTex.map[1].notNull())
                rows.push_back(menuRow("Use texture", true, []() {}, true));
        }
        else
        {
            const int now = mTex.map[2].notNull() ? kShinyTexture : (mTex.shiny & TEM_SHINY_MASK);
            for (int s = 0; s < int(std::size(kShinyNames)); ++s)
                rows.push_back(menuRow(kShinyNames[s], true, [this, s, alpha]() { SLFaceEdit::setShiny(U32(s), LLUUID::null, LLUUID::null, alpha); mRefresh = true; },
                                       mTex.shinySame && s == now));
            if (mTex.map[2].notNull())
                rows.push_back(menuRow("Use texture", true, []() {}, true));
        }
        menuAt(std::move(rows), 160.f, at, true);
    }
    void openAlphaMenu(Rml::Element* at)
    {
        if (mV.alphaRO)
            return;
        std::vector<ssparts::MenuRow> rows;
        if (mV.pbr)
        {
            for (int i = 0; i < 3; ++i)
            {
                const std::string value = kPbrAlphaValues[i];
                rows.push_back(menuRow(kPbrAlphaLabels[i], true, [this, value]() { SLFaceEdit::setPbrOverride(SLFaceEdit::PbrAlphaMode, LLSD(value)); mRefresh = true; },
                                       mTex.pAlphaModeSame && mTex.pAlphaMode == value));
            }
        }
        else
        {
            const std::vector<std::string> names = slbuild::alphaModeNames();
            const bool alpha = mTex.isAlpha;
            for (int i = 0; i < int(names.size()); ++i)
                rows.push_back(menuRow(names[i], true, [this, i, alpha]() { SLFaceEdit::SelectedTEMaterial::setDiffuseAlphaMode(alpha, U8(i)); mRefresh = true; },
                                       mTex.alphaModeSame && mV.alphaMode == names[i]));
        }
        menuAt(std::move(rows), 160.f, at, true);
    }
    void openTexgen(Rml::Element* at)
    {
        if (mTexRO)
            return;
        std::vector<ssparts::MenuRow> rows;
        const char* const names[] = { "Default", "Planar" };
        for (int i = 0; i < 2; ++i)
            rows.push_back(menuRow(names[i], true, [this, i]() { SLFaceEdit::setTexGen(i); mRefresh = true; }, mTex.texgenSame && mTex.texgen == i));
        menuAt(std::move(rows), 140.f, at, false);
    }

    // Media settings: classic's floater, filled from the selection as the texture panel's Add media fills it; several
    // faces ask first (MultipleFacesSelected).
    void openMediaSettings()
    {
        if (!mTex.canMedia)
            return;
        LLFloaterMediaSettings::getInstance();
        if (LLFloaterTools* tools = gFloaterTools ? gFloaterTools : LLFloaterReg::getTypedInstance<LLFloaterTools>("build"))
            tools->refreshMediaSettings();
        if (LLSelectMgr::getInstance()->getSelection()->isMultipleTESelected())
            LLNotificationsUtil::add("MultipleFacesSelected", LLSD(), LLSD(), [](const LLSD& notification, const LLSD& response)
            {
                if (LLNotificationsUtil::getSelectedOption(notification, response) == 0)
                    LLFloaterReg::showInstance("media_settings");
            });
        else
            LLFloaterReg::showInstance("media_settings");
    }
    void askRemoveMedia()
    {
        if (!mTex.canMedia || !mTex.hasMedia)
            return;
        const U32 version = SLObjectEdit::selectionVersion();
        LLNotificationsUtil::add("DeleteMedia", LLSD(), LLSD(), [version](const LLSD& notification, const LLSD& response)
        {
            if (LLNotificationsUtil::getSelectedOption(notification, response) == 0 && SLObjectEdit::selectionVersion() == version)
                SLFaceEdit::removeMedia();
        });
    }

    // A texture (or a material) from Inventory dropped on a map: classic's checks (the picker's permission filter,
    // SLFaceEdit::dropAcceptable), then set through the face model.
    void inventoryDropAt(Rml::Element* hover, MASK mask, bool drop, EDragAndDropType type, void* cargo, EAcceptance* accept,
                         std::string& tooltip) override
    {
        *accept = ACCEPT_NO;
        if (mV.tab == 4)
        {
            dropContent(hover, mask, drop, type, cargo, accept, tooltip);
            return;
        }
        if (mV.tab != 3 || mTexRO || !cargo)
            return;
        std::string id;
        for (Rml::Element* e = hover; e && e != doc && id.empty(); e = e->GetParentNode())
            if (e->GetId().rfind("etm-", 0) == 0 || e->GetId() == "etmat")
                id = e->GetId();
        int index = 0;
        char kind = 0;
        const bool material = id == "etmat";
        if (!material && std::sscanf(id.c_str(), "etm-%c-%d", &kind, &index) != 2)
            return;
        const bool pbr = material || kind == 'p';
        if ((material && (type != DAD_MATERIAL || mV.matRO)) || (!material && type != DAD_TEXTURE) || (pbr && !material && mPbrRO))
            return;
        LLInventoryItem* item = static_cast<LLInventoryItem*>(cargo);
        const PermissionMask filter = mapMask(pbr, material ? -1 : index);
        PermissionMask have = 0;
        if (item->getPermissions().allowCopyBy(gAgent.getID()))
            have |= PERM_COPY;
        if (item->getPermissions().allowModifyBy(gAgent.getID()))
            have |= PERM_MODIFY;
        if (item->getPermissions().allowOperationBy(PERM_TRANSFER, gAgent.getID()))
            have |= PERM_TRANSFER;
        if ((have & filter) != filter)
        {
            if (type == DAD_TEXTURE)
                tooltip = LLTrans::getString("TooltipTextureRestrictedDrop");
            return;
        }
        if (!SLFaceEdit::dropAcceptable(item))
            return;
        *accept = ACCEPT_YES_SINGLE;
        if (drop)
        {
            sendMap(pbr, material ? -1 : index, item->getAssetUUID(), item->getUUID());
            mRefresh = true;
        }
    }

    void commitFeat(int i, double value)
    {
        if (!featEditable(i))
            return;
        const FeatField& f = kFeatFields[i];
        const float v = llclamp(float(value), f.lo, f.hi);
        LLViewerObject* object = SLObjectFeatures::target();
        static const SLObjectFeatures::LightField light[] = { SLObjectFeatures::LightField::Intensity, SLObjectFeatures::LightField::Radius,
                                                              SLObjectFeatures::LightField::Falloff, SLObjectFeatures::LightField::FieldOfView,
                                                              SLObjectFeatures::LightField::Focus, SLObjectFeatures::LightField::Ambiance };
        static const SLObjectFeatures::PhysField phys[] = { SLObjectFeatures::PhysField::Gravity, SLObjectFeatures::PhysField::Friction,
                                                            SLObjectFeatures::PhysField::Density, SLObjectFeatures::PhysField::Restitution };
        if (i <= 5)
            SLObjectFeatures::setLightValue(object, light[i], v);
        else if (i <= 13)
        {
            SLObjectFeatures::Flex flex = mFeatures.flex;
            switch (i)
            {
            case 6: flex.softness = int(std::lround(v)); break;
            case 7: flex.gravity = v; break;
            case 8: flex.drag = v; break;
            case 9: flex.wind = v; break;
            case 10: flex.tension = v; break;
            default: flex.force[i - 11] = v; break;
            }
            SLObjectFeatures::setFlexValues(object, flex);
        }
        else if (i <= 15)
        {
            SLObjectFeatures::Probe probe = mFeatures.probe;
            (i == 14 ? probe.ambiance : probe.nearClip) = v;
            SLObjectFeatures::setProbeValues(object, probe);
        }
        else
            SLObjectFeatures::setPhysicsValue(phys[i - 16], v);
        mRefresh = true;
    }

    void switchFeature(int which)
    {
        const SLObjectFeatures::State& s = mFeatures;
        LLViewerObject* object = SLObjectFeatures::target();
        if (!s.any || !object)
            return;
        if (which == 3)
        {
            if (s.canAnimated)
                SLObjectFeatures::setAnimatedMesh(object, !s.animated);
        }
        else if (s.canModify)
        {
            if (which == 0)
                SLObjectFeatures::setLight(object, !s.light.on);
            else if (which == 1)
                SLObjectFeatures::setFlexible(object, !s.flex.on);
            else if (which == 2)
                SLObjectFeatures::setProbe(object, !s.probe.on);
        }
        mRefresh = true;
    }

    // The light color: the color picker (the new interface's, proposal 35; classic's while it cannot open).
    void pickLightColour(bool classic = false)
    {
        LLViewerObject* object = SLObjectFeatures::target();
        if (!object || !mFeatures.canModify || !mFeatures.light.on)
            return;
        LLPointer<LLViewerObject> keep = object;
        const LLColor4 was = mFeatures.light.colour;
        auto usable = [keep]() { return keep.notNull() && !keep->isDead() && keep->isSelected() && keep->permModify(); };
        if (!classic && ssNewUIColorPickerOn())
        {
            SSColorPickRequest r;
            r.owner   = key;
            r.title   = "Light color";
            r.subject = mV.crumbs.empty() ? std::string() : mV.crumbs.back().label;
            r.current = was;
            r.valid   = usable;
            r.preview = [usable, keep](const LLColor4& c, float) { if (usable()) SLObjectFeatures::setLightColour(keep.get(), c); };
            r.choose  = r.preview;
            r.revert  = [usable, keep, was]() { if (usable()) SLObjectFeatures::setLightColour(keep.get(), was); };
            r.fallback = []()
            {
                if (EditWindow* e = findEdit())
                    e->pickLightColour(true);
            };
            if (ssNewUIOpenColorPicker(std::move(r)))
                return;
        }
        LLColorSwatchCtrl* swatch = lightSwatch();
        if (!swatch)
            return;
        auto apply = [usable, keep, swatch](LLUICtrl*, const LLSD&)
        {
            if (usable())
                SLObjectFeatures::setLightColour(keep.get(), swatch->get());
        };
        swatch->setCommitCallback(apply);
        swatch->setOnSelectCallback(apply);
        swatch->setOnCancelCallback([usable, keep, was](LLUICtrl*, const LLSD&)
        {
            if (usable())
                SLObjectFeatures::setLightColour(keep.get(), was);
        });
        swatch->set(was);
        swatch->showPicker(true);
    }

    void pickProjector()
    {
        LLViewerObject* object = SLObjectFeatures::target();
        if (!object || !mFeatures.canModify || !mFeatures.light.on)
            return;
        if (ssNewUITexPickerOn())
        {
            // the native picker (proposal 32); Cancel sends the texture the light had
            LLPointer<LLViewerObject> keep = object;
            const LLUUID              was  = mFeatures.light.texture;
            SSTexPickRequest          r;
            r.slot          = sstexpick::Slot::Projector;
            r.owner         = key;
            r.subject       = mV.crumbs.empty() ? std::string() : mV.crumbs.back().label;
            r.attachment    = object->isAttachment();
            r.current       = was;
            r.blankId       = IMG_WHITE;
            r.transparentId = IMG_INVISIBLE;
            // (as the light color's: the object still selected and modifiable, else the picker closes)
            auto usable     = [keep]() { return keep.notNull() && !keep->isDead() && keep->isSelected() && keep->permModify(); };
            r.valid         = usable;
            r.preview       = [keep, usable](const LLUUID& asset, const LLUUID& item) { if (usable()) SLObjectFeatures::setLightTexture(keep.get(), asset, item); };
            r.choose        = r.preview;
            r.revert        = [keep, usable, was]() { if (usable()) SLObjectFeatures::setLightTexture(keep.get(), was, LLUUID::null); };
            r.fallback      = []()
            {
                if (EditWindow* e = findEdit())
                    e->pickProjectorClassic();
            };
            if (ssNewUIOpenTexPicker(std::move(r)))
                return;
        }
        pickProjectorClassic();
    }
    void pickProjectorClassic()
    {
        LLViewerObject* object = SLObjectFeatures::target();
        if (!object || !mFeatures.canModify || !mFeatures.light.on)
            return;
        if (LLFloater* open = mPicker.get())
        {
            open->setMinimized(false);
            open->setVisibleAndFrontmost(true);
            return;
        }
        const PermissionMask mask = object->isAttachment() ? PERM_COPY | PERM_TRANSFER : PERM_NONE;
        LLFloaterTexturePicker* picker = new LLFloaterTexturePicker(pickerOwner(), mFeatures.light.texture, LLUUID::null, IMG_INVISIBLE, IMG_WHITE,
                                                                    false, true, "SELECT TEXTURE", mask, mask, false, nullptr, PICK_TEXTURE);
        mPicker = picker->getHandle();
        LLPointer<LLViewerObject> keep = object;
        picker->setOnFloaterCommitCallback(
            [keep](LLTextureCtrl::ETexturePickOp op, LLPickerSource, const LLUUID& asset, const LLUUID& item, const LLUUID&)
            {
                if (op == LLTextureCtrl::TEXTURE_SELECT && keep.notNull() && !keep->isDead())
                    SLObjectFeatures::setLightTexture(keep.get(), asset, item);
            });
        picker->setLocalTextureEnabled(false);
        picker->setBakeTextureEnabled(false);
        picker->setCanApply(false, true, false);
        gFloaterView->addChild(picker);
        picker->openFloater();
        picker->setFocus(true);
    }

    // The Content type menu (as the build floater's): All types, or any of the kinds, several at once.
    void openContentTypes(Rml::Element* at)
    {
        static const std::pair<const char*, const char*> kKinds[] = {
            { "Scripts", "script" },       { "Notecards", "notecard" },   { "Objects", "object" },     { "Textures", "texture" },
            { "Snapshots", "snapshot" },   { "Sounds", "sound" },         { "Animations", "animation" }, { "Gestures", "gesture" },
            { "Landmarks", "landmark" },   { "Clothing", "clothing" },    { "Body parts", "body part" }, { "Materials", "material" },
            { "Settings", "settings" },    { "Calling cards", "calling card" } };
        auto apply = [this]()
        {
            std::string label = "All types";
            if (mContentKinds.size() == 1)
                for (const auto& [name, kind] : kKinds)
                    if (mContentKinds.count(kind))
                        label = name;
            if (mContentKinds.size() > 1)
                label = llformat("%d types", int(mContentKinds.size()));
            set(mV.contentType, label, "contentType");
            set(mV.contentTypeOn, !mContentKinds.empty(), "contentTypeOn");
            mContentRowsDirty = true;
            mRefresh          = true;
        };
        std::vector<ssparts::MenuRow> rows;
        rows.push_back(menuRow("All types", true, [this, apply]() { mContentKinds.clear(); apply(); }, mContentKinds.empty()));
        rows.back().check = true;
        for (const auto& [name, kind] : kKinds)
        {
            const std::string k = kind;
            ssparts::MenuRow row = menuRow(name, true, [this, apply, k]()
            {
                if (!mContentKinds.erase(k))
                    mContentKinds.insert(k);
                apply();
            }, mContentKinds.count(k) > 0);
            row.check = true;
            rows.push_back(std::move(row));
        }
        rows[1].sep = true;
        menuAt(std::move(rows), 150.f, at, true);
    }
    void openPhysShape(Rml::Element* at)
    {
        if (!mFeatures.canShape || !mFeatures.shown.lockedWhy.empty())
            return;
        std::vector<ssparts::MenuRow> rows;
        for (U8 shape : mFeatures.physics.shapes)
            rows.push_back(menuRow(physShapeLabel(shape), true, [this, shape]()
            {
                SLObjectFeatures::setPhysicsShape(shape);
                mRefresh = true;
            }, shape == mFeatures.physics.shape));
        menuAt(std::move(rows), 160.f, at, false);
    }
    void openMaterial(Rml::Element* at)
    {
        if (!mFeatures.canMaterial)
            return;
        std::vector<ssparts::MenuRow> rows;
        const std::vector<std::string> names = slbuild::materialNames();
        for (int code = 0; code < int(names.size()); ++code)
            rows.push_back(menuRow(names[code], true, [this, code]()
            {
                SLObjectFeatures::setMaterialWithPhysics(U8(code));
                mRefresh = true;
            }, code == mFeatures.physics.material));
        menuAt(std::move(rows), 160.f, at, false);
    }

    // ---- committing values (only to the selection they were typed for: edit-commit-guard) ----
    bool sameSelection(U32 version) const { return SLObjectEdit::selectionVersion() == version; }

    void commitCell(int row, int axis, double value)
    {
        if (row == 0)
            SLObjectEdit::setPosition(axis, value);
        else if (row == 1)
            SLObjectEdit::setSize(axis, value);
        else
            SLObjectEdit::setRotation(axis, value);
    }
    void commitShape(const ShapeField& f, double value)
    {
        if (!mState.volume || !mState.shapeEditable || mState.locks.shape)
            return;
        SLObjectEdit::ShapeEdit e = mState.shape;
        float hi = f.hi;
        if (f.value == &SLObjectEdit::ShapeEdit::hollow)
            hi = slbuild::shapeFields(e.type, e.hole).hollowMax;
        else if (f.value == &SLObjectEdit::ShapeEdit::twistBegin || f.value == &SLObjectEdit::ShapeEdit::twist)
        {
            const slbuild::ShapeFields sf = slbuild::shapeFields(e.type, e.hole);
            hi = sf.twistMax;
            e.*(f.value) = llclamp(float(value), sf.twistMin, hi);
            SLObjectEdit::setShape(e);
            mRefresh = true;
            return;
        }
        e.*(f.value) = llclamp(float(value), f.lo, hi);
        SLObjectEdit::setShape(e);
        mRefresh = true;
    }

    bool parseCellId(const std::string& id, int& row, int& axis) const
    {
        char a = 0;
        if (std::sscanf(id.c_str(), "ep-%d-%c", &row, &a) != 2 || row < 0 || row > 2)
            return false;
        axis = a == 'x' ? 0 : (a == 'y' ? 1 : (a == 'z' ? 2 : -1));
        return axis >= 0;
    }
    bool scrubbable(const std::string& id) const
    {
        if (gridSetting(id))
            return true;
        if (id.rfind("et-", 0) == 0)
            return !mTexRO && texKnown(id);
        int row = 0, axis = 0;
        if (parseCellId(id, row, axis))
            return !mState.locks.row[row] && valueKnown(id);
        if (const int i = featIndex(id); i >= 0)
            return featEditable(i);
        return shapeField(id) && mState.volume && mState.shapeEditable && !mState.locks.shape;
    }
    bool valueKnown(const std::string& id) const
    {
        int row = 0, axis = 0;
        if (!parseCellId(id, row, axis))
            return true;
        return slbuild::mixedOr(axisOf(rowValues(mState, row), axis), kRowDecimals[row], "") != "mixed";
    }
    // Grid…'s two numbers: the settings classic's Grid options spinners hold, with their ranges
    static const char* gridSetting(const std::string& id)
    {
        return id == "eg-res" ? "GridResolution" : (id == "eg-size" ? "GridDrawSize" : nullptr);
    }
    void commitGrid(const std::string& id, double value)
    {
        if (id == "eg-res")
            gSavedSettings.setF32("GridResolution", llclamp(F32(value), 0.01f, 5.f));
        else
            gSavedSettings.setF32("GridDrawSize", llclamp(F32(value), 1.f, 50.f));
    }
    double valueOf(const std::string& id) const
    {
        if (const char* g = gridSetting(id))
            return gSavedSettings.getF32(g);
        if (id.rfind("et-", 0) == 0)
            return texValue(id);
        int row = 0, axis = 0;
        if (parseCellId(id, row, axis))
        {
            const std::vector<slbuild::Vec3>& vs = rowValues(mState, row);
            return vs.empty() ? 0.0 : vs.front()[axis];
        }
        if (const ShapeField* f = shapeField(id))
            return mState.shape.*(f->value);
        if (const int i = featIndex(id); i >= 0)
            return featGet(i);
        return 0.0;
    }
    // A field's range where it has a fixed one (the commit clamps again where it depends on others, Shape's hollow)
    bool rangeOf(const std::string& id, float& lo, float& hi) const
    {
        if (id == "eg-res") { lo = 0.01f; hi = 5.f; return true; }
        if (id == "eg-size") { lo = 1.f; hi = 50.f; return true; }
        if (const TexField* f = texField(id)) { lo = f->lo; hi = f->hi; return true; }
        if (const ShapeField* f = shapeField(id)) { lo = f->lo; hi = f->hi; return true; }
        if (const int i = featIndex(id); i >= 0) { lo = kFeatFields[i].lo; hi = kFeatFields[i].hi; return true; }
        return false;
    }
    double scrubStep(const std::string& id) const
    {
        if (gridSetting(id))
            return id == "eg-res" ? 0.01 : 0.1;
        if (id.rfind("et-", 0) == 0)
            return texStep(id) / 5.0;
        int row = 0, axis = 0;
        if (parseCellId(id, row, axis))
            return row == 2 ? 0.5 : 0.005;
        if (const int i = featIndex(id); i >= 0)
            return kFeatFields[i].step / 5.0;
        const ShapeField* f = shapeField(id);
        return f ? f->step / 5.0 : 0.0;
    }
    double wheelStep(const std::string& id) const
    {
        if (gridSetting(id))
            return id == "eg-res" ? 0.1 : 0.5;
        if (id.rfind("et-", 0) == 0)
            return texStep(id);
        int row = 0, axis = 0;
        if (parseCellId(id, row, axis))
            return row == 2 ? 1.0 : 0.01;
        if (const int i = featIndex(id); i >= 0)
            return kFeatFields[i].step;
        const ShapeField* f = shapeField(id);
        return f ? f->step : 0.0;
    }
    void commitId(const std::string& id, double value)
    {
        int row = 0, axis = 0, map = 0, col = 0;
        if (gridSetting(id))
            commitGrid(id, value);
        else if (placeCell(id, map, col))
        {
            if (!mTexRO)
                commitPlacement(map, col, value);
        }
        else if (id.rfind("et-", 0) == 0)
            commitTex(id, value);
        else if (parseCellId(id, row, axis))
        {
            if (!mState.locks.row[row])
                commitCell(row, axis, value);
            mRefresh = true;
        }
        else if (const ShapeField* f = shapeField(id))
            commitShape(*f, value);
        else if (const int i = featIndex(id); i >= 0)
            commitFeat(i, value);
    }
    void sendScrub(F64 now)
    {
        mScrub.dirty = false;
        mScrub.next  = now + kScrubPeriod;
        if (sameSelection(mScrub.version))
            commitId(mScrub.id, mScrub.value);
    }

    // Up / Down in a number field step it as the wheel does (Shift: a tenth), from what is typed there; the field
    // shows the new value at once and keeps the focus.
    bool arrowKey(Rml::Event& e)
    {
        const auto key = Rml::Input::KeyIdentifier(e.GetParameter<int>("key_identifier", 0));
        if (key != Rml::Input::KI_UP && key != Rml::Input::KI_DOWN)
            return false;
        Rml::Element* input = e.GetTargetElement();
        if (!input || input->GetTagName() != "input" || mScrub.on)
            return false;
        const std::string id = input->GetId();
        if (id.empty() || !scrubbable(id) || !(sameSelection(mFocusVersion) || gridSetting(id)))
            return false;
        const double step = wheelStep(id) * (e.GetParameter<int>("shift_key", 0) ? 0.1 : 1.0);
        if (step <= 0.0)
            return false;
        std::string text = input->GetAttribute<Rml::String>("value", "");
        text.erase(std::remove(text.begin(), text.end(), ','), text.end());
        double base = 0.0;
        if (text == mShownText && id == mArrowId)
            base = mArrowValue; // (the value the last press sent: the object may not have it back yet, and stepping
                                // from what it still reads would repeat the same step, so a held key crawled)
        else if (text == mShownText || !parseNumber(text, base))
            base = valueOf(id);
        double value = base + (key == Rml::Input::KI_UP ? step : -step);
        float lo = 0.f, hi = 0.f;
        if (rangeOf(id, lo, hi))
            value = llclamp(value, double(lo), double(hi));
        commitId(id, value);
        mArrowId    = id;
        mArrowValue = value;
        int decimals = 0;
        for (double d = step; d < 0.999 && decimals < 4; d *= 10.0)
            ++decimals;
        int row = 0, axis = 0;
        if (parseCellId(id, row, axis))
            decimals = std::max(decimals, int(kRowDecimals[row]));
        const std::string shown = llformat("%.*f", decimals, value);
        input->SetAttribute("value", shown);
        mShownText = shown; // (leaving the field doesn't send it again)
        e.StopImmediatePropagation();
        mRefresh = true;
        return true;
    }

    // A typed field left (blur): its text committed when it changed, else put back.
    void typed(Rml::Event& e) { typedInput(e.GetTargetElement()); }
    void typedInput(Rml::Element* input)
    {
        if (!input || mScrub.on)
            return;
        const std::string id   = input->GetId();
        std::string       text = input->GetAttribute<Rml::String>("value", "");
        double value = 0;
        const bool changed = text != mShownText;
        if (const int i = featIndex(id); i >= 0 && kFeatFields[i].decimals < 0)
            text.erase(std::remove(text.begin(), text.end(), ','), text.end()); // (a whole number's thousands separators)
        if (changed && (sameSelection(mFocusVersion) || gridSetting(id)) && parseNumber(text, value))
            commitId(id, value);
        mRefresh = true;
    }

    // ---- clipboard (classic's text: "<x, y, z>") ----
    slbuild::Vec3 rowFirst(int row) const
    {
        const std::vector<slbuild::Vec3>& vs = rowValues(mState, row);
        return vs.empty() ? slbuild::Vec3{} : vs.front();
    }
    void copyRow(int row)
    {
        mClip[row]    = rowFirst(row);
        mHasClip[row] = true;
        LLView::getWindow()->copyTextToClipboard(utf8str_to_wstring(vectorText(mClip[row])));
    }
    void copyAll()
    {
        std::string text;
        for (int row = 0; row < 3; ++row)
        {
            mClip[row]    = rowFirst(row);
            mHasClip[row] = true;
            text += vectorText(mClip[row]);
            if (row < 2)
                text += "\n";
        }
        LLView::getWindow()->copyTextToClipboard(utf8str_to_wstring(text));
    }
    void pasteVector(int row, const slbuild::Vec3& v)
    {
        if (mState.locks.row[row] || !mState.any)
            return;
        for (int axis = 0; axis < 3; ++axis)
            commitCell(row, axis, v[axis]);
        mRefresh = true;
    }
    bool pasteRow(int row)
    {
        LLWString w;
        slbuild::Vec3 v;
        if (LLView::getWindow()->pasteTextFromClipboard(w) && parseVector(wstring_to_utf8str(w), v))
            pasteVector(row, v);
        else if (mHasClip[row])
            pasteVector(row, mClip[row]);
        else
            return false;
        return true;
    }
    bool pasteAll()
    {
        if (mState.locks.placement)
            return false;
        bool any = false;
        for (int row = 0; row < 3; ++row)
            if (mHasClip[row])
            {
                pasteVector(row, mClip[row]);
                any = true;
            }
        return any;
    }

    // A Copy or Paste button answers for a moment: a tick (and "Copied" / "Pasted" on a worded one), or a warning
    // tint and "Nothing to paste" when there was nothing; it goes back by itself in sync().
    struct Flash
    {
        Rml::ObserverPtr<Rml::Element> el;
        std::string                    word; // the button's own word, put back
        F64                            until = 0.0;
    };
    std::vector<Flash> mFlashes;
    void flash(Rml::Element* button, bool ok, const char* word)
    {
        if (!button)
            return;
        for (Flash& f : mFlashes) // (pressed again while showing: restart it)
            if (f.el.get() == button)
            {
                unflash(f);
                f.el.reset();
            }
        Flash f;
        f.el = button->GetObserverPtr();
        button->SetClass("done", ok);
        button->SetClass("fail", !ok);
        Rml::Element* span = nullptr;
        for (int i = 0; i < button->GetNumChildren() && !span; ++i)
            if (button->GetChild(i)->GetTagName() == "span")
                span = button->GetChild(i);
        if (span && word)
        {
            f.word = span->GetInnerRML();
            span->SetInnerRML(word);
        }
        f.until = LLTimer::getTotalSeconds() + (ok ? 1.2 : 1.8); // (the clock sync() gets)
        mFlashes.push_back(std::move(f));
    }
    void unflash(Flash& f)
    {
        Rml::Element* button = f.el.get();
        if (!button)
            return;
        button->SetClass("done", false);
        button->SetClass("fail", false);
        if (!f.word.empty())
            for (int i = 0; i < button->GetNumChildren(); ++i)
                if (button->GetChild(i)->GetTagName() == "span")
                {
                    button->GetChild(i)->SetInnerRML(f.word);
                    break;
                }
    }
    void endFlashes(F64 now)
    {
        for (auto it = mFlashes.begin(); it != mFlashes.end();)
        {
            if (it->el.get() && now < it->until)
            {
                ++it;
                continue;
            }
            unflash(*it);
            it = mFlashes.erase(it);
        }
    }

    // ---- the menus ----
    void openGrid(Rml::Element* at)
    {
        const std::vector<std::string> modes = slbuild::gridModes(mState.kind);
        const int mode = int(LLSelectMgr::getInstance()->getGridMode());
        std::vector<ssparts::MenuRow> rows;
        ssparts::MenuRow head = menuRow("The grid lines up with", false, {});
        head.head = true;
        rows.push_back(head);
        for (int i = 0; i < int(modes.size()); ++i)
        {
            ssparts::MenuRow r = menuRow(modes[i], true, [this, i]()
            {
                LLSelectMgr::getInstance()->setGridMode((EGridMode)i);
                LLFloaterTools::setGridMode(i);
                mRefresh = true;
            }, i == mode);
            r.caption = gridModeCaption(modes[i]);
            rows.push_back(r);
        }
        const slbuild::Options o = slbuild::options(mTool);
        if (o.snap)
        {
            ssparts::MenuRow snap = menuRow("Snap to grid", true, [this]() { toggleSetting("SnapEnabled"); });
            snap.check = true; // (a tick that shows whether it is on)
            snap.on    = gSavedSettings.getBOOL("SnapEnabled");
            snap.sep   = true;
            rows.push_back(snap);
        }
        if (mState.kind != slbuild::SelectKind::Hud)
        {
            ssparts::MenuRow use = menuRow("Selection as reference", LLSelectMgr::getInstance()->getSelection()->getRootObjectCount() > 0, [this]() { useSelectionAsReference(); }, false, !o.snap);
            use.keys = "Shift G";
            rows.push_back(use);
        }
        if (o.gridLink)
        {
            ssparts::MenuRow opts = menuRow(mV.gridOpen ? "Hide grid options" : "Grid options\xE2\x80\xA6", true, [this]() { toggleGridOptions(); });
            opts.keys = "Ctrl Shift B";
            rows.push_back(opts);
        }
        menuAt(std::move(rows), 250.f, at, false);
    }
    // The Grid menu's second line under a mode: what it lines up with (board 40), Reference naming its object.
    std::string gridModeCaption(const std::string& mode)
    {
        if (mode == "World") return "The region's axes: east, north, up";
        if (mode == "Local") return "The selection's own axes";
        if (mode == "Screen") return "The screen's axes";
        if (mode == "Attachment") return "The axes of the body part it's worn on";
        const std::string name = gridReferenceName();
        return name.empty() ? "The axes of an object you pick" : "The axes of " + name;
    }
    // Reference mode's object, by name: the selection's name for it when it is selected or was when it became the
    // reference; "" when there is none.
    std::string gridReferenceName()
    {
        LLViewerObject* ref = LLSelectMgr::getInstance()->getGridObject();
        if (!ref)
            return std::string();
        if (LLSelectNode* node = LLSelectMgr::getInstance()->getSelection()->findNode(ref))
            if (!node->mName.empty())
                mGridRefNames[ref->getID()] = node->mName;
        const auto it = mGridRefNames.find(ref->getID());
        return it != mGridRefNames.end() ? it->second : std::string("the picked object");
    }
    // Shift+G's (classic's Use Selection for Grid): the selection's roots become the reference.
    void useSelectionAsReference()
    {
        LLSelectMgr* sm = LLSelectMgr::getInstance();
        sm->clearGridObjects();
        struct Add : public LLSelectedObjectFunctor
        {
            bool apply(LLViewerObject* o) override { LLSelectMgr::getInstance()->addGridObject(o); return true; }
        } add;
        sm->getSelection()->applyToRootObjects(&add);
        sm->setGridMode(GRID_MODE_REF_OBJECT);
        LLFloaterTools::setGridMode(int(GRID_MODE_REF_OBJECT));
        gridReferenceName(); // (remembers its name while it is selected)
        mRefresh = true;
    }
public:
    void toggleGridOptions() { showGridOptions(true); }
    // toggle false: a request to show it opens the band and leaves it open
    // Create off, back to the tool before it (the + Create button's second press; Esc in the world). False: not creating.
    bool leaveCreate()
    {
        if (!mV.creating && LLToolMgr::getInstance()->getCurrentTool() != LLToolCompCreate::getInstance())
            return false;
        selectTool(mLastTool);
        mCreateFromEdit = false;
        mRefresh        = true;
        return true;
    }

    // Esc in the world while Create is on: back to editing when Create was switched on from editing (+ Create,
    // Ctrl+B in the open window); when build mode began in Create, Esc ends it (the owner, 2026-12-13).
    bool escapeCreate()
    {
        if (!mV.creating && LLToolMgr::getInstance()->getCurrentTool() != LLToolCompCreate::getInstance())
            return false;
        if (mCreateFromEdit)
            return leaveCreate();
        SLBuildMode::leave();
        return true;
    }

    // + Create and Ctrl+B while the window is open: Create on, or (on) back to the tool before it, in place.
    bool toggleCreate()
    {
        LLToolset* ts = LLToolMgr::getInstance()->getCurrentToolset();
        if (!ts)
            return false;
        if (!leaveCreate())
        {
            ts->selectTool(LLToolCompCreate::getInstance());
            mCreateFromEdit = true; // (Esc comes back here)
        }
        mRefresh = true;
        return true;
    }

    void showGridOptions(bool toggle)
    {
        set(mV.gridOpen, toggle ? !mV.gridOpen : true, "gridOpen");
        mRefresh = true;
    }
private:
    void openType(Rml::Element* at)
    {
        if (!mState.volume || !mState.shapeEditable || mState.locks.shape)
            return;
        std::vector<ssparts::MenuRow> rows;
        for (const TypeName& t : kTypes)
        {
            const slbuild::Shape shape = t.shape;
            rows.push_back(menuRow(t.label, true, [this, shape]()
            {
                SLObjectEdit::ShapeEdit e = mState.shape;
                e.wasType = e.type;
                e.type    = shape;
                SLObjectEdit::setShape(e);
                mRefresh = true;
            }, shape == mState.shape.type));
        }
        menuAt(std::move(rows), 160.f, at, false);
    }
    void openHole(Rml::Element* at)
    {
        if (!mState.volume || !mState.shapeEditable || mState.locks.shape)
            return;
        std::vector<ssparts::MenuRow> rows;
        for (int i = 0; i < int(std::size(kHoles)); ++i)
            rows.push_back(menuRow(kHoles[i], true, [this, i]()
            {
                SLObjectEdit::ShapeEdit e = mState.shape;
                e.hole = slbuild::Hole(i);
                e.hollow = std::min(e.hollow, slbuild::shapeFields(e.type, e.hole).hollowMax);
                SLObjectEdit::setShape(e);
                mRefresh = true;
            }, int(mState.shape.hole) == i));
        menuAt(std::move(rows), 160.f, at, false);
    }
    // Grid options (board 40c): the settings, the snap at the camera's distance now, Reference mode's object.
    static constexpr float kGridSteps[6] = { 0.01f, 0.05f, 0.1f, 0.25f, 0.5f, 1.f };
    void syncGrid()
    {
        const F32 step = gSavedSettings.getF32("GridResolution");
        const bool finer = gSavedSettings.getBOOL("GridSubUnit");
        const S32 finest = llclamp(gSavedSettings.getS32("GridSubdivision"), 1, 32);
        set(mV.gridSub, finer, "gridSub");
        set(mV.gridMouse, bool(gSavedSettings.getBOOL("SnapToMouseCursor")), "gridMouse");
        set(mV.gridCross, bool(gSavedSettings.getBOOL("GridCrossSections")), "gridCross");
        set(mV.gridOpacity, gSavedSettings.getF32("GridOpacity"), "gridOpacity");
        set(mV.gridOpacityText, llformat("%d", ll_round(gSavedSettings.getF32("GridOpacity") * 100.f)), "gridOpacityText");
        set(mV.gridFinest, llformat("1/%d", finest), "gridFinest");
        int at = -1;
        for (int i = 0; i < 6; ++i)
            if (std::fabs(step - kGridSteps[i]) < 0.0005f)
                at = i;
        set(mV.gridStepAt, at, "gridStepAt");
        if (focusedId() != "eg-res")
            set(mV.gridRes, slbuild::snapText(step), "gridRes");
        if (focusedId() != "eg-size")
            set(mV.gridSize, slbuild::snapText(gSavedSettings.getF32("GridDrawSize")), "gridSize");
        // the snap now: classic's subdivision at the selection's center, the axis across the view
        LLSelectMgr* sm = LLSelectMgr::getInstance();
        const bool hud = sm->getSelection()->getSelectType() == SELECT_TYPE_HUD;
        float range = 0.f;
        if (hud)
            range = gAgentCamera.mHUDCurZoom > 0.f ? 1.f / gAgentCamera.mHUDCurZoom : 0.f;
        else if (sm->getSelection()->getObjectCount())
            range = (sm->getSavedBBoxOfSelection().getCenterAgent() - LLViewerCamera::getInstance()->getOrigin()).length();
        const float snap = slbuild::snapStepNow(step, LLViewerCamera::getInstance()->getPixelMeterRatio(), range, finer ? finest : 1);
        set(mV.gridSnapNow, slbuild::snapText(snap), "gridSnapNow");
        const bool ref = sm->getGridMode() == GRID_MODE_REF_OBJECT && mState.kind != slbuild::SelectKind::Hud;
        set(mV.gridRefOn, ref, "gridRefOn");
        if (ref)
        {
            const std::string name = gridReferenceName();
            set(mV.gridRefName, name.empty() ? std::string("None yet") : name, "gridRefName");
        }
    }
    // Pick in world: classic's object picker, once; the object clicked (its root) becomes the reference.
    static inline bool sGridPicking = false;
    void pickGridReference()
    {
        if (mV.gridPicking)
        {
            sGridPicking = false;
            LLToolMgr::getInstance()->clearTransientTool();
            mRefresh = true;
            return;
        }
        sGridPicking = true;
        LLToolObjPicker::getInstance()->setExitCallback(&EditWindow::onGridPicked, nullptr);
        LLToolMgr::getInstance()->setTransientTool(LLToolObjPicker::getInstance());
        mRefresh = true;
    }
    static void onGridPicked(void*)
    {
        if (!sGridPicking)
            return;
        sGridPicking = false;
        const LLUUID id = LLToolObjPicker::getInstance()->getObjectID();
        LLToolMgr::getInstance()->clearTransientTool();
        LLViewerObject* hit = id.notNull() ? gObjectList.findObject(id) : nullptr;
        if (!hit || hit->isAvatar())
            return;
        LLViewerObject* root = hit->getRootEdit();
        LLSelectMgr* sm = LLSelectMgr::getInstance();
        sm->clearGridObjects();
        sm->addGridObject(root);
        sm->setGridMode(GRID_MODE_REF_OBJECT);
        LLFloaterTools::setGridMode(int(GRID_MODE_REF_OBJECT));
    }
    // The tip card: the grid control under the pointer (an element with a "tt" attribute), after the kit's rest.
    static constexpr F64 kTipRest = 0.3;
    bool syncTip(F64 now)
    {
        Rml::ElementDocument* d = doc;
        Rml::Element* hover = d && d->IsVisible() && !(gViewerWindow && gViewerWindow->getLeftMouseDown()) ? d->GetContext()->GetHoverElement() : nullptr;
        Rml::Element* over = nullptr;
        if (hover && hover->GetOwnerDocument() == d)
            for (Rml::Element* e = hover; e && e != d; e = e->GetParentNode())
                if (e->HasAttribute("tt")) { over = e; break; }
        if (over != mTipOver) { mTipOver = over; mTipSince = now; }
        const bool show = over && now - mTipSince >= kTipRest;
        const auto attr = [&](const char* name) { return show ? over->GetAttribute<Rml::String>(name, "") : std::string(); };
        set(mV.tip, attr("tt"), "tip");
        set(mV.tipWhat, attr("tw"), "tipWhat");
        set(mV.tipLow, attr("tlo"), "tipLow");
        set(mV.tipHigh, attr("thi"), "tipHigh");
        set(mV.tipKey, attr("tk"), "tipKey");
        set(mV.tipLine, attr("tl"), "tipLine");
        Rml::Element* wrap = d ? d->GetElementById("etip") : nullptr;
        if (!wrap)
            return false;
        if (!show)
        {
            const bool was = wrap->IsClassSet("shown");
            wrap->SetClass("shown", false);
            mTipLaidFor = nullptr;
            return was;
        }
        // under the control (over it when the window ends first), its left edge with the control's, inside by 8 dp
        const float density = d->GetContext()->GetDensityIndependentPixelRatio();
        Rml::Element* parent = wrap->GetOffsetParent() ? wrap->GetOffsetParent() : d;
        const float ox = parent->GetAbsoluteLeft(), oy = parent->GetAbsoluteTop();
        const float boxW = parent->GetClientWidth() / density, boxH = parent->GetClientHeight() / density;
        const float cardW = std::min(280.f, boxW - 16.f), cardH = wrap->GetOffsetHeight() / density;
        Rml::Element* anchor = hover && over->GetOffsetWidth() / density > cardW ? hover : over; // (a wide row: by the part pointed at)
        const float left = llclamp((anchor->GetAbsoluteLeft() - ox) / density, 8.f, std::max(8.f, boxW - 8.f - cardW));
        const float top = (over->GetAbsoluteTop() - oy) / density, bottom = top + over->GetOffsetHeight() / density;
        const float y = bottom + 4.f + cardH <= boxH - 8.f ? bottom + 4.f : std::max(8.f, top - 4.f - cardH);
        wrap->SetProperty("width", llformat("%ddp", int(cardW)));
        wrap->SetProperty("left", llformat("%ddp", int(left)));
        wrap->SetProperty("top", llformat("%ddp", int(y)));
        const bool ready = mTipLaidFor == over; // (laid out once with this control's text first: never shown in the wrong place)
        mTipLaidFor = over;
        if (ready != wrap->IsClassSet("shown"))
            wrap->SetClass("shown", ready);
        return true;
    }
    Rml::Element* mTipOver = nullptr;
    ImpactWeights mWeights;   // the land impact card's weights
    Rml::Element* mTipLaidFor = nullptr;
    F64 mTipSince = 0;
    void toggleSetting(const char* name)
    {
        gSavedSettings.setBOOL(name, !gSavedSettings.getBOOL(name));
        mRefresh = true;
    }

    void addEvents()
    {
        mEvents.guard([this](Rml::Event&)
        {
            if (!mClosed)
                SLObjectUndo::mark(); // (what this action changes is one step of the undo)
            return !mClosed;
        });
        mEvents.on("body", [](Rml::Event&, const ssparts::EvArgs&) {});
        mEvents.onLeft("tool", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i < 0 || i >= int(std::size(kToolOf)))
                return;
            selectTool(int(kToolOf[i])); // (from Face: a link stays selected, Edit linked stays on, so the scope reads Link)
            mRefresh = true;
        });
        mEvents.onLeft("scope", [this](Rml::Event&, const ssparts::EvArgs& a) { setScope(a.num(0)); });
        mEvents.onLeft("crumb", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int level = a.num(0);
            if (level == 0 && mV.scope != 0)
                setScope(0); // (the whole linkset)
            else if (level == 1 && mV.scope == 2)
                setScope(1); // (the link, not its faces)
        });
        mEvents.onLeft("link", [this](Rml::Event&, const ssparts::EvArgs&) // (the header's and the Links tab's: classic's)
        {
            SLLinkset::link();
            mRefresh = true;
        });
        mEvents.onLeft("unlink", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            SLLinkset::unlink();
            mRefresh = true;
        });
        mEvents.onLeft("create", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            toggleCreate();
        });
        // a shape: the one a click places, and Copy selection off (classic's choice of a shape)
        mEvents.onLeft("createShape", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i < 0 || size_t(i) >= std::size(kShapes))
                return;
            LLToolPlacer::setObjectType(kShapes[size_t(i)].pcode);
            gSavedSettings.setBOOL("CreateToolCopySelection", false);
            gFocusMgr.setMouseCapture(nullptr);
            mRefresh = true;
        });
        mEvents.onLeft("keepCreate", [this](Rml::Event&, const ssparts::EvArgs&) { toggleSetting("CreateToolKeepSelected"); });
        mEvents.onLeft("copySel", [this](Rml::Event&, const ssparts::EvArgs&) { toggleSetting("CreateToolCopySelection"); });
        mEvents.onLeft("copyCenter", [this](Rml::Event&, const ssparts::EvArgs&) { toggleSetting("CreateToolCopyCenters"); });
        mEvents.onLeft("copyRotate", [this](Rml::Event&, const ssparts::EvArgs&) { toggleSetting("CreateToolCopyRotates"); });
        mEvents.on("grid", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, 1, [this](Rml::Element* at) { openGrid(at); }); });
        mEvents.on("ctype", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, 8, [this](Rml::Element* at) { openContentTypes(at); }); });
        mEvents.onLeft("both", [this](Rml::Event&, const ssparts::EvArgs&) { toggleSetting("ScaleUniform"); });
        mEvents.onLeft("stretch", [this](Rml::Event&, const ssparts::EvArgs&) { toggleSetting("ScaleStretchTextures"); });
        mEvents.onLeft("physView", [this](Rml::Event&, const ssparts::EvArgs&) { toggleSetting("ShowPhysicsShapeInEdit"); });
        mEvents.onLeft("gridSub", [this](Rml::Event&, const ssparts::EvArgs&) { toggleSetting("GridSubUnit"); });
        mEvents.onLeft("gridMouse", [this](Rml::Event&, const ssparts::EvArgs&) { toggleSetting("SnapToMouseCursor"); });
        mEvents.onLeft("gridCross", [this](Rml::Event&, const ssparts::EvArgs&) { toggleSetting("GridCrossSections"); });
        mEvents.onLeft("gridPick", [this](Rml::Event&, const ssparts::EvArgs&) { pickGridReference(); });
        mEvents.onLeft("gridStep", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.empty() ? -1 : int(a.real(0, -1));
            if (i < 0 || i >= 6)
                return;
            gSavedSettings.setF32("GridResolution", kGridSteps[i]);
            mRefresh = true;
        });
        mEvents.on("gridFinest", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            if (!mV.gridSub)
                return;
            menuButton(e, 26, [this](Rml::Element* at)
            {
                const S32 now = gSavedSettings.getS32("GridSubdivision");
                std::vector<ssparts::MenuRow> rows;
                for (S32 n : { 2, 4, 8, 16, 32 })
                    rows.push_back(menuRow(llformat("1/%d", n), true, [this, n]() { gSavedSettings.setS32("GridSubdivision", n); mRefresh = true; }, n == now));
                menuAt(std::move(rows), 90.f, at, false);
            });
        });
        mEvents.on("gridOpacity", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (a.empty())
                return;
            const float v = llclamp(a.real(0, gSavedSettings.getF32("GridOpacity")), 0.f, 1.f);
            mV.gridOpacity = v; // (the slider already shows it)
            gSavedSettings.setF32("GridOpacity", v);
        });
        mEvents.onLeft("step", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            // Link: link by link; Face: face by face, on into the next link (classic's stepping either way)
            const slbuild::StepDir dir = a.num(1) < 0 ? slbuild::StepDir::Previous : slbuild::StepDir::Next;
            const bool include = gKeyboard && (gKeyboard->currentMask(true) & MASK_SHIFT);
            // One face is one link's: stepping faces of a whole linkset (Edit linked turned off elsewhere) lost the
            // selection, so the window turns Edit linked on first, as the Face scope does.
            const bool faces = LLToolMgr::getInstance()->getCurrentTool() == LLToolFace::getInstance();
            if (faces && !gSavedSettings.getBOOL("EditLinkedParts"))
            {
                gSavedSettings.setBOOL("EditLinkedParts", true);
                LLSelectMgr::getInstance()->demoteSelectionToIndividuals();
            }
            SLObjectEdit::stepSelection(slbuild::StepMode::Classic, dir, include);
            mRefresh = true;
        });
        mEvents.onLeft("tab", [this](Rml::Event&, const ssparts::EvArgs& a) { setTab(a.num(0)); });
        mEvents.onLeft("fold", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int g = a.num(0);
            if (g < 0 || g >= kGroupCount)
                return;
            gOpen[g] = !gOpen[g];
            set(mV.*(kGroups[g].open), gOpen[g], kGroups[g].openName);
        });
        // General
        mEvents.on("text", [this](Rml::Event& e, const ssparts::EvArgs&) { typedText(e); });
        mEvents.onLeft("who", [this](Rml::Event&, const ssparts::EvArgs& a) { openWho(a.num(0)); });
        mEvents.onLeft("groupChange", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mGeneral.canSetGroup)
                SLObjectGeneral::chooseGroup();
        });
        mEvents.onLeft("deed", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mGeneral.canDeed)
                SLObjectGeneral::deed();
        });
        mEvents.onLeft("share", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!mV.share.enabled)
                return;
            SLObjectGeneral::setPerm(SLObjectGeneral::PermField::GroupShare, mV.share.mixed || !mV.share.on);
            mRefresh = true;
        });
        mEvents.onLeft("perm", [this](Rml::Event&, const ssparts::EvArgs& a) { setPermCell(a.num(0), a.num(1)); });
        mEvents.onLeft("forSale", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!mV.forSale.enabled)
                return;
            const bool on = mV.forSale.mixed || !mV.forSale.on;
            SLObjectGeneral::setSale(on, saleKind(), mGeneral.price);
            mRefresh = true;
        });
        mEvents.onLeft("search", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!mV.search.enabled)
                return;
            SLObjectGeneral::setIncludeInSearch(mV.search.mixed || !mV.search.on);
            mRefresh = true;
        });
        // Features
        mEvents.on("feat", [this](Rml::Event& e, const ssparts::EvArgs&) { typed(e); });
        mEvents.onLeft("fswitch", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation(); // (the head's click is the fold)
            switchFeature(a.num(0));
        });
        mEvents.onLeft("colour", [this](Rml::Event&, const ssparts::EvArgs&) { pickLightColour(); });
        mEvents.onLeft("projector", [this](Rml::Event&, const ssparts::EvArgs&) { pickProjector(); });
        mEvents.onLeft("probeShape", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (!mFeatures.canModify || !mFeatures.probe.on || mFeatures.probe.mirror)
                return;
            SLObjectFeatures::Probe probe = mFeatures.probe;
            probe.box = a.num(0) == 0;
            if (probe.box != mFeatures.probe.box)
                SLObjectFeatures::setProbeValues(SLObjectFeatures::target(), probe);
            mRefresh = true;
        });
        mEvents.onLeft("probeFlag", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (!mFeatures.canModify || !mFeatures.probe.on)
                return;
            SLObjectFeatures::Probe probe = mFeatures.probe;
            if (a.num(0) == 0)
                probe.dynamic = !probe.dynamic;
            else if (mFeatures.mirrorsEnabled)
                probe.mirror = !probe.mirror;
            SLObjectFeatures::setProbeValues(SLObjectFeatures::target(), probe);
            mRefresh = true;
        });
        mEvents.on("physShape", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, 6, [this](Rml::Element* at) { openPhysShape(at); }); });
        mEvents.on("material", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, 7, [this](Rml::Element* at) { openMaterial(at); }); });
        mEvents.on("clickMenu", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, 4, [this](Rml::Element* at) { openClick(at); }); });
        mEvents.on("kindMenu", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, 5, [this](Rml::Element* at) { openSaleKind(at); }); });
        mEvents.onLeft("copy", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            e.StopPropagation();
            if (mState.any)
            {
                copyAll();
                flash(e.GetCurrentElement(), true, "Copied");
            }
        });
        mEvents.onLeft("paste", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            e.StopPropagation();
            if (mState.locks.placement || !mState.any)
                return;
            const bool pasted = pasteAll();
            flash(e.GetCurrentElement(), pasted, pasted ? "Pasted" : "Nothing to paste");
        });
        mEvents.onLeft("rowCopy", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation();
            const int row = a.num(0);
            if (row >= 0 && row < 3 && mState.any)
            {
                copyRow(row);
                flash(e.GetCurrentElement(), true, nullptr);
            }
        });
        mEvents.onLeft("rowPaste", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation();
            const int row = a.num(0);
            if (row >= 0 && row < 3 && mState.any && !mState.locks.row[row])
                flash(e.GetCurrentElement(), pasteRow(row), nullptr);
        });
        mEvents.on("focus", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            mFocusVersion = SLObjectEdit::selectionVersion();
            Rml::Element* input = e.GetTargetElement();
            mShownText = input ? input->GetAttribute<Rml::String>("value", "") : std::string();
            mArrowId.clear(); // (a new field, or the same one again: Up / Down start from what the object reads)
        });
        mEvents.on("cell", [this](Rml::Event& e, const ssparts::EvArgs&) { typed(e); });
        mEvents.on("shape", [this](Rml::Event& e, const ssparts::EvArgs&) { typed(e); });
        mEvents.on("wheel", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            Rml::Element* input = e.GetTargetElement();
            Rml::Element* page  = doc ? doc->GetElementById("ep") : nullptr;
            if (!input || (!gridSetting(input->GetId()) && page && page->GetScrollHeight() > page->GetClientHeight() + 1.f))
                return; // (rule 7.5: a page that scrolls only scrolls; Grid… sits above the page)
            const std::string id = input->GetId();
            if (!scrubbable(id))
                return;
            const float dy = e.GetParameter<float>("wheel_delta_y", 0.f);
            if (dy == 0.f)
                return;
            e.StopPropagation();
            const double fine = (gKeyboard && (gKeyboard->currentMask(true) & MASK_SHIFT)) ? 0.1 : 1.0;
            commitId(id, valueOf(id) + (dy < 0.f ? 1.0 : -1.0) * wheelStep(id) * fine);
        });
        mEvents.onLeft("flag", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i < 0 || i >= int(mV.flags.size()) || !mV.flags[i].enabled)
                return;
            const ssedit::Flag& f = mV.flags[i];
            SLObjectEdit::setFlag(kFlags[i], f.mixed || !f.on);
            mRefresh = true;
        });
        mEvents.on("type", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, 2, [this](Rml::Element* at) { openType(at); }); });
        mEvents.on("hole", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, 3, [this](Rml::Element* at) { openHole(at); }); });
        mEvents.onLeft("reset", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            SLObjectEdit::resetChanged();
            SLFaceEdit::resetChanged();
            mRefresh = true;
        });
        addTextureEvents();
        addContentEvents();
        addLinksEvents();
    }

    void addLinksEvents()
    {
        mEvents.onLeft("lrow", [this](Rml::Event&, const ssparts::EvArgs& a) { pressLink(a.num(0)); });
        mEvents.onLeft("lface", [this](Rml::Event&, const ssparts::EvArgs& a) { pressFace(a.num(0)); });
        mEvents.onLeft("lfopen", [this](Rml::Event&, const ssparts::EvArgs& a) // (a double click: the face in Texture)
        {
            pressFace(a.num(0));
            setTab(3);
        });
        mEvents.on("crenameIn", [](Rml::Event& e, const ssparts::EvArgs&) { e.StopPropagation(); }); // (not the row's press / open)
        mEvents.on("crenameBlur", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mRenameStage == kRenameTyping) // (a press elsewhere: what was typed is kept)
                endRename(true);
        });
        mEvents.onLeft("cclear", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            mV.contentQuery.clear();
            dirty("contentQuery");
        });
        mEvents.onLeft("lclear", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            mV.linkQuery.clear();
            dirty("linkQuery");
        });
    }

    void addContentEvents()
    {
        mEvents.onLeft("cnew", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mV.content.canNew)
                SLObjectContents::newScript();
        });
        mEvents.onLeft("cperms", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mV.content.canPerms)
                SLObjectContents::permissions();
        });
        mEvents.onLeft("creset", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mV.content.canReset)
                SLObjectContents::resetScripts();
        });
        mEvents.on("crow", [this](Rml::Event& e, const ssparts::EvArgs& a) { pressContentRow(e, a.num(0)); });
        mEvents.onLeft("copen", [this](Rml::Event&, const ssparts::EvArgs& a) // (a double click: the bridge's openItem)
        {
            const int i = a.num(0);
            if (i >= 0 && i < int(mContentIds.size()))
                mContents.open(mContentIds[size_t(i)]);
        });
    }

    void addTextureEvents()
    {
        mEvents.onLeft("side", [this](Rml::Event&, const ssparts::EvArgs& a) { setSide(a.num(0) == 0 ? slbuild::Side::PBR : slbuild::Side::BlinnPhong); });
        mEvents.onLeft("backToPbr", [this](Rml::Event&, const ssparts::EvArgs&) { setSide(slbuild::Side::PBR); });
        mEvents.onLeft("hideWater", [this](Rml::Event&, const ssparts::EvArgs&) { setHideWater(!mV.hideWater.on); });
        mEvents.onLeft("fullbright", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!mV.fullbright.enabled)
                return;
            SLFaceEdit::setFullbright(mV.fullbright.mixed || !mV.fullbright.on);
            mRefresh = true;
        });
        mEvents.onLeft("doubleSided", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!mV.doubleSided.enabled)
                return;
            SLFaceEdit::setPbrOverride(SLFaceEdit::PbrDoubleSided, LLSD(mV.doubleSided.mixed || !mV.doubleSided.on));
            mRefresh = true;
        });
        mEvents.onLeft("map", [this](Rml::Event&, const ssparts::EvArgs& a) { pickMap(a.num(0) == 0, a.num(1)); });
        mEvents.onLeft("pbrPick", [this](Rml::Event&, const ssparts::EvArgs&) { pickMap(true, -1); });
        mEvents.onLeft("tint", [this](Rml::Event&, const ssparts::EvArgs& a) { pickTint(a.num(0) == 0, a.num(1)); });
        mEvents.on("mapMenu", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            const int index = a.num(0);
            menuButton(e, 20 + index, [this, index](Rml::Element* at) { openMapMenu(index, at); });
        });
        mEvents.on("alphaMenu", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, 24, [this](Rml::Element* at) { openAlphaMenu(at); }); });
        mEvents.on("texgen", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, 25, [this](Rml::Element* at) { openTexgen(at); }); });
        mEvents.onLeft("sync", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!mV.sync.enabled)
                return;
            gSavedSettings.setBOOL("SyncMaterialSettings", !gSavedSettings.getBOOL("SyncMaterialSettings"));
            mRefresh = true;
        });
        mEvents.onLeft("planar", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!mV.planar.enabled)
                return;
            gAlignPlanar = !gAlignPlanar;
            if (gAlignPlanar)
                sendAlignedPlacement();
            mRefresh = true;
        });
        mEvents.onLeft("align", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            e.StopPropagation(); // (the button sits in Placement's head: no fold)
            if (!mV.alignOn)
                return;
            SLFaceEdit::alignLayer(LLRender::DIFFUSE_MAP, mTex.isAlpha);
            mRefresh = true;
        });
        mEvents.onLeft("matSave", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mV.canSave)
                LLMaterialEditor::saveObjectsMaterialAs();
        });
        mEvents.onLeft("copyPbr", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mTexRO || !mTex.hasPbr)
                return;
            SLFaceEdit::copyPbrToBlinnPhong();
            mRefresh = true;
        });
        mEvents.onLeft("matEdit", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mV.canEditMat)
                LLMaterialEditor::loadLive();
        });
        mEvents.onLeft("addMedia", [this](Rml::Event&, const ssparts::EvArgs&) { openMediaSettings(); });
        mEvents.onLeft("mediaSettings", [this](Rml::Event&, const ssparts::EvArgs&) { openMediaSettings(); });
        mEvents.onLeft("fitMedia", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mTex.canMedia && mTex.hasMedia)
                SLFaceEdit::fitMediaToFace();
            mRefresh = true;
        });
        mEvents.onLeft("removeMedia", [this](Rml::Event&, const ssparts::EvArgs&) { askRemoveMedia(); });
    }

    ssedit::View                           mV;
    ssparts::Events                        mEvents;
    SLObjectEdit::State                    mState;
    SLObjectGeneral::State                 mGeneral;
    SLObjectFeatures::State                mFeatures;
    LLUUID                                 mProjId;
    std::string                            mProjName, mProjKeep;
    LLHandle<LLFloater>                    mPicker;
    bool                                   mAsking = false, mAskingPbr = false; // the native picker is open for this map
    int                                    mAskingMap = 0;
    TexRead                                mTex;
    std::unique_ptr<TexRead>               mTexBase;
    std::map<LLUUID, std::string>          mNames;
    std::map<std::string, std::string>     mPicKeep;
    std::string                            mFaceKey;
    slbuild::Side                          mSide = slbuild::Side::PBR, mBlankSide = slbuild::Side::PBR;
    std::string                            mArrowId;          // the field Up / Down last stepped, and to what
    double                                 mArrowValue = 0.0;
    bool                                   mSideChosen = false, mTexRO = true, mPbrRO = true;
    int                                    mTexChanged = 0;
    std::unique_ptr<SLObjectEdit::State>   mBase; // the values when the selection was made (the rows' dots)
    U32                                    mVersion = 0, mFocusVersion = 0;
    std::string                            mShownText;
    F64                                    mNextRead = 0.0;
    TextFieldGuard                         mFieldGuard;
    bool                                   mGuarded = false;
    bool                                   mRefresh = true, mClosed = false, mHandoff = false;
    int                                    mMenu = 0;
    Scrub                                  mScrub;
    std::array<slbuild::Vec3, 3>           mClip;
    std::array<bool, 3>                    mHasClip = { false, false, false };
    SLObjectContents                       mContents;        // the Content tab's object and its inventory listener
    std::vector<LLUUID>                    mContentIds;      // the shown rows' items, in order
    std::set<LLUUID>                       mContentSel;      // the chosen rows' items (Ctrl adds, Shift a range)
    LLUUID                                 mContentAnchor;   // where a Shift range starts
    U32                                    mContentVersion = U32(-1);
    bool                                   mContentRowsDirty = false, mContentAdd = false, mContentDelete = false, mContentDrop = false;
    slbuild::Tool                          mTool = slbuild::Tool::Move;
    std::map<LLUUID, std::string>          mGridRefNames; // Reference objects' names, from when they were selected
    bool                                   mCreateFromEdit = false; // Create switched on from editing: Esc goes back to it
    int                                    mLastTool = 0; // the transform tool Link or Linkset goes back to from Face
    std::vector<SLLinkset::Link>           mLinks;           // the Links tab's linkset, root first (unfiltered)
    std::vector<SLLinkset::Face>           mFaces;           // the faces of mFaceLink, as their rows show them
    std::vector<LLUUID>                    mLinkIds;         // the shown (filtered) link rows' links, in order
    LLUUID                                 mLinkClicked, mFaceLink;
    std::string                            mLinkFilter;      // the filter's words the rows were filtered by
    std::string                            mContentFilter;   // the Content filter's words the rows were filtered by
    std::set<std::string>                  mContentKinds;    // the Content type menu's kinds (none: all types)
    LLUUID                                 mRenameId;        // the Content row being renamed in place
    std::string                            mRenameFrom;      // its name when the rename began
    int                                    mRenameStage = 0; // kRenameNone / Shown / Typing
    F64                                    mRenameUntil = 0.0;
};

EditWindow* findEdit()
{
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (w && w->kind == kKind)
            if (EditWindow* e = dynamic_cast<EditWindow*>(w))
                return e;
    return nullptr;
}

bool classicShown() { return gFloaterTools && gFloaterTools->getVisible(); }

// Every way into Edit opens this window now: the routing table says so, and classic Edit is not the one open.
bool nativeRoutes()
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    return windows.active() && ssroute::opensNative(kKind, windows.routeState()) && !classicShown();
}

void openNow(const std::string& tab)
{
    if (!gPending) // (closed or left before it opened)
        return;
    gPending = false;
    if (!nativeRoutes())
        return;
    SSNewUIWindow* w = SSNewUIWindows::instance().open(kKind);
    if (EditWindow* e = dynamic_cast<EditWindow*>(w); e && !tab.empty())
        e->reveal(tab);
}

void openNative(const std::string& tab)
{
    if (EditWindow* e = findEdit())
    {
        if (!tab.empty())
            e->reveal(tab);
        return;
    }
    if (gPending)
        return;
    gPending = true;
    doOnIdleOneTime([tab]() { openNow(tab); });
}

void closeNative()
{
    gPending = false;
    if (EditWindow* e = findEdit())
        SSNewUIWindows::instance().close(e);
}
} // namespace

bool ssNewUIShowEdit(const LLSD& key, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!ssroute::opensNative(kKind, windows.routeState()))
        return false;
    const std::string tab = key.isString() ? key.asString() : std::string();
    if (classicShown()) // (classic Edit is the open one: its requests stay its own)
    {
        SSNewUIClassicWindow classic;
        LLFloaterReg::showInstance("build", key, true);
        return true;
    }
    EditWindow* open = findEdit();
    if (toggle && open)
    {
        windows.close(open);
        return true;
    }
    openNative(tab);
    return true;
}

bool ssNewUIEditGridOptions(bool toggle)
{
    EditWindow* open = findEdit();
    if (!open)
        return false;
    open->showGridOptions(toggle);
    return true;
}

// Esc in the world while Create is on: back to the tool before it, as a second press of + Create does.
bool ssNewUIEditLeaveCreate()
{
    EditWindow* open = findEdit();
    return open && open->escapeCreate();
}

// Ctrl+B while the Edit window is open: it switches between Create and editing in place (no close and reopen).
bool ssNewUIEditToggleCreate()
{
    EditWindow* open = findEdit();
    return open && open->toggleCreate();
}

bool ssNewUIIsEdit(const SSNewUIWindow* w) { return w && w->kind == kKind; }

void ssNewUIOpenClassicEdit(SSNewUIWindow* w)
{
    if (EditWindow* e = dynamic_cast<EditWindow*>(w))
        e->handToClassic(kTabLabels[gTab]);
}

void ssNewUIRegisterEdit(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = "Edit";
    k.place   = { -12.f, 40.f, 400.f, 680.f };
    k.minW    = 360.f;
    k.minH    = 420.f;
    k.multi   = false;
    k.restore = false; // (build mode is not reopened at login)
    k.make    = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<EditWindow>(); };
    windows.registerKind(k);

    SLBuildMode::NativeView view;
    view.routes = &nativeRoutes;
    view.open   = &openNative;
    view.close  = &closeNative;
    SLBuildMode::setNativeView(view);
}
