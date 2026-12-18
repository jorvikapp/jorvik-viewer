// The Edit window's undo: see slobjectundo.h.
#include "llviewerprecompiledheaders.h"

#include "slobjectundo.h"

#include "llagent.h"
#include "llgltfmateriallist.h"
#include "llmanip.h"
#include "llmaterialmgr.h"
#include "llselectmgr.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "llviewerregion.h"
#include "llviewertexturelist.h"
#include "llviewerwindow.h"
#include "llvolume.h"
#include "message.h"

#include <deque>
#include <map>
#include <memory>

namespace
{
// What one object holds that Edit changes.
struct Face
{
    LLTextureEntry            entry;
    LLMaterialPtr             material;    // (a copy: the face's own may change under it)
    LLUUID                    renderMaterial;
    LLPointer<LLGLTFMaterial> pbrOverride; // (a copy)
};
struct Param
{
    bool                           inUse = false;
    std::shared_ptr<LLNetworkData> data; // (a copy, null when the object never had one)
};
struct State
{
    LLUUID         id;
    bool           root = true;
    LLVector3      position, scale;
    LLQuaternion   rotation;
    bool           volume = false;
    LLVolumeParams shape;
    std::vector<Face> faces;
    std::map<U16, Param> params;
    U32  flags = 0;
    U8   physicsShape = 0, material = 0, clickAction = 0;
    F32  gravity = 0.f, friction = 0.f, density = 0.f, restitution = 0.f;
    bool named = false;
    std::string name, description;
};
enum Part : U32
{
    kTransform = 1, kShape = 2, kFaces = 4, kParams = 8, kPhysics = 16, kClick = 32, kName = 64
};
struct Change
{
    State before, after;
    U32   parts = 0;
};
using Step = std::vector<Change>;

constexpr U16 kParamTypes[] = { LLNetworkData::PARAMS_FLEXIBLE, LLNetworkData::PARAMS_LIGHT, LLNetworkData::PARAMS_SCULPT,
                                LLNetworkData::PARAMS_LIGHT_IMAGE, LLNetworkData::PARAMS_EXTENDED_MESH,
                                LLNetworkData::PARAMS_REFLECTION_PROBE }; // (the render material goes with the faces)
constexpr U32    kPhysicsFlags = FLAGS_USE_PHYSICS | FLAGS_PHANTOM | FLAGS_TEMPORARY_ON_REZ;
constexpr size_t kMaxSteps     = 100;
constexpr F64    kSettle       = 0.4; // s without an action before a change is a step
constexpr F64    kForget       = 3.0; // s: an action that changed nothing is let go

std::shared_ptr<LLNetworkData> newParam(U16 type)
{
    switch (type)
    {
        case LLNetworkData::PARAMS_FLEXIBLE: return std::make_shared<LLFlexibleObjectData>();
        case LLNetworkData::PARAMS_LIGHT: return std::make_shared<LLLightParams>();
        case LLNetworkData::PARAMS_SCULPT: return std::make_shared<LLSculptParams>();
        case LLNetworkData::PARAMS_LIGHT_IMAGE: return std::make_shared<LLLightImageParams>();
        case LLNetworkData::PARAMS_EXTENDED_MESH: return std::make_shared<LLExtendedMeshParams>();
        case LLNetworkData::PARAMS_REFLECTION_PROBE: return std::make_shared<LLReflectionProbeParams>();
        default: return nullptr;
    }
}

State stateOf(LLViewerObject* o)
{
    State s;
    s.id       = o->getID();
    s.root     = o->isRoot();
    s.position = o->getPosition();
    s.rotation = o->getRotation();
    s.scale    = o->getScale();
    if (o->getPCode() == LL_PCODE_VOLUME && o->getVolume())
    {
        s.volume = true;
        s.shape  = o->getVolume()->getParams();
    }
    for (U8 te = 0; te < o->getNumTEs(); ++te)
    {
        const LLTextureEntry* tep = o->getTE(te);
        if (!tep)
            break;
        Face f;
        f.entry = *tep;
        if (tep->getMaterialParams().notNull())
            f.material = new LLMaterial(tep->getMaterialParams()->asLLSD());
        f.renderMaterial = o->getRenderMaterialID(te);
        if (const LLGLTFMaterial* over = tep->getGLTFMaterialOverride())
            f.pbrOverride = new LLGLTFMaterial(*over);
        s.faces.push_back(f);
    }
    for (U16 type : kParamTypes)
    {
        Param p;
        p.inUse = o->getParameterEntryInUse(type);
        if (const LLNetworkData* now = o->getParameterEntry(type))
            if ((p.data = newParam(type)))
                p.data->copy(*now);
        s.params[type] = p;
    }
    s.flags        = o->getFlags() & kPhysicsFlags;
    s.physicsShape = o->getPhysicsShapeType();
    s.gravity      = o->getPhysicsGravity();
    s.friction     = o->getPhysicsFriction();
    s.density      = o->getPhysicsDensity();
    s.restitution  = o->getPhysicsRestitution();
    s.material     = o->getMaterial();
    s.clickAction  = o->getClickAction();
    if (const LLSelectNode* node = LLSelectMgr::getInstance()->getSelection()->findNode(o); node && node->mValid)
    {
        s.named       = true;
        s.name        = node->mName;
        s.description = node->mDescription;
    }
    return s;
}

bool sameOverride(const LLGLTFMaterial* a, const LLGLTFMaterial* b)
{
    if (!a || !b)
        return !a == !b;
    return *a == *b;
}

U32 differences(const State& a, const State& b)
{
    U32 parts = 0;
    if (a.position != b.position || a.scale != b.scale || a.rotation != b.rotation)
        parts |= kTransform;
    if (a.volume && b.volume && !(a.shape == b.shape))
        parts |= kShape;
    bool faces = a.faces.size() != b.faces.size();
    for (size_t i = 0; !faces && i < a.faces.size(); ++i)
    {
        const Face& x = a.faces[i];
        const Face& y = b.faces[i];
        faces = x.entry != y.entry || x.renderMaterial != y.renderMaterial || !sameOverride(x.pbrOverride.get(), y.pbrOverride.get())
                || x.material.isNull() != y.material.isNull() || (x.material.notNull() && x.material->asLLSD().asString() != y.material->asLLSD().asString());
    }
    if (faces)
        parts |= kFaces;
    for (const auto& [type, p] : a.params)
    {
        const auto it = b.params.find(type);
        if (it == b.params.end())
            continue;
        const Param& q = it->second;
        if (p.inUse != q.inUse || (p.inUse && p.data && q.data && !(*p.data == *q.data)))
        {
            parts |= kParams;
            break;
        }
    }
    if (a.flags != b.flags || a.physicsShape != b.physicsShape || a.gravity != b.gravity || a.friction != b.friction
        || a.density != b.density || a.restitution != b.restitution || a.material != b.material)
        parts |= kPhysics;
    if (a.clickAction != b.clickAction)
        parts |= kClick;
    if (a.named && b.named && (a.name != b.name || a.description != b.description))
        parts |= kName;
    return parts;
}

void header(const char* message)
{
    LLMessageSystem* msg = gMessageSystem;
    msg->newMessage(message);
    msg->nextBlockFast(_PREHASH_AgentData);
    msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
    msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
}
void send(LLViewerObject* o)
{
    if (o->getRegion())
        gMessageSystem->sendReliable(o->getRegion()->getHost());
}

// Each object back to `s` in the parts given: what it shows at once, and the region told.
void apply(LLViewerObject* o, const State& s, U32 parts)
{
    if (parts & kTransform)
    {
        o->setPosition(s.position);
        o->setRotation(s.rotation);
        o->setScale(s.scale);
        LLManip::rebuild(o);
        // the region takes its own values: a root moves and turns its linkset (its parts keep their places on it),
        // its own size alone; a part its own place, turn and size
        header("MultipleObjectUpdate");
        U8 data[36];
        auto block = [&](U8 type, bool pos, bool rot, bool size)
        {
            S32 at = 0;
            if (pos) { htolememcpy(&data[at], s.position.mV, MVT_LLVector3, 12); at += 12; }
            if (rot) { const LLVector3 v = s.rotation.packToVector3(); htolememcpy(&data[at], v.mV, MVT_LLQuaternion, 12); at += 12; }
            if (size) { htolememcpy(&data[at], s.scale.mV, MVT_LLVector3, 12); at += 12; }
            gMessageSystem->nextBlockFast(_PREHASH_ObjectData);
            gMessageSystem->addU32Fast(_PREHASH_ObjectLocalID, o->getLocalID());
            gMessageSystem->addU8Fast(_PREHASH_Type, type);
            gMessageSystem->addBinaryDataFast(_PREHASH_Data, data, at);
        };
        if (s.root)
        {
            block(UPD_POSITION | UPD_ROTATION | UPD_LINKED_SETS, true, true, false);
            block(UPD_SCALE, false, false, true);
        }
        else
            block(UPD_POSITION | UPD_ROTATION | UPD_SCALE, true, true, true);
        send(o);
    }
    if (parts & (kParams | kShape))
    {
        for (const auto& [type, p] : s.params)
        {
            if (p.inUse && p.data)
                o->setParameterEntry(type, *p.data, true);
            else if (!p.inUse && o->getParameterEntryInUse(type))
                o->setParameterEntryInUse(type, false, true);
        }
    }
    if ((parts & kShape) && s.volume)
    {
        LLVolumeParams shape = s.shape;
        o->updateVolume(shape);
        o->sendShapeUpdate();
    }
    if (parts & kFaces)
    {
        bool pbr = false;
        for (U8 te = 0; te < s.faces.size() && te < o->getNumTEs(); ++te)
        {
            const Face&           f   = s.faces[te];
            const LLTextureEntry& was = f.entry;
            const LLTextureEntry* tep = o->getTE(te);
            if (!tep)
                break;
            if (tep->getID() != was.getID() && was.getID().notNull())
                o->setTEImage(te, LLViewerTextureManager::getFetchedTexture(was.getID(), FTT_DEFAULT, true, LLGLTexture::BOOST_NONE,
                                                                             LLViewerTexture::LOD_TEXTURE));
            o->setTEColor(te, was.getColor());
            o->setTEScale(te, was.getScaleS(), was.getScaleT());
            o->setTEOffset(te, was.getOffsetS(), was.getOffsetT());
            o->setTERotation(te, was.getRotation());
            o->setTEBumpmap(te, was.getBumpmap());
            o->setTEShiny(te, was.getShiny());
            o->setTEFullbright(te, was.getFullbright());
            o->setTETexGen(te, was.getTexGen());
            o->setTEGlow(te, was.getGlow());
            o->setTEMediaFlags(te, was.getMediaFlags());
            const bool sameLegacy = f.material.isNull() == tep->getMaterialParams().isNull()
                                    && (f.material.isNull() || f.material->asLLSD().asString() == tep->getMaterialParams()->asLLSD().asString());
            if (!sameLegacy)
            {
                if (f.material.isNull())
                {
                    LLMaterialMgr::getInstance()->remove(o->getID(), te);
                    o->setTEMaterialParams(te, nullptr);
                }
                else
                {
                    LLMaterialPtr material = new LLMaterial(f.material->asLLSD());
                    LLMaterialMgr::getInstance()->put(o->getID(), te, *material);
                    o->setTEMaterialParams(te, material);
                }
            }
            if (o->getRenderMaterialID(te) != f.renderMaterial)
            {
                o->setRenderMaterialID(te, f.renderMaterial, false);
                LLPointer<LLGLTFMaterial> over = f.pbrOverride.notNull() ? new LLGLTFMaterial(*f.pbrOverride) : nullptr;
                if (over.notNull())
                    o->setTEGLTFMaterialOverride(te, over);
                LLGLTFMaterialList::queueApply(o, te, f.renderMaterial, over.get());
                pbr = true;
            }
            else if (!sameOverride(tep->getGLTFMaterialOverride(), f.pbrOverride.get()))
            {
                LLGLTFMaterialList::queueModify(o, te, f.pbrOverride.get());
                pbr = true;
            }
        }
        o->sendTEUpdate();
        if (pbr)
            LLGLTFMaterialList::flushUpdates();
    }
    if (parts & kPhysics)
    {
        o->setFlagsWithoutUpdate(kPhysicsFlags, false);
        if (s.flags)
            o->setFlagsWithoutUpdate(s.flags, true);
        o->setPhysicsShapeType(s.physicsShape);
        o->setPhysicsGravity(s.gravity);
        o->setPhysicsFriction(s.friction);
        o->setPhysicsDensity(s.density);
        o->setPhysicsRestitution(s.restitution);
        o->updateFlags(true);
        if (o->setMaterial(s.material))
            o->sendMaterialUpdate();
    }
    if (parts & kClick)
    {
        o->setClickAction(s.clickAction);
        header("ObjectClickAction");
        gMessageSystem->nextBlockFast(_PREHASH_ObjectData);
        gMessageSystem->addU32Fast(_PREHASH_ObjectLocalID, o->getLocalID());
        gMessageSystem->addU8("ClickAction", s.clickAction);
        send(o);
    }
    if ((parts & kName) && s.named)
    {
        if (LLSelectNode* node = LLSelectMgr::getInstance()->getSelection()->findNode(o))
        {
            node->mName        = s.name;
            node->mDescription = s.description;
        }
        header("ObjectName");
        gMessageSystem->nextBlockFast(_PREHASH_ObjectData);
        gMessageSystem->addU32Fast(_PREHASH_LocalID, o->getLocalID());
        gMessageSystem->addStringFast(_PREHASH_Name, s.name);
        send(o);
        header("ObjectDescription");
        gMessageSystem->nextBlockFast(_PREHASH_ObjectData);
        gMessageSystem->addU32Fast(_PREHASH_LocalID, o->getLocalID());
        gMessageSystem->addStringFast(_PREHASH_Description, s.description);
        send(o);
    }
}

struct History
{
    bool              active = false;
    std::vector<State> pending; // the selection as it was before the action
    bool              hasPending = false;
    F64               markedAt = 0.0, lastAction = 0.0;
    bool              mouseWas = false;
    std::deque<Step>  undo, redo;
};
History& h()
{
    static History history;
    return history;
}

std::vector<LLViewerObject*> selected()
{
    std::vector<LLViewerObject*> out;
    LLObjectSelectionHandle sel = LLSelectMgr::getInstance()->getSelection();
    for (LLObjectSelection::iterator it = sel->begin(); it != sel->end(); ++it)
        if (LLViewerObject* o = (*it)->getObject(); o && !o->isDead() && o->permModify())
            out.push_back(o);
    return out;
}

// What the action changed, as a step (the pointer let go and a moment passed, or `now` forced).
void settle(F64 now, bool force)
{
    History& s = h();
    if (!s.hasPending)
        return;
    const bool mouse = gViewerWindow && gViewerWindow->getLeftMouseDown();
    if (!force && (mouse || now - s.lastAction < kSettle))
        return;
    Step step;
    for (const State& was : s.pending)
    {
        LLViewerObject* o = gObjectList.findObject(was.id);
        if (!o || o->isDead())
            continue;
        State nowState = stateOf(o);
        if (const U32 parts = differences(was, nowState))
            step.push_back({ was, std::move(nowState), parts });
    }
    if (!step.empty())
    {
        s.undo.push_back(std::move(step));
        while (s.undo.size() > kMaxSteps)
            s.undo.pop_front();
        s.redo.clear();
        s.hasPending = false;
        s.pending.clear();
    }
    else if (force || now - s.markedAt > kForget)
    {
        s.hasPending = false;
        s.pending.clear();
    }
}

bool replay(std::deque<Step>& from, std::deque<Step>& to, bool back)
{
    History& s = h();
    settle(LLTimer::getTotalSeconds(), true); // (a change just made is a step of its own first)
    if (from.empty())
        return false;
    Step step = std::move(from.back());
    from.pop_back();
    for (Change& c : step)
        if (LLViewerObject* o = gObjectList.findObject(c.before.id); o && !o->isDead() && o->permModify())
            apply(o, back ? c.before : c.after, c.parts);
    to.push_back(std::move(step));
    s.hasPending = false; // (what the step just did is not an action of the person's)
    s.pending.clear();
    return true;
}
} // namespace

