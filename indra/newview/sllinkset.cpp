// #703 The links model: classic Edit's Links tab's reads (LLPanelObjectLinks, #252), stage 1's selection (SLObjectEdit::
// selectPart) and classic's Link and Unlink, shared with the new Edit window (decision 29, board 33f).
#include "llviewerprecompiledheaders.h"

#include "sllinkset.h"

#include "llagent.h"
#include "llcallbacklist.h"
#include "llgltfmaterial.h"
#include "llmaterial.h"
#include "llselectmgr.h"
#include "lltextureentry.h"
#include "lltoolface.h"
#include "lltoolmgr.h"
#include "llviewercontrol.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "llviewerregion.h"
#include "llviewertexture.h"
#include "message.h"
#include "rlvactions.h"
#include "slobjectedit.h"

#include <algorithm>
#include <deque>
#include <unordered_map>
#include <unordered_set>

namespace
{
struct NameDesc
{
    std::string name, desc;
};
std::unordered_map<LLUUID, NameDesc> sNames;
std::unordered_set<LLUUID>           sRequested; // asked, reply pending
std::deque<LLUUID>                   sQueue;     // to ask (rate-limited)
bool                                 sDraining = false;
U32                                  sNamesVersion = 0;
constexpr size_t kRequestsPerFrame = 8;
constexpr size_t kNameCacheMax     = 8192;

void keepName(const LLUUID& id, const std::string& name, const std::string& desc)
{
    if (sNames.size() > kNameCacheMax)
        sNames.clear();
    NameDesc& nd = sNames[id];
    nd.name      = name;
    nd.desc      = desc;
    ++sNamesVersion;
}

bool drainNameQueue()
{
    size_t sent = 0;
    while (!sQueue.empty() && sent < kRequestsPerFrame)
    {
        const LLUUID id = sQueue.front();
        sQueue.pop_front();
        LLViewerObject* obj    = gObjectList.findObject(id);
        LLViewerRegion* region = obj && !obj->isDead() ? obj->getRegion() : nullptr;
        if (!region || !gMessageSystem)
        {
            sRequested.erase(id);
            continue;
        }
        LLMessageSystem* msg = gMessageSystem;
        msg->newMessageFast(_PREHASH_RequestObjectPropertiesFamily);
        msg->nextBlockFast(_PREHASH_AgentData);
        msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
        msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
        msg->nextBlockFast(_PREHASH_ObjectData);
        msg->addU32Fast(_PREHASH_RequestFlags, 0);
        msg->addUUIDFast(_PREHASH_ObjectID, id);
        msg->sendReliable(region->getHost());
        ++sent;
    }
    sDraining = !sQueue.empty();
    return !sDraining; // true: done, stop repeating
}

// The selection's linkset root (classic's Links tab: the first selected object's edit root, never an avatar).
LLViewerObject* currentRoot()
{
    LLObjectSelectionHandle sel = LLSelectMgr::getInstance()->getSelection();
    if (sel->isEmpty())
        return nullptr;
    LLViewerObject* first = sel->getFirstObject();
    LLViewerObject* root  = first ? first->getRootEdit() : nullptr;
    if (!root || root->isDead() || root->isAvatar())
        return nullptr;
    return root;
}
} // namespace

bool SLLinkset::selectable(LLViewerObject* object)
{
    if (!object || object->isDead())
        return false;
    if (RlvActions::isRlvEnabled() && !RlvActions::canEdit(object))
        return false;
    return true;
}

std::vector<SLLinkset::Link> SLLinkset::links()
{
    harvestNames();
    std::vector<Link> out;
    LLViewerObject* root = currentRoot();
    if (!root)
        return out;
    auto add = [&out](LLViewerObject* o, int number, bool isRoot)
    {
        Link l;
        l.number   = number;
        l.id       = o->getID();
        l.root     = isRoot;
        l.known    = name(l.id, l.name, l.desc);
        l.selected = o->isSelected();
        l.editable = selectable(o) && o->permModify();
        out.push_back(std::move(l));
    };
    add(root, 1, true);
    int number = 1;
    for (LLViewerObject* child : root->getChildren())
    {
        ++number; // (a seated avatar keeps its number, as the selection line counts it)
        if (child && !child->isAvatar())
            add(child, number, false);
    }
    std::vector<LLUUID> ids;
    for (const Link& l : out)
        if (!l.known)
            ids.push_back(l.id);
    requestNames(ids);
    return out;
}

