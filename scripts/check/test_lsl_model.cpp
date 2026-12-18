// #703 Tests for the script window's LSL model (checks while typing): indra/newview/ssnewuilsl*.h/.cpp (sslsl).
#include "ssnewuilsllex.h"
#include "ssnewuilslparse.h"
#include "ssnewuilslparse.cpp"
#include "ssnewuilslnames.cpp"
#include "ssnewuilsltypes.cpp"
#include "ssnewuilslformat.cpp"
#include "ssnewuilslassist.cpp"
#include "ssnewuilslnav.cpp"
#include "ssnewuilsloutline.cpp"

#include <algorithm>
#include <pthread.h>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++gFailures;
    }
}
using namespace sslsl;
using ssedit::Pos;

void lexing()
{
    auto k = lex({ U"integer x = 0x1F; // c", U"float f = 1.5e3; string s = \"a\\\"b\";", U"vector v = <1, .5, 2.>; x += 1; @l;" });
    expect(k[0].t == T::KwType && k[0].text == U"integer", "a type word");
    expect(k[1].t == T::Ident && k[1].text == U"x" && k[1].a == (Pos{ 0, 8 }) && k[1].b == (Pos{ 0, 9 }), "a name");
    expect(k[3].t == T::Int && k[3].text == U"0x1F", "hex integer");
    expect(k[4].t == T::Op && k[4].text == U";" && k[4].a == (Pos{ 0, 16 }), "positions in columns");
    expect(k[5].t == T::KwType && k[5].a == (Pos{ 1, 0 }), "the comment is dropped, the next line follows");
    expect(k[8].t == T::Float && k[8].text == U"1.5e3", "a float with an exponent");
    expect(k[13].t == T::Str && k[13].text == U"\"a\\\"b\"", "an escaped quote stays in its string");
    size_t i = 15;
    expect(k[i].t == T::KwType && k[i].text == U"vector", "vector is a type word");
    expect(k[i + 3].text == U"<" && k[i + 4].t == T::Int, "a vector literal's '<' and a number");
    expect(k[i + 6].t == T::Float && k[i + 6].text == U".5", "a float starting with '.'");
    expect(k[i + 8].t == T::Float && k[i + 8].text == U"2.", "a float ending with '.'");
    expect(k[i + 9].text == U">", "the '>' closing it");
    expect(k[i + 12].t == T::Op && k[i + 12].text == U"+=", "a two-letter operator");
    expect(k[i + 15].t == T::Op && k[i + 15].text == U"@", "a label's '@'");
    expect(k.back().t == T::End, "one End at the end");

    auto u = lex({ U"string s = \"open" });
    expect(u.size() == 5 && u[3].t == T::Bad && u[3].a == (Pos{ 0, 11 }) && u.back().t == T::End, "an unclosed string is one Bad token");
    auto c = lex({ U"a /* x", U"y" });
    expect(c.size() == 3 && c[1].t == T::Bad && c[1].a == (Pos{ 0, 2 }), "an unclosed comment is one Bad token");
    auto n = lex({ U"a /* /* */ b", U"x = 1.0f; y = 1e-3; z = 0xffFF;" });
    expect(n[1].text == U"b", "comments do not nest");
    expect(n[4].t == T::Float && n[4].text == U"1.0f", "a float's f suffix");
    expect(n[8].t == T::Float && n[8].text == U"1e-3", "a negative exponent");
    expect(n[12].t == T::Int && n[12].text == U"0xffFF", "hex in both cases");
    auto o = lex({ U"a<<=b>>c<=d>=e==f!=g&&h||i++j--k" });
    std::u32string ops;
    for (auto& t : o)
        if (t.t == T::Op) ops += t.text + U" ";
    expect(ops == U"<< = >> <= >= == != && || ++ -- ", "longest operators first");
    auto w = lex({ U"if else for do while jump return state default quaternion rotation key list print" });
    expect(w[0].t == T::KwIf && w[1].t == T::KwElse && w[2].t == T::KwFor && w[3].t == T::KwDo && w[4].t == T::KwWhile &&
               w[5].t == T::KwJump && w[6].t == T::KwReturn && w[7].t == T::KwState && w[8].t == T::KwDefault,
           "the control words");
    expect(w[9].t == T::KwType && w[10].t == T::KwType && w[11].t == T::KwType && w[12].t == T::KwType, "the types, quaternion too");
    expect(w[13].t == T::Ident, "print is a name here");
    // what the server's lexer accepts: stray characters are dropped, strings run over lines, L"..." is a string
    auto sp = lex({ U"\u00a0llSay(0, \"x\");\\ \u200b;" });
    expect(sp[0].t == T::Ident && sp[0].text == U"llSay" && sp.size() == 9, "a no-break space, a zero-width space, a backslash: dropped");
    auto bom = lex({ U"\ufeffdefault { }" });
    expect(bom[0].t == T::KwDefault, "a byte order mark: dropped");
    auto ml = lex({ U"s = \"one", U"two\";" });
    expect(ml.size() == 5 && ml[2].t == T::Str && ml[2].text == U"\"one\ntwo\"" && ml[2].a == (Pos{ 0, 4 }) && ml[2].b == (Pos{ 1, 4 }) &&
               ml[3].a == (Pos{ 1, 4 }),
           "a string over two lines is one token");
    auto wide = lex({ U"s = L\"abc\";" });
    expect(wide.size() == 5 && wide[2].t == T::Str && wide[2].text == U"L\"abc\"", "L\"abc\" is a string");
    auto open2 = lex({ U"s = \"open", U"more" });
    expect(open2.size() == 4 && open2[2].t == T::Bad && open2[2].a == (Pos{ 0, 4 }) && open2[2].b == (Pos{ 0, 5 }),
           "a string unclosed at the end: one Bad token, its quote");
    auto t = lex({ U"\ta = \"\xe9\"; b" });
    expect(t[4].a == (Pos{ 0, 10 }), "a tab and a non-ASCII letter are one column each");
}
std::vector<std::u32string> split(const std::u32string& s)
{
    std::vector<std::u32string> out(1);
    for (char32_t c : s)
        if (c == U'\n') out.emplace_back();
        else out.back() += c;
    return out;
}

std::vector<Problem> parsed(const std::u32string& text, Tree* tree = nullptr)
{
    std::vector<Problem> p;
    Tree t = parse(lex(split(text)), p);
    if (tree) *tree = std::move(t);
    return p;
}

int countKind(const Tree& t, N kind)
{
    int n = 0;
    for (const Node& x : t.nodes)
        n += x.kind == kind;
    return n;
}

// the problems, printed only after a failed expectation
int gShown = 0;
void dump(const std::vector<Problem>& ps)
{
    if (gFailures == gShown) return;
    gShown = gFailures;
    for (const Problem& p : ps)
        std::printf("  problem %zu:%zu msg %d %s\n", p.at.a.line + 1, p.at.a.col + 1, (int)p.msg, p.args.empty() ? "" : p.args[0].c_str());
}

bool clean(const std::u32string& text, const char* what)
{
    auto p = parsed(text);
    expect(p.empty(), what);
    if (!p.empty()) dump(p);
    return p.empty();
}

// f run on a thread with a 1 MB stack (the Windows main thread's): deep recursion crashes here as in the viewer
void onSmallStack(void (*f)(void*), void* arg)
{
    struct Call
    {
        void (*f)(void*);
        void* arg;
    } call{ f, arg };
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 1024 * 1024);
    pthread_t th;
    pthread_create(&th, &attr, [](void* c) -> void* {
        Call* x = static_cast<Call*>(c);
        x->f(x->arg);
        return nullptr;
    }, &call);
    pthread_join(th, nullptr);
    pthread_attr_destroy(&attr);
}