void SLObjectUndo::setActive(bool on)
{
    History& s = h();
    if (s.active == on)
        return;
    s = History();
    s.active = on;
}

bool SLObjectUndo::active() { return h().active; }

void SLObjectUndo::mark()
{
    History& s = h();
    if (!s.active)
        return;
    const F64 now = LLTimer::getTotalSeconds();
    s.lastAction  = now;
    if (s.hasPending)
        return;
    for (LLViewerObject* o : selected())
        s.pending.push_back(stateOf(o));
    s.hasPending = !s.pending.empty();
    s.markedAt   = now;
}

void SLObjectUndo::tick(F64 now)
{
    History& s = h();
    if (!s.active)
        return;
    // a press in the world (a move, turn or stretch with the handles): the selection as it was, before the drag
    const bool mouse = gViewerWindow && gViewerWindow->getLeftMouseDown();
    if (mouse && !s.mouseWas)
        mark();
    if (mouse)
        s.lastAction = now;
    s.mouseWas = mouse;
    settle(now, false);
}

bool SLObjectUndo::canUndo()
{
    const History& s = h();
    return s.active && (!s.undo.empty() || s.hasPending);
}

bool SLObjectUndo::canRedo()
{
    const History& s = h();
    return s.active && !s.redo.empty();
}

bool SLObjectUndo::undo()
{
    History& s = h();
    return s.active && replay(s.undo, s.redo, true);
}

bool SLObjectUndo::redo()
{
    History& s = h();
    return s.active && replay(s.redo, s.undo, false);
}
