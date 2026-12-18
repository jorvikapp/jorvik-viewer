// #703 Edit's shared rules (decision 29, one model for classic Edit and the new interface's Edit window): stepping
// through links and faces (classic's LLToolsSelectNextPartFace), which shape fields an object type shows (classic's
// LLPanelObject::getState), the grid modes of a selection, each tool's options and selection line, and value text.
// Standard library only, so the check suite tests it on the host (scripts/check/test_build_rules.cpp).
#pragma once

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace slbuild
{
enum class StepMode { Classic, LinkOnly, FaceOnly };
enum class StepDir { Next, Previous };

// One link of the selected object; index 0 is the root, as classic's children.push_front(root).
struct Link
{
    bool selected = false;
    bool avatar   = false;
    int  faces    = 0;
};

struct StepIn
{
    std::vector<Link> links;
    int      selectedCount = 0;
    int      lastFace      = -1;
    bool     faceTool      = false;
    bool     editLinked    = false;
    StepMode mode          = StepMode::Classic;
    StepDir  dir           = StepDir::Next;
    bool     include       = false;
    int      current       = -1;  // the link the face step reads (classic: the selection's first node); -1 = the first selected
};

// face -1 selects the whole link; add keeps the rest of the selection (Shift).
struct StepOut
{
    bool act  = false;
    int  link = -1;
    int  face = -1;
    bool add  = false;
};

inline int firstSelected(const std::vector<Link>& links)
{
    for (size_t i = 0; i < links.size(); ++i)
        if (links[i].selected)
            return (int)i;
    return -1;
}

inline StepOut step(const StepIn& in)
{
    StepOut out;
    const bool fwd        = in.dir == StepDir::Next;
    const bool cycleFaces = in.mode == StepMode::FaceOnly || (in.mode == StepMode::Classic && in.faceTool);
    const bool cycleLinks = in.mode != StepMode::FaceOnly && in.editLinked;
    if (!cycleFaces && !cycleLinks)
        return out;

    const int n = (int)in.links.size();
    int  target  = -1;
    bool restart = !cycleFaces;
    int  newFace = 0;

    if (cycleFaces)
    {
        target = in.current >= 0 ? in.current : firstSelected(in.links);
        if (target < 0 || target >= n)
            return out;
        const int count = in.links[target].faces;
        const int sel   = in.lastFace;
        if (fwd)
        {
            if (sel < 0)
                newFace = 0;
            else if (sel + 1 < count)
                newFace = sel + 1;
            else
                restart = true;
        }
        else
        {
            if (sel > count)
                newFace = count - 1;
            else if (sel - 1 >= 0)
                newFace = sel - 1;
            else
                restart = true;
        }
        if (in.mode == StepMode::FaceOnly && restart)
        {
            out.link = target;
            out.face = sel;
            return out;
        }
    }

    if (cycleLinks && in.selectedCount > 0 && restart)
    {
        for (int i = 0; i < n; ++i)
        {
            if (!in.links[i].selected)
                continue;
            if (in.selectedCount > 1 && !in.include)
            {
                target = i;
                if (fwd)
                    break;
            }
            else
            {
                int it = i;
                if (fwd)
                {
                    ++it;
                    while (it != n && (in.links[it].avatar || (in.include && in.links[it].selected)))
                        ++it;
                }
                else
                {
                    it = (it == 0 ? n : it);
                    --it;
                    while (it != 0 && (in.links[it].avatar || (in.include && in.links[it].selected)))
                        --it;
                }
                target = (it == n ? 0 : it);
                break;
            }
        }
    }

    if (target < 0)
        return out;
    out.act  = true;
    out.link = target;
    out.add  = in.include;
    if (cycleFaces && in.mode != StepMode::LinkOnly)
        out.face = restart ? (fwd ? 0 : in.links[target].faces - 1) : newFace;
    else
        out.face = -1;
    return out;
}

// Classic's twist ranges (llprimitive.cpp OBJECT_TWIST_* and OBJECT_TWIST_LINEAR_*).
constexpr float kTwistMin       = -360.f;
constexpr float kTwistMax       = 360.f;
constexpr float kTwistLinearMin = -180.f;
constexpr float kTwistLinearMax = 180.f;

enum class Shape { Box, Cylinder, Prism, Sphere, Torus, Tube, Ring, Sculpt, Mesh, None };
enum class Hole { Same, Circle, Square, Triangle };

struct ShapeFields
{
    bool  cut = false, hollow = false, twist = false, topSize = false, topShear = false, advancedCut = false, taper = false,
          skew = false, radiusOffset = false, revolutions = false, sculptMap = false;
    bool  sizeIsHole = false, cutIsDimple = false, cutIsSlice = false;
    float twistMin = kTwistLinearMin, twistMax = kTwistLinearMax, hollowMax = 95.f;
};

inline ShapeFields shapeFields(Shape shape, Hole hole)
{
    ShapeFields f;
    if (shape == Shape::Mesh)
        return f;
    f.cut = f.hollow = f.twist = f.topSize = f.topShear = true;
    switch (shape)
    {
    case Shape::Sphere:
        f.topSize = f.topShear = false;
        f.advancedCut = f.cutIsDimple = true;
        f.twistMin = kTwistMin;
        f.twistMax = kTwistMax;
        break;
    case Shape::Torus:
    case Shape::Tube:
    case Shape::Ring:
        f.sizeIsHole = f.skew = f.advancedCut = f.taper = f.radiusOffset = f.revolutions = true;
        f.twistMin = kTwistMin;
        f.twistMax = kTwistMax;
        break;
    case Shape::Sculpt:
        f.cut = f.hollow = f.twist = f.topSize = f.topShear = false;
        f.sculptMap = true;
        break;
    case Shape::Box:
    case Shape::Cylinder:
    case Shape::Prism:
        f.advancedCut = f.cutIsSlice = true;
        break;
    default:
        break;
    }
    if (hole == Hole::Square && (shape == Shape::Cylinder || shape == Shape::Torus || shape == Shape::Prism ||
                                 shape == Shape::Ring || shape == Shape::Sphere))
        f.hollowMax = 70.f;
    return f;
}

enum class SelectKind { World, Attachment, Hud };

inline std::vector<std::string> gridModes(SelectKind kind)
{
    switch (kind)
    {
    case SelectKind::Hud:
        return { "Screen", "Local" };
    case SelectKind::Attachment:
        return { "Attachment", "Local", "Reference" };
    default:
        return { "World", "Local", "Reference" };
    }
}

// The step the snap uses now (classic LLManip::getSubdivisionLevel, the axis across the view): the grid's step over the
// power of two that keeps one division at least 3 pixels wide at the camera's distance, from 1/32 (far: coarser) up to
// the finest allowed (1 when Finer up close is off). No camera (no distance or scale): the step.
inline float snapStepNow(float step, float pixelsPerMeterAtOne, float range, int finest)
{
    if (step <= 0.f || range <= 0.f || pixelsPerMeterAtOne <= 0.f)
        return step;
    const float wanted = step * pixelsPerMeterAtOne / (range * 3.f);
    float divisions = std::pow(2.f, std::floor(std::log2(wanted)));
    divisions = std::fmin(std::fmax(divisions, 1.f / 32.f), float(finest < 1 ? 1 : finest));
    return step / divisions;
}
// A length in meters as Grid options says it: up to 4 decimals, no trailing zeros ("0.125", "0.5", "2").
inline std::string snapText(float meters)
{
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.4f", meters);
    std::string s = buf;
    while (!s.empty() && s.back() == '0')
        s.pop_back();
    if (!s.empty() && s.back() == '.')
        s.pop_back();
    return s;
}

enum class Tool { Move, Rotate, Stretch, Face, Align };

struct Options
{
    bool grid = false, snap = false, editLinked = false, gridLink = false, bothSides = false, stretchTextures = false;
    std::string hint;
};

inline Options options(Tool tool)
{
    Options o;
    switch (tool)
    {
    case Tool::Move:
    case Tool::Rotate:
    case Tool::Stretch:
        o.grid = o.snap = o.editLinked = o.gridLink = true;
        if (tool == Tool::Stretch)
            o.bothSides = o.stretchTextures = true;
        break;
    case Tool::Face: // (a scope, Linkset | Link | Face, with its own tooltip: nothing to set)
        break;
    case Tool::Align:
        o.hint = "Click an arrow to line up on that side. Shift+click: no overlap.";
        break;
    }
    return o;
}

// What a click in the world selects (boards 33, 33j, 33l): the whole linkset, one link (Edit linked) or faces (the
// Face tool, always with Edit linked). The arrows beside it step links or faces (classic's stepping), never linksets.
enum class Scope { Linkset, Link, Face };

inline Scope scopeOf(bool faceTool, bool editLinked)
{
    return faceTool ? Scope::Face : (editLinked ? Scope::Link : Scope::Linkset);
}

inline bool scopeSteps(Scope scope) { return scope != Scope::Linkset; }

// The faces in the path, numbered as the window numbers them (from 1): up to three by number, more as a count.
inline std::string facesLabel(const std::vector<int>& faces)
{
    if (faces.empty())
        return "No face";
    if (faces.size() == 1)
        return "Face " + std::to_string(faces.front());
    if (faces.size() > 3)
        return std::to_string(faces.size()) + " faces";
    std::string out = "Faces ";
    for (size_t i = 0; i < faces.size(); ++i)
        out += (i ? ", " : "") + std::to_string(faces[i]);
    return out;
}

// Rule 4.6: a unit of letters takes a space, a sign ("°", "%") sits on the number.
inline std::string number(double v, int decimals, const char* unit)
{
    char buf[64];
    double scale = std::pow(10.0, decimals);
    double r     = std::round(v * scale) / scale;
    if (r == 0.0)
        r = 0.0;
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, r);
    std::string s = buf;
    if (s.size() > 1 && s[0] == '-' && s.find_first_not_of("-0.") == std::string::npos)
        s.erase(0, 1);
    if (unit && *unit)
    {
        const unsigned char c = (unsigned char)unit[0];
        const bool sign = !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'));
        if (!sign)
            s += ' ';
        s += unit;
    }
    return s;
}