LLUUID SLLinkset::facesLink(const LLUUID& clicked)
{
    LLViewerObject* root = currentRoot();
    if (!root)
        return LLUUID::null;
    if (clicked.notNull())
    {
        LLViewerObject* o = gObjectList.findObject(clicked);
        if (o && !o->isDead() && o->isSelected() && o->getRootEdit() == root)
            return clicked;
    }
    const bool      individual = gSavedSettings.getBOOL("EditLinkedParts") || LLSelectMgr::getInstance()->getTEMode();
    LLViewerObject* first      = individual ? LLSelectMgr::getInstance()->getSelection()->getFirstObject() : nullptr;
    LLViewerObject* obj        = first ? first : root;
    return obj && !obj->isDead() && !obj->isAvatar() ? obj->getID() : LLUUID::null;
}

std::vector<SLLinkset::Face> SLLinkset::faces(const LLUUID& link)
{
    std::vector<Face> out;
    LLViewerObject* obj = link.notNull() ? gObjectList.findObject(link) : nullptr;
    if (!obj || obj->isDead() || obj->isAvatar())
        return out;
    LLSelectNode* node   = LLSelectMgr::getInstance()->getSelection()->findNode(obj);
    const bool    teMode = LLSelectMgr::getInstance()->getTEMode();
    const S32     count  = obj->getNumTEs();
    out.reserve(size_t(std::max(count, 0)));
    for (S32 te = 0; te < count; ++te)
    {
        const LLTextureEntry* tep = obj->getTE(U8(te));
        if (!tep)
            continue;
        Face f;
        f.index    = te;
        f.colour   = tep->getColor();
        f.selected = node && teMode && node->isTESelected(te);
        const LLGLTFMaterial* gltf = tep->getGLTFRenderMaterial();
        f.material = obj->getRenderMaterialID(U8(te));
        if (gltf || f.material.notNull())
        {
            f.pbr = true;
            if (gltf)
            {
                f.alpha   = gltf->mAlphaMode == LLGLTFMaterial::ALPHA_MODE_BLEND  ? LLMaterial::DIFFUSE_ALPHA_MODE_BLEND
                            : gltf->mAlphaMode == LLGLTFMaterial::ALPHA_MODE_MASK ? LLMaterial::DIFFUSE_ALPHA_MODE_MASK
                                                                                  : LLMaterial::DIFFUSE_ALPHA_MODE_NONE;
                f.texture = gltf->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR];
                f.colour  = srgbColor4(gltf->mBaseColor); // (the linear factor, as shown)
            }
            else
                f.pending = true; // (the material's asset is still loading)
        }
        else
        {
            if (tep->getMaterialParams().notNull())
                f.alpha = tep->getMaterialParams()->getDiffuseAlphaMode();
            else
            {
                // No material: classic blends when the face's colour or its diffuse texture has alpha.
                LLViewerTexture* img   = obj->getTEImage(U8(te));
                const bool       blend = tep->getAlpha() < 0.999f || (img && img->getComponents() == 4);
                f.alpha = blend ? LLMaterial::DIFFUSE_ALPHA_MODE_BLEND : LLMaterial::DIFFUSE_ALPHA_MODE_NONE;
            }
            f.texture = tep->getID();
        }
        out.push_back(std::move(f));
    }
    return out;
}

// Classic's Links panel keeps a HUD's zoom over its deselect (llpanelobjectlinks.cpp); so do these.
static void selectKeepingHudZoom(LLViewerObject* obj, int face, bool faces)
{
    LLSelectMgr* sm = LLSelectMgr::getInstance();
    F32       target_zoom = 1.f, current_zoom = 1.f;
    LLVector3 target_pan, current_pan;
    sm->getAgentHUDZoom(target_zoom, current_zoom, target_pan, current_pan);
    SLObjectEdit::selectPart(obj, face, false, faces);
    sm->setAgentHUDZoom(target_zoom, current_zoom, target_pan, current_pan);
}

