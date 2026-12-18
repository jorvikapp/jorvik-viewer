// #703 The LSL model's types (step 2 of the check while typing). See ssnewuilslparse.h (checkTypes).
//
// Checked, because every server compiler (LSO2, Mono, LSL on the Luau VM) refuses it:
//  - a value that does not fit where a type is needed: a global's or local's initializer, a plain '=' to a variable, a
//    return's value against its function's type (Msg::WrongType), an argument of a function the script or the keyword
//    file declares (Msg::ArgType; print is not one). Fits: the same type; an integer where a float is wanted; a key
//    where a string is, and a string where a key is.
//  - a call to a function with no value used as a value (Msg::NoValue): anywhere but as a statement of its own (or a
//    for's first and last parts), conditions included.
//  - a string or key with an integer, float, vector or rotation under + - * / % (Msg::Operands).
// Not checked: the compound assignments (+= ...), members (v.x = ...), casts, comparisons, the type of a condition (a
// list or string one is fine), and what is unsure until compiled in world (scripts/check/data/lsl/UNSURE.md): a
// non-list where a list is wanted (list l = 5;), a key added to a string. A type not known (an undeclared name, a
// broken call, a function with a broken header, a name the keyword file lacks) never gives a mark.
//
// No recursion: a chain of thousands of '+' is one deep branch of the tree, so the types are worked out in one pass
// over an explicit stack (children before their parent), then each node checked.
#include "ssnewuilslparse.h"

#include <utility>

// GCC 14 (CI's compiler) reports -Wfree-nonheap-object on the inlined ~vector<Type> of
// TypeChecker below ("operator delete called on pointer with nonzero offset"): a false
// positive of its range analysis on the size-constructed vectors (Jetstream 1.7.0.40 and
// 1.6.0 Beta 6 failed to build on it). The vectors are ordinary heap vectors.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wfree-nonheap-object"
#endif

namespace sslsl
{
namespace
{
const char* typeWordOf(Type t)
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

bool known(Type t) { return t != Type::Unknown && t != Type::Void; }

// a value of type `got` where `want` is needed
bool fits(Type want, Type got)
{
    if (!known(want) || !known(got) || want == got) return true;
    if (want == Type::List) return true; // a non-list into a list: unsure (UNSURE.md)
    if (want == Type::Float && got == Type::Integer) return true;
    if ((want == Type::String && got == Type::Key) || (want == Type::Key && got == Type::String)) return true;
    return false;
}

bool numeric(Type t) { return t == Type::Integer || t == Type::Float; }
bool textual(Type t) { return t == Type::String || t == Type::Key; }

// + - * / %: the result, Unknown when it is not one of the language's certain rows
Type arithmetic(const std::u32string& op, Type l, Type r)
{
    const bool add = op == U"+", sub = op == U"-", mul = op == U"*", div = op == U"/", mod = op == U"%";
    if (add && (l == Type::List || r == Type::List)) return Type::List;
    if (l == Type::Integer && r == Type::Integer && (add || sub || mul || div || mod)) return Type::Integer;
    if (numeric(l) && numeric(r) && (add || sub || mul || div)) return Type::Float;
    if (add && l == Type::String && r == Type::String) return Type::String;
    if ((add || sub) && l == Type::Vector && r == Type::Vector) return Type::Vector;
    if ((add || sub) && l == Type::Rotation && r == Type::Rotation) return Type::Rotation;
    if (mul && l == Type::Vector && r == Type::Vector) return Type::Float;
    if ((mul || div) && l == Type::Vector && numeric(r)) return Type::Vector;
    if (mul && numeric(l) && r == Type::Vector) return Type::Vector;
    if ((mul || div) && l == Type::Vector && r == Type::Rotation) return Type::Vector;
    if ((mul || div) && l == Type::Rotation && r == Type::Rotation) return Type::Rotation;
    if (mod && l == Type::Vector && r == Type::Vector) return Type::Vector;
    return Type::Unknown;
}

bool isArithmetic(const std::u32string& op) { return op == U"+" || op == U"-" || op == U"*" || op == U"/" || op == U"%"; }
bool isComparisonOrBits(const std::u32string& op)
{
    return op == U"==" || op == U"!=" || op == U"<" || op == U">" || op == U"<=" || op == U">=" || op == U"&&" ||
           op == U"||" || op == U"&" || op == U"|" || op == U"^" || op == U"<<" || op == U">>";
}

class TypeChecker
{
public:
    TypeChecker(const Tree& tree, const std::vector<int>& ns, const std::vector<Symbol>& syms, std::vector<Problem>& o)
        : t(tree), nodeSymbol(ns), symbols(syms), out(o), type(tree.nodes.size(), Type::Unknown),
          statement(tree.nodes.size(), false), returns(tree.nodes.size(), Type::Unknown)
    {
    }

