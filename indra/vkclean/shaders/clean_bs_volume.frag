#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_samplerless_texture_functions : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#define CLEAN_SKY_LUT   // (#819) skyColor() reads the sky-view LUT (draw set 0 binding 52) when valid
#ifdef CLEAN_PROJ_SHADOW_RAYQUERY
#extension GL_EXT_ray_query : require   // the ray-query twin: the sun ray + one picked local light's ray per cell
#endif
// vkclean -- SPLIT TRANSPARENCY, STAGE A: THE TRANSLUCENCY LIGHTING VOLUME (fullscreen fragment twin;
// clean_bs_volume_body.glsl holds the shared shading code; clean_bs_volume.comp is the live indirect compute kernel).

#include "clean_bs_volume_body.glsl"

void main()
{
    const uvec2 fp = uvec2(gl_FragCoord.xy);
    const uint W = uint(bs.grid.x + 0.5), H = uint(bs.grid.y + 0.5), D = uint(bs.grid.z + 0.5);
    const uint k = (fp.y / H) * max(bs.tile.x, 1u) + fp.x / W;
    if (k >= D || fp.x / W >= max(bs.tile.x, 1u)) return;
    const ivec3 cell = ivec3(int(fp.x % W), int(fp.y % H), int(k));
    // OPAQUE + ALPHA-COLUMN CULL: read the column's precomputed 3x3 farthest opaque view depth
    // (uBsColFar, W x H R32F; -1.0 = empty 3x3 alpha neighbourhood when alpha-column culling is active)
    // BEFORE hashing/jittering so culled cells exit immediately with 1 L1-cached fetch.
    const float zNear = bsSliceDepth(float(k) / float(D));
    const float zo = texelFetch(uBsColFar, cell.xy, 0).r;
    if (zo < 0.0 || zNear > zo)
    {
        const float zPrev = k > 0u ? bsSliceDepth((float(k) - 1.0) / float(D)) : 0.0;
        if (zo < 0.0 || (k > 0u && zPrev > zo))
        {   // (empty alpha column or two slices behind opaque: never read; confidence 0 -- every read's weighted
            //  mean drops it; PostO/PostS are not read here so skip those 2 stores)
            imageStore(uBsOutShR, cell, vec4(0.0)); imageStore(uBsOutShG, cell, vec4(0.0));
            imageStore(uBsOutShB, cell, vec4(0.0)); imageStore(uBsOutSun, cell, vec4(0.0));
            return;
        }
    }
    bsShadeCell(cell, W, H, D, zNear, zo);
}
