// #703 The script window's help with the script's own names (board 29). See ssnewuilslassist.h.
#include "ssnewuilslassist.h"

#include <algorithm>

namespace sslsl
{
const char* typeWord(Type t)
{
    switch (t)
    {
        case Type::Integer: return "integer";
        case Type::Float: return "float";
        case Type::String: return "string";
        case Type::Key: return "key";
        case Type::Vector: return "vector";
        case Type::Rotation: return "rotation";
        case Type::List: return "list";
        default: return "";
    }
}

namespace
{
std::string params(const Symbol& s)
{
    std::string out = "(";
    for (size_t i = 0; i < s.params.size(); ++i)
    {
        if (i) out += ", ";
        out += typeWord(s.params[i]);
        if (i < s.paramNames.size()) out += (*typeWord(s.params[i]) ? " " : "") + s.paramNames[i];
    }
    return out + ")";
}
bool callable(const Symbol& s)
{
    return s.kind == SymKind::Function || s.kind == SymKind::Handler ||
           (s.kind == SymKind::Builtin && s.builtin && s.builtin->kind != Builtin::Kind::Constant);
}
} // namespace

std::string signature(const Symbol& s)
{
    const std::string type = typeWord(s.type);
    if (callable(s)) return (type.empty() ? std::string() : type + " ") + s.name + params(s);
    return type.empty() ? s.name : type + " " + s.name;
}

std::vector<NameRow> ownCompletions(const Model& m, ssedit::Pos at, std::string_view prefix, size_t most)
{
    std::vector<NameRow> out;
    const auto& S = m.symbols();
    auto group = [](SymKind k) {
        switch (k)
        {
            case SymKind::Param:
            case SymKind::Local: return 0;
            case SymKind::Global: return 1;
            case SymKind::Function: return 2;
            case SymKind::State: return 3;
            default: return -1;
        }
    };
    for (int i : m.visibleAt(at))
    {
        const Symbol& s = S[size_t(i)];
        if (group(s.kind) < 0 || s.name.compare(0, prefix.size(), prefix) != 0) continue;
        NameRow r;
        r.symbol = i;
        r.name   = s.name;
        r.kind   = s.kind;
        r.type   = s.type;
        r.line   = s.decl.a.line;
        if (s.kind == SymKind::Function) r.params = params(s);
        out.push_back(std::move(r));
    }
    std::stable_sort(out.begin(), out.end(), [&](const NameRow& a, const NameRow& b) { return group(a.kind) < group(b.kind); });
    if (out.size() > most) out.resize(most);
    return out;
}

namespace
{
bool identStart(char32_t c) { return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c == U'_'; }
bool identPart(char32_t c) { return identStart(c) || (c >= U'0' && c <= U'9'); }
} // namespace

bool callBefore(const std::vector<std::u32string>& lines, ssedit::Pos p, CallHere& out)
{
    if (lines.empty()) return false;
    p.line = std::min(p.line, lines.size() - 1);
    struct Open
    {
        char32_t    c;       // ( [ { or < (a vector)
        std::string name;    // a call's
        ssedit::Pos nameAt;
        int         commas = 0;
    };
    std::vector<Open> stack;
    enum class Last : uint8_t { Start, Value, Word } last = Last::Start; // Start: an expression may start here
    std::u32string word;      // the last word (a call's name when '(' follows it)
    ssedit::Pos    wordAt;
    bool           inBlock = false, inString = false;
    for (size_t ln = p.line > 50 ? p.line - 50 : 0; ln <= p.line; ++ln)
    {
        const std::u32string& l = lines[ln];
        const size_t          end = ln == p.line ? std::min(p.col, l.size()) : l.size();
        if (!inBlock && !inString) last = Last::Start; // (a line's start: an expression may start there)
        for (size_t i = 0; i < end; ++i)
        {
            const char32_t c = l[i];
            if (inBlock)
            {
                if (c == U'*' && i + 1 < l.size() && l[i + 1] == U'/') { inBlock = false; ++i; }
                continue;
            }
            if (inString)
            {
                if (c == U'\\') ++i;
                else if (c == U'"') { inString = false; last = Last::Value; }
                continue;
            }
            if (c == U'/' && i + 1 < l.size() && l[i + 1] == U'/') break;
            if (c == U'/' && i + 1 < l.size() && l[i + 1] == U'*') { inBlock = true; ++i; continue; }
            if (c == U'"') { inString = true; continue; }
            if (c == U' ' || c == U'\t') continue;
            if (identStart(c))
            {
                size_t e = i;
                while (e < l.size() && identPart(l[e]))
                    ++e;
                word   = l.substr(i, e - i);
                wordAt = ssedit::Pos{ ln, i };
                last   = word == U"return" ? Last::Start : Last::Word;
                i      = e - 1;
                continue;
            }
            if (c >= U'0' && c <= U'9')
            {
                while (i + 1 < end && (identPart(l[i + 1]) || l[i + 1] == U'.'))
                    ++i;
                last = Last::Value;
                continue;
            }
            const bool named = last == Last::Word && word != U"if" && word != U"while" && word != U"for" && word != U"return";
            switch (c)
            {
                case U'(':
                    stack.push_back(Open{ c, named ? ssedit::toUtf8(word) : std::string(), wordAt, 0 });
                    last = Last::Start;
                    continue;
                case U'[':
                case U'{':
                    stack.push_back(Open{ c, std::string(), ssedit::Pos{}, 0 });
                    last = Last::Start;
                    continue;
                case U'<':
                    if (last == Last::Start && !(i + 1 < l.size() && (l[i + 1] == U'<' || l[i + 1] == U'=')))
                    {
                        stack.push_back(Open{ c, std::string(), ssedit::Pos{}, 0 });
                        continue;
                    }
                    break;
                case U'>':
                    if (!stack.empty() && stack.back().c == U'<' && last != Last::Start)
                    {
                        stack.pop_back();
                        last = Last::Value;
                        continue;
                    }
                    break;
                case U')':
                case U']':
                case U'}':
                {
                    const char32_t want = c == U')' ? U'(' : c == U']' ? U'[' : U'{';
                    while (!stack.empty() && stack.back().c != want && stack.back().c != U'{')
                        stack.pop_back();
                    if (!stack.empty() && stack.back().c == want) stack.pop_back();
                    last = c == U'}' ? Last::Start : Last::Value;
                    continue;
                }
                case U',':
                    if (!stack.empty()) ++stack.back().commas;
                    last = Last::Start;
                    continue;
                default: break;
            }
            last = Last::Start; // an operator, '=', ';' ...: an expression may start after it
        }
    }
    for (size_t k = stack.size(); k-- > 0;)
    {
        const Open& o = stack[k];
        if (o.c == U'{') return false; // (a block: the calls outside it are not this place's)
        if (o.c != U'(' || o.name.empty()) continue;
        out.name   = o.name;
        out.arg    = o.commas;
        out.nameAt = o.nameAt;
        return true;
    }
    return false;
}

SigParts signatureParts(Type ret, std::string_view name, const std::vector<Type>& params, const std::vector<std::string>& names, int arg)
{
    std::vector<std::string> parts;
    for (size_t i = 0; i < params.size(); ++i)
    {
        std::string w = typeWord(params[i]);
        if (i < names.size()) w += (w.empty() ? "" : " ") + names[i];
        parts.push_back(std::move(w));
    }
    auto join = [&](size_t a, size_t b) {
        std::string s;
        for (size_t i = a; i < b; ++i)
            s += (i > a ? ", " : "") + parts[i];
        return s;
    };
    SigParts s;
    const std::string type = typeWord(ret);
    s.before = (type.empty() ? std::string() : type + " ") + std::string(name) + "(";
    const size_t n = parts.size();
    if (arg < 0 || size_t(arg) >= n)
    {
        s.before += join(0, n);
        s.after = ")";
        return s;
    }
    s.before += join(0, size_t(arg)) + (arg > 0 ? ", " : "");
    s.arg   = parts[size_t(arg)];
    s.after = (size_t(arg) + 1 < n ? ", " + join(size_t(arg) + 1, n) : std::string()) + ")";
    return s;
}
} // namespace sslsl
