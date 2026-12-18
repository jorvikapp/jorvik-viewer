// #703 The LSL model's built-in names from the script editor's words. See ssnewuilslwords.h.
#include "llviewerprecompiledheaders.h"
#include "ssnewuilslwords.h"

#include "llsyntaxid.h"
#include "lltrans.h"
#include "llviewernetwork.h"

namespace sslsl
{
namespace
{
std::string trim(const std::string& s)
{
    const size_t a = s.find_first_not_of(" \t");
    if (a == std::string::npos)
        return std::string();
    return s.substr(a, s.find_last_not_of(" \t") - a + 1);
}
} // namespace

Builtins builtinsOf(const sswords::Set& words)
{
    Builtins out;
    for (const sswords::Entry& e : words.entries)
    {
        Builtin b;
        if (e.tok == sssyntax::Tok::Function)
            b.kind = Builtin::Kind::Function;
        else if (e.tok == sssyntax::Tok::Event)
            b.kind = Builtin::Kind::Event;
        else if (e.tok == sssyntax::Tok::Constant)
            b.kind = Builtin::Kind::Constant;
        else
            continue;
        if (b.kind == Builtin::Kind::Constant)
            b.ret = typeOf(std::string_view(trim(e.value.substr(0, e.value.find('=')))));
        else
        {
            b.ret = typeOf(std::string_view(e.ret));
            // "integer channel, string name"
            size_t at = 0;
            while (at < e.args.size())
            {
                size_t comma = e.args.find(',', at);
                if (comma == std::string::npos)
                    comma = e.args.size();
                const std::string arg = trim(e.args.substr(at, comma - at));
                at = comma + 1;
                if (arg.empty())
                    continue;
                const size_t space = arg.find(' ');
                b.params.push_back(typeOf(std::string_view(arg.substr(0, space))));
                b.paramNames.push_back(space == std::string::npos ? std::string() : trim(arg.substr(space + 1)));
            }
        }
        out.add(e.name, std::move(b));
    }
    return out;
}

const Builtins& lslBuiltins()
{
    static Builtins built;
    static uint64_t version = 0;
    if (version != sswords::version() || built.empty())
    {
        built   = builtinsOf(sswords::words(sssyntax::Lang::LSL));
        version = sswords::version();
    }
    // a name is marked unknown only against the region's own list: the default file can lag the grid, and OpenSim
    // regions have their own functions
    built.setComplete(LLSyntaxIdLSL::getInstance()->hasRegionKeywords() && !LLGridManager::getInstance()->isOpenSimGrid());
    return built;
}

namespace
{
std::string word(const char* name) { return LLTrans::getString(name); }

// What the check expected, in words: a phrase's own string, a token quoted (";", "while").
std::string whatWords(const std::string& what)
{
    static const std::pair<const char*, const char*> phrases[] = {
        { "an expression", "NewUILslWhatExpression" }, { "a statement", "NewUILslWhatStatement" },
        { "a declaration or a state", "NewUILslWhatDeclaration" }, { "a state", "NewUILslWhatState" },
        { "a state name", "NewUILslWhatStateName" }, { "an event", "NewUILslWhatEvent" },
        { "a type", "NewUILslWhatType" }, { "a name", "NewUILslWhatName" }, { "a label", "NewUILslWhatLabel" },
        { "a member", "NewUILslWhatMember" }, { "default", "NewUILslWhatDefault" } };
    for (const auto& p : phrases)
        if (what == p.first)
            return word(p.second);
    return "\"" + what + "\"";
}
} // namespace

// A check's problem in words (strings.xml NewUILsl*; moved from the script window, the Upload window says them too).
std::string lslProblemWords(const Problem& p)
{
    LLStringUtil::format_map_t args;
    auto arg = [&p](size_t i) { return i < p.args.size() ? p.args[i] : std::string(); };
    args["[NAME]"] = arg(0);
    switch (p.msg)
    {
        case Msg::Expected:
            args["[WHAT]"] = whatWords(arg(0));
            return LLTrans::getString("NewUILslExpected", args);
        case Msg::TooDeep: return word("NewUILslTooDeep");
        case Msg::UnknownName: return LLTrans::getString("NewUILslUnknownName", args);
        case Msg::UnknownFunction: return LLTrans::getString("NewUILslUnknownFunction", args);
        case Msg::UnknownState: return LLTrans::getString("NewUILslUnknownState", args);
        case Msg::UnknownLabel: return LLTrans::getString("NewUILslUnknownLabel", args);
        case Msg::UnknownEvent: return LLTrans::getString("NewUILslUnknownEvent", args);
        case Msg::Duplicate: return LLTrans::getString("NewUILslDuplicate", args);
        case Msg::ArgCount:
            args["[WANT]"] = arg(1);
            args["[GOT]"]  = arg(2);
            return LLTrans::getString(arg(1) == "0" ? "NewUILslArgCount0" : arg(1) == "1" ? "NewUILslArgCount1" : "NewUILslArgCount", args);
        case Msg::EventParams:
            args["[SIG]"] = arg(1);
            return LLTrans::getString(arg(1).empty() ? "NewUILslEventParams0" : "NewUILslEventParams", args);
        case Msg::DuplicateEvent: return LLTrans::getString("NewUILslDuplicateEvent", args);
        case Msg::ReturnValue: return word("NewUILslReturnValue");
        case Msg::ReturnNoValue: return word("NewUILslReturnNoValue");
        case Msg::NoDefault: return word("NewUILslNoDefault");
        case Msg::Unclosed: return word(arg(0) == "comment" ? "NewUILslUnclosedComment" : "NewUILslUnclosedString");
        case Msg::WrongType:
            args["[WANT]"] = arg(0);
            args["[GOT]"]  = arg(1);
            return LLTrans::getString("NewUILslWrongType", args);
        case Msg::ArgType:
            args["[N]"]    = arg(1);
            args["[WANT]"] = arg(2);
            args["[GOT]"]  = arg(3);
            return LLTrans::getString("NewUILslArgType", args);
        case Msg::NoValue: return LLTrans::getString("NewUILslNoValue", args);
        case Msg::Operands:
            args["[OP]"]    = arg(0);
            args["[LEFT]"]  = arg(1);
            args["[RIGHT]"] = arg(2);
            return LLTrans::getString("NewUILslOperands", args);
    }
    return std::string();
}
} // namespace sslsl