    void run()
    {
        if (t.root < 0) return;
        order();
        for (int id : post)
            type[id] = typeOfNode(id);
        for (int id : post)
            check(id);
    }

private:
    const Tree&                t;
    const std::vector<int>&    nodeSymbol;
    const std::vector<Symbol>& symbols;
    std::vector<Problem>&      out;
    std::vector<Type>          type;
    std::vector<bool>          statement; // a value not used as one (a statement of its own, a for's first or last part)
    std::vector<Type>          returns;   // a Return node's function's type (Unknown: not checked)
    std::vector<int>           post;      // every node, children before their parent

    Type kidType(const Node& n, size_t k) const { return k < n.kids.size() && n.kids[k] >= 0 ? type[n.kids[k]] : Type::Unknown; }

    // the post order, the statement-level values and each return's function, with a stack
    void order()
    {
        struct Item
        {
            int  id;
            Type fn;
            bool done;
        };
        std::vector<Item> todo{ { t.root, Type::Unknown, false } };
        while (!todo.empty())
        {
            Item it = todo.back();
            todo.pop_back();
            if (it.id < 0 || size_t(it.id) >= t.nodes.size()) continue;
            if (it.done)
            {
                post.push_back(it.id);
                continue;
            }
            const Node& n = t.nodes[it.id];
            Type fn = it.fn;
            if (n.kind == N::Function) fn = n.broken ? Type::Unknown : n.type;
            else if (n.kind == N::Event || n.kind == N::State) fn = Type::Unknown; // (a value returned there: ReturnValue)
            if (n.kind == N::Return) returns[it.id] = fn;
            auto statementLevel = [&](int x) {
                while (x >= 0 && size_t(x) < t.nodes.size())
                {
                    statement[x] = true;
                    if (t.nodes[x].kind != N::Paren || t.nodes[x].kids.empty()) break;
                    x = t.nodes[x].kids[0];
                }
            };
            if (n.kind == N::ExprStmt && !n.kids.empty()) statementLevel(n.kids[0]);
            if (n.kind == N::For)
                for (size_t k = 0; k < n.kids.size(); k += 2) // init and step (the lists), not the condition or body
                    if (k < 3 && n.kids[k] >= 0 && t.nodes[n.kids[k]].kind == N::List)
                        for (int e : t.nodes[n.kids[k]].kids)
                            statementLevel(e);
            todo.push_back({ it.id, fn, true });
            for (size_t k = n.kids.size(); k-- > 0;)
                todo.push_back({ n.kids[k], fn, false });
        }
    }

