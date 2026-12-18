/**
 * @file ssuploadnames.h
 * @brief Level-of-detail naming for model uploads: which name suffix marks which level (decision 27, board 32).
 *
 * Pure and header-only (std only), host-tested by scripts/check/test_upload_names.cpp.
 *
 * Automatic reads the order from the whole set of names: a _LOD3, or _LOD0 on the picked file with no bare base
 * name beside it, is the game-engine order; a _LOD0 beside it, or beside the bare base, is SL standard; a set
 * with only _LOD1/_LOD2 is unsure and When unsure decides. The other
 * namings are fixed: SL standard, game engine (with or without _LOD0 on High), words, or the custom patterns
 * saved in the classic Mesh*Suffix settings.
 */

#ifndef SS_UPLOADNAMES_H
#define SS_UPLOADNAMES_H

#include <array>
#include <cctype>
#include <map>
#include <string>
#include <vector>

namespace ssuploadnames
{
// In LLModel level order (lowest, low, medium, high, physics); each "" or "_X". The type of
// LLModelLoader::LODSuffixArray.
using Suffixes = std::array<std::string, 5>;

enum class Order { SlStandard, GameEngine, GameEngineLod0, Words, Custom };
enum class Naming { Automatic, SlStandard, GameEngine, GameEngineLod0, Words, Custom };

inline Naming namingOf(const std::string& setting)
{
    if (setting == "sl") return Naming::SlStandard;
    if (setting == "game") return Naming::GameEngine;
    if (setting == "game_lod0") return Naming::GameEngineLod0;
    if (setting == "words") return Naming::Words;
    if (setting == "custom") return Naming::Custom;
    return Naming::Automatic;
}

inline std::string settingOf(Naming naming)
{
    switch (naming)
    {
    case Naming::SlStandard: return "sl";
    case Naming::GameEngine: return "game";
    case Naming::GameEngineLod0: return "game_lod0";
    case Naming::Words: return "words";
    case Naming::Custom: return "custom";
    case Naming::Automatic: break;
    }
    return "auto";
}

inline Order unsureOf(const std::string& setting)
{
    return setting == "game" ? Order::GameEngine : Order::SlStandard;
}

namespace detail
{
inline std::string lowerCopy(std::string s)
{
    for (char& ch : s)
    {
        ch = (char)std::tolower((unsigned char)ch);
    }
    return s;
}

// The name without a Blender duplicate number (".001").
inline std::string withoutNumber(const std::string& name)
{
    size_t dot = name.find_last_of('.');
    if (dot != std::string::npos && dot + 1 < name.size()
        && name.find_first_not_of("0123456789", dot + 1) == std::string::npos)
    {
        return name.substr(0, dot);
    }
    return name;
}

// The level token a name ends with: 0..3 for _LOD0.._LOD3 (case ignored, ".NNN" ignored), else -1.
// *spelling gets how the name writes "LOD" ("LOD", "lod", "Lod", ...).
inline int lodToken(const std::string& name, std::string* spelling = nullptr)
{
    const std::string n = withoutNumber(name);
    if (n.size() < 5)
    {
        return -1;
    }
    const std::string tail = n.substr(n.size() - 5);
    const std::string low = lowerCopy(tail);
    if (low.compare(0, 4, "_lod") != 0 || low[4] < '0' || low[4] > '3')
    {
        return -1;
    }
    if (spelling)
    {
        *spelling = tail.substr(1, 3);
    }
    return low[4] - '0';
}

inline std::string underscored(const std::string& s)
{
    return s.empty() ? s : "_" + s;
}

inline Order orderOf(Naming naming)
{
    switch (naming)
    {
    case Naming::GameEngine: return Order::GameEngine;
    case Naming::GameEngineLod0: return Order::GameEngineLod0;
    case Naming::Words: return Order::Words;
    case Naming::Custom: return Order::Custom;
    default: break;
    }
    return Order::SlStandard;
}

// The four level tokens of a preset, without '_' (lowest, low, medium, high).
inline std::array<std::string, 4> presetLevels(Order order)
{
    switch (order)
    {
    case Order::GameEngine: return {"LOD3", "LOD2", "LOD1", ""};
    case Order::GameEngineLod0: return {"LOD3", "LOD2", "LOD1", "LOD0"};
    case Order::Words: return {"LOWEST", "LOW", "MED", "HIGH"};
    default: break;
    }
    return {"LOD0", "LOD1", "LOD2", ""};
}
} // namespace detail

// The suffixes of an order. custom holds the five settings as saved (without '_'); physics always comes from
// custom[4]. lod is how the files spell "LOD" (the loaders compare case-sensitively, and so do file lookups on
// Linux); it changes a preset's _LODn tokens only (never words, physics or the custom patterns).
inline Suffixes suffixes(Order order, const Suffixes& custom, const std::string& lod = "LOD")
{
    Suffixes out;
    if (order == Order::Custom)
    {
        for (size_t i = 0; i < out.size(); ++i)
        {
            out[i] = detail::underscored(custom[i]);
        }
        return out;
    }
    const std::array<std::string, 4> levels = detail::presetLevels(order);
    for (size_t i = 0; i < levels.size(); ++i)
    {
        std::string level = levels[i];
        if (lod.size() == 3 && level.compare(0, 3, "LOD") == 0)
        {
            level.replace(0, 3, lod);
        }
        out[i] = detail::underscored(level);
    }
    out[4] = detail::underscored(custom[4]);
    return out;
}

// A name without a Blender ".NNN" and one trailing _LOD0.._LOD3 (case ignored).
inline std::string baseOf(const std::string& stem)
{
    const std::string n = detail::withoutNumber(stem);
    return detail::lodToken(n) >= 0 ? n.substr(0, n.size() - 5) : n;
}

// The stems with the picked stem's base (case ignored), the picked one left out.
inline std::vector<std::string> beside(const std::string& picked_stem, const std::vector<std::string>& dir_stems)
{
    const std::string base = detail::lowerCopy(baseOf(picked_stem));
    const std::string picked = detail::lowerCopy(picked_stem);
    std::vector<std::string> out;
    for (const std::string& stem : dir_stems)
    {
        const std::string low = detail::lowerCopy(stem);
        if (low != picked && detail::lowerCopy(baseOf(stem)) == base)
        {
            out.push_back(stem);
        }
    }
    return out;
}

struct Detected
{
    Order order = Order::SlStandard;
    bool found = false;     // a level token was seen
    bool sure = false;      // found, and not the _LOD1/_LOD2-only case
    std::string lod;        // how the names spell "LOD": the picked file's, else the first seen; "" when none
};

// Automatic: the order the whole set of names says (the picked file's and the others'; case and ".NNN"
// ignored). A _LOD3 anywhere is the game-engine order (with _LOD0 on High when a _LOD0 is there too). Else a
// _LOD0 is SL standard when the bare base name is in the set (chair beside chair_LOD0) or the _LOD0 is not the
// picked file; a picked _LOD0 with no bare base is the game-engine order with _LOD0 on High. Only _LOD1/_LOD2,
// or no level names, is unsure: When unsure decides.
inline Detected detect(const std::string& picked_stem, const std::vector<std::string>& others, Order when_unsure)
{
    Detected d;
    bool has0 = false, has3 = false, middle = false;
    std::vector<std::string> bases;      // lower-case bases of the names with a level token
    std::vector<std::string> plain;      // lower-case names without one
    auto see = [&](const std::string& name)
    {
        std::string spelling;
        const int token = detail::lodToken(name, &spelling);
        if (token < 0)
        {
            if (!name.empty())
            {
                plain.push_back(detail::lowerCopy(detail::withoutNumber(name)));
            }
            return token;
        }
        if (d.lod.empty())
        {
            d.lod = spelling;
        }
        bases.push_back(detail::lowerCopy(baseOf(name)));
        if (token == 0) has0 = true;
        if (token == 3) has3 = true;
        if (token == 1 || token == 2) middle = true;
        return token;
    };
    const bool picked0 = see(picked_stem) == 0;
    for (const std::string& other : others)
    {
        see(other);
    }
    bool bare = false;
    for (const std::string& name : plain)
    {
        for (const std::string& base : bases)
        {
            bare = bare || name == base;
        }
    }
    d.found = !bases.empty();
    d.sure = true;
    if (has3)
    {
        d.order = has0 ? Order::GameEngineLod0 : Order::GameEngine;
    }
    else if (has0)
    {
        d.order = picked0 && !bare ? Order::GameEngineLod0 : Order::SlStandard;
    }
    else
    {
        d.order = when_unsure;
        d.sure = false;
        d.found = middle;
    }
    return d;
}

// The suffixes a load uses. Any naming other than Automatic is fixed.
inline Suffixes resolve(Naming naming, Order when_unsure, const Suffixes& custom, const std::string& picked_stem,
                        const std::vector<std::string>& others, Detected* out = nullptr)
{
    Detected d;
    if (naming == Naming::Automatic)
    {
        d = detect(picked_stem, others, when_unsure);
    }
    else
    {
        d.order = detail::orderOf(naming);
        d.found = true;
        d.sure = true;
    }
    if (out)
    {
        *out = d;
    }
    return suffixes(d.order, custom, d.lod.empty() ? "LOD" : d.lod);
}

// Where a label's level suffix starts (".NNN" after it ignored; compared case-sensitively, as the loaders'
// LLModelLoader::getSuffixPosition does), else npos.
inline size_t suffixAt(const std::string& label, const Suffixes& sfx)
{
    size_t end = label.size();
    const size_t dot = label.find_last_of('.');
    if (dot != std::string::npos && dot + 1 < label.size()
        && label.find_first_not_of("0123456789", dot + 1) == std::string::npos)
    {
        end = dot;
    }
    size_t at = std::string::npos;
    for (const std::string& s : sfx)
    {
        if (!s.empty() && end >= s.size() && label.compare(end - s.size(), s.size(), s) == 0 && end - s.size() < at)
        {
            at = end - s.size();
        }
    }
    return at;
}

// After an unsure load read its object names as written: a label's base under the resolved suffixes, as the
// loader would have named it (the level suffix dropped, a split model's letter kept after the base).
inline std::string labelBase(const std::string& label, int submodel, const Suffixes& sfx)
{
    std::string core = label;
    std::string letter;
    if (submodel > 0 && core.size() > 1)
    {
        letter = core.substr(core.size() - 1);
        core.erase(core.size() - 1);
    }
    const size_t at = suffixAt(core, sfx);
    return (at == std::string::npos ? core : core.substr(0, at)) + letter;
}

// A model's key in a list of files: its base name, lower case ("Table_LOD3.002" -> "table").
inline std::string modelKey(const std::string& stem)
{
    return detail::lowerCopy(baseOf(stem));
}

// The bulk uploader: each model's suffixes, by modelKey, read from that model's own files (the stems sharing its
// key; no file is the picked one). A fixed naming gives every model the same.
inline std::map<std::string, Suffixes> ordersByModel(Naming naming, Order when_unsure, const Suffixes& custom,
                                                     const std::vector<std::string>& stems)
{
    std::map<std::string, std::vector<std::string>> models;
    for (const std::string& stem : stems)
    {
        models[modelKey(stem)].push_back(stem);
    }
    std::map<std::string, Suffixes> out;
    for (const auto& model : models)
    {
        out[model.first] = resolve(naming, when_unsure, custom, "", model.second);
    }
    return out;
}

struct Tried
{
    int level = -1;     // 0 lowest .. 3 high, 4 physics, -1 none
    Order order = Order::SlStandard;
    bool sure = true;
};

// Settings' Try a name: the level a name reads as. Under Automatic the name counts as one beside the picked
// file. A name matches a level when it ends with its suffix (".NNN" ignored, case ignored); a name with no
// suffix is High when High's suffix is "".
inline Tried tryName(const std::string& name, Naming naming, Order when_unsure, const Suffixes& custom)
{
    Tried t;
    if (naming == Naming::Automatic)
    {
        const Detected d = detect("", {name}, when_unsure);
        t.order = d.order;
        t.sure = !d.found || d.sure;
    }
    else
    {
        t.order = detail::orderOf(naming);
    }
    const Suffixes sfx = suffixes(t.order, custom);
    const std::string n = detail::lowerCopy(detail::withoutNumber(name));
    size_t best = 0;
    for (int level = 0; level < (int)sfx.size(); ++level)
    {
        const std::string s = detail::lowerCopy(sfx[level]);
        if (!s.empty() && n.size() > s.size() && s.size() > best
            && n.compare(n.size() - s.size(), s.size(), s) == 0)
        {
            t.level = level;
            best = s.size();
        }
    }
    if (t.level < 0 && sfx[3].empty() && !n.empty())
    {
        t.level = 3;
    }
    return t;
}

// Try a name's words, as strings.xml keys: the level, the order, and the caption's form ("[LEVEL], [ORDER]",
// with "(unsure)" when Automatic could not be sure). A name matching no level is UploadLodNone.
struct TryKeys
{
    std::string level, order, format;
};

inline TryKeys tryKeys(const Tried& t)
{
    static const char* const levels[] = {"UploadLodLowest", "UploadLodLow", "UploadLodMedium", "UploadLodHigh",
                                         "UploadLodPhysics"};
    TryKeys k;
    k.level = t.level >= 0 && t.level < 5 ? levels[t.level] : "UploadLodNone";
    switch (t.order)
    {
    case Order::GameEngine: k.order = "UploadOrderGame"; break;
    case Order::GameEngineLod0: k.order = "UploadOrderGameLod0"; break;
    case Order::Words: k.order = "UploadOrderWords"; break;
    case Order::Custom: k.order = "UploadOrderCustom"; break;
    case Order::SlStandard: k.order = "UploadOrderSl"; break;
    }
    k.format = t.sure ? "UploadLodTry" : "UploadLodTryUnsure";
    return k;
}

// The naming classic's saved suffixes become, once: Automatic for the SL-standard levels, the preset whose four
// level suffixes match, else Custom. Physics is not compared.
inline Naming migrate(const Suffixes& custom)
{
    auto matches = [&custom](Order order)
    {
        const std::array<std::string, 4> levels = detail::presetLevels(order);
        for (size_t i = 0; i < levels.size(); ++i)
        {
            if (custom[i] != levels[i])
            {
                return false;
            }
        }
        return true;
    };
    if (matches(Order::SlStandard)) return Naming::Automatic;
    if (matches(Order::GameEngine)) return Naming::GameEngine;
    if (matches(Order::GameEngineLod0)) return Naming::GameEngineLod0;
    if (matches(Order::Words)) return Naming::Words;
    return Naming::Custom;
}
} // namespace ssuploadnames

#endif // SS_UPLOADNAMES_H
