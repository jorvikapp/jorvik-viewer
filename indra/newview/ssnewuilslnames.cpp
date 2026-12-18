// #703 The LSL model's names (checks while typing): scopes, symbols and their uses, and the structure rules. See
// ssnewuilsl.h.
//
// Checked, because every server compiler rejects it: a name, function, state, label or event that does not exist; a
// name declared twice in one scope (two globals, two functions, two states, two locals in one block, two parameters);
// the wrong number of arguments; an event's parameters not the keyword file's (count and types); one event twice in a
// state; a value returned from an event or a function without a type, none from a function with one; no default state.
// Not checked (unsure; types are ssnewuilsltypes.cpp's): constant global initializers, a state change inside a
// function, every path returning, a local sharing a parameter's or an outer block's name, a variable sharing a
// function's name, a name shadowing a built-in.
#include "ssnewuilsl.h"
#include "ssnewuilslparse.h"

#include <unordered_set>

#include <algorithm>
#include <unordered_map>

namespace sslsl
{
const Builtin* Builtins::find(std::u32string_view name) const
{
    std::string s;
    s.reserve(name.size());
    for (char32_t c : name)
    {
        if (c > 0x7f) return nullptr; // the language's names are ASCII
        s += (char)c;
    }
    auto it = mNames.find(s);
    return it == mNames.end() ? nullptr : &it->second;
}

namespace
{
const char* typeName(Type t)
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
        case Type::Void: return "void";
        default: return "?";
    }
}
} // namespace

class ModelBuilder
{
public:
    ModelBuilder(const Tree& tree, const Builtins& builtins, Model& model)
        : nodeSymbol(tree.nodes.size(), -1), t(tree), b(builtins), m(model) {}

    void run()
    {
        m.mScopes.push_back(Scope{ -1, t.nodes[t.root].range, {} });
        vars.emplace_back();
        const Node& root = t.nodes[t.root];
        // the script's own functions, globals and states first: they are visible everywhere
        for (int id : root.kids)
        {
            const Node& n = t.nodes[id];
            if (n.kind == N::Function) declareTop(functions, id, SymKind::Function);
            else if (n.kind == N::State) declareTop(states, id, SymKind::State);
        }
        for (int id : root.kids)
            if (t.nodes[id].kind == N::Global) declareTop(globals, id, SymKind::Global);
        if (!states.count(U"default")) problem(Range{}, Msg::NoDefault, {});
        for (int id : root.kids)
        {
            const Node& n = t.nodes[id];
            if (n.kind == N::Global)
            {
                for (int k : n.kids)
                    walk(k, 0);
            }
            else if (n.kind == N::Function)
                handler(id, 0, n.broken ? Type::Unknown : n.type, false);
            else if (n.kind == N::State)
                state(id);
        }
    }

    std::vector<Problem> found;
    std::vector<int>     nodeSymbol; // the symbol each Name / Call node resolved to (-1 none): the type check's

private:
    const Tree&     t;
    const Builtins& b;
    Model&          m;
    using Names = std::unordered_map<std::u32string, int>;
    Names              functions, globals, states, builtinSyms;
    std::vector<Names> vars;   // each scope's variables (scope 0: none, the globals are apart)
    Names              labels; // the current function's or handler's
    std::unordered_set<int> brokenFunctions; // their headers had a mistake: their calls are not counted
    Type               returns = Type::Void;
    bool               inEvent = false;

    void problem(Range at, Msg msg, std::vector<std::string> args) { found.push_back(Problem{ at, msg, std::move(args) }); }

    int newScope(int parent, Range extent)
    {
        m.mScopes.push_back(Scope{ parent, extent, {} });
        vars.emplace_back();
        return (int)m.mScopes.size() - 1;
    }

    int symbol(SymKind kind, const Node& n, int scope)
    {
        Symbol s;
        s.kind = kind;
        s.name = ssedit::toUtf8(n.text);
        s.type = n.type;
        s.decl = n.nameAt;
        s.scope = scope;
        if (kind == SymKind::Function || kind == SymKind::State || kind == SymKind::Handler) s.body = n.range;
        m.mSymbols.push_back(std::move(s));
        int id = (int)m.mSymbols.size() - 1;
        m.mScopes[scope].symbols.push_back(id);
        return id;
    }

