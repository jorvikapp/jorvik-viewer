// Host test: the names materials and their textures upload under (LLMaterialNames, llmaterialnames.h).
#include "llmaterialnames.h"

#include <cstdio>
#include <string>
#include <vector>

namespace
{
unsigned failures = 0;
void eq(const std::string& got, const std::string& want, const char* what)
{
    if (got != want)
    {
        std::fprintf(stderr, "%s: got \"%s\", want \"%s\"\n", what, got.c_str(), want.c_str());
        ++failures;
    }
}
void eqi(int got, int want, const char* what)
{
    if (got != want)
    {
        std::fprintf(stderr, "%s: got %d, want %d\n", what, got, want);
        ++failures;
    }
}
}

int main()
{
    using namespace LLMaterialNames;
    // materials: their own name, else the scene's, else the file's; classic keeps "<file> (<material>)"
    eq(material("PolarisSpire_Materials", "Spire Brass", "", false), "Spire Brass", "own name");
    eq(material("PolarisSpire_Materials", "", "Scene", false), "Scene", "scene name");
    eq(material("chair", "", "", false), "chair", "file name");
    eq(material("PolarisSpire_Materials", "Spire Brass", "", true), "PolarisSpire_Materials (Spire Brass)", "classic");
    eq(material("chair", "", "", true), "chair", "classic, no names");

    // the part a texture is known by: the image's name, else its file's, else none (own); classic as before
    eq(part("Brass_BaseColor", "", 0, false), "Brass_BaseColor", "image name");
    eq(part("", "textures/brass_n.png", 1, false), "brass_n", "uri file name");
    eq(part("", "textures\\brass_n.png", 1, false), "brass_n", "uri, backslashes");
    eq(part("", "data:image/png;base64,AAAA", 0, false), "", "a data uri is no name");
    eq(part("", "", 3, false), "", "nothing");
    eq(part("Brass_BaseColor", "", 0, true), "Base Color", "classic ignores the image name");
    eq(part("", "textures/brass.png", 0, true), "brass (Base Color)", "classic appends the type");
    eq(part("", "textures/brass_normal.png", 1, true), "brass_normal", "classic: the type already in it");

    // the upload name
    eq(texture("Spire Brass", 0, "Brass_BaseColor", false), "Brass_BaseColor", "own: the part");
    eq(texture("Spire Brass", 0, "", false), "Spire Brass (Base Color)", "own: fallback");
    eq(texture("Spire Brass", 1, "", false), "Spire Brass (Normal)", "own: normal");
    eq(texture("Spire Brass", 2, "", false), "Spire Brass (Metallic Roughness)", "own: ORM");
    eq(texture("Spire Brass", 3, "", false), "Spire Brass (Emissive)", "own: emissive");
    eq(texture("Spire Brass", 0, "Base Color", false), "Spire Brass (Base Color)", "own: the default word is no name");
    eq(texture("PolarisSpire_Materials (Spire Brass)", 0, "Base Color", true),
       "PolarisSpire_Materials (Spire Brass): Base Color", "classic");

    // UploadTextureNames (#703, board 32): "material" names textures by material and map, "image" keeps the image's
    eq(texture("Spire Brass", 0, textureKnownAs("Brass_BaseColor", "material"), false), "Spire Brass (Base Color)",
       "texture names: material and map");
    eq(texture("Spire Brass", 0, textureKnownAs("Brass_BaseColor", "image"), false), "Brass_BaseColor",
       "texture names: the image's");
    eq(textureKnownAs("Brass_BaseColor", "bogus"), "Brass_BaseColor", "texture names: unknown reads as image");

    // a material's texture slot points at textures[i], whose source is the image
    eqi(imageOf(1, std::vector<int>{ 3, 0 }), 0, "texture 1 -> image 0");
    eqi(imageOf(2, std::vector<int>{ 3, 0 }), -1, "out of range");
    eqi(imageOf(-1, std::vector<int>{ 3 }), -1, "no texture");

    std::printf("%s\n", failures ? "FAIL" : "ok");
    return failures ? 1 : 0;
}
