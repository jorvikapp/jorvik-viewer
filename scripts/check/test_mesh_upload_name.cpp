// Host test: the name a model uploads under never carries the High LOD suffix the loaders add for matching
// (LLMeshBulk::uploadName, llmeshbulkupload.h).
#include <cstdint>
typedef std::int32_t S32; // the header leans on the precompiled header's types
#include "llmeshbulkupload.h"

#include <cstdio>
#include <string>

namespace
{
unsigned failures = 0;
void check(const std::string& label, const std::string& high_suffix, const std::string& want)
{
    const std::string got = LLMeshBulk::uploadName(label, high_suffix);
    if (got != want)
    {
        std::fprintf(stderr, "uploadName(\"%s\", \"%s\") = \"%s\", want \"%s\"\n", label.c_str(), high_suffix.c_str(),
                     got.c_str(), want.c_str());
        ++failures;
    }
}
}

int main()
{
    check("chair", "", "chair");                 // SL standard: High has no suffix
    check("chair_LOD0", "_LOD0", "chair");       // game-engine preset: High is _LOD0
    check("chairb_LOD0", "_LOD0", "chairb");     // a model split for the face limit keeps its letter
    check("chair_HIGH", "_HIGH", "chair");       // the LOWEST..HIGH preset
    check("chair_LOD1", "", "chair_LOD1");       // nothing else is taken off
    check("chair_lod0", "_LOD0", "chair_lod0");  // only the suffix the loader added, as it added it
    check("_LOD0", "_LOD0", "_LOD0");            // never an empty name
    check("", "_LOD0", "");
    std::printf("%s\n", failures ? "FAIL" : "ok");
    return failures ? 1 : 0;
}