    void declareTop(Names& in, int nodeId, SymKind kind)
    {
        const Node& n = t.nodes[nodeId];
        if (n.text.empty()) return;
        int id = symbol(kind, n, 0);
        if (kind == SymKind::Function)
            for (int k : n.kids)
                if (t.nodes[k].kind == N::Param)
                {
                    m.mSymbols[id].params.push_back(t.nodes[k].type);
                    m.mSymbols[id].paramNames.push_back(ssedit::toUtf8(t.nodes[k].text));
                }
        auto added = in.emplace(n.text, id);
        if (!added.second)
        {
            problem(n.nameAt, Msg::Duplicate, { m.mSymbols[id].name });
            if (kind == SymKind::Function) brokenFunctions.insert(added.first->second); // which one a call means: unsure
        }
        if (n.broken) brokenFunctions.insert(id);
    }

    void declareVar(int nodeId, SymKind kind, int scope)
    {
        const Node& n = t.nodes[nodeId];
        if (n.text.empty()) return;
        int id = symbol(kind, n, scope);
        if (!vars[scope].emplace(n.text, id).second) problem(n.nameAt, Msg::Duplicate, { m.mSymbols[id].name });
    }

    int builtinSymbol(const std::u32string& name, const Builtin* entry)
    {
        auto it = builtinSyms.find(name);
        if (it != builtinSyms.end()) return it->second;
        Symbol s;
        s.kind = SymKind::Builtin;
        s.name = ssedit::toUtf8(name);
        s.type = entry->ret;
        s.params = entry->params;
        s.paramNames = entry->paramNames;
        s.builtin = entry;
        m.mSymbols.push_back(std::move(s));
        int id = (int)m.mSymbols.size() - 1;
        m.mScopes[0].symbols.push_back(id);
        builtinSyms.emplace(name, id);
        return id;
    }

    // the labels in a body: in its statements only (no expression holds one), with a stack, not recursion
    void collectLabels(int id, int scope)
    {
        std::vector<int> todo{ id };
        while (!todo.empty())
        {
            int x = todo.back();
            todo.pop_back();
            if (x < 0) continue;
            const Node& n = t.nodes[x];
            if (n.kind == N::Label && !n.text.empty())
            {
                int s = symbol(SymKind::Label, n, scope);
                labels.emplace(n.text, s);
            }
            if (n.kind == N::Block || n.kind == N::If || n.kind == N::For || n.kind == N::While || n.kind == N::Do)
                for (size_t k = n.kids.size(); k-- > 0;)
                    todo.push_back(n.kids[k]);
        }
    }

    // a function's or an event's parameters and body
    void handler(int nodeId, int parentScope, Type ret, bool event)
    {
        const Node& n = t.nodes[nodeId];
        int scope = newScope(parentScope, n.range);
        labels.clear();
        returns = ret;
        inEvent = event;
        for (int k : n.kids)
        {
            if (t.nodes[k].kind == N::Param) declareVar(k, SymKind::Param, scope);
            else collectLabels(k, scope);
        }
        for (int k : n.kids)
            if (t.nodes[k].kind != N::Param) walk(k, scope);
    }