void parsing()
{
    Tree t;
    auto p = parsed(U"integer gCount = 1;\n"
                    U"string name(integer n, string s) { return s; }\n"
                    U"default\n{\n    state_entry() { gCount = 2; }\n    touch_start(integer n) { state other; }\n}\n"
                    U"state other\n{\n    state_entry() { state default; }\n}\n", &t);
    expect(p.empty(), "a plain script parses");
    dump(p);
    expect(countKind(t, N::Global) == 1 && countKind(t, N::Function) == 1 && countKind(t, N::State) == 2, "its globals, functions and states");
    expect(countKind(t, N::Event) == 3 && countKind(t, N::Param) == 3, "its events and parameters");

    clean(U"f() { }\ndefault { state_entry() {\n"
          U"  integer i; float x = 1.0; list l = [];\n"
          U"  if (i) x = 2; else if (!i) { x = 3; } else ;\n"
          U"  for (; 1;) { }\n  for (i = 0, x = 1; i < 10; ++i, x *= 2) ;\n"
          U"  while (i--) { jump done; }\n  do i++; while (i < 3);\n"
          U"  @done;\n  { ; }\n  return;\n  state default;\n} }",
          "every statement form");
    clean(U"default { state_entry() {\n"
          U"  string s = (string)x + (string)(-1);\n  float f = (float)-1;\n"
          U"  rotation r = <1, 2, 3, 4> * <0, 0, 0, 1>; vector v = <1, 2, 3> * r;\n"
          U"  integer b = a < b; b = <1,2,3> == <a, b, c>; b = a > b;\n"
          U"  list l = [1, \"a\", <0, 0, 0>, 2.5, (key)\"\"];\n"
          U"  v.x = 1; v.z++; --v.y; r.s += 1.0; b = -x; b = !a; b = ~a; b = a << 2 >> 1;\n"
          U"  a = b = 1; a = (b = 2) + 3; b = a && b || !c; b = a & b | c ^ d % 2;\n"
          U"  v = <-1.0, -v.x, llFrand(1.0)>; llSay(0, llList2String(l, -1));\n"
          U"} }",
          "expressions: casts, vectors next to comparisons, lists, members, operators");

    // a missing ';' (line 3): one mark right after the "1"
    p = parsed(U"default {\n state_entry() {\n  integer x = 1\n  x = 2;\n  llSay(0, \"a\");\n } }");
    expect(p.size() == 1 && p[0].msg == Msg::Expected && p[0].args == std::vector<std::string>{ ";" } &&
               p[0].at.a == (Pos{ 2, 15 }),
           "a missing ';' is one mark after the token before");
    dump(p);

    // an unclosed '{' in an event, then the next event typed in full
    p = parsed(U"default {\n state_entry() {\n  if (1) {\n   llSay(0, \"a\");\n }\n"
               U" touch_start(integer n) {\n  llSay(0, \"b\");\n }\n}", &t);
    expect(p.size() == 1 && p[0].msg == Msg::Expected && p[0].args == std::vector<std::string>{ "}" } && p[0].at.a.line == 4,
           "an unclosed '{' is one mark where the next event starts");
    expect(countKind(t, N::Event) == 2, "the next event is still read");
    dump(p);

    // a statement outside a state
    p = parsed(U"llSay(0, \"x\");\ndefault { state_entry() { } }", &t);
    expect(p.size() == 1 && p[0].msg == Msg::Expected && p[0].args == std::vector<std::string>{ "a declaration or a state" } &&
               p[0].at.a == (Pos{ 0, 0 }),
           "a statement outside a state is one mark");
    expect(countKind(t, N::State) == 1, "the state after it is read");
    dump(p);

    // the states' order: default first, nothing but states after it
    p = parsed(U"state a { state_entry() { } }\ndefault { state_entry() { } }");
    expect(p.size() == 1 && p[0].msg == Msg::Expected && p[0].args == std::vector<std::string>{ "default" }, "default comes first");
    p = parsed(U"default { state_entry() { } }\ninteger x;\nf() { }");
    expect(p.size() == 1 && p[0].msg == Msg::Expected && p[0].args == std::vector<std::string>{ "a state" } && p[0].at.a.line == 1,
           "globals after the states are one mark");
    dump(p);

    // half-typed code: one mark near it, the rest still read
    p = parsed(U"default {\n state_entry() {\n  llSay(0, \"a\");\n  llOw\n }\n touch_start(integer n) { }\n}", &t);
    expect(p.size() == 1 && p[0].at.a.line <= 4, "a half-typed name is one mark");
    expect(countKind(t, N::Event) == 2, "the events after it are read");
    dump(p);
    p = parsed(U"default {\n state_entry() {\n  llSay(0, \"a\"\n }\n}");
    expect(p.size() == 1 && p[0].args == std::vector<std::string>{ ")" }, "an unclosed call is one mark");
    dump(p);

    // depth: 5000 parentheses, 5000 braces
    std::u32string deep = U"default { state_entry() { integer x = ";
    deep += std::u32string(5000, U'(') + U"1" + std::u32string(5000, U')') + U"; } }";
    p = parsed(deep);
    expect(p.size() == 1 && p[0].msg == Msg::TooDeep, "5000 parentheses: one mark, no crash");
    dump(p);
    deep = U"default { state_entry() " + std::u32string(5000, U'{') + std::u32string(5000, U'}') + U" }";
    p = parsed(deep);
    expect(p.size() == 1 && p[0].msg == Msg::TooDeep, "5000 braces: one mark, no crash");
    dump(p);
    p = parsed(U"default { state_entry() { x = " + std::u32string(5000, U'(') + U" } }");
    expect(!p.empty() && p.size() <= 2, "5000 unclosed parentheses: a mark or two, no crash");
    std::u32string opens;
    for (int n = 0; n < 400; ++n)
        opens += U"(\n";
    p = parsed(U"default { state_entry() { x = " + opens + U"1;\n}\n touch_start(integer n) { }\n}");
    expect(p.size() == 1 && p[0].msg == Msg::TooDeep, "400 '(' over lines: the depth mark only, what follows not checked");
    dump(p);

    // a vector's last element may hold a comparison (the grammar shifts '<', and '>' before a name or a number)
    p = parsed(U"default { state_entry() { vector v = <1, 2, a < b>; v = <1, 2, a > b>; v = <1, 2, a == b>; "
               U"rotation r = <1, 2, 3, a < b>; v = <1, 2, 3> - v; v = <1, 2, 3> * r; } }");
    expect(p.empty(), "a comparison in a vector's last element: no mark");
    dump(p);

    // an unclosed string or comment says so, once
    p = parsed(U"default { state_entry() {\n llOwnerSay(\"open);\n }\n touch_start(integer n) { }\n}");
    expect(p.size() == 1 && p[0].msg == Msg::Unclosed && p[0].args == std::vector<std::string>{ "string" } &&
               p[0].at.a == (Pos{ 1, 12 }),
           "an unclosed string: one mark, at its quote");
    dump(p);
    p = parsed(U"default { state_entry() {\n /* note\n llOwnerSay(\"x\");\n }\n}");
    expect(p.size() == 1 && p[0].msg == Msg::Unclosed && p[0].args == std::vector<std::string>{ "comment" } &&
               p[0].at.a == (Pos{ 1, 1 }),
           "an unclosed comment: one mark, at its start");
    dump(p);

    // a for loop needs its condition (confirmed in world: "for (;;)" does not compile)
    p = parsed(U"default { state_entry() { for (;;) { } } }");
    expect(p.size() == 1 && p[0].msg == Msg::Expected && p[0].args == std::vector<std::string>{ "an expression" } &&
               p[0].at.a == (Pos{ 0, 32 }),
           "a for loop without its condition is one mark, at the ';'");
    dump(p);

    // after nesting too deep, nothing more is said
    p = parsed(U"default { state_entry() " + std::u32string(5000, U'{') + U" }");
    expect(p.size() == 1 && p[0].msg == Msg::TooDeep, "5000 unclosed braces: one mark");
    dump(p);
    p = parsed(U"default { state_entry() " + std::u32string(300, U'{') + U"llSay(0, 1);" + std::u32string(300, U'}') +
               U"\n touch_start(integer n) { } }");
    expect(p.size() == 1 && p[0].msg == Msg::TooDeep, "300 nested blocks, closed: the depth mark only");
    dump(p);

    // nothing at all, and garbage
    expect(parsed(U"").empty(), "an empty script has no syntax mark (no default is the names pass's)");
    p = parsed(U"default { state_entry() { $ } }");
    expect(p.empty(), "a stray character is dropped, as the server's lexer does");
}
struct Row
{
    Builtin::Kind            kind;
    const char*              name;
    const char*              ret;
    std::vector<const char*> types, names;
};

