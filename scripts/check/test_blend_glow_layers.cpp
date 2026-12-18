// Fixture for the GLOW TEXEL DISCARD (RenderVKBlendGlowTexelDiscard; scripts/check/checks/blend_glow_layers.py):
// the blend FSs' own transparent-texel discard (glslc -E of each blend variant; from each function, the transparent-texel
// discard -- a blend draw's alpha under 1/255 -- with every const local it is computed from) over the surface's inputs. A texel is
// discarded only when it adds neither colour nor glow:
//   a glowing strand's empty card texel             discarded (the Moochie curtains: 2 FPS on the full lit FS)
//   a glowing strand's lit dot                      shaded
//   #26: a transparent prim with an opaque glowing texture (tint alpha 0)   shaded (its glow is a halo)
//   an untextured glowing transparent prim (#26)    shaded
//   an emissive-mask glowing face's transparent texel   shaded (its glow ignores the alpha)
//   a PBR glowing face's transparent texel          discarded (its glow coverage is its final alpha)
//   a plain transparent texel                       discarded;   a plain visible texel   shaded
// and with the A/B off (blend_policy.z bit 30 clear) no glowing texel is discarded.
#include <cstdio>

struct Material { uint flags = 0u; vec4 base_color_factor = vec4(1.0f); vec4 spec_color_gloss = vec4(0.0f);
                  vec4 emissive_factor = vec4(0.0f); };
struct FrameInfo { uvec4 blend_policy = uvec4(0u); vec4 ao_params2 = vec4(0.0f); };   // (ao_params2.z: Highlight Transparent)
static Material m;
static vec4 texel(1.0f), base(1.0f), v_tint(1.0f);
static uint v_flags = 2u;          // (bit 1: an alpha-blend draw)
static FrameInfo ssr;
// (the MBOIT moments pass reads the same surface from the material table and its texel alpha)
static Material materials[1];
static const uint v_material_id = 0u;
static float texel_a = 1.0f;

#include KILL_FILE

static int fails = 0;
static void expect(const char* name, uint flags, float fa, float ta, float xa, bool glow_on, bool want)
{
    m = Material();
    m.flags = flags;
    m.base_color_factor = vec4(1.0f, 1.0f, 1.0f, fa);
    v_tint = vec4(1.0f, 1.0f, 1.0f, ta);
    texel = vec4(1.0f, 1.0f, 1.0f, xa);
    base = m.base_color_factor * v_tint * ((flags & 1u) != 0u ? texel : vec4(1.0f));
    ssr.blend_policy = uvec4(0u, 0u, glow_on ? 0x40000000u : 0u, 0u);
    materials[0] = m;
    texel_a = (flags & 1u) != 0u ? xa : 1.0f;
    const bool got = KILL_FN();
    if (got != want)
    {
        std::printf("%s%s: %s (want %s)\n", name, glow_on ? "" : " [A/B off]", got ? "discarded" : "shaded",
                    want ? "discarded" : "shaded");
        ++fails;
    }
}

int main()
{
    const uint TEX = 1u, PBR = 64u, EMASK = 128u, GLOW = 0x40u << 8;
    for (bool on : {true, false})
    {
        expect("glowing strand, empty card texel", TEX | GLOW, 1.0f, 0.6f, 0.0f, on, on);
        expect("glowing strand, light dot", TEX | GLOW, 1.0f, 0.6f, 1.0f, on, false);
        expect("#26 halo: tint 0, opaque glowing texture", TEX | GLOW, 1.0f, 0.0f, 1.0f, on, false);
        expect("untextured glowing transparent prim (#26)", GLOW, 1.0f, 0.0f, 1.0f, on, false);
        expect("emissive-mask glowing face, transparent texel", TEX | GLOW | EMASK, 1.0f, 1.0f, 0.0f, on, false);
        expect("PBR glowing face, transparent texel", TEX | GLOW | PBR, 1.0f, 1.0f, 0.0f, on, on);
        expect("plain transparent texel", TEX, 1.0f, 1.0f, 0.0f, on, true);
        expect("plain visible texel", TEX, 1.0f, 0.5f, 0.5f, on, false);
    }
    std::printf("%d failures\n", fails);
    return fails ? 1 : 0;
}