inline std::string mixedOr(const std::vector<double>& vs, int decimals, const char* unit)
{
    if (vs.empty())
        return "";
    double lo = vs[0], hi = vs[0];
    for (double v : vs)
    {
        lo = std::fmin(lo, v);
        hi = std::fmax(hi, v);
    }
    if (hi - lo > 0.5 * std::pow(10.0, -decimals))
        return "mixed";
    return number(vs[0], decimals, unit);
}
// ---- The object model's pure parts (slobjectedit) ----

struct Vec3
{
    double x = 0, y = 0, z = 0;
    double  operator[](int i) const { return i == 0 ? x : (i == 1 ? y : z); }
    double& operator[](int i) { return i == 0 ? x : (i == 1 ? y : z); }
};

// One axis typed with several objects selected: only that axis changes on each; the others keep their own values.
inline std::vector<Vec3> applyAxis(const std::vector<Vec3>& current, int axis, double value)
{
    std::vector<Vec3> out = current;
    if (axis < 0 || axis > 2)
        return out;
    for (Vec3& v : out)
        v[axis] = value;
    return out;
}

// What the selection lets you change, as classic's Object panel enables its fields (rule 6.2: a read-only field says why).
struct Locks
{
    bool noModify = false; // the owner (you) may not modify it
    bool noMove   = false; // you may not move it (someone else's, no move permission)
    bool locked   = false; // its Locked flag (the owner's own lock)
};
// Placement's rows lock one by one as classic's Object panel enables them: Position and Rotation with move (canMove,
// canRotate), Size with modify (canScale). `placement` is any of them (Paste all needs every row).
struct FieldLocks
{
    bool        row[3]    = { false, false, false }; // Position, Size, Rotation
    std::string rowWhy[3];
    bool        placement = false;
    bool        behaviour = false;
    bool        shape     = false;
    std::string why;
};
inline FieldLocks fieldsLocked(const Locks& l)
{
    FieldLocks f;
    const char* locked = "This object is locked";
    const bool  noMove = l.noMove || l.locked;
    const bool  noSize = l.noModify || l.locked;
    f.row[0] = f.row[2] = noMove;
    f.row[1] = noSize;
    if (noMove)
        f.rowWhy[0] = f.rowWhy[2] = l.locked ? locked : "You can't move this object";
    if (noSize)
        f.rowWhy[1] = l.locked ? locked : "You can't modify this object";
    f.placement = noMove || noSize;
    if (l.noModify)
    {
        f.behaviour = f.shape = true;
        f.why = "You can't modify this object";
    }
    else if (f.placement)
        f.why = noMove ? f.rowWhy[0] : f.rowWhy[1];
    return f;
}

