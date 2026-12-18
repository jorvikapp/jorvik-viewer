// Host test: level-of-detail naming for model uploads (ssuploadnames.h, decision 27, board 32).
#include "ssuploadnames.h"

#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace
{
unsigned failures = 0;
void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}
void eq(const std::string& got, const std::string& want, const char* what)
{
    if (got != want)
    {
        std::fprintf(stderr, "%s: got \"%s\", want \"%s\"\n", what, got.c_str(), want.c_str());
        ++failures;
    }
}
void eqs(const ssuploadnames::Suffixes& got, const ssuploadnames::Suffixes& want, const char* what)
{
    for (size_t i = 0; i < got.size(); ++i)
    {
        if (got[i] != want[i])
        {
            std::fprintf(stderr, "%s [%zu]: got \"%s\", want \"%s\"\n", what, i, got[i].c_str(), want[i].c_str());
            ++failures;
        }
    }
}
}

int main()
{
    using namespace ssuploadnames;
    const Suffixes c = {"LOD0", "LOD1", "LOD2", "", "PHYS"};

    // detect: Automatic reads the order from the names (decision 27)
    {
        Detected d = detect("chair", {}, Order::SlStandard);
        check(!d.found, "chair alone: nothing found");
        check(d.order == Order::SlStandard, "chair alone: SL standard");
    }
    check(detect("chair_LOD0", {"chair_LOD1", "chair_LOD2", "chair_LOD3"}, Order::SlStandard).order == Order::GameEngineLod0,
          "_LOD0 on the picked file: game engine with _LOD0");
    check(detect("chair", {"chair_LOD1", "chair_LOD2", "chair_LOD3"}, Order::SlStandard).order == Order::GameEngine,
          "_LOD3 beside: game engine");
    check(detect("chair", {"chair_LOD0", "chair_LOD1", "chair_LOD2", "chair_LOD3"}, Order::SlStandard).order
              == Order::GameEngineLod0,
          "one file holding _LOD0 to _LOD3: game engine with _LOD0");
    {
        Detected d = detect("chair", {"chair_LOD0", "chair_LOD1"}, Order::GameEngine);
        check(d.order == Order::SlStandard, "_LOD0 beside: SL standard");
        check(d.found && d.sure, "_LOD0 beside: sure");
    }
    {
        Detected d = detect("chair", {"chair_LOD1", "chair_LOD2"}, Order::SlStandard);
        check(d.order == Order::SlStandard && d.found && !d.sure, "only _LOD1/_LOD2: unsure, SL standard");
        d = detect("chair", {"chair_LOD1", "chair_LOD2"}, Order::GameEngine);
        check(d.order == Order::GameEngine && !d.sure, "only _LOD1/_LOD2: unsure, game engine");
    }
    // Final review: the whole set decides. A bare base beside a picked _LOD0 is SL standard (decision 27: a _LOD0
    // beside it); a picked _LOD0 with only level siblings is the game-engine order.
    {
        Detected d = detect("chair_LOD0", {"chair"}, Order::GameEngine);
        check(d.order == Order::SlStandard && d.sure, "picked _LOD0 with a bare chair beside: SL standard");
        check(detect("chair_LOD0", {"chair", "chair_LOD1", "chair_LOD2"}, Order::SlStandard).order == Order::SlStandard,
              "picked _LOD0 in an SL-standard set: SL standard");
        check(detect("chair_LOD0", {"Chair.001"}, Order::SlStandard).order == Order::SlStandard,
              "bare base: case and .NNN ignored");
        check(detect("chair_LOD0", {"Cube", "chair_LOD1"}, Order::SlStandard).order == Order::GameEngineLod0,
              "an unrelated object is not a bare base");
        check(detect("chair_LOD0", {}, Order::SlStandard).order == Order::GameEngineLod0, "picked _LOD0 alone: game engine");
        check(detect("chair_LOD3", {}, Order::SlStandard).order == Order::GameEngine, "picked _LOD3: game engine");
        check(detect("", {"chair", "chair_LOD0", "chair_LOD1"}, Order::GameEngine).order == Order::SlStandard,
              "no picked file (bulk): bare base and _LOD0 -> SL standard");
    }
    // Final review: the suffixes keep the names' own spelling of LOD (the loader compares case-sensitively).
    {
        Detected d = detect("chair", {"chair_lod1", "chair_lod3.001"}, Order::SlStandard);
        check(d.order == Order::GameEngine, "lower case, Blender .001: game engine");
        eq(d.lod, "lod", "lower case seen");
        eq(detect("chair", {"chair_Lod1", "chair_Lod3"}, Order::SlStandard).lod, "Lod", "mixed case kept");
        eq(detect("chair_LOD1", {"chair_lod3"}, Order::SlStandard).lod, "LOD", "the picked file's spelling first");
        eq(detect("chair", {}, Order::SlStandard).lod, "", "no token: no spelling");
        eqs(resolve(Naming::Automatic, Order::SlStandard, c, "chair", {"chair_Lod1", "chair_Lod3"}),
            {"_Lod3", "_Lod2", "_Lod1", "", "_PHYS"}, "automatic, mixed case kept");
    }

    // baseOf / beside
    eq(baseOf("chair_LOD2.003"), "chair", "baseOf drops .NNN and the level");
    eq(baseOf("chair_lod1"), "chair", "baseOf ignores case");
    eq(baseOf("chair_PHYS"), "chair_PHYS", "baseOf keeps other suffixes");
    {
        const std::vector<std::string> b = beside("chair", {"chair", "chair_LOD1", "Chair_LOD2", "chairs_LOD1", "table_LOD3"});
        check(b == std::vector<std::string>({"chair_LOD1", "Chair_LOD2"}), "beside: same base, case ignored, picked left out");
    }

    // suffixes
    eqs(suffixes(Order::SlStandard, c), {"_LOD0", "_LOD1", "_LOD2", "", "_PHYS"}, "SL standard");
    eqs(suffixes(Order::GameEngine, c), {"_LOD3", "_LOD2", "_LOD1", "", "_PHYS"}, "game engine");
    eqs(suffixes(Order::GameEngineLod0, c), {"_LOD3", "_LOD2", "_LOD1", "_LOD0", "_PHYS"}, "game engine, _LOD0");
    eq(suffixes(Order::Words, c)[2], "_MED", "words medium");
    eqs(suffixes(Order::Custom, {"L0", "L1", "L2", "", "COL"}), {"_L0", "_L1", "_L2", "", "_COL"}, "custom");
    {
        const Suffixes s = suffixes(Order::GameEngine, c, "lod");
        eq(s[0], "_lod3", "lower: level tokens");
        eq(s[4], "_PHYS", "lower: physics as set");
        eq(suffixes(Order::GameEngineLod0, c, "Lod")[3], "_Lod0", "spelling: _LOD0 on High");
        eq(suffixes(Order::Words, c, "lod")[2], "_MED", "spelling leaves words alone");
    }

    // resolve: a fixed naming ignores the files
    eqs(resolve(Naming::Words, Order::SlStandard, c, "chair", {"chair_LOD3"}), suffixes(Order::Words, c), "fixed naming");
    {
        Detected d;
        eqs(resolve(Naming::Automatic, Order::SlStandard, c, "chair", {"chair_lod3"}, &d),
            suffixes(Order::GameEngine, c, "lod"), "automatic, lower case");
        check(d.found && d.sure && d.lod == "lod", "resolve reports what it found");
    }

    // Final review: the bulk uploader reads each model's order from that model's own files, not the whole list.
    {
        const std::map<std::string, Suffixes> orders = ordersByModel(
            Naming::Automatic, Order::SlStandard, c,
            {"chair", "chair_LOD0", "chair_LOD1", "chair_LOD2", "lamp", "lamp_lod0.001", "Table_LOD0", "Table_LOD1",
             "Table_LOD2", "Table_LOD3", "chair_PHYS"});
        eq(modelKey("Table_LOD3.002"), "table", "modelKey: lower-case base");
        check(orders.count("chair") && orders.at("chair") == suffixes(Order::SlStandard, c), "bulk: chair SL standard");
        check(orders.count("lamp") && orders.at("lamp") == suffixes(Order::SlStandard, c, "lod"), "bulk: lamp SL standard, lower");
        check(orders.count("table") && orders.at("table") == suffixes(Order::GameEngineLod0, c), "bulk: Table game engine");
        const std::map<std::string, Suffixes> fixed =
            ordersByModel(Naming::Words, Order::SlStandard, c, {"chair_LOD3", "lamp"});
        check(fixed.at("chair") == suffixes(Order::Words, c) && fixed.at("lamp") == suffixes(Order::Words, c),
              "bulk: a fixed naming for every model");
    }

    // Final review: after an unsure raw load, a label's base under the resolved order (what the loader would have
    // named it): the level suffix dropped (case as written, ".NNN" ignored), a split model's letter kept.
    {
        const Suffixes ge = suffixes(Order::GameEngineLod0, c);
        eq(labelBase("chair_LOD3", 0, ge), "chair", "labelBase: level dropped");
        eq(labelBase("chair_LOD0b", 1, ge), "chairb", "labelBase: split letter kept");
        eq(labelBase("chair_LOD2.001", 0, ge), "chair", "labelBase: .NNN ignored");
        eq(labelBase("chair_lod2", 0, ge), "chair_lod2", "labelBase: the loader's case-sensitive compare");
        eq(labelBase("Cube", 0, ge), "Cube", "labelBase: no suffix");
        eq(labelBase("b", 1, ge), "b", "labelBase: one letter");
    }

    // tryName (board 32: chair_LOD3 -> Lowest, game engine)
    {
        Tried t = tryName("chair_LOD3", Naming::Automatic, Order::SlStandard, c);
        check(t.level == 0 && t.order == Order::GameEngine && t.sure, "try chair_LOD3: lowest, game engine");
        t = tryName("chair_LOD1", Naming::Automatic, Order::SlStandard, c);
        check(t.level == 1 && t.order == Order::SlStandard && !t.sure, "try chair_LOD1: low, SL standard, unsure");
        check(tryName("chair", Naming::Automatic, Order::SlStandard, c).level == 3, "try chair: high");
        check(tryName("chair_PHYS", Naming::Automatic, Order::SlStandard, c).level == 4, "try chair_PHYS: physics");
        check(tryName("chair_LOD0", Naming::GameEngineLod0, Order::SlStandard, c).level == 3, "try chair_LOD0, _LOD0 on High");
        check(tryName("chair", Naming::GameEngineLod0, Order::SlStandard, c).level == -1, "try chair, _LOD0 on High: none");
        check(tryName("chair_lod2.001", Naming::SlStandard, Order::SlStandard, c).level == 2, "try: case and .NNN ignored");
    }

    // Try a name's words (strings.xml keys): board 32's "Lowest, game engine"
    {
        TryKeys k = tryKeys(tryName("chair_LOD3", Naming::Automatic, Order::SlStandard, c));
        eq(k.level, "UploadLodLowest", "try words: level");
        eq(k.order, "UploadOrderGame", "try words: order");
        eq(k.format, "UploadLodTry", "try words: sure");
        k = tryKeys(tryName("chair_LOD1", Naming::Automatic, Order::SlStandard, c));
        eq(k.level, "UploadLodLow", "try words: low");
        eq(k.order, "UploadOrderSl", "try words: SL standard");
        eq(k.format, "UploadLodTryUnsure", "try words: unsure");
        k = tryKeys(tryName("chair", Naming::GameEngineLod0, Order::SlStandard, c));
        eq(k.level, "UploadLodNone", "try words: no level");
        eq(tryKeys(tryName("chair_PHYS", Naming::Custom, Order::SlStandard, c)).level, "UploadLodPhysics", "try words: physics");
        eq(tryKeys(tryName("chair_LOD0", Naming::GameEngineLod0, Order::SlStandard, c)).order, "UploadOrderGameLod0",
           "try words: _LOD0 on High");
        eq(tryKeys(tryName("chair_MED", Naming::Words, Order::SlStandard, c)).level, "UploadLodMedium", "try words: medium");
        eq(tryKeys(tryName("chair_MED", Naming::Words, Order::SlStandard, c)).order, "UploadOrderWords", "try words: words");
        eq(tryKeys(tryName("x", Naming::Custom, Order::SlStandard, c)).order, "UploadOrderCustom", "try words: custom");
        eq(tryKeys(tryName("chair", Naming::Automatic, Order::SlStandard, c)).level, "UploadLodHigh", "try words: high");
    }

    // migrate: classic's suffixes become a naming once
    check(migrate(c) == Naming::Automatic, "migrate SL standard -> Automatic");
    check(migrate({"LOD3", "LOD2", "LOD1", "LOD0", "COL"}) == Naming::GameEngineLod0, "migrate game engine, _LOD0");
    check(migrate({"LOD3", "LOD2", "LOD1", "", "PHYS"}) == Naming::GameEngine, "migrate game engine");
    check(migrate({"LOWEST", "LOW", "MED", "HIGH", "PHYS"}) == Naming::Words, "migrate words");
    check(migrate({"L0", "L1", "L2", "", "PHYS"}) == Naming::Custom, "migrate custom");

    // setting values
    check(namingOf("bogus") == Naming::Automatic, "unknown naming -> Automatic");
    eq(settingOf(Naming::GameEngineLod0), "game_lod0", "settingOf");
    for (Naming n : {Naming::Automatic, Naming::SlStandard, Naming::GameEngine, Naming::GameEngineLod0, Naming::Words,
                     Naming::Custom})
    {
        check(namingOf(settingOf(n)) == n, "namingOf(settingOf(n)) round trip");
    }
    check(unsureOf("game") == Order::GameEngine, "unsureOf game");
    check(unsureOf("sl") == Order::SlStandard && unsureOf("x") == Order::SlStandard, "unsureOf other");

    if (failures)
    {
        std::fprintf(stderr, "%u failure(s)\n", failures);
        return 1;
    }
    return 0;
}