// the built-in names of the keyword file (lsl_builtins.inc, made by the check: one row a name)
const Builtins& real()
{
    static const Builtins b = [] {
        const Builtin::Kind F = Builtin::Kind::Function, E = Builtin::Kind::Event, C = Builtin::Kind::Constant;
        static const Row rows[] = {
#include "lsl_builtins.inc"
        };
        Builtins r;
        for (const Row& row : rows)
        {
            Builtin x;
            x.kind = row.kind;
            x.ret = typeOf(std::string_view(row.ret));
            for (const char* ty : row.types)
                x.params.push_back(typeOf(std::string_view(ty)));
            for (const char* n : row.names)
                x.paramNames.push_back(n);
            r.add(row.name, x);
        }
        return r;
    }();
    return b;
}

std::vector<Problem> checked(const std::u32string& text, const Builtins& b = real())
{
    return Model::build(split(text), b).problems();
}

void one(const std::u32string& text, Msg m, const std::vector<std::string>& args, const char* what)
{
    auto p = checked(text);
    expect(p.size() == 1 && p[0].msg == m && p[0].args == args, what);
    dump(p);
}

std::u32string inEvent(const std::u32string& body) { return U"default { state_entry() { " + body + U" } }"; }

const Symbol* named(const Model& m, const char* name)
{
    for (const Symbol& s : m.symbols())
        if (s.name == name) return &s;
    return nullptr;
}

void names()
{
    expect(!real().empty() && real().find(U"llSay") && real().find(U"llSay")->params.size() == 2, "the keyword file's names are there");
    const std::u32string ok = U"integer gCount;\nstring gName = \"x\";\nstring gOther = gName;\n"
                              U"integer twice(integer n, string s) {\n integer gCount = n * 2;\n { integer m = gCount; gCount = m; }\n"
                              U" return helper(gCount);\n}\n"
                              U"integer helper(integer v) { return v + llStringLength(gName); }\n"
                              U"go() { state other; }\n"
                              U"default {\n state_entry() {\n  integer i = twice(1, \"a\");\n  llSay(PUBLIC_CHANNEL, (string)i);\n"
                              U"  if (i) jump done;\n  i = 2;\n  @done;\n  print(i);\n  state other;\n }\n"
                              U" touch_start(integer total) { llSay(0, llDetectedName(0)); twice(total, gOther); }\n}\n"
                              U"state other { state_entry() { state default; } }\n";
    Model m = Model::build(split(ok), real());
    expect(m.problems().empty(), "a clean script has no marks");
    dump(m.problems());
    const Symbol* tw = named(m, "twice");
    expect(tw && tw->kind == SymKind::Function && tw->type == Type::Integer && tw->params == std::vector<Type>{ Type::Integer, Type::String } &&
               tw->uses.size() == 2,
           "a function's symbol: its type, parameters and uses");
    expect(tw && tw->decl.a == (Pos{ 3, 8 }), "a function's symbol: where it is declared");
    const Symbol* g = named(m, "gCount");
    expect(g && g->kind == SymKind::Global, "the global");
    int locals = 0;
    for (const Symbol& s : m.symbols())
        locals += s.kind == SymKind::Local && s.name == "gCount";
    expect(locals == 1, "the local of the same name, its own symbol");
    expect(g && g->uses.empty(), "the local's uses are not the global's");
    expect(named(m, "llSay") && named(m, "llSay")->kind == SymKind::Builtin && named(m, "llSay")->uses.size() == 2, "a built-in used twice");
    expect(named(m, "other") && named(m, "other")->kind == SymKind::State && named(m, "other")->uses.size() == 2, "a state and its changes");
    expect(named(m, "done") && named(m, "done")->kind == SymKind::Label && named(m, "done")->uses.size() == 1, "a label and its jump");
    expect(named(m, "touch_start") && named(m, "touch_start")->kind == SymKind::Handler, "an event's handler");
    expect(named(m, "total") && named(m, "total")->kind == SymKind::Param, "an event's parameter");

    one(inEvent(U"y = 1;"), Msg::UnknownName, { "y" }, "an unknown name");
    one(inEvent(U"llSya(0, \"x\");"), Msg::UnknownFunction, { "llSya" }, "an unknown function");
    one(inEvent(U"state nowhere;"), Msg::UnknownState, { "nowhere" }, "an unknown state");
    one(inEvent(U"jump nowhere;"), Msg::UnknownLabel, { "nowhere" }, "an unknown label");
    one(U"default { touch_strat(integer n) { } }", Msg::UnknownEvent, { "touch_strat" }, "an unknown event");
    one(U"default { llSay(integer n) { } }", Msg::UnknownEvent, { "llSay" }, "a function is not an event");
    one(inEvent(U"integer x; integer x;"), Msg::Duplicate, { "x" }, "a local declared twice in one block");
    one(U"integer g; integer g;\ndefault { state_entry() { } }", Msg::Duplicate, { "g" }, "a global declared twice");
    one(U"f() { } f() { }\ndefault { state_entry() { } }", Msg::Duplicate, { "f" }, "a function declared twice");
    one(U"default { state_entry() { } }\nstate a { state_entry() { } }\nstate a { state_entry() { } }", Msg::Duplicate, { "a" },
        "a state declared twice");
    one(inEvent(U"llSay(0);"), Msg::ArgCount, { "llSay", "2", "1" }, "a built-in given too few arguments");
    one(U"f(integer a, string b) { }\ndefault { state_entry() { f(1, \"a\", 2); } }", Msg::ArgCount, { "f", "2", "3" },
        "a function given too many arguments");
    one(U"default { touch_start() { } }", Msg::EventParams, { "touch_start", "integer NumberOfTouches" }, "an event without its parameter");
    one(U"default { touch_start(string n) { } }", Msg::EventParams, { "touch_start", "integer NumberOfTouches" },
        "an event's parameter of the wrong type");
    one(U"default { state_entry() { } state_entry() { } }", Msg::DuplicateEvent, { "state_entry" }, "an event twice in one state");
    one(inEvent(U"return 1;"), Msg::ReturnValue, {}, "a value returned from an event");
    one(U"f() { return 1; }\ndefault { state_entry() { } }", Msg::ReturnValue, {}, "a value returned from a function without a type");
    one(U"integer f() { return; }\ndefault { state_entry() { } }", Msg::ReturnNoValue, {}, "no value returned from a typed function");
    auto p = checked(U"integer x;\nf() { }");
    expect(p.size() == 1 && p[0].msg == Msg::NoDefault && p[0].at.a == (Pos{ 0, 0 }), "no default state");
    dump(p);
    one(inEvent(U"x = 1; integer x;"), Msg::UnknownName, { "x" }, "a local used before it is declared");
    one(inEvent(U"{ integer x; } x = 1;"), Msg::UnknownName, { "x" }, "a local out of its block");
    expect(checked(inEvent(U"integer x = 1; { integer x = 2; }")).empty(), "a local in an inner block may share an outer one's name");
    expect(checked(U"f(integer a) { integer a; }\ndefault { state_entry() { } }").empty(), "a body's local may share a parameter's name");

    // one mistake, one mark: a half-typed name is its syntax mark only
    p = checked(U"default {\n state_entry() {\n  llOw\n }\n}");
    expect(p.size() == 1 && p[0].msg == Msg::Expected, "a half-typed name: one mark");
    dump(p);
    p = checked(U"defualt { state_entry() { } }");
    expect(p.size() == 1 && p[0].msg == Msg::Expected, "a misspelt default: the syntax mark, not also no default");
    dump(p);

    // the keyword file not arrived yet: no built-in name is unknown
    Builtins none;
    expect(checked(U"default { touch_strat(integer n) { llSya(0, \"x\"); y = PUBLIC_CHANNEL; } }", none).empty(),
           "no keyword file: no unknown built-ins");
    expect(checked(inEvent(U"state nowhere;"), none).size() == 1, "no keyword file: the script's own names are still checked");

    // columns after a tab and a non-ASCII letter
    p = checked(U"default { state_entry() {\n  string s = \"h\u00e9llo\tx\"; y = 1;\n} }");
    expect(p.size() == 1 && p[0].at.a == (Pos{ 1, 24 }) && p[0].at.b == (Pos{ 1, 25 }), "a mark's column counts letters, not bytes");
    dump(p);

    // the check off: no marks, the names still there
    Model off = Model::build(split(U"integer x;\nf() { x = 1; }"), real(), Options{ false });
    expect(off.problems().empty() && named(off, "x") && named(off, "x")->uses.size() == 1, "the check off: no marks, names kept");
}
// the queries' sample (and go to definition's, the uses', the outline's)
const char32_t* const kSample = U"integer gA = 1;\n"
                                U"integer f(integer n) {\n"
                                U"    if (n) {\n"
                                U"        return llAbs(n);\n"
                                U"    }\n"
                                U"    return 0;\n"
                                U"}\n"
                                U"default {\n"
                                U"    state_entry() {\n"
                                U"        integer gA = f(2);\n"
                                U"        llSay(0, llList2String([gA], f(1)));\n"
                                U"    }\n"
                                U"    touch_start(integer t) { llSay(0, \"x\"); }\n"
                                U"}";