// Each selected object's values when the selection was made, to count what changed and put it back (Reset changed).
struct ObjectValues
{
    Vec3 position, size, rotation;
    bool locked = false, physical = false, temporary = false, phantom = false;
    std::vector<double> shape;
};
struct Snapshot
{
    std::vector<ObjectValues> objects;
};
inline bool sameValues(const ObjectValues& a, const ObjectValues& b)
{
    auto within = [](const Vec3& p, const Vec3& q, double eps) {
        return std::fabs(p.x - q.x) <= eps && std::fabs(p.y - q.y) <= eps && std::fabs(p.z - q.z) <= eps;
    };
    if (!within(a.position, b.position, 0.0005) || !within(a.size, b.size, 0.0005) || !within(a.rotation, b.rotation, 0.005))
        return false;
    if (a.locked != b.locked || a.physical != b.physical || a.temporary != b.temporary || a.phantom != b.phantom)
        return false;
    if (a.shape.size() != b.shape.size())
        return false;
    for (size_t i = 0; i < a.shape.size(); ++i)
        if (std::fabs(a.shape[i] - b.shape[i]) > 0.0005)
            return false;
    return true;
}
inline int changedCount(const Snapshot& at, const Snapshot& now)
{
    const size_t n = at.objects.size() < now.objects.size() ? at.objects.size() : now.objects.size();
    int changed = 0;
    for (size_t i = 0; i < n; ++i)
        if (!sameValues(at.objects[i], now.objects[i]))
            ++changed;
    return changed;
}

// ---- The General tab (slobjectgeneral; classic's LLPanelPermissions::refresh) ----

// Mirrored from llpermissionsflags.h so the rules stay standard-library only.
constexpr int kPermTransfer = 0x2000;
constexpr int kPermModify   = 0x4000;
constexpr int kPermCopy     = 0x8000;
constexpr int kPermMove     = 0x80000;

struct PermBits
{
    int base = 0, owner = 0, group = 0, everyone = 0, next = 0;
};

// on: bits set on every selected object; mixed: bits set on some and not others (classic's mask_on, and neither mask_on
// nor mask_off). you: what you may do with it (LLViewerObject::permMove and the rest). canEdit: classic's
// has_change_perm_ability; canSell: has_change_sale_ability.
struct PermInput
{
    PermBits on, mixed;
    int  you        = 0;
    bool canEdit    = false;
    bool canSell    = false;
    bool groupOwned = false;
    bool isOwner    = false;
};

struct PermCell
{
    bool applies = false, settable = false, on = false, mixed = false;
};

struct PermGrid
{
    PermCell groupShare, anyoneMove, anyoneCopy, nextCopy, nextModify, nextTransfer;
    std::string owner, next;
};

inline std::string joinVerbs(const std::vector<std::string>& verbs)
{
    std::string s;
    for (size_t i = 0; i < verbs.size(); ++i)
    {
        if (i)
            s += (i + 1 == verbs.size()) ? " and " : ", ";
        s += verbs[i];
    }
    return s;
}

