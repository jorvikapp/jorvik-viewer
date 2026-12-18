// #703 The pop-out slots (ssrmluihost.h's kRmlUiAuxSlots) are shared by everything that puts an RmlUi document in an
// operating-system window of its own: the native-only windows (ssnativewindows.cpp) and the new interface's framework
// windows (ssnewuiwindowout.cpp). Each claims its slot here while it holds it, so the two never draw into one context.
#pragma once

#include "ssrmluihost.h"

#include <bitset>
#include <cstdint>

inline std::bitset<kRmlUiAuxSlots>& ssRmlUiAuxClaims()
{
    static std::bitset<kRmlUiAuxSlots> claims;
    return claims;
}
inline bool ssRmlUiAuxClaimed(uint32_t slot) { return slot < kRmlUiAuxSlots && ssRmlUiAuxClaims().test(slot); }
inline void ssRmlUiAuxClaim(uint32_t slot, bool on)
{
    if (slot < kRmlUiAuxSlots)
        ssRmlUiAuxClaims().set(slot, on);
}
// A slot no one holds, claimed; UINT32_MAX when all are taken.
inline uint32_t ssRmlUiAuxTake()
{
    for (uint32_t slot = 0; slot < kRmlUiAuxSlots; ++slot)
        if (!ssRmlUiAuxClaims().test(slot))
        {
            ssRmlUiAuxClaims().set(slot);
            return slot;
        }
    return UINT32_MAX;
}