void queries()
{
    Model m = Model::build(split(kSample), real());
    expect(m.problems().empty(), "the sample is clean");
    dump(m.problems());
    const auto& S = m.symbols();
    int local = m.symbolAt(Pos{ 9, 16 });
    expect(local >= 0 && S[local].kind == SymKind::Local && S[local].name == "gA", "symbolAt a declaration");
    expect(m.symbolAt(Pos{ 10, 32 }) == local && m.symbolAt(Pos{ 10, 34 }) == local, "symbolAt a use, and right after it");
    int global = m.symbolAt(Pos{ 0, 9 });
    expect(global >= 0 && global != local && S[global].kind == SymKind::Global, "the global of the same name is its own");
    int say = m.symbolAt(Pos{ 10, 9 });
    expect(say >= 0 && S[say].kind == SymKind::Builtin && S[say].name == "llSay", "symbolAt a built-in");
    expect(m.symbolAt(Pos{ 10, 2 }) == -1, "symbolAt whitespace");
    int f = m.symbolAt(Pos{ 1, 8 });
    expect(f >= 0 && S[f].kind == SymKind::Function && m.symbolAt(Pos{ 10, 37 }) == f, "a function's declaration and call");

    auto names = [&](Pos p) {
        std::vector<std::string> out;
        for (int i : m.visibleAt(p))
            out.push_back(S[i].name);
        return out;
    };
    auto count = [](const std::vector<std::string>& v, const char* n) { return (int)std::count(v.begin(), v.end(), n); };
    auto v = names(Pos{ 10, 8 });
    expect(count(v, "gA") == 1 && count(v, "f") == 1 && count(v, "n") == 0 && count(v, "t") == 0 && count(v, "llSay") == 0,
           "visibleAt: the names in reach, once each, no built-ins");
    int first = -1;
    for (int i : m.visibleAt(Pos{ 10, 8 }))
        if (S[i].name == "gA") first = i;
    expect(first == local, "visibleAt: the inner of two names");
    first = -1;
    for (int i : m.visibleAt(Pos{ 9, 8 }))
        if (S[i].name == "gA") first = i;
    expect(first == global, "visibleAt: a local is not in reach before its declaration");
    v = names(Pos{ 3, 15 });
    expect(count(v, "n") == 1 && count(v, "gA") == 1, "visibleAt: a function's parameter inside it");

    Call c;
    expect(m.callAt(Pos{ 10, 14 }, c) && c.name == "llSay" && c.arg == 0 && c.symbol == say, "callAt the first argument");
    expect(m.callAt(Pos{ 10, 17 }, c) && c.name == "llSay" && c.arg == 1, "callAt the second, before the inner call's name");
    expect(m.callAt(Pos{ 10, 32 }, c) && c.name == "llList2String" && c.arg == 0, "callAt inside the inner call");
    expect(m.callAt(Pos{ 10, 37 }, c) && c.name == "llList2String" && c.arg == 1, "callAt the inner call's second argument");
    expect(m.callAt(Pos{ 10, 40 }, c) && c.name == "f" && c.arg == 0 && c.symbol == f && c.nameAt.a == (Pos{ 10, 37 }),
           "callAt the innermost, right before its ')'");
    expect(!m.callAt(Pos{ 10, 43 }, c) && !m.callAt(Pos{ 9, 4 }, c), "callAt outside any call");
    Model half = Model::build(split(U"default { state_entry() {\n llSay(0, \n} }"), real());
    expect(half.callAt(Pos{ 1, 10 }, c) && c.name == "llSay" && c.arg == 1, "callAt a call being typed");

    auto o = m.outline();
    expect(o.size() == 3 && o[0].name == "gA" && o[0].kind == SymKind::Global && o[1].name == "f" && o[2].name == "default" &&
               o[2].kind == SymKind::State,
           "the outline: globals, functions, states in order");
    expect(o.size() == 3 && o[2].children.size() == 2 && o[2].children[0].name == "state_entry" && o[2].children[1].name == "touch_start" &&
               o[2].children[1].body.a.line == 12,
           "the outline: a state's events");
    auto folds = m.folds();
    std::vector<size_t> lines;
    for (const Range& r : folds)
        lines.push_back(r.a.line * 100 + r.b.line);
    expect((lines == std::vector<size_t>{ 106, 204, 713, 811 }), "folds: functions, blocks, states, events over 2+ lines, one a line");
}
const char* msgName(Msg m)
{
    static const char* names[] = { "Expected",  "TooDeep",   "UnknownName",    "UnknownFunction", "UnknownState",
                                   "UnknownLabel", "UnknownEvent", "Duplicate", "ArgCount",     "EventParams",
                                   "DuplicateEvent", "ReturnValue", "ReturnNoValue", "NoDefault", "Unclosed",
                                   "WrongType", "ArgType", "NoValue", "Operands" };
    return names[(int)m];
}

std::vector<std::u32string> readLines(const std::filesystem::path& p)
{
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return split(ssedit::fromUtf8(ss.str()));
}

struct Deep
{
    std::u32string text;
    std::vector<Problem> problems;
};

void deepRun(void* d)
{
    Deep* x = static_cast<Deep*>(d);
    x->problems = Model::build(split(x->text), real()).problems();
}

std::u32string many(const std::u32string& s, int n)
{
    std::u32string out;
    for (int i = 0; i < n; ++i)
        out += s;
    return out;
}