    void state(int nodeId)
    {
        const Node& n = t.nodes[nodeId];
        int scope = newScope(0, n.range);
        Names seen;
        for (int e : n.kids)
        {
            const Node& ev = t.nodes[e];
            int sym = symbol(SymKind::Handler, ev, scope);
            for (int k : ev.kids)
                if (t.nodes[k].kind == N::Param)
                {
                    m.mSymbols[sym].params.push_back(t.nodes[k].type);
                    m.mSymbols[sym].paramNames.push_back(ssedit::toUtf8(t.nodes[k].text));
                }
            if (!seen.emplace(ev.text, sym).second)
                problem(ev.nameAt, Msg::DuplicateEvent, { m.mSymbols[sym].name });
            const Builtin* entry = b.find(ev.text);
            if (entry && entry->kind == Builtin::Kind::Event)
            {
                m.mSymbols[sym].builtin = entry;
                if (m.mSymbols[sym].params != entry->params)
                {
                    std::string sig;
                    for (size_t i = 0; i < entry->params.size(); ++i)
                    {
                        if (i) sig += ", ";
                        sig += typeName(entry->params[i]);
                        if (i < entry->paramNames.size()) sig += " " + entry->paramNames[i];
                    }
                    problem(ev.nameAt, Msg::EventParams, { m.mSymbols[sym].name, sig });
                }
            }
            else if (b.complete())
                problem(ev.nameAt, Msg::UnknownEvent, { m.mSymbols[sym].name });
            handler(e, scope, Type::Void, true);
        }
    }

    int lookupVar(const std::u32string& name, int scope) const
    {
        for (int s = scope; s >= 0; s = m.mScopes[s].parent)
        {
            auto it = vars[s].find(name);
            if (it != vars[s].end()) return it->second;
        }
        auto g = globals.find(name);
        return g == globals.end() ? -1 : g->second;
    }

    void use(int sym, Range at) { m.mSymbols[sym].uses.push_back(at); }

    // Long chains (a + b + c ..., a = b = c ..., else if ...) are walked in a loop: the parser does not limit their
    // length, and one frame a link would run out of stack.
    void walk(int id, int scope)
    {
        if (id < 0) return;
        const Node& n = t.nodes[id];
        switch (n.kind)
        {
            case N::Binary:
            {
                std::vector<int> rights;
                int x = id;
                for (; x >= 0 && t.nodes[x].kind == N::Binary && t.nodes[x].kids.size() == 2; x = t.nodes[x].kids[0])
                    rights.push_back(t.nodes[x].kids[1]);
                walk(x, scope);
                for (size_t j = rights.size(); j-- > 0;)
                    walk(rights[j], scope);
                return;
            }
            case N::Assign:
            {
                int x = id;
                for (; x >= 0 && t.nodes[x].kind == N::Assign && t.nodes[x].kids.size() == 2; x = t.nodes[x].kids[1])
                    walk(t.nodes[x].kids[0], scope);
                walk(x, scope);
                return;
            }
            case N::If:
            {
                int x = id;
                while (true)
                {
                    const Node& f = t.nodes[x];
                    for (size_t j = 0; j < f.kids.size() && j < 2; ++j)
                        walk(f.kids[j], scope);
                    int other = f.kids.size() > 2 ? f.kids[2] : -1;
                    if (other < 0 || t.nodes[other].kind != N::If)
                    {
                        walk(other, scope);
                        return;
                    }
                    x = other;
                }
            }
            case N::Block:
            {
                int s = newScope(scope, n.range);
                for (int k : n.kids)
                    walk(k, s);
                return;
            }
            case N::Decl:
                declareVar(id, SymKind::Local, scope);
                break;
            case N::Name:
            {
                int v = lookupVar(n.text, scope);
                if (v >= 0)
                {
                    use(v, n.nameAt);
                    nodeSymbol[id] = v;
                    return;
                }
                const Builtin* entry = b.find(n.text);
                if (entry && entry->kind == Builtin::Kind::Constant)
                {
                    nodeSymbol[id] = builtinSymbol(n.text, entry);
                    use(nodeSymbol[id], n.nameAt);
                    return;
                }
                // a function's name used as a value, or a built-in function: the type check's to say
                if (functions.count(n.text) || entry) return;
                if (b.complete()) problem(n.nameAt, Msg::UnknownName, { ssedit::toUtf8(n.text) });
                return;
            }
            case N::Call:
            {
                call(id);
                break;
            }
            case N::Return:
                if (returns == Type::Unknown) break; // a function whose type is not known
                if (!n.kids.empty() && (inEvent || returns == Type::Void)) problem(n.range, Msg::ReturnValue, {});
                else if (n.kids.empty() && !inEvent && returns != Type::Void) problem(n.range, Msg::ReturnNoValue, {});
                break;
            case N::StateChange:
            {
                auto it = states.find(n.text);
                if (it != states.end()) use(it->second, n.nameAt);
                else if (!n.text.empty()) problem(n.nameAt, Msg::UnknownState, { ssedit::toUtf8(n.text) });
                return;
            }
            case N::Jump:
            {
                auto it = labels.find(n.text);
                if (it != labels.end()) use(it->second, n.nameAt);
                else if (!n.text.empty()) problem(n.nameAt, Msg::UnknownLabel, { ssedit::toUtf8(n.text) });
                return;
            }
            default:
                break;
        }
        for (int k : n.kids)
            walk(k, scope);
    }

