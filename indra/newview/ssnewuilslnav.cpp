// #703 The script window's moving around its names (board 29). See ssnewuilslnav.h.
#include "ssnewuilslnav.h"

#include <algorithm>

namespace sslsl
{
Target definitionAt(const Model& m, ssedit::Pos p, Range& decl, std::string& builtin)
{
    const int s = m.symbolAt(p);
    if (s < 0) return Target::None;
    const Symbol& y = m.symbols()[size_t(s)];
    if (y.kind == SymKind::Builtin || y.kind == SymKind::Handler)
    {
        builtin = y.name;
        return Target::Builtin;
    }
    if (y.decl.empty()) return Target::None;
    decl = y.decl;
    return Target::Declared;
}

std::vector<Range> followable(const Model& m, size_t line)
{
    std::vector<Range> out;
    for (const Symbol& y : m.symbols())
    {
        if (y.kind == SymKind::Builtin || y.kind == SymKind::Handler || y.decl.empty()) continue;
        for (const Range& u : y.uses)
            if (u.a.line == line && !u.empty()) out.push_back(u);
    }
    std::sort(out.begin(), out.end(), [](const Range& a, const Range& b) { return a.a < b.a; });
    return out;
}

bool usesOf(const Model& m, ssedit::Pos p, std::vector<Range>& out, int& on)
{
    out.clear();
    on = -1;
    const int s = m.symbolAt(p);
    if (s < 0) return false;
    const Symbol& y = m.symbols()[size_t(s)];
    if (y.kind == SymKind::Builtin || y.kind == SymKind::Handler || y.decl.empty()) return false;
    out.push_back(y.decl);
    for (const Range& u : y.uses)
        if (!u.empty()) out.push_back(u);
    if (out.size() < 2)
    {
        out.clear();
        return false;
    }
    std::sort(out.begin(), out.end(), [](const Range& a, const Range& b) { return a.a < b.a; });
    out.erase(std::unique(out.begin(), out.end()), out.end());
    for (size_t i = 0; i < out.size(); ++i)
        if (out[i].a <= p && p <= out[i].b && on < 0) on = int(i);
    return true;
}

int renameTarget(const Model& m, ssedit::Pos p, Refusal& why)
{
    why = Refusal::None;
    const int s = m.symbolAt(p);
    if (s < 0) return -1;
    const Symbol& y = m.symbols()[size_t(s)];
    if (y.kind == SymKind::Builtin || y.kind == SymKind::Handler || (y.kind == SymKind::State && y.name == "default") || y.decl.empty())
    {
        why = Refusal::Language;
        return -1;
    }
    return s;
}

bool isKeyword(std::u32string_view w)
{
    static const char32_t* const words[] = { U"integer", U"float", U"string", U"key", U"vector", U"rotation", U"quaternion",
                                             U"list", U"if", U"else", U"for", U"do", U"while", U"jump", U"return", U"state",
                                             U"default", U"print" };
    for (const char32_t* k : words)
        if (w == k) return true;
    return false;
}

std::vector<Range> renameRanges(const Model& m, int s)
{
    std::vector<Range> out;
    if (s < 0 || size_t(s) >= m.symbols().size()) return out;
    const Symbol& y = m.symbols()[size_t(s)];
    if (!y.decl.empty()) out.push_back(y.decl);
    for (const Range& u : y.uses)
        if (!u.empty()) out.push_back(u);
    std::sort(out.begin(), out.end(), [](const Range& a, const Range& b) { return a.a < b.a; });
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

Refusal renameCheck(const Model& m, const Builtins& b, int s, std::u32string_view name)
{
    if (name.empty()) return Refusal::Empty;
    auto start = [](char32_t c) { return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || c == U'_'; };
    if (!start(name[0])) return Refusal::NotAName;
    for (char32_t c : name)
        if (!start(c) && !(c >= U'0' && c <= U'9')) return Refusal::NotAName;
    if (isKeyword(name)) return Refusal::Keyword;
    if (b.find(name)) return Refusal::LanguageName;
    const auto& S = m.symbols();
    if (s < 0 || size_t(s) >= S.size()) return Refusal::None;
    const std::string utf8 = ssedit::toUtf8(std::u32string(name));
    if (utf8 == S[size_t(s)].name) return Refusal::None;
    auto reaches = [&](ssedit::Pos at, auto pred) {
        for (int i : m.visibleAt(at))
            if (pred(i)) return true;
        return false;
    };
    // a name of that spelling in reach where s is declared or used
    for (const Range& r : renameRanges(m, s))
        if (reaches(r.a, [&](int i) { return i != s && S[size_t(i)].name == utf8; })) return Refusal::Taken;
    // a use of one where s is in reach (it would be caught by the new name)
    for (size_t t = 0; t < S.size(); ++t)
    {
        if (S[t].name != utf8 || int(t) == s || S[t].kind == SymKind::Builtin) continue;
        for (const Range& r : renameRanges(m, int(t)))
            if (reaches(r.a, [&](int i) { return i == s; })) return Refusal::Taken;
    }
    return Refusal::None;
}

void History::jumped(ssedit::Pos from)
{
    mBack.push_back(from);
    mForward.clear();
    if (mBack.size() > kMost) mBack.erase(mBack.begin(), mBack.begin() + std::ptrdiff_t(mBack.size() - kMost));
}

bool History::back(ssedit::Pos current, ssedit::Pos& to)
{
    if (mBack.empty()) return false;
    to = mBack.back();
    mBack.pop_back();
    mForward.push_back(current);
    return true;
}

bool History::forward(ssedit::Pos current, ssedit::Pos& to)
{
    if (mForward.empty()) return false;
    to = mForward.back();
    mForward.pop_back();
    mBack.push_back(current);
    return true;
}
} // namespace sslsl