// long valid code on a 1 MB stack: no crash, no false mark
void deep()
{
    Deep plus{ U"default { state_entry() { string s = \"a\"" + many(U" + \"a\"", 30000) + U"; llOwnerSay(s); } }", {} };
    onSmallStack(deepRun, &plus);
    expect(plus.problems.empty(), "a 30000-term + chain: no crash, no mark");
    dump(plus.problems);
    Deep assign{ U"default { state_entry() { integer a; a = " + many(U"a = ", 3000) + U"1; } }", {} };
    onSmallStack(deepRun, &assign);
    expect(assign.problems.empty(), "a 3000-long = chain: no crash, no mark");
    dump(assign.problems);
    Deep elif{ U"default { state_entry() { integer a;\n if (a == 0) a = 1;\n", {} };
    for (int i = 1; i < 1500; ++i)
        elif.text += U" else if (a == " + ssedit::fromUtf8(std::to_string(i)) + U") a = 2;\n";
    elif.text += U" else a = 3;\n} }";
    onSmallStack(deepRun, &elif);
    expect(elif.problems.empty(), "1500 else-if branches: no mark");
    dump(elif.problems);
}

// one mistake in a declaration: one mark, not one at every use
void cascades()
{
    auto p = checked(U"foo(integer a, str\ndefault { state_entry() { foo(1, 2); foo(3, 4); } }");
    expect(p.size() == 1 && p[0].msg == Msg::Expected && p[0].at.a.line == 0, "a half-typed parameter: one mark");
    dump(p);
    p = checked(U"foo(intger a) { }\ndefault { state_entry() { foo(1); foo(2); } }");
    expect(p.size() == 1 && p[0].msg == Msg::Expected && p[0].at.a == (Pos{ 0, 4 }), "a misspelt parameter type: one mark");
    dump(p);
    p = checked(U"intger foo(integer a)\n{\n    return a;\n}\ndefault { state_entry() { foo(1); foo(2); } }");
    expect(p.size() == 1 && p[0].msg == Msg::Expected && p[0].at.a == (Pos{ 0, 0 }), "a misspelt return type: one mark");
    dump(p);
    p = checked(U"default { state_entry() {\n intger count = 0;\n count = 1;\n count += 2;\n llOwnerSay((string)count);\n} }");
    expect(p.size() == 1 && p[0].msg == Msg::Expected && p[0].at.a == (Pos{ 1, 1 }), "a misspelt local type: one mark");
    dump(p);
    p = checked(U"intger gCount = 0;\ndefault { state_entry() { gCount = 1; gCount++; } }");
    expect(p.size() == 1 && p[0].msg == Msg::Expected && p[0].at.a == (Pos{ 0, 0 }), "a misspelt global type: one mark");
    dump(p);
    p = checked(U"default { state_entry() {\n llSetText(\n \"x\" +, <1, 1, 1>, 1.0);\n} }");
    expect(p.size() == 1 && p[0].msg == Msg::Expected, "a broken call over lines: one mark, no argument count");
    dump(p);
    p = checked(U"integer f(integer a) { return a; }\nf()\n{\n    return;\n}\ndefault { state_entry() {\n f();\n f(1);\n} }");
    expect(p.size() == 1 && p[0].msg == Msg::Duplicate, "a function declared twice: one mark, its calls not counted");
    dump(p);
    Builtins partial = real();
    partial.setComplete(false);
    p = checked(U"default { state_entry() { llSya(0, \"x\"); y = ZZZ; llSay(0); } }", partial);
    expect(p.size() == 1 && p[0].msg == Msg::ArgCount, "names not the region's own: nothing unknown, counts still checked");
    dump(p);
}

// step 2 of the check: types, only where every compiler refuses; an unknown type never marks
void types()
{
    one(inEvent(U"integer i = \"a\";"), Msg::WrongType, { "integer", "string" }, "types: a string into an integer");
    one(inEvent(U"llSay(0, 5);"), Msg::ArgType, { "llSay", "2", "string", "integer" }, "types: an argument of the wrong type");
    one(U"integer f() { return \"x\"; }\ndefault { state_entry() { f(); } }", Msg::WrongType, { "integer", "string" }, "types: a return of the wrong type");
    one(inEvent(U"integer i = llSay(0, \"x\");"), Msg::NoValue, { "llSay" }, "types: a call with no value used as one");
    one(inEvent(U"if (llSay(0, \"x\")) ;"), Msg::NoValue, { "llSay" }, "types: no value as a condition");
    one(inEvent(U"string s = \"a\" + 1;"), Msg::Operands, { "+", "string", "integer" }, "types: a string and an integer added");
    one(inEvent(U"integer i; i = [1];"), Msg::WrongType, { "integer", "list" }, "types: a list where a non-list is wanted");
    expect(checked(inEvent(U"float f = 1; key k = \"x\"; string s = k; f = 2; k = s; llSay(0, k);")).empty(),
           "types: integer to float, string and key both ways");
    auto ok = checked(inEvent(U"vector v = <1,2,3> * 2; float d = v * v; rotation r = ZERO_ROTATION * ZERO_ROTATION; v = v * r; v = v % v;"
                              U" list l = [] + 1 + \"a\"; l = 1 + l; if ([]) ; if (\"\") ; integer b = \"a\" == \"b\"; string s; s += 1;"
                              U" (llSay(0, \"x\")); for (llSay(0, \"a\"); b; llSay(0, \"b\")) ; v.x = 1; d = -b; b = !d;"));
    expect(ok.empty(), "types: what the language accepts is never marked");
    dump(ok);
    auto u = checked(inEvent(U"integer i = zz + 1;"));
    expect(u.size() == 1 && u[0].msg == Msg::UnknownName, "types: an unknown name gives its own mark, no type mark");
    Builtins partial = real();
    partial.setComplete(false);
    expect(checked(inEvent(U"integer i = osFoo();"), partial).empty(), "types: an unknown function (OpenSim) is silent");
    auto broken = checked(U"integer f(integer a, { return a; }\ndefault { state_entry() { string s = f(1); } }");
    expect(std::none_of(broken.begin(), broken.end(), [](const Problem& p) { return p.msg == Msg::WrongType || p.msg == Msg::ArgType; }),
           "types: a function with a broken header: its calls give no type mark");
    expect(checked(inEvent(U"list l = 5; string s = (key)\"a\" + \"b\";")).empty(), "types: the unsure rules are not checked");
    auto chain = std::u32string(U"string s = \"a\"");
    for (int i = 0; i < 20000; ++i)
        chain += U" + \"b\"";
    expect(checked(inEvent(chain + U";")).empty(), "types: a long chain is read without recursion");
}

// Format (#703, board 29): indentation by structure as edits; applied through the editing model's replaceEach
std::vector<std::u32string> formatted(const std::vector<std::u32string>& lines, sssyntax::Lang lang, size_t first = 0, size_t last = size_t(-1))
{
    if (last == size_t(-1)) last = lines.size() - 1;
    Formatted f = format(lines, lang, first, last);
    std::u32string all;
    for (size_t i = 0; i < lines.size(); ++i)
        all += (i ? U"\n" : U"") + lines[i];
    ssedit::Buffer b(ssedit::Mode::Code, 1 << 20);
    b.setText(ssedit::toUtf8(all));
    b.replaceEach(f.edits);
    return b.lines();
}