inline PermGrid permsGrid(const PermInput& in)
{
    PermGrid g;
    const int owner = in.on.owner;
    auto cell = [](int on, int mixed, int bit, bool applies, bool settable) {
        PermCell c;
        c.applies  = applies;
        c.settable = applies && settable;
        c.mixed    = applies && (mixed & bit) != 0;
        c.on       = applies && !c.mixed && (on & bit) != 0;
        return c;
    };

    const int share = kPermCopy | kPermModify | kPermMove;
    g.groupShare.applies  = true;
    g.groupShare.settable = in.canEdit;
    g.groupShare.on       = (in.on.group & share) == share;
    g.groupShare.mixed    = !g.groupShare.on && ((in.on.group | in.mixed.group) & share) != 0;

    g.anyoneMove = cell(in.on.everyone, in.mixed.everyone, kPermMove, (owner & kPermMove) != 0, in.canEdit);
    g.anyoneCopy = cell(in.on.everyone, in.mixed.everyone, kPermCopy,
                        (owner & kPermCopy) != 0 && (owner & kPermTransfer) != 0, in.canEdit);

    const bool ownerTransfers = (owner & kPermTransfer) != 0;
    g.nextCopy     = cell(in.on.next, in.mixed.next, kPermCopy, ownerTransfers && (in.on.base & kPermCopy) != 0, in.canSell);
    g.nextModify   = cell(in.on.next, in.mixed.next, kPermModify, ownerTransfers && (in.on.base & kPermModify) != 0, in.canSell);
    g.nextTransfer = cell(in.on.next, in.mixed.next, kPermTransfer, ownerTransfers,
                          in.canSell && (in.on.next & kPermCopy) != 0);

    const char* differ = "Permissions differ across the selection.";
    std::vector<std::string> yours;
    if (in.you & kPermMove)
        yours.push_back("move");
    if (in.you & kPermCopy)
        yours.push_back("copy");
    if (in.you & kPermModify)
        yours.push_back("modify");
    if (in.you & kPermTransfer)
        yours.push_back("transfer");
    if (in.mixed.owner & (kPermMove | kPermCopy | kPermModify | kPermTransfer))
        g.owner = differ;
    else if (yours.empty())
        g.owner = "You can only look at it.";
    else
        g.owner = "You can " + joinVerbs(yours) + " it.";

    const bool anyMixed = g.groupShare.mixed || g.anyoneMove.mixed || g.anyoneCopy.mixed || g.nextCopy.mixed ||
                          g.nextModify.mixed || g.nextTransfer.mixed;
    if (anyMixed)
        g.next = differ;
    else if (!ownerTransfers)
        g.next = "";
    else
    {
        const int next = in.on.next;
        std::vector<std::string> may;
        if (next & kPermCopy)
            may.push_back("copy");
        if (next & kPermModify)
            may.push_back("modify");
        if (next & kPermTransfer)
            may.push_back("transfer");
        if (may.empty())
            may.push_back("move");
        g.next = "The next owner may " + joinVerbs(may) + " it";
        if (!(next & kPermTransfer))
            g.next += ", and cannot give it away";
        if (!(next & kPermCopy))
            g.next += ", and cannot copy it";
        if (!(next & kPermModify))
            g.next += ", and cannot change it";
        g.next += ".";
    }
    return g;
}

// LLSaleInfo::EForSale order: FS_ORIGINAL 1, FS_COPY 2, FS_CONTENTS 3.
enum class SaleKind { Original = 1, Copy = 2, Contents = 3 };

struct SaleRules
{
    bool canSell = false;
    std::vector<SaleKind> kinds;
    std::string warning;
};

inline const char* saleKindName(SaleKind k)
{
    switch (k)
    {
    case SaleKind::Original:
        return "Original";
    case SaleKind::Copy:
        return "Copy";
    default:
        return "Contents";
    }
}

// Classic: selling needs Transfer (llpanelpermissions.cpp, has_change_sale_ability && owner Transfer); a copy can be
// sold only with Copy too (cannot_actually_sell).
inline SaleRules saleRules(const PermBits& bits, bool isOwner, int price)
{
    SaleRules r;
    const bool transfer = (bits.owner & kPermTransfer) != 0;
    r.canSell = isOwner && transfer;
    if (transfer)
    {
        r.kinds.push_back(SaleKind::Original);
        if (bits.owner & kPermCopy)
            r.kinds.push_back(SaleKind::Copy);
        r.kinds.push_back(SaleKind::Contents);
    }
    if (r.canSell && price == 0)
        r.warning = "At L$0 anyone can take it for free.";
    return r;
}

// Classic's "Click to" list and order (floater_tools.xml, clickaction); the values are the combo's.
struct ClickAction
{
    const char* value;
    const char* label;
};
inline std::vector<ClickAction> clickActions()
{
    return { { "Touch", "Touch (default)" }, { "Sit", "Sit" }, { "Buy", "Buy" }, { "Pay", "Pay" }, { "Open", "Open" },
             { "Zoom", "Zoom" }, { "Ignore", "Ignore" }, { "None", "None" } };
}

// ---- The Features tab (slobjectfeatures; classic's LLPanelVolume::getState) ----

struct FeatureInput
{
    bool isVolume = false, singleVolume = false, isMesh = false, isSculpt = false;
    bool pathLine = false;          // LLVOVolume::canBeFlexible: a line or flexible path
    bool flexibleOn = false;
    bool isRoot = false, singleRoot = false;
    bool isAttachment = false, canModify = false;
};

struct FeatureShown
{
    bool light = false, flexible = false, probe = false, physics = false, animatedMesh = false;
    std::string lockedWhy;
};

