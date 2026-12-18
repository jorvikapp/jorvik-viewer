// #703 Where your friends are (decision 38, board 46c): while the world map's friend list shows, each online friend who
// lets you see them on the map is asked for (FindAgent, as the classic map's tracker asks for one), every 30 s, at most
// 20 at once; their replies come here before the tracker's (llcallingcard.cpp). The rules: sswm (ssworldmapmodel.h).
#pragma once

#include "lluuid.h"
#include "v3dmath.h"

#include <map>

class SSFriendLocations
{
public:
    static SSFriendLocations& instance();
    // On while the list shows; off, nothing is asked and what is known is forgotten.
    void want(bool on);
    // Per frame from the world map: asks those due, drops who stopped sharing, went offline or went quiet.
    void tick(F64 now);
    // A FindAgent reply: true when it answers one of these asks (the tracker is not told, unless it tracks them too).
    bool found(const LLUUID& prey, const LLVector3d& pos);
    const std::map<LLUUID, LLVector3d>& where() const { return mWhere; }

private:
    bool                         mOn = false;
    F64                          mNow = 0.0;
    std::map<LLUUID, F64>        mAsked;
    std::map<LLUUID, F64>        mHeard;
    std::map<LLUUID, LLVector3d> mWhere;
};