void formatting()
{
    using L = std::vector<std::u32string>;
    const auto LSL = sssyntax::Lang::LSL, LUAU = sssyntax::Lang::Luau;
    expect(formatted(L{ U"default", U"{", U"state_entry()", U"{", U"llSay(0, \"x\");   ", U"}", U"}" }, LSL) ==
               L{ U"default", U"{", U"    state_entry()", U"    {", U"        llSay(0, \"x\");", U"    }", U"}" },
           "format: levels by braces, trailing spaces gone");
    expect(formatted(L{ U"f(){", U"if (x)", U"llSay(0,\"a\");", U"else", U"llSay(0,\"b\");", U"}" }, LSL) ==
               L{ U"f(){", U"    if (x)", U"        llSay(0,\"a\");", U"    else", U"        llSay(0,\"b\");", U"}" },
           "format: a single statement after if / else");
    expect(formatted(L{ U"default{state_entry(){", U"llSay(0,", U"      \"x\");", U"}}" }, LSL) ==
               L{ U"default{state_entry(){", U"        llSay(0,", U"              \"x\");", U"}}" },
           "format: a continuation keeps its relative indent");
    expect(formatted(L{ U"default{state_entry(){", U"llSay(0, \"{ // not code\");", U"/* } */", U"}}" }, LSL)[3] == U"}}",
           "format: braces in strings and comments are not structure");
    expect(formatted(L{ U"/*", U"   keep  ", U"*/", U"default{state_entry(){}}" }, LSL)[1] == U"   keep", "format: a comment's inside keeps its indent");
    expect(formatted(L{ U"  #define X 1", U"default{state_entry(){}}" }, LSL)[0] == U"  #define X 1", "format: preprocessor lines as they are");
    expect(formatted(L{ U"x();", U"", U"", U"", U"y();" }, LSL).size() == 4, "format: three blank lines become two");
    expect(formatted(L{ U"x();", U"", U"", U"", U"" }, LSL).size() == 3, "format: blank lines at the end too");
    auto bad = format(L{ U"default{", U"state_entry(){", U"}" }, sssyntax::Lang::LSL, 0, 2);
    expect(!bad.ok && bad.blockedLine == 0 && bad.edits.empty(), "format: unbalanced braces: not formatted, the line to fix");
    auto extra = format(L{ U"default{", U"}", U"}" }, sssyntax::Lang::LSL, 0, 2);
    expect(!extra.ok && extra.blockedLine == 2, "format: an extra closer: its own line");
    auto open = format(L{ U"default{ state_entry() {", U"llSay(0, \"x);", U"}}" }, sssyntax::Lang::LSL, 0, 2);
    expect(!open.ok && open.blockedLine == 1, "format: a string never closed: its line");
    expect(format(L{ U"default{", U"x();", U"y();", U"}" }, sssyntax::Lang::LSL, 2, 2).edits.size() == 1, "format: only the selected lines");
    auto once = formatted(L{ U"default{state_entry(){", U"llSay(0,1);}}" }, LSL);
    expect(format(once, sssyntax::Lang::LSL, 0, once.size() - 1).edits.empty(), "format: formatting twice changes nothing");
    expect(formatted(L{ U"f(){", U"if (a)", U"{", U"x();", U"}", U"else if (b)", U"y();", U"z();", U"}" }, LSL) ==
               L{ U"f(){", U"    if (a)", U"    {", U"        x();", U"    }", U"    else if (b)", U"        y();", U"    z();", U"}" },
           "format: a brace on its own line, else if, the single statement ends");
    expect(formatted(L{ U"f(){", U"string s = \"a\" +", U"\"b\";", U"x();", U"}" }, LSL) ==
               L{ U"f(){", U"    string s = \"a\" +", U"    \"b\";", U"    x();", U"}" },
           "format: a statement over lines: never less than its first line");
    expect(formatted(L{ U"f(){", U"\tx();\t", U"}" }, LSL)[1] == U"    x();", "format: tabs become spaces, trailing tabs go");
    expect(formatted(L{ U"local function f()", U"if x then", U"print(1)", U"elseif y then", U"print(2)", U"else", U"print(3)", U"end", U"end" }, LUAU) ==
               L{ U"local function f()", U"    if x then", U"        print(1)", U"    elseif y then", U"        print(2)", U"    else", U"        print(3)", U"    end", U"end" },
           "format: SLua by function / then / end");
    expect(formatted(L{ U"repeat", U"x()", U"until y", U"local t = {", U"1,", U"}" }, LUAU) ==
               L{ U"repeat", U"    x()", U"until y", U"local t = {", U"    1,", U"}" },
           "format: SLua repeat / until and tables");
    expect(formatted(L{ U"for i = 1, 3 do", U"print(\"end\") -- then", U"end" }, LUAU) == L{ U"for i = 1, 3 do", U"    print(\"end\") -- then", U"end" },
           "format: SLua words in strings and comments are not structure");
    expect(!format(L{ U"if x then", U"y()" }, sssyntax::Lang::Luau, 0, 1).ok, "format: SLua: a block never ended");
    // every script of the corpus that compiles: formatted, still clean, and formatting it again changes nothing
    namespace fs = std::filesystem;
    for (const auto& e : fs::directory_iterator("scripts/check/data/lsl/ok"))
    {
        if (e.path().extension() != ".lsl") continue;
        const auto lines = readLines(e.path());
        const Formatted f = format(lines, LSL, 0, lines.size() - 1);
        const auto once = formatted(lines, LSL);
        const bool ok = f.ok && Model::build(once, real()).problems().empty() && format(once, LSL, 0, once.size() - 1).edits.empty();
        if (!ok) std::printf("FAIL: format: %s\n", e.path().string().c_str());
        gFailures += !ok;
    }
}

// completion and pointing at the script's own names (#703, board 29)
void assist()
{
    Model m = Model::build(split(U"integer stGlobal;\n"
                                 U"vector colourAt(integer i, float fade) { return <i, fade, 0>; }\n"
                                 U"startGlow(float fade) { }\n"
                                 U"default { state_entry() { integer steps = 1; integer stride = 2;\n"
                                 U"    llSay(0, \"x\"); } }\n"
                                 U"state stopped { state_entry() { } }"),
                           real());
    auto rows = ownCompletions(m, Pos{ 4, 4 }, "st", 10);
    std::vector<std::string> names;
    for (const auto& r : rows)
        names.push_back(r.name);
    expect(rows.size() == 5 && rows[0].kind == SymKind::Local && rows[1].kind == SymKind::Local, "completion: locals first");
    expect(names.size() == 5 && names[2] == "stGlobal" && names[3] == "startGlow" && names[4] == "stopped", "completion: then globals, functions, states");
    expect(rows.size() == 5 && rows[3].params == "(float fade)" && rows[2].type == Type::Integer && rows[2].line == 0,
           "completion: a function's arguments, a global's type and line");
    expect(ownCompletions(m, Pos{ 4, 4 }, "ll", 10).empty(), "completion: no built-ins (the keyword file's list has them)");
    expect(ownCompletions(m, Pos{ 4, 4 }, "st", 2).size() == 2, "completion: at most `most`");
    expect(ownCompletions(m, Pos{ 0, 3 }, "st", 10).size() == 3, "completion: outside a body, no locals");
    expect(signature(m.symbols()[m.symbolAt(Pos{ 1, 8 })]) == "vector colourAt(integer i, float fade)", "signature: a function");
    expect(signature(m.symbols()[m.symbolAt(Pos{ 2, 1 })]) == "startGlow(float fade)", "signature: no value, no return word");
    expect(signature(m.symbols()[m.symbolAt(Pos{ 0, 9 })]) == "integer stGlobal", "signature: a variable");
    expect(std::string(typeWord(Type::Rotation)) == "rotation" && std::string(typeWord(Type::Void)).empty(), "typeWord");
}

