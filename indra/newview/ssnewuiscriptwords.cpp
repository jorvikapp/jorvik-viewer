// #703 The script editor's words (ssnewuiscriptwords.h): the classic keyword files read as LLKeywords reads them
// (llkeywords.cpp processTokensGroup: the groups constants, controls, events, functions, types, preprocessor; a
// name's "arguments", "return", "type", "value", "tooltip", "deprecated", "god-mode").
#include "llviewerprecompiledheaders.h"

#include "ssnewuiscriptwords.h"
#include "ssnewuicodeedit.h"

#include "llsd.h"
#include "llstring.h"
#include "llsyntaxid.h"

#include <algorithm>

namespace sswords
{
namespace
{
sssyntax::Tok tokOf(const std::string& group)
{
    if (group == "constants") return sssyntax::Tok::Constant;
    if (group == "controls") return sssyntax::Tok::Control;
    if (group == "events") return sssyntax::Tok::Event;
    if (group == "functions") return sssyntax::Tok::Function;
    if (group == "types") return sssyntax::Tok::Type;
    if (group == "preprocessor") return sssyntax::Tok::Preproc;
    return sssyntax::Tok::Plain;
}

// LLKeywords::getArguments: "type name, type name"
std::string argsOf(const LLSD& arguments)
{
    std::string out;
    if (!arguments.isArray())
        return out;
    for (LLSD::array_const_iterator a = arguments.beginArray(); a != arguments.endArray(); ++a)
    {
        if (!a->isMap())
            continue;
        for (LLSD::map_const_iterator m = a->beginMap(); m != a->endMap(); ++m)
        {
            if (!out.empty())
                out += ", ";
            out += m->second.get("type").asString() + " " + m->first;
        }
    }
    return out;
}

void build(const LLSD& xml, Set& set)
{
    set.words.clear();
    set.entries.clear();
    if (!xml.isMap())
        return;
    for (LLSD::map_const_iterator g = xml.beginMap(); g != xml.endMap(); ++g)
    {
        const sssyntax::Tok tok = tokOf(g->first);
        if (tok == sssyntax::Tok::Plain || !g->second.isMap())
            continue;
        for (LLSD::map_const_iterator n = g->second.beginMap(); n != g->second.endMap(); ++n)
        {
            Entry e;
            e.name = n->first;
            e.tok  = tok;
            if (n->second.isMap())
            {
                const LLSD& d = n->second;
                e.ret        = d.has("return") ? d["return"].asString() : std::string();
                e.args       = argsOf(d["arguments"]);
                e.tip        = d.has("tooltip") ? d["tooltip"].asString() : std::string();
                e.deprecated = d.has("deprecated") && d["deprecated"].asString() == "true";
                e.god        = d.has("god-mode") && d["god-mode"].asString() == "true";
                e.sleep      = d.has("sleep") && d["sleep"].asReal() > 0.0 ? llformat("%g", d["sleep"].asReal()) : std::string();
                if (tok == sssyntax::Tok::Constant && d.has("type"))
                    e.value = d["type"].asString() + (d.has("value") ? " = " + d["value"].asString() : std::string());
            }
            set.words[ssedit::fromUtf8(e.name)] = tok;
            set.entries.push_back(std::move(e));
        }
    }
    std::sort(set.entries.begin(), set.entries.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
}

struct Store
{
    Set                         lsl, luau;
    bool                        lslBuilt = false, luauBuilt = false;
    uint64_t                    version  = 1;
    boost::signals2::connection changed;
};
Store& store()
{
    static Store s;
    return s;
}
} // namespace

std::string tooltip(const Entry& e)
{
    std::string t;
    switch (e.tok)
    {
        case sssyntax::Tok::Constant: t = e.name + (e.value.empty() ? std::string() : ": " + e.value); break;
        case sssyntax::Tok::Event: t = e.name + "(" + e.args + ")"; break;
        case sssyntax::Tok::Function:
            t = (e.ret.empty() ? std::string() : e.ret + " ") + e.name + "(" + e.args + ");";
            if (!e.sleep.empty())
                t += "\nSleep: " + e.sleep;
            break;
        default: break;
    }
    if (!e.tip.empty())
        t += (t.empty() ? "" : "\n") + e.tip;
    return t;
}

std::string firstLine(const std::string& tip)
{
    const size_t nl = tip.find('\n');
    return nl == std::string::npos ? tip : tip.substr(0, nl);
}

const Entry* Set::find(const std::string& name) const
{
    auto it = std::lower_bound(entries.begin(), entries.end(), name, [](const Entry& e, const std::string& n) { return e.name < n; });
    return it != entries.end() && it->name == name ? &*it : nullptr;
}

std::vector<const Entry*> Set::starting(const std::string& prefix, size_t most) const
{
    std::vector<const Entry*> out;
    if (prefix.empty())
        return out;
    auto it = std::lower_bound(entries.begin(), entries.end(), prefix, [](const Entry& e, const std::string& n) { return e.name < n; });
    for (; it != entries.end() && it->name.compare(0, prefix.size(), prefix) == 0; ++it)
        if (!it->god)
            out.push_back(&*it);
    std::stable_sort(out.begin(), out.end(), [](const Entry* a, const Entry* b)
                     {
                         auto rank = [](const Entry* e) { return e->deprecated ? 2 : (e->tok == sssyntax::Tok::Function || e->tok == sssyntax::Tok::Constant) ? 0 : 1; };
                         return rank(a) < rank(b);
                     });
    if (out.size() > most)
        out.resize(most);
    return out;
}

const Set& words(sssyntax::Lang lang)
{
    Store& s = store();
    if (!s.changed.connected())
        s.changed = LLSyntaxIdLSL::getInstance()->addSyntaxIDCallback([]()
                                                                       {
                                                                           store().lslBuilt = false;
                                                                           ++store().version;
                                                                       });
    if (lang == sssyntax::Lang::Luau)
    {
        if (!s.luauBuilt)
        {
            LLSyntaxLua::getInstance()->initialize();
            build(LLSyntaxLua::getInstance()->getKeywordsXML(), s.luau);
            s.luauBuilt = true;
        }
        return s.luau;
    }
    if (!s.lslBuilt)
    {
        LLSyntaxIdLSL::getInstance()->initialize();
        build(LLSyntaxIdLSL::getInstance()->getKeywordsXML(), s.lsl);
        s.lslBuilt = true; // (built again when the region's file is in: its signal above)
    }
    return s.lsl;
}

uint64_t version() { return store().version; }
} // namespace sswords
