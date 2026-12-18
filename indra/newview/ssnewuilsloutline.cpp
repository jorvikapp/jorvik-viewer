// #703 The outline (board 29, decision 28). See ssnewuilsloutline.h.
#include "ssnewuilsloutline.h"
#include "ssnewuilslassist.h"

namespace sslsl
{
namespace
{
bool inBody(const Range& r, ssedit::Pos p) { return !(p < r.a) && !(r.b < p); }

char foldAscii(char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; }

bool nameHas(const std::string& name, std::string_view q)
{
    if (q.size() > name.size()) return false;
    for (size_t i = 0; i + q.size() <= name.size(); ++i)
    {
        size_t k = 0;
        while (k < q.size() && foldAscii(name[i + k]) == foldAscii(q[k]))
            ++k;
        if (k == q.size()) return true;
    }
    return false;
}

OutlineRow outlineRow(OutlineRow::Kind kind, const OutlineItem& it, std::string in)
{
    OutlineRow r;
    r.kind = kind;
    r.name = it.name;
    r.type = typeWord(it.type);
    r.in   = std::move(in);
    r.line = it.decl.a.line;
    r.at   = it.decl.a;
    return r;
}
} // namespace

std::vector<std::string> pathAt(const std::vector<OutlineItem>& items, ssedit::Pos p)
{
    for (const OutlineItem& it : items)
    {
        if ((it.kind != SymKind::Function && it.kind != SymKind::State) || !inBody(it.body, p)) continue;
        std::vector<std::string> path{ it.name };
        for (const OutlineItem& h : it.children)
            if (inBody(h.body, p))
            {
                path.push_back(h.name);
                break;
            }
        return path;
    }
    return {};
}

std::vector<OutlineRow> outlineRows(const std::vector<OutlineItem>& items, std::string_view query)
{
    using K = OutlineRow::Kind;
    std::vector<OutlineRow> out;
    const struct
    {
        SymKind kind;
        K       heading, each;
    } sections[] = { { SymKind::Global, K::Globals, K::Global }, { SymKind::Function, K::Functions, K::Function }, { SymKind::State, K::States, K::State } };
    for (const auto& sec : sections)
    {
        std::vector<OutlineRow> rows;
        for (const OutlineItem& it : items)
        {
            if (it.kind != sec.kind) continue;
            if (query.empty() || nameHas(it.name, query)) rows.push_back(outlineRow(sec.each, it, std::string()));
            for (const OutlineItem& h : it.children)
                if (query.empty() || nameHas(h.name, query)) rows.push_back(outlineRow(K::Event, h, it.name));
        }
        if (rows.empty()) continue;
        if (query.empty())
        {
            OutlineRow head;
            head.kind = sec.heading;
            out.push_back(std::move(head));
        }
        out.insert(out.end(), rows.begin(), rows.end());
    }
    return out;
}
} // namespace sslsl