// argument hints: the call around the caret read from the text (no model per keystroke)
void hints()
{
    CallHere c;
    auto L1 = split(U"    llSetText(\"Paused\", colourAt(1, ");
    expect(callBefore(L1, Pos{ 0, L1[0].size() }, c) && c.name == "colourAt" && c.arg == 1, "hint: the innermost call, its second argument");
    expect(c.nameAt == (Pos{ 0, 24 }), "hint: where the call's name is");
    auto L2 = split(U"llSay(0, llList2String([1,2], f(\"a,b\"");
    expect(callBefore(L2, Pos{ 0, L2[0].size() }, c) && c.name == "f" && c.arg == 0, "hint: commas in strings and lists do not count");
    auto L3 = split(U"llSetPos(<1, 2, ");
    expect(callBefore(L3, Pos{ 0, L3[0].size() }, c) && c.name == "llSetPos" && c.arg == 0, "hint: commas in a vector do not count");
    auto L4 = split(U"if (a < b) llSay(0, ");
    expect(callBefore(L4, Pos{ 0, L4[0].size() }, c) && c.name == "llSay" && c.arg == 1, "hint: a comparison is not a vector");
    auto L5 = split(U"llSay(0, \"x\");");
    expect(!callBefore(L5, Pos{ 0, L5[0].size() }, c), "hint: none after the call closed");
    auto L6 = split(U"llSay(0,\n  // a, b\n  ");
    expect(callBefore(L6, Pos{ 2, 2 }, c) && c.name == "llSay" && c.arg == 1, "hint: over lines, commas in comments do not count");
    auto L7 = split(U"if (x");
    expect(!callBefore(L7, Pos{ 0, L7[0].size() }, c), "hint: a control word's parentheses are not a call");
    auto L8 = split(U"x = (a, ");
    expect(!callBefore(L8, Pos{ 0, L8[0].size() }, c), "hint: parentheses with no name before them are not a call");
    auto L9 = split(U"llSay(0, llVecMag(<1, 2, 3>), ");
    expect(callBefore(L9, Pos{ 0, L9[0].size() }, c) && c.name == "llSay" && c.arg == 2, "hint: a closed vector and call inside");
    auto s = signatureParts(Type::Vector, "colourAt", { Type::Integer, Type::Float }, { "i", "fade" }, 1);
    expect(s.before == "vector colourAt(integer i, " && s.arg == "float fade" && s.after == ")", "signature parts: the argument being typed");
    s = signatureParts(Type::Void, "go", {}, {}, 0);
    expect(s.before == "go(" && s.arg.empty() && s.after == ")", "signature parts: no arguments");
    s = signatureParts(Type::Void, "f", { Type::Integer }, { "n" }, 3);
    expect(s.before == "f(integer n" && s.arg.empty() && s.after == ")", "signature parts: past the last argument nothing is marked");
    s = signatureParts(Type::Void, "f", { Type::Integer, Type::Float }, { "n", "x" }, 0);
    expect(s.before == "f(" && s.arg == "integer n" && s.after == ", float x)", "signature parts: the first argument");
}

// go to definition, the places to follow, back and forward
void navigation()
{
    Model m = Model::build(split(kSample), real());
    Range d;
    std::string bi;
    expect(definitionAt(m, Pos{ 10, 37 }, d, bi) == Target::Declared && d.a == (Pos{ 1, 8 }), "definition: a call goes to its function");
    expect(definitionAt(m, Pos{ 10, 32 }, d, bi) == Target::Declared && d.a.line == 9, "definition: a use goes to its local");
    expect(definitionAt(m, Pos{ 10, 9 }, d, bi) == Target::Builtin && bi == "llSay", "definition: a built-in is the language's");
    expect(definitionAt(m, Pos{ 12, 6 }, d, bi) == Target::Builtin && bi == "touch_start", "definition: an event's name is the language's");
    expect(definitionAt(m, Pos{ 10, 2 }, d, bi) == Target::None, "definition: nothing on whitespace");
    expect(definitionAt(m, Pos{ 1, 9 }, d, bi) == Target::Declared && d.a == (Pos{ 1, 8 }), "definition: on the declaration itself");
    Model st = Model::build(split(U"default { state_entry() { @top; jump top; state two; } }\nstate two { state_entry() { } }"), real());
    expect(definitionAt(st, Pos{ 0, 39 }, d, bi) == Target::Declared && d.a.line == 0 && d.a.col == 27, "definition: a jump goes to its label");
    expect(definitionAt(st, Pos{ 0, 50 }, d, bi) == Target::Declared && d.a.line == 1, "definition: a state change goes to its state");
    auto f = followable(m, 10);
    expect(f.size() == 2 && f[0].a == (Pos{ 10, 32 }) && f[1].a == (Pos{ 10, 37 }), "followable: gA and f on the line, no built-ins");
    expect(followable(m, 9).size() == 1, "followable: not a declaration");
    History h;
    Pos to;
    h.jumped(Pos{ 1, 0 });
    expect(h.back(Pos{ 5, 0 }, to) && to == (Pos{ 1, 0 }), "history: back");
    expect(h.forward(Pos{ 1, 0 }, to) && to == (Pos{ 5, 0 }), "history: forward");
    expect(h.back(Pos{ 5, 0 }, to) && !h.back(Pos{ 1, 0 }, to), "history: nothing before the first jump");
    h.jumped(Pos{ 2, 0 });
    expect(!h.forward(Pos{ 2, 0 }, to), "history: a new jump drops forward");
    History many;
    for (size_t i = 0; i < 60; ++i)
        many.jumped(Pos{ i, 0 });
    int n = 0;
    while (many.back(Pos{ 99, 0 }, to))
        ++n;
    expect(n == 50, "history: at most kMost places");
}

// the uses of the name at the caret
void usesTest()
{
    Model m = Model::build(split(kSample), real());
    std::vector<Range> u;
    int on = -1;
    expect(usesOf(m, Pos{ 9, 16 }, u, on) && u.size() == 2 && on == 0 && u[1].a.line == 10, "uses: a local's declaration and use");
    expect(usesOf(m, Pos{ 10, 33 }, u, on) && on == 1, "uses: the caret's one");
    expect(usesOf(m, Pos{ 1, 8 }, u, on) && u.size() == 3 && u[0].a == (Pos{ 1, 8 }) && u[1].a.line == 9 && u[2].a.line == 10,
           "uses: a function declared and called twice, in order");
    expect(!usesOf(m, Pos{ 10, 9 }, u, on), "uses: none for a built-in");
    expect(!usesOf(m, Pos{ 10, 2 }, u, on), "uses: none on whitespace");
    expect(!usesOf(m, Pos{ 12, 6 }, u, on), "uses: none for an event");
    Model one = Model::build(split(U"integer gOnly;\ndefault { state_entry() { } }"), real());
    expect(!usesOf(one, Pos{ 0, 9 }, u, on), "uses: none for a name in one place");
}

// rename: what is renamed, and what is refused, in words
void renaming()
{
    Model m = Model::build(split(U"integer gDelay = 30;\nfloat gAlpha = 1.0;\n"
                                 U"default { state_entry() { llSetTimerEvent(gDelay); integer n = gDelay; } }"),
                           real());
    Refusal why;
    int s = renameTarget(m, Pos{ 2, 44 }, why);
    expect(s >= 0 && m.symbols()[size_t(s)].name == "gDelay", "rename: the name at the caret");
    expect(renameTarget(m, Pos{ 2, 30 }, why) < 0 && why == Refusal::Language, "rename: a built-in is the language's");
    expect(renameTarget(m, Pos{ 2, 13 }, why) < 0 && why == Refusal::Language, "rename: an event is the language's");
    expect(renameTarget(m, Pos{ 2, 2 }, why) < 0 && why == Refusal::Language, "rename: default is the language's");
    expect(renameTarget(m, Pos{ 2, 9 }, why) < 0 && why == Refusal::None, "rename: nothing there");
    expect(renameCheck(m, real(), s, U"gWait") == Refusal::None, "rename: a new name");
    expect(renameCheck(m, real(), s, U"gDelay") == Refusal::None, "rename: the same name");
    expect(renameCheck(m, real(), s, U"gAlpha") == Refusal::Taken, "rename: a global already declared");
    expect(renameCheck(m, real(), s, U"n") == Refusal::Taken, "rename: a local in reach at a use");
    int n = m.symbolAt(Pos{ 2, 60 });
    expect(n >= 0 && m.symbols()[size_t(n)].name == "n", "rename: the local n");
    expect(renameCheck(m, real(), n, U"gDelay") == Refusal::Taken, "rename: a use of the new name would be caught");
    expect(renameCheck(m, real(), n, U"gOther") == Refusal::None, "rename: a local to a free name");
    expect(renameCheck(m, real(), s, U"llSay") == Refusal::LanguageName, "rename: a name of the language");
    expect(renameCheck(m, real(), s, U"state") == Refusal::Keyword, "rename: a word of the language");
    expect(renameCheck(m, real(), s, U"2x") == Refusal::NotAName && renameCheck(m, real(), s, U"g Wait") == Refusal::NotAName, "rename: not a name");
    expect(renameCheck(m, real(), s, U"") == Refusal::Empty, "rename: empty");
    expect(renameRanges(m, s).size() == 3, "rename: the declaration and both uses");
    Model two = Model::build(split(U"f() { integer a; }\ng() { integer b; }\ndefault { state_entry() { } }"), real());
    const int a = two.symbolAt(Pos{ 0, 14 });
    expect(a >= 0 && renameCheck(two, real(), a, U"b") == Refusal::None, "rename: a name in another function is free");
}

