#version 460
// vkclean -- MBOIT RIGGED AVATAR-DEPTH + CUTOFF MERGE (RenderVKAlphaMBOIT; LLCleanAlphaMBOITVK).
//
// Active-tile (mTiles, kWorldMbTileVertSpv) depth-only pass run between static MBOIT shade and
// rigged MBOIT shade when avatar alpha depth (mAvDepth) is live. Writes uAvatarSceneDepth into
// mAlphaMB->mDepth (which already holds max(zO_pushed, zCutoff) from P_CUTOFF on active tiles and
// 1.0 on inactive tiles) with depthCompare = GREATER (reversed-Z, depthWrite = true):
//   max(max(zO_pushed, zCutoff), mAvDepth) == max(zCutoff, mAvDepth)  (since mAvDepth >= zO >= zO_pushed).
// Zero extra VRAM; rigged MBOIT shade then binds mAlphaMB->mDepth and benefits from both mAvDepth
// (keeping eyes behind eyelids out) and RenderVKMBOITCutoff early-Z rejection.
layout(set = 0, binding = 69) uniform sampler2DArray uAvatarSceneDepth;

void main()
{
    const ivec2 px = ivec2(gl_FragCoord.xy);
    gl_FragDepth = texelFetch(uAvatarSceneDepth, ivec3(px, 0), 0).r;
}