    Type typeOfNode(int id) const
    {
        const Node& n = t.nodes[id];
        auto value = [](Type x) { return x == Type::Void ? Type::Unknown : x; }; // (no value: already its own mark)
        switch (n.kind)
        {
            case N::Int: return Type::Integer;
            case N::Float: return Type::Float;
            case N::Str: return Type::String;
            case N::VectorLit: return Type::Vector;
            case N::RotationLit: return Type::Rotation;
            case N::ListLit: return Type::List;
            case N::Name: return nodeSymbol[id] >= 0 ? value(symbols[nodeSymbol[id]].type) : Type::Unknown;
            case N::Call: return nodeSymbol[id] >= 0 ? symbols[nodeSymbol[id]].type : Type::Unknown;
            case N::Cast: return n.type;
            case N::Paren: return kidType(n, 0);
            case N::Member: return Type::Float;
            case N::Unary:
                if (n.text == U"!" || n.text == U"~") return Type::Integer;
                return value(kidType(n, 0));
            case N::Postfix: return value(kidType(n, 0));
            case N::Assign: return value(kidType(n, 0));
            case N::Binary:
                if (isComparisonOrBits(n.text)) return Type::Integer;
                if (isArithmetic(n.text)) return arithmetic(n.text, value(kidType(n, 0)), value(kidType(n, 1)));
                return Type::Unknown;
            default: return Type::Unknown;
        }
    }

    void problem(Range at, Msg msg, std::vector<std::string> args) { out.push_back(Problem{ at, msg, std::move(args) }); }

    void wrong(Type want, int valueId)
    {
        if (valueId < 0) return;
        const Type got = type[valueId];
        if (!fits(want, got)) problem(t.nodes[valueId].range, Msg::WrongType, { typeWordOf(want), typeWordOf(got) });
    }

    void check(int id)
    {
        const Node& n = t.nodes[id];
        switch (n.kind)
        {
            case N::Call:
            {
                if (type[id] == Type::Void && !statement[id])
                    problem(n.nameAt, Msg::NoValue, { ssedit::toUtf8(n.text) });
                const int s = nodeSymbol[id];
                if (s < 0 || n.broken) return;
                const Symbol& f = symbols[s];
                if (f.kind != SymKind::Function && f.kind != SymKind::Builtin) return;
                if (f.params.size() != n.kids.size()) return; // (the count's own mark)
                for (size_t k = 0; k < n.kids.size(); ++k)
                {
                    const int a = n.kids[k];
                    if (a < 0 || fits(f.params[k], type[a])) continue;
                    problem(t.nodes[a].range, Msg::ArgType,
                            { f.name, std::to_string(k + 1), typeWordOf(f.params[k]), typeWordOf(type[a]) });
                }
                return;
            }
            case N::Global:
            case N::Decl:
                if (!n.kids.empty()) wrong(n.type, n.kids[0]);
                return;
            case N::Assign:
            {
                if (n.text != U"=" || n.kids.size() != 2 || n.kids[0] < 0) return;
                const int target = nodeSymbol[n.kids[0]];
                if (t.nodes[n.kids[0]].kind != N::Name || target < 0) return;
                const SymKind k = symbols[target].kind;
                if (k != SymKind::Global && k != SymKind::Local && k != SymKind::Param) return;
                wrong(symbols[target].type, n.kids[1]);
                return;
            }
            case N::Return:
                if (!n.kids.empty() && known(returns[id])) wrong(returns[id], n.kids[0]);
                return;
            case N::Binary:
            {
                if (!isArithmetic(n.text) || n.kids.size() != 2 || n.kids[0] < 0 || n.kids[1] < 0) return;
                const Type l = type[n.kids[0]], r = type[n.kids[1]];
                auto other = [](Type x) { return numeric(x) || x == Type::Vector || x == Type::Rotation; };
                if ((textual(l) && other(r)) || (other(l) && textual(r)))
                    problem(n.range, Msg::Operands, { ssedit::toUtf8(n.text), typeWordOf(l), typeWordOf(r) });
                return;
            }
            default: return;
        }
    }
};
} // namespace

void checkTypes(const Tree& t, const std::vector<int>& nodeSymbol, const std::vector<Symbol>& symbols, std::vector<Problem>& out)
{
    TypeChecker(t, nodeSymbol, symbols, out).run();
}
} // namespace sslsl
