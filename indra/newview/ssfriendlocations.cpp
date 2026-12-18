// #703 Where your friends are (ssfriendlocations.h).
#include "llviewerprecompiledheaders.h"
#include "ssfriendlocations.h"

#include "llagent.h"
#include "llcallingcard.h"
#include "message.h"
#include "ssworldmapmodel.h"

#include <vector>

SSFriendLocations& SSFriendLocations::instance()
{
    static SSFriendLocations one;
    return one;
}

void SSFriendLocations::want(bool on)
{
    mOn = on;
    if (!on)
    {
        mAsked.clear();
        mHeard.clear();
        mWhere.clear();
    }
}

void SSFriendLocations::tick(F64 now)
{
    mNow = now;
    if (!mOn || !gMessageSystem || !gAgent.getRegion())
        return;
    // who shares now (online, with the right to see them on the map)
    LLCollectMappableBuddies collect;
    LLAvatarTracker::instance().applyFunctor(collect);
    std::vector<std::string> sharing;
    for (const auto& [id, name] : collect.mMappable)
        sharing.push_back(id.asString());
    // what is known, through the rules (who stopped sharing, who went quiet)
    std::map<std::string, sswm::Seen> seen;
    for (const auto& [id, pos] : mWhere)
        seen[id.asString()] = { { pos.mdV[VX], pos.mdV[VY] }, mHeard[id] };
    sswm::keepOnly(seen, sharing);
    sswm::expire(seen, now);
    for (auto it = mWhere.begin(); it != mWhere.end();)
        it = seen.count(it->first.asString()) ? std::next(it) : mWhere.erase(it);
    // ask those due
    std::map<std::string, double> asked;
    for (const auto& [id, at] : mAsked)
        asked[id.asString()] = at;
    for (const std::string& who : sswm::due(sharing, asked, now))
    {
        const LLUUID id(who);
        mAsked[id] = now;
        LLMessageSystem* msg = gMessageSystem;
        msg->newMessageFast(_PREHASH_FindAgent);
        msg->nextBlockFast(_PREHASH_AgentBlock);
        msg->addUUIDFast(_PREHASH_Hunter, gAgentID);
        msg->addUUIDFast(_PREHASH_Prey, id);
        msg->addIPAddrFast(_PREHASH_SpaceIP, 0); // (filled in by the simulator)
        msg->nextBlockFast(_PREHASH_LocationBlock);
        msg->addF64Fast(_PREHASH_GlobalX, 0.0);
        msg->addF64Fast(_PREHASH_GlobalY, 0.0);
        gAgent.sendReliableMessage();
    }
}

bool SSFriendLocations::found(const LLUUID& prey, const LLVector3d& pos)
{
    const auto it = mAsked.find(prey);
    if (!mOn || it == mAsked.end() || mNow - it->second > sswm::kForgetAfter)
        return false;
    mWhere[prey] = pos;
    mHeard[prey] = mNow;
    return true;
}
