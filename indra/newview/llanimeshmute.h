/**
 * @file llanimeshmute.h
 * @brief ANIMESH FOLLOWS ITS WEARER'S MUTE STATE (#1816): the pure decision, no viewer types.
 *
 * An animesh object is drawn by its own control avatar (LLControlAvatar). That control avatar
 * is a viewer-made object with a generated UUID (LLViewerObjectList::createObjectViewer), so
 * asking IT whether it is blocked (LLVOAvatar::isInMuteList) is never true, and its own
 * isVisuallyMuted only ever saw its own render-time limit. Blocking someone therefore hid
 * their body and worn attachments but left an animesh they wear (a tail, a pet on the
 * shoulder) floating where they were -- the Vulkan renderer's avatar render policy
 * (llcleanrenderervk.cpp avatarHiddenByPolicy) and the avatar LOD owner
 * (LLCleanIngest::vkAvatarLODTick) asked the control avatar only about itself.
 *
 * LL's rule (LLControlAvatar::isImpostor / shouldRenderRigged): attached animated objects
 * match the state of the avatar they are attached to. Here:
 *   - a worn animesh is hidden whenever its wearer is not drawn normally: blocked (LL
 *     AOA_INVISIBLE), seated on an object not received yet (orphaned: hidden like its wearer),
 *     or render-muted -- jellydoll / Do Not Render / over the complexity or render-time limit /
 *     RLVa silhouette. A jellydoll's worn attachments vanish and only its system body is drawn;
 *     an animesh has no system body, so nothing of it is left to draw;
 *   - your own avatar's worn animesh never hides for a wearer reason;
 *   - otherwise (and for animesh rezzed in-world) the control avatar's own state decides, as
 *     before.
 * Rezzed in-world animesh owned by a blocked resident stays visible, as in LL: a block hides the
 * resident, what they wear, and the particles of what they own (llviewerpartsim.cpp,
 * isOwnerInMuteList with the particle source's owner). It does not hide their objects in the
 * world, whose owner the viewer does not reliably know anyway: LLViewerObject::mOwnerID only
 * arrives with sound / particle data or a selection. Derender (llderenderlist) covers those.
 *
 * Tested by scripts/check/test_animesh_mute.cpp (check: animesh-mute).
 */

#pragma once

#include <cstdint>

namespace LLAnimeshMute
{

enum class Reason : uint8_t
{
    Drawn = 0,          // drawn
    WearerBlocked,       // worn by a blocked resident
    WearerOrphaned,      // worn by an avatar seated on an object not received yet
    WearerRenderMuted,   // worn by a jellydoll / Do Not Render / over-limit avatar
    Own,                 // the control avatar's own render-mute state (not a wearer reason)
};

struct State
{
    bool attached = false;              // worn: the root volume is an attachment with a wearer
    bool wearer_self = false;           // ... worn by our own avatar
    bool wearer_blocked = false;        // ... wearer is on the block list (isInMuteList)
    bool wearer_orphaned = false;       // ... wearer is seated on an object not received yet
    bool wearer_render_muted = false;   // ... wearer is visually muted (isVisuallyMuted)
    bool own_render_muted = false;      // the control avatar's own isVisuallyMuted
};

inline Reason hideReason(const State& s)
{
    if (s.attached && !s.wearer_self)
    {
        if (s.wearer_blocked)      return Reason::WearerBlocked;
        if (s.wearer_orphaned)     return Reason::WearerOrphaned;
        if (s.wearer_render_muted) return Reason::WearerRenderMuted;
    }
    return s.own_render_muted ? Reason::Own : Reason::Drawn;
}

inline bool isWearerReason(Reason r)
{
    return r == Reason::WearerBlocked || r == Reason::WearerOrphaned || r == Reason::WearerRenderMuted;
}

// Once-per-change log edge, per control avatar: true when the reason changed AND the change
// involves a wearer reason (hidden with, or shown again after, its wearer). A change between
// Drawn and Own (the animesh's own render-time limit, which can wobble) is not logged here.
struct Edge
{
    Reason last = Reason::Drawn;

    bool update(Reason now)
    {
        const Reason was = last;
        last = now;
        return was != now && (isWearerReason(was) || isWearerReason(now));
    }
};

inline const char* reasonText(Reason r)
{
    switch (r)
    {
    case Reason::Drawn:             return "drawn";
    case Reason::WearerBlocked:     return "its wearer is blocked";
    case Reason::WearerOrphaned:    return "its wearer is seated on an object not received yet";
    case Reason::WearerRenderMuted: return "its wearer is not rendered (jellydoll / do not render / over the limits)";
    case Reason::Own:               return "its own render limit";
    }
    return "?";
}

} // namespace LLAnimeshMute