// scripts/check/data/lsl: every ok/ script gives no mark; every bad/ one gives exactly its "// expect: line:col Msg" marks
void corpus()
{
    namespace fs = std::filesystem;
    const fs::path root = "scripts/check/data/lsl";
    if (!fs::is_directory(root / "ok") || !fs::is_directory(root / "bad"))
    {
        expect(false, "the corpus is there (run from the repository root)");
        return;
    }
    int files = 0;
    for (const char* dir : { "ok", "bad" })
    {
        std::vector<fs::path> paths;
        for (const auto& e : fs::directory_iterator(root / dir))
            if (e.path().extension() == ".lsl") paths.push_back(e.path());
        std::sort(paths.begin(), paths.end());
        for (const fs::path& p : paths)
        {
            ++files;
            auto lines = readLines(p);
            std::vector<std::string> want, got;
            for (const std::u32string& l : lines)
            {
                std::string s = ssedit::toUtf8(l);
                if (s.rfind("// expect: ", 0) == 0) want.push_back(s.substr(11));
            }
            const Model model = Model::build(lines, real());
            for (const Problem& pr : model.problems())
                got.push_back(std::to_string(pr.at.a.line + 1) + ":" + std::to_string(pr.at.a.col + 1) + " " + msgName(pr.msg));
            if (std::string(dir) == "ok") want.clear();
            else expect(!want.empty(), "a bad script says what it expects");
            if (want != got)
            {
                ++gFailures;
                std::printf("FAIL: %s\n", p.string().c_str());
                for (const auto& w : want)
                    std::printf("  want %s\n", w.c_str());
                for (const auto& g : got)
                    std::printf("  got  %s\n", g.c_str());
            }
        }
    }
    expect(files >= 60, "the corpus has its scripts");
}

// a 64 KB script, built 20 times: the best time is the cost of one check
void speed()
{
    std::u32string text = U"integer gTotal;\nlist gItems;\n";
    int n = 0;
    while (text.size() < 63 * 1024)
    {
        std::u32string i = ssedit::fromUtf8(std::to_string(n++));
        text += U"integer handle" + i + U"(integer channel, string message, key id)\n{\n"
                U"    list words = llParseString2List(llToLower(message), [\" \"], []);\n"
                U"    string command = llList2String(words, 0);\n"
                U"    if (command == \"add\" && id != NULL_KEY)\n    {\n"
                U"        gTotal += (integer)llList2String(words, 1) + channel;\n"
                U"        gItems += [command, <1.0, 2.0, 3.0> * llGetRot()];\n    }\n"
                U"    else if (command == \"say\")\n        llRegionSayTo(id, 0, (string)gTotal);\n"
                U"    return llGetListLength(gItems);\n}\n";
    }
    text += U"default\n{\n    state_entry()\n    {\n        llOwnerSay((string)handle0(1, \"add 2\", llGetOwner()));\n    }\n}\n";
    auto lines = split(text);
    double best = 1e9;
    for (int r = 0; r < 20; ++r)
    {
        auto t0 = std::chrono::steady_clock::now();
        Model m = Model::build(lines, real());
        auto t1 = std::chrono::steady_clock::now();
        expect(m.problems().empty(), "the speed script is clean");
        dump(m.problems());
        best = std::min(best, std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    expect(best < 5.0, "a 64 KB script is checked in under 5 ms");
    std::printf("64 KB script (%d functions) checked in %.2f ms\n", n, best);

    // a script with a mistake on most lines (pasted from elsewhere, half converted): still quick
    std::u32string bad;
    n = 0;
    while (bad.size() < 63 * 1024)
    {
        std::u32string i = ssedit::fromUtf8(std::to_string(n++));
        bad += U"fn" + i + U"(integer a)\n{\n    llSay(0 \"x\");\n    y" + i + U" = zz + a;\n    llOwnerSay(1, 2);\n"
               U"    intger q = a\n    return a;\n}\n";
    }
    bad += U"default { state_entry() { } }\n";
    auto badLines = split(bad);
    best = 1e9;
    size_t marks = 0;
    for (int r = 0; r < 10; ++r)
    {
        auto t0 = std::chrono::steady_clock::now();
        Model m = Model::build(badLines, real());
        auto t1 = std::chrono::steady_clock::now();
        marks = m.problems().size();
        best = std::min(best, std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    expect(best < 5.0, "a 64 KB script full of mistakes is checked in under 5 ms");
    expect(marks == kMaxProblems, "a script full of mistakes: the first kMaxProblems marks only (each costs the window words)");
    std::printf("64 KB script full of mistakes (%zu marks) checked in %.2f ms\n", marks, best);
}
} // namespace

void outlining()
{
    Model m = Model::build(split(kSample), real());
    auto  o = m.outline();
    expect((pathAt(o, Pos{ 10, 8 }) == std::vector<std::string>{ "default", "state_entry" }), "path: state and event at the caret");
    expect((pathAt(o, Pos{ 12, 30 }) == std::vector<std::string>{ "default", "touch_start" }), "path: another event");
    expect((pathAt(o, Pos{ 3, 8 }) == std::vector<std::string>{ "f" }), "path: a function");
    expect(pathAt(o, Pos{ 0, 3 }).empty(), "path: none outside every body");
    expect((pathAt(o, Pos{ 7, 9 }) == std::vector<std::string>{ "default" }), "path: a state, between its events");
    auto rows = outlineRows(o, "");
    using K   = OutlineRow::Kind;
    std::vector<K> kinds;
    for (const auto& r : rows)
        kinds.push_back(r.kind);
    expect((kinds == std::vector<K>{ K::Globals, K::Global, K::Functions, K::Function, K::States, K::State, K::Event, K::Event }), "outline: sections in order");
    expect(rows.size() == 8 && rows[1].name == "gA" && rows[1].type == "integer" && rows[3].type == "integer", "outline: a global's and a function's type");
    expect(rows.size() == 8 && rows[6].in == "default" && rows[6].at == (Pos{ 8, 4 }), "outline: an event's state and declaration");
    auto hit = outlineRows(o, "TOUCH");
    expect(hit.size() == 1 && hit[0].kind == K::Event && hit[0].name == "touch_start" && hit[0].in == "default" && hit[0].line == 12,
           "outline: a name found, with its state and line");
    expect(outlineRows(o, "zz").empty(), "outline: nothing found");
    Model none = Model::build(split(U"default { state_entry() { } }"), real());
    auto  r2   = outlineRows(none.outline(), "");
    expect(r2.size() == 3 && r2[0].kind == K::States, "outline: an empty section is left out");
}

int main()
{
    lexing();
    parsing();
    names();
    queries();
    deep();
    cascades();
    types();
    formatting();
    assist();
    hints();
    navigation();
    usesTest();
    renaming();
    outlining();
    corpus();
    speed();
    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("all LSL model tests pass\n");
    return 0;
}