inline FeatureShown featuresShown(const FeatureInput& in)
{
    FeatureShown f;
    const bool one = in.isVolume && in.singleVolume;
    f.light        = one;
    f.probe        = one && !in.isMesh;
    f.flexible     = one && (in.flexibleOn || (in.pathLine && !in.isMesh && !in.isSculpt));
    f.physics      = !in.isAttachment;
    f.animatedMesh = in.isVolume && in.isRoot && in.singleRoot;
    if (!in.canModify)
        f.lockedWhy = "You can't modify this object";
    return f;
}

struct PhysicsPreset
{
    float gravity = 1.f, friction = 0.5f, density = 1000.f, restitution = 0.4f;
};

// The material codes classic's Material list offers (LL_MCODE_STONE 0 to LL_MCODE_RUBBER 6; Light is not offered).
inline std::vector<std::string> materialNames()
{
    return { "Stone", "Metal", "Glass", "Wood", "Flesh", "Plastic", "Rubber" };
}

// What choosing a material sets (classic LLPanelVolume::onCommitMaterial): gravity DEFAULT_GRAVITY_MULTIPLIER, friction
// and restitution from LLMaterialTable::basic (llmaterialtable.cpp initBasicTable), density DEFAULT_DENSITY (the server
// keeps 1000 whatever the material).
inline PhysicsPreset materialPreset(int code)
{
    static const float friction[]    = { 0.8f, 0.3f, 0.2f, 0.6f, 0.9f, 0.4f, 0.9f, 0.2f };
    static const float restitution[] = { 0.4f, 0.4f, 0.7f, 0.5f, 0.3f, 0.7f, 0.9f, 0.7f };
    PhysicsPreset p;
    if (code >= 0 && code < 8)
    {
        p.friction    = friction[code];
        p.restitution = restitution[code];
    }
    return p;
}

// Rule 4.6: whole numbers with a thousands separator (density 2,600; price L$1,250).
inline std::string wholeNumber(double v)
{
    long long n = (long long)std::llround(v);
    const bool neg = n < 0;
    if (neg)
        n = -n;
    std::string digits = std::to_string(n);
    std::string s;
    for (size_t i = 0; i < digits.size(); ++i)
    {
        if (i && (digits.size() - i) % 3 == 0)
            s += ',';
        s += digits[i];
    }
    return neg ? "-" + s : s;
}

// Text a name or description field takes (classic LLTextValidate::validateASCIIPrintableNoPipe): printable ASCII and no
// '|'. Typed or pasted text with any other character is refused whole, never changed.
inline bool printableNoPipeOk(const std::string& text)
{
    for (char c : text)
        if (c < 0x20 || c > 0x7e || c == '|')
            return false;
    return true;
}

// Reset changed's flags, object by object: each object its own Physical, Temporary and Phantom from the snapshot. Locked
// is a selection-wide permission send, so it is reset only when every object had the same lock.
enum class FlagKind { Physical, Temporary, Phantom };
struct FlagReset
{
    size_t   object = 0;
    FlagKind flag   = FlagKind::Physical;
    bool     value  = false;
};
struct FlagResets
{
    std::vector<FlagReset> flags;
    bool                   lockKnown = false, lock = false;
};
inline FlagResets flagResets(const Snapshot& at, const Snapshot& now)
{
    FlagResets out;
    if (at.objects.size() != now.objects.size() || at.objects.empty())
        return out;
    bool lockSame = true, lockChanged = false;
    for (size_t i = 0; i < at.objects.size(); ++i)
    {
        const ObjectValues& a = at.objects[i];
        const ObjectValues& n = now.objects[i];
        if (a.physical != n.physical)
            out.flags.push_back({ i, FlagKind::Physical, a.physical });
        if (a.temporary != n.temporary)
            out.flags.push_back({ i, FlagKind::Temporary, a.temporary });
        if (a.phantom != n.phantom)
            out.flags.push_back({ i, FlagKind::Phantom, a.phantom });
        lockSame    = lockSame && a.locked == at.objects.front().locked;
        lockChanged = lockChanged || a.locked != n.locked;
    }
    out.lockKnown = lockSame && lockChanged;
    out.lock      = at.objects.front().locked;
    return out;
}

// A typed price (L$): digits with thousands separators, the unit and spaces ignored; false for anything else.
inline bool parseWholeNumber(const std::string& text, long long& out)
{
    std::string digits;
    for (size_t i = 0; i < text.size(); ++i)
    {
        const char c = text[i];
        if (c >= '0' && c <= '9')
            digits += c;
        else if (c == 'L' && i + 1 < text.size() && text[i + 1] == '$')
            ++i;
        else if (c != ',' && c != ' ')
            return false;
    }
    if (digits.empty() || digits.size() > 12)
        return false;
    out = std::stoll(digits);
    return true;
}