    void call(int id)
    {
        const Node& n = t.nodes[id];
        std::string name = ssedit::toUtf8(n.text);
        m.mCalls.push_back(Model::CallSite{ -1, name, n.nameAt, n.inner, n.seps });
        if (n.text == U"print") return; // the compiler's own word, not in the keyword file
        size_t want = 0;
        bool count = !n.broken;
        auto f = functions.find(n.text);
        if (f != functions.end())
        {
            use(f->second, n.nameAt);
            m.mCalls.back().symbol = f->second;
            want = m.mSymbols[f->second].params.size();
            count &= !brokenFunctions.count(f->second);
            if (!brokenFunctions.count(f->second)) nodeSymbol[id] = f->second; // (a broken header: its types unsure)
        }
        else
        {
            const Builtin* entry = b.find(n.text);
            if (entry && entry->kind == Builtin::Kind::Function)
            {
                m.mCalls.back().symbol = builtinSymbol(n.text, entry);
                use(m.mCalls.back().symbol, n.nameAt);
                nodeSymbol[id] = m.mCalls.back().symbol;
                want = entry->params.size();
            }
            else
            {
                // a variable called, or a constant: the type check's to say
                if (!entry && lookupVarAnywhere(n.text) < 0 && b.complete())
                    problem(n.nameAt, Msg::UnknownFunction, { name });
                return;
            }
        }
        if (count && n.kids.size() != want)
            problem(n.nameAt, Msg::ArgCount, { name, std::to_string(want), std::to_string(n.kids.size()) });
    }

    int lookupVarAnywhere(const std::u32string& name) const
    {
        auto g = globals.find(name);
        if (g != globals.end()) return g->second;
        for (const Names& s : vars)
        {
            auto it = s.find(name);
            if (it != s.end()) return it->second;
        }
        return -1;
    }
};

namespace
{
bool inside(const Range& r, ssedit::Pos p) { return r.a <= p && p <= r.b; }
} // namespace

int Model::symbolAt(ssedit::Pos p) const
{
    int atEnd = -1;
    auto test = [&](const Range& r, int i) {
        if (r.empty()) return false;
        if (r.a <= p && p < r.b) return true;
        if (p == r.b && atEnd < 0) atEnd = i;
        return false;
    };
    for (size_t i = 0; i < mSymbols.size(); ++i)
    {
        if (test(mSymbols[i].decl, (int)i)) return (int)i;
        for (const Range& u : mSymbols[i].uses)
            if (test(u, (int)i)) return (int)i;
    }
    return atEnd;
}

std::vector<int> Model::visibleAt(ssedit::Pos p) const
{
    std::vector<int> out;
    if (mScopes.empty()) return out;
    int scope = 0;
    for (size_t s = 1; s < mScopes.size(); ++s)
        if (inside(mScopes[s].extent, p)) scope = (int)s; // children come after their parents
    std::vector<const std::string*> seen;
    for (int s = scope; s >= 0; s = mScopes[s].parent)
        for (int i : mScopes[s].symbols)
        {
            const Symbol& y = mSymbols[i];
            if (y.kind == SymKind::Builtin || y.kind == SymKind::Handler) continue;
            if (y.kind == SymKind::Local && !(y.decl.a < p)) continue;
            bool dup = false;
            for (const std::string* n : seen)
                dup |= *n == y.name;
            if (dup) continue;
            seen.push_back(&y.name);
            out.push_back(i);
        }
    return out;
}

