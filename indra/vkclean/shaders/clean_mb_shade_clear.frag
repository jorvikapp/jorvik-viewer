#version 450
// vkclean -- MBOIT ACTIVE-TILE SHADE CLEAR (RenderVKAlphaMBOIT; LLCleanAlphaMBOITVK::beginShade).
//
// Drawn via vkCmdDrawIndirect from mTiles (kWorldMbTileVertSpv) at the start of beginShade() over
// LOAD_OP_DONT_CARE shade targets (uMbSum = 0, uMbGlow = 0, uMbReveal = 1). Clears ONLY the 16x16 tiles
// that clean_mb_tile_scan.comp marked active (0 quads = 0 bytes cleared when pre-water is empty; sparse
// clear proportional to active tile coverage otherwise). Every pixel clean_mb_resolve.frag reads lies in
// an active tile from the exact same indirect command.
layout(location = 0) out vec4 outSum;
layout(location = 1) out vec4 outGlow;
layout(location = 2) out float outReveal;

void main()
{
    outSum = vec4(0.0);
    outGlow = vec4(0.0);
    outReveal = 1.0;
}