// The sale price as classic's permissions panel shows and sends it (LLPanelPermissions::refresh, setAllSaleInfo): yours
// (or your group's, with the power to set sales) is the price per object, mixed sending DEFAULT_PRICE (llsaleinfo.h);
// someone else's shows the total, read-only; differing owners or a public object show none.
constexpr int kDefaultPrice = 10;
struct PriceInput
{
    bool     ownersSame = false, yours = false, publicOwned = false, canTransfer = false;
    unsigned numForSale = 0;
    bool     forSaleMixed = false, priceMixed = false;
    int      total = 0, individual = 0;
};
struct SalePrice
{
    std::string text;
    bool        editable = false;
    int         send     = 0;
};
inline SalePrice salePrice(const PriceInput& in)
{
    SalePrice p;
    if (!in.ownersSame)
        return p;
    if (in.yours)
    {
        const bool tentative = in.numForSale > 0 && (in.forSaleMixed || in.priceMixed);
        p.text     = tentative ? std::string("mixed") : wholeNumber(in.individual);
        p.send     = tentative ? kDefaultPrice : in.individual;
        p.editable = in.numForSale > 0 && in.canTransfer && !in.forSaleMixed;
        return p;
    }
    if (in.numForSale && !in.publicOwned)
        p.text = wholeNumber(in.total);
    return p;
}
// The Texture tab (boards 33c, 33j, 33k). The switch picks the material, PBR or Blinn-Phong; media plays over it and is
// its own group, so it is not a side.
enum class Side { PBR, BlinnPhong };
struct FaceInput
{
    bool canModify = true, hasMedia = false, hasPbr = false, hidesWater = false;
    bool hasNormal = false, hasSpecular = false;
};

// What classic's texture panel (FSPanelFace::getState) leaves editable: a face that hides water locks the rest of the
// tab; Hide water itself is locked by a PBR material or media on the face.
struct TextureLocks
{
    bool        all = false;
    std::string why;
    bool        hideWater = false;
    std::string hideWaterWhy;
};
inline TextureLocks textureLocks(const FaceInput& in)
{
    TextureLocks l;
    if (!in.canModify)
    {
        l.all = l.hideWater = true;
        l.why = l.hideWaterWhy = "You can't modify this object";
        return l;
    }
    if (in.hasPbr)
    {
        l.hideWater    = true;
        l.hideWaterWhy = "A PBR material decides this";
    }
    else if (in.hasMedia)
    {
        l.hideWater    = true;
        l.hideWaterWhy = "This face shows media";
    }
    if (in.hidesWater)
    {
        l.all = true;
        l.why = "This face hides water";
    }
    return l;
}

// Placement's rows: classic enables the normal and specular placement only when the face has that map.
inline std::vector<std::string> placementRows(Side side, const FaceInput& in)
{
    if (side == Side::PBR)
        return { "Base color", "Normal", "Metal-rough", "Emissive" };
    std::vector<std::string> rows{ "Diffuse" };
    if (in.hasNormal)
        rows.push_back("Normal");
    if (in.hasSpecular)
        rows.push_back("Specular");
    return rows;
}

// Media is drawn through the first map's placement, the row Fit to face sets (FSPanelFace::onClickAutoFix).
inline std::string placementRowTip(size_t row, bool hasMedia)
{
    return row == 0 && hasMedia ? std::string("Media on this face uses this row too") : std::string();
}

// Alpha mode as classic's panel reads it: LLMaterial's DIFFUSE_ALPHA_MODE_* order; no alpha channel forces None,
// transparency above zero forces blending, and either locks the choice, as does a texture not yet loaded.
inline std::vector<std::string> alphaModeNames()
{
    return { "None", "Alpha blending", "Alpha masking", "Emissive mask" };
}
struct AlphaView
{
    int         mode = 0;
    bool        editable = false;
    std::string why;
    bool        cutoffShown = false;
};
inline AlphaView alphaView(int stored, bool hasAlpha, bool missingAsset, double transparencyPct)
{
    AlphaView a;
    a.mode = stored;
    if (missingAsset) // (classic counts it as alpha until it loads: transparency still forces blending)
    {
        a.mode = transparencyPct > 0.0 ? 1 : stored;
        a.why  = "The texture hasn't loaded yet";
    }
    else if (!hasAlpha)
    {
        a.mode = 0;
        a.why  = "This texture has no alpha channel";
    }
    else if (transparencyPct > 0.0)
    {
        a.mode = 1;
        a.why  = "Transparency above 0 % needs Alpha blending";
    }
    a.editable    = a.why.empty();
    a.cutoffShown = a.mode == 2;
    return a;
}

// Blinn-Phong's map-dependent fields: Use texture for bumpiness needs a normal map; Use texture for shininess,
// Glossiness, Environment and the specular tint need a specular map (FSInternalFaceHasBPSpecularMap).
struct BlinnPhongExtras
{
    bool bumpUseTexture = false, shinyUseTexture = false, specularShown = false;
};
inline BlinnPhongExtras blinnPhongExtras(const FaceInput& in)
{
    BlinnPhongExtras e;
    e.bumpUseTexture  = in.hasNormal;
    e.shinyUseTexture = e.specularShown = in.hasSpecular;
    return e;
}

// A value typed in one placement row: with Synchronize materials on it goes to every map, as classic's
// SyncMaterialSettings; off, to that row only.
inline std::vector<double> placementApply(const std::vector<double>& current, double value, bool synchronized, size_t row)
{
    std::vector<double> out = current;
    if (synchronized)
    {
        for (double& v : out)
            v = value;
    }
    else if (row < out.size())
        out[row] = value;
    return out;
}

// ---- Content and Links (stage 4) ----