bool Model::callAt(ssedit::Pos p, Call& c) const
{
    const CallSite* best = nullptr;
    for (const CallSite& s : mCalls)
        if (inside(s.inner, p) && (!best || best->inner.a < s.inner.a)) best = &s;
    if (!best) return false;
    c.symbol = best->symbol;
    c.name = best->name;
    c.nameAt = best->nameAt;
    c.arg = 0;
    for (const ssedit::Pos& sep : best->seps)
        c.arg += sep < p;
    return true;
}

std::vector<OutlineItem> Model::outline() const
{
    std::vector<OutlineItem> out;
    if (mScopes.empty()) return out;
    for (int i : mScopes[0].symbols)
    {
        const Symbol& y = mSymbols[i];
        if (y.kind != SymKind::Global && y.kind != SymKind::Function && y.kind != SymKind::State) continue;
        OutlineItem item{ y.kind, y.name, y.decl, y.body.empty() ? y.decl : y.body, {}, y.type };
        if (y.kind == SymKind::State)
            for (size_t s = 1; s < mScopes.size(); ++s)
                if (mScopes[s].parent == 0 && mScopes[s].extent.a == y.body.a)
                    for (int h : mScopes[s].symbols)
                        if (mSymbols[h].kind == SymKind::Handler)
                            item.children.push_back(OutlineItem{ SymKind::Handler, mSymbols[h].name, mSymbols[h].decl, mSymbols[h].body, {}, Type::Unknown });
        out.push_back(std::move(item));
    }
    std::stable_sort(out.begin(), out.end(), [](const OutlineItem& x, const OutlineItem& y) { return x.decl.a < y.decl.a; });
    return out;
}

std::vector<Range> Model::folds() const
{
    std::vector<Range> out;
    for (size_t s = 1; s < mScopes.size(); ++s)
    {
        const Range& r = mScopes[s].extent;
        if (r.b.line <= r.a.line) continue;
        auto same = std::find_if(out.begin(), out.end(), [&](const Range& o) { return o.a.line == r.a.line; });
        if (same == out.end()) out.push_back(r);
        else if (r.a < same->a || same->b < r.b) *same = Range{ std::min(same->a, r.a), std::max(same->b, r.b) };
    }
    std::sort(out.begin(), out.end(), [](const Range& x, const Range& y) { return x.a < y.a; });
    return out;
}

Model Model::build(const std::vector<std::u32string>& lines, const Builtins& b, Options o)
{
    Model m;
    std::vector<Problem> syntax;
    Tree tree = parse(lex(lines), syntax);
    ModelBuilder builder(tree, b, m);
    builder.run();
    if (!o.check) return m;
    checkTypes(tree, builder.nodeSymbol, m.mSymbols, builder.found);
    // one mistake, one mark: a line with a syntax mark gets no other; no default is not said over a syntax mark
    // no default state at all: that is the mark, not "default expected" at the first state
    bool noDefault = std::any_of(builder.found.begin(), builder.found.end(), [](const Problem& p) { return p.msg == Msg::NoDefault; });
    if (noDefault)
        syntax.erase(std::remove_if(syntax.begin(), syntax.end(),
                                    [](const Problem& p) { return p.msg == Msg::Expected && p.args == std::vector<std::string>{ "default" }; }),
                     syntax.end());
    std::vector<size_t> lines_;
    for (const Problem& p : syntax)
        lines_.push_back(p.at.a.line);
    std::sort(lines_.begin(), lines_.end());
    m.mProblems = syntax;
    for (Problem& p : builder.found)
    {
        if (p.msg == Msg::NoDefault && !syntax.empty()) continue;
        if (std::binary_search(lines_.begin(), lines_.end(), p.at.a.line)) continue;
        m.mProblems.push_back(std::move(p));
    }
    std::stable_sort(m.mProblems.begin(), m.mProblems.end(), [](const Problem& x, const Problem& y) { return x.at.a < y.at.a; });
    if (m.mProblems.size() > kMaxProblems) m.mProblems.resize(kMaxProblems);
    return m;
}
} // namespace sslsl