void SLLinkset::selectLink(const LLUUID& link)
{
    LLViewerObject* obj = link.notNull() ? gObjectList.findObject(link) : nullptr;
    if (!selectable(obj) || obj->isAvatar())
        return;
    if (!gSavedSettings.getBOOL("EditLinkedParts")) // (one part of a linkset is selected with Edit linked on)
        gSavedSettings.setBOOL("EditLinkedParts", true);
    selectKeepingHudZoom(obj, -1, false);
}

void SLLinkset::selectFace(const LLUUID& link, int face)
{
    LLViewerObject* obj = link.notNull() ? gObjectList.findObject(link) : nullptr;
    if (!selectable(obj) || obj->isAvatar() || face < 0 || face >= obj->getNumTEs())
        return;
    if (LLToolMgr::getInstance()->getCurrentTool() != LLToolFace::getInstance()) // (faces are the Face tool's selection)
        if (LLToolset* set = LLToolMgr::getInstance()->getCurrentToolset())
            set->selectTool(LLToolFace::getInstance());
    selectKeepingHudZoom(obj, face, true);
}

bool SLLinkset::canLink()
{
    return LLSelectMgr::getInstance()->enableLinkObjects();
}

bool SLLinkset::canUnlink()
{
    return LLSelectMgr::getInstance()->enableUnlinkObjects();
}

void SLLinkset::link() // (classic's checks and prompts: LLSelectMgr)
{
    if (canLink())
        LLSelectMgr::getInstance()->linkObjects();
}

void SLLinkset::unlink()
{
    if (canUnlink())
        LLSelectMgr::getInstance()->unlinkObjects();
}

// Names the new window harvested first, kept for classic's Links panel, which updates a row's name only for what its
// own harvest reports as changed.
static std::vector<LLUUID> sForClassic;

void SLLinkset::harvestNames(std::vector<LLUUID>* changed)
{
    if (changed)
    {
        changed->insert(changed->end(), sForClassic.begin(), sForClassic.end());
        sForClassic.clear();
    }
    else if (sForClassic.size() > 8192)
        sForClassic.clear();
    LLObjectSelectionHandle sel = LLSelectMgr::getInstance()->getSelection();
    for (LLObjectSelection::iterator it = sel->begin(); it != sel->end(); ++it)
    {
        LLSelectNode*   node = *it;
        LLViewerObject* o    = node ? node->getObject() : nullptr;
        if (!o || !node->mValid)
            continue;
        auto found = sNames.find(o->getID());
        if (found != sNames.end() && found->second.name == node->mName && found->second.desc == node->mDescription)
            continue;
        keepName(o->getID(), node->mName, node->mDescription);
        (changed ? *changed : sForClassic).push_back(o->getID());
    }
}

bool SLLinkset::name(const LLUUID& id, std::string& outName, std::string& outDesc)
{
    auto it = sNames.find(id);
    if (it == sNames.end())
    {
        outName.clear();
        outDesc.clear();
        return false;
    }
    outName = it->second.name;
    outDesc = it->second.desc;
    return true;
}

void SLLinkset::requestNames(const std::vector<LLUUID>& ids)
{
    for (const LLUUID& id : ids)
    {
        if (sNames.count(id) || sRequested.count(id))
            continue;
        LLViewerObject* o = gObjectList.findObject(id);
        if (o && o->isSelected()) // (the selection's ObjectProperties reply brings it)
            continue;
        sRequested.insert(id);
        sQueue.push_back(id);
    }
    if (!sQueue.empty() && !sDraining)
    {
        sDraining = true;
        doOnIdleRepeating(drainNameQueue);
    }
}

bool SLLinkset::nameArrived(const LLUUID& id, const std::string& gotName, const std::string& gotDesc)
{
    if (!sRequested.erase(id))
        return false;
    keepName(id, gotName, gotDesc);
    return true;
}

U32 SLLinkset::namesVersion()
{
    return sNamesVersion;
}