struct ContentInput
{
    int  selectedObjects = 0;
    bool canModify       = false;
    bool isAttachment    = false;
    bool inventoryKnown  = false;
};
struct ContentLocks
{
    bool        show      = false; // the list (one object selected)
    bool        canAdd    = false; // New script, drops
    bool        canDelete = false;
    std::string line;              // said instead of, or over, the list
};
// Classic shows an object's contents with one object selected; more than one gets one line here (classic shows
// nothing). A no-mod object lists but refuses adding and deleting, as classic.
inline ContentLocks contentLocks(const ContentInput& in)
{
    ContentLocks c;
    if (in.selectedObjects <= 0)
        return c;
    if (in.selectedObjects > 1)
    {
        c.line = "Select one object to see its contents";
        return c;
    }
    c.show      = true;
    c.canAdd    = in.canModify;
    c.canDelete = in.canModify;
    if (!in.canModify)
        c.line = "You can't modify this object";
    else if (!in.inventoryKnown)
        c.line = "Loading contents\xE2\x80\xA6";
    return c;
}

inline std::string contentFooter(int items, int running)
{
    std::string s = std::to_string(items) + (items == 1 ? " item" : " items");
    if (running > 0)
        s += " \xC2\xB7 " + std::to_string(running) + (running == 1 ? " script running" : " scripts running");
    return s;
}

// The links filter: the whole query as a link number, or a case-insensitive part of the name or description.
inline bool linkFilter(const std::string& query, int linkNumber, const std::string& name, const std::string& desc)
{
    if (query.empty())
        return true;
    if (query == std::to_string(linkNumber))
        return true;
    auto lower = [](std::string t)
    {
        for (char& ch : t)
            if (ch >= 'A' && ch <= 'Z')
                ch = char(ch - 'A' + 'a');
        return t;
    };
    const std::string q = lower(query);
    return lower(name).find(q) != std::string::npos || lower(desc).find(q) != std::string::npos;
}

// Classic's alpha modes (LLMaterial::DIFFUSE_ALPHA_MODE_*) as the Links tab's face table says them.
inline std::string alphaWord(int mode)
{
    switch (mode)
    {
    case 1: return "Blend";
    case 2: return "Mask";
    case 3: return "Emissive";
    default: return "None";
    }
}

// ---- The Land window (decision 30, boards 34 and 34b): Terraform's brushes and Select land's actions ----

// Classic's brushes in RadioLandBrushAction's order (0 to 6: flatten, raise, lower, smooth, noise, revert, set height).
enum class Brush { Flatten, Raise, Lower, Smooth, Roughen, Revert, SetHeight };

inline std::vector<Brush> brushes()
{
    return { Brush::Flatten, Brush::Raise, Brush::Lower, Brush::Smooth, Brush::Roughen, Brush::Revert, Brush::SetHeight };
}

inline std::string brushLabel(Brush b)
{
    switch (b)
    {
    case Brush::Flatten: return "Flatten";
    case Brush::Raise: return "Raise";
    case Brush::Lower: return "Lower";
    case Brush::Smooth: return "Smooth";
    case Brush::Roughen: return "Roughen";
    case Brush::Revert: return "Revert";
    case Brush::SetHeight: return "Set height";
    }
    return std::string();
}

// The brush's icon (the set's NewUI_Brush<Name>_Icon textures).
inline const char* brushIcon(Brush b)
{
    switch (b)
    {
    case Brush::Flatten: return "NewUI_BrushFlatten_Icon";
    case Brush::Raise: return "NewUI_BrushRaise_Icon";
    case Brush::Lower: return "NewUI_BrushLower_Icon";
    case Brush::Smooth: return "NewUI_BrushSmooth_Icon";
    case Brush::Roughen: return "NewUI_BrushRoughen_Icon";
    case Brush::Revert: return "NewUI_BrushRevert_Icon";
    case Brush::SetHeight: return "NewUI_BrushSetHeight_Icon";
    }
    return "";
}

// What the brush is doing, for "hold to keep <verb>".
inline std::string brushVerb(Brush b)
{
    switch (b)
    {
    case Brush::Flatten: return "flattening";
    case Brush::Raise: return "raising";
    case Brush::Lower: return "lowering";
    case Brush::Smooth: return "smoothing";
    case Brush::Roughen: return "roughening";
    case Brush::Revert: return "reverting";
    case Brush::SetHeight: return "setting the height";
    }
    return std::string();
}

// RadioLandBrushAction's value for a brush, and back (a value out of range reads as Flatten, as classic's radio does).
inline int brushIndex(Brush b) { return int(b); }
inline Brush brushOf(int index) { return index >= 0 && index <= 6 ? Brush(index) : Brush::Flatten; }

// What the world label over the brush says: "4 m · hold to keep raising" (the size in whole meters).
inline std::string brushWorldLabel(double size, Brush b)
{
    return std::to_string((long long)std::llround(size)) + " m \xC2\xB7 hold to keep " + brushVerb(b);
}

// Size is classic's slider (1 to 11 m, whole meters). Strength is LandBrushForce, a multiplier classic's slider moves on a
// log scale (0.1 to 100); the window's slider does the same and its field shows the multiplier with two decimals.
constexpr double kBrushSizeMin = 1.0, kBrushSizeMax = 11.0;
constexpr double kBrushForceMin = 0.1, kBrushForceMax = 100.0;
inline double clampBrushSize(double v) { return std::fmin(kBrushSizeMax, std::fmax(kBrushSizeMin, std::round(v))); }
inline double clampBrushForce(double v) { return std::fmin(kBrushForceMax, std::fmax(kBrushForceMin, v)); }
// The slider's place (0 to 1) of a force, and the force of a place.
inline double forceToSlider(double force)
{
    return (std::log10(clampBrushForce(force)) - std::log10(kBrushForceMin)) / (std::log10(kBrushForceMax) - std::log10(kBrushForceMin));
}
inline double sliderToForce(double place)
{
    const double lo = std::log10(kBrushForceMin), hi = std::log10(kBrushForceMax);
    return clampBrushForce(std::pow(10.0, lo + std::fmin(1.0, std::fmax(0.0, place)) * (hi - lo)));
}

// What the parcel under the brush (or the selection) is, to the person at the keyboard. The first group is Terraform's
// (classic LLToolBrushLand::canTerraformParcel and the parcel's Edit terrain flag), the rest Select land's (classic
// LLPanelLandInfo::refresh's role checks).
struct ParcelInput
{
    bool isOwner = false;              // the parcel is yours (or you hold the land-edit power of its group)
    bool groupMayTerraform = false;    // it is group-owned: the group's members with that power may
    bool everyoneMayTerraform = false; // the parcel's Edit terrain flag
    bool inGroup = false;              // you hold that power in its group
    bool estateManager = false;
    bool godMode = false;
    bool regionBlocksTerraform = false; // the region's own switch (an estate manager is exempt)
    bool parcelKnown = true;           // false: the parcel under the brush is not known (yet): the server decides, nothing is refused here
    std::string regionName, parcelName; // for the words of a refusal (classic's RegionNoTerraforming / ParcelNoTerraforming)
    bool forSaleToYou = false;         // classic's Buy land check (unowned land, or for sale and open to you)
    bool ownsAll = false;              // every unit of the selection is yours
    bool ownsSome = false;
    bool canDivide = false;            // classic's role check for Subdivide / Join
    bool canRelease = false;           // classic's role check for Abandon
    bool wholeParcel = false;          // the selection is one parcel, whole
    int  parcelsInSelection = 1;
};

struct Terraform
{
    bool        allowed = false;
    std::string line;   // the line the window shows ("Terraforming is turned off here" when refused)
    std::string reason; // refused: why, in classic's words; empty when allowed
};

// Classic's checks (LLToolBrushLand::canTerraformRegion / canTerraformParcel; the parcel's Edit terrain flag also lets the
// server allow it). A refused stroke sends nothing (the brush and the window both ask this).
inline Terraform terraformAllowed(const ParcelInput& in)
{
    Terraform t;
    if (in.regionBlocksTerraform && !in.estateManager && !in.godMode)
    {
        t.line   = "Terraforming is turned off here";
        t.reason = "The region " + in.regionName + " does not allow terraforming.";
        return t;
    }
    t.allowed = !in.parcelKnown || in.godMode || in.estateManager || in.isOwner || in.everyoneMayTerraform ||
                (in.groupMayTerraform && in.inGroup);
    if (t.allowed)
    {
        t.line = "You can change the terrain on this parcel";
        return t;
    }
    t.line   = "Terraforming is turned off here";
    t.reason = "You are not allowed to terraform parcel " + in.parcelName + ".";
    return t;
}

struct LandActions
{
    bool subdivide = false, join = false, buy = false, abandon = false;
};

// Join: two or more parcels, all yours. Subdivide: an area inside one parcel of yours (never a whole parcel).
inline LandActions landActions(const ParcelInput& in)
{
    LandActions a;
    const bool mayChange = in.canDivide && (in.ownsSome || in.estateManager || in.godMode);
    a.join      = in.parcelsInSelection >= 2 && in.ownsAll && mayChange;
    a.subdivide = in.parcelsInSelection == 1 && !in.wholeParcel && mayChange;
    a.buy       = in.forSaleToYou;
    a.abandon   = in.canRelease;
    return a;
}

// "512 m² of 1,024 m²"
inline std::string areaLine(int area, int total)
{
    return wholeNumber(area) + " m\xC2\xB2 of " + wholeNumber(total) + " m\xC2\xB2";
}
// The world labels while an area is dragged: "512 m²" and "32 × 16 m".
inline std::string areaLabel(int area) { return wholeNumber(area) + " m\xC2\xB2"; }
inline std::string sizeLabel(double w, double h)
{
    return wholeNumber(w) + " \xC3\x97 " + wholeNumber(h) + " m";
}
// The footer: "Objects on this parcel: 312 of 1,500"
inline std::string objectsLine(int objects, int max)
{
    return "Objects on this parcel: " + wholeNumber(objects) + " of " + wholeNumber(max);
}

// The Edit footer's land impact card (owner, 2026-12-14): the region's download, physics and server weights for the
// selection (the classic Object Weights floater's), then the parcel's objects when the selection is on one parcel
// (used < 0: unknown, or it crosses parcels).
struct Weights
{
    enum State { Asking, Have, Failed } state = Asking;
    float download = 0.f, physics = 0.f, server = 0.f;
};

inline std::string impactCard(const Weights& w, int used, int capacity)
{
    std::string s;
    if (w.state == Weights::Have)
        s = "Download " + number(w.download, 1, "") + " \xC2\xB7 physics " + number(w.physics, 1, "") + " \xC2\xB7 server "
            + number(w.server, 1, "") + ".";
    else if (w.state == Weights::Asking)
        s = "Asking the region for the download, physics and server weights.";
    else
        s = "The region did not send the download, physics and server weights.";
    if (used >= 0 && capacity > 0)
        s += " " + objectsLine(used, capacity);
    return s;
}
} // namespace slbuild
