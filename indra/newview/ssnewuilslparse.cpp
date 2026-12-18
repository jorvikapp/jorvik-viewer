// #703 The LSL model's parser (checks while typing). See ssnewuilslparse.h.
#include "ssnewuilslparse.h"

#include <algorithm>
#include <utility>

namespace sslsl
{
Type typeOf(std::u32string_view w)
{
    if (w.empty() || w == U"void") return Type::Void;
    if (w == U"integer") return Type::Integer;
    if (w == U"float") return Type::Float;
    if (w == U"string") return Type::String;
    if (w == U"key") return Type::Key;
    if (w == U"vector") return Type::Vector;
    if (w == U"rotation" || w == U"quaternion") return Type::Rotation;
    if (w == U"list") return Type::List;
    return Type::Unknown;
}

Type typeOf(std::string_view w)
{
    std::u32string u(w.begin(), w.end()); // the type words are ASCII
    return typeOf(std::u32string_view(u));
}

namespace
{
// LSL's binary operators, loosest first (&& and || bind alike); assignment is looser still and right to left.
int precedence(const Token& t)
{
    if (t.t != T::Op) return -1;
    const std::u32string& o = t.text;
    if (o == U"&&" || o == U"||") return 0;
    if (o == U"|") return 1;
    if (o == U"^") return 2;
    if (o == U"&") return 3;
    if (o == U"==" || o == U"!=") return 4;
    if (o == U"<" || o == U"<=" || o == U">" || o == U">=") return 5;
    if (o == U"<<" || o == U">>") return 6;
    if (o == U"+" || o == U"-") return 7;
    if (o == U"*" || o == U"/" || o == U"%") return 8;
    return -1;
}

bool isAssign(const Token& t)
{
    return t.t == T::Op && (t.text == U"=" || t.text == U"+=" || t.text == U"-=" || t.text == U"*=" || t.text == U"/=" ||
                            t.text == U"%=");
}

class Parser
{
public:
    Parser(const std::vector<Token>& tokens, std::vector<Problem>& problems) : k(tokens), probs(problems) {}

    Tree run()
    {
        t.root = node(N::Script, Range{ k.front().a, k.back().b });
        bool seenState = false, seenDefault = false, afterStates = false;
        while (cur().t != T::End)
        {
            errored = synced = unwinding = false;
            size_t start = i;
            int item = -1;
            if (cur().t == T::KwDefault || cur().t == T::KwState)
            {
                if (cur().t == T::KwState && !seenDefault)
                {
                    expected("default", false);
                    errored = false;
                }
                seenDefault |= cur().t == T::KwDefault;
                seenState = true;
                item = parseState();
            }
            else if (seenState)
            {
                // nothing but states after the states: one mark, then on to the next state
                if (!afterStates) expected("a state", false);
                afterStates = true;
                advance();
                while (cur().t != T::End && !stateHeaderAhead())
                    advance();
                continue;
            }
            else if ((cur().t == T::KwType || cur().t == T::Ident) && at(1).t == T::Ident && isOp(at(2), U"("))
                item = parseFunction(true);
            else if (cur().t == T::KwType || (cur().t == T::Ident && at(1).t == T::Ident))
                item = parseGlobal();
            else if (cur().t == T::Ident && isOp(at(1), U"(") && functionHeaderAhead())
                item = parseFunction(false);
            else
                expected("a declaration or a state", false);
            if (item >= 0) t.nodes[t.root].kids.push_back(item);
            if (errored && !unwinding && !synced) recover();
            if (i == start) advance();
        }
        return std::move(t);
    }

private:
    const std::vector<Token>& k;
    std::vector<Problem>&     probs;
    Tree                      t;
    size_t                    i = 0;
    int                       depth = 0;
    bool errored = false;   // a mistake in this statement: the rest of it is not checked
    bool synced = false;    // the mistake was a ';' missing at a line's end: read on from the next line
    bool unwinding = false; // a header met in a body never closed: the bodies end without more marks
    bool silent = false;    // an unclosed string or comment was marked: nothing after it is
    bool vecTail = false;   // reading a vector's last element: a '>' closes it unless an operand follows

    // a token that only starts an operand (so a '>' before it compares, as the grammar shifts it)
    static bool startsOperand(const Token& x)
    {
        return x.t == T::Ident || x.t == T::Int || x.t == T::Float || x.t == T::Str || isOp(x, U"(") || isOp(x, U"[") ||
               isOp(x, U"!") || isOp(x, U"~");
    }
    // nested brackets: their '>' are comparisons again
    struct Flat
    {
        Parser& p;
        bool    was;
        explicit Flat(Parser& parser) : p(parser), was(parser.vecTail) { p.vecTail = false; }
        ~Flat() { p.vecTail = was; }
    };

    const Token& cur() const { return k[i]; }
    const Token& at(size_t j) const { return k[std::min(i + j, k.size() - 1)]; }
    const Token& prev() const { return k[i ? i - 1 : 0]; }
    static bool  isOp(const Token& x, const char32_t* o) { return x.t == T::Op && x.text == o; }
    bool         op(const char32_t* o) const { return isOp(cur(), o); }
    void         advance()
    {
        if (cur().t != T::End) ++i;
    }
    bool accept(const char32_t* o)
    {
        if (!op(o)) return false;
        ++i;
        return true;
    }

    int node(N kind, Range r)
    {
        Node n;
        n.kind = kind;
        n.range = r;
        t.nodes.push_back(std::move(n));
        return (int)t.nodes.size() - 1;
    }
    // the kid is made first: making it may move the nodes
    void addKid(int parent, int kid) { t.nodes[parent].kids.push_back(kid); }
    int nodeHere(N kind) { return node(kind, Range{ cur().a, cur().b }); }
    void close(int n) { t.nodes[n].range.b = std::max(t.nodes[n].range.a, prev().b); }
    int errorNode() { return nodeHere(N::Error); }

    void report(Range r, Msg m, std::vector<std::string> args = {})
    {
        if (errored) return;
        errored = true;
        if (silent || probs.size() >= kMaxProblems) return;
        if (!probs.empty() && probs.back().at.a.line == r.a.line) return; // one mark a line
        probs.push_back(Problem{ r, m, std::move(args) });
    }
    // a closer (';' ')' ']' '}' '>' ',') missing is marked right after the token before; the rest at the token met
    void expected(const char* what, bool closer)
    {
        if (cur().t == T::Bad)
        {
            // an unclosed string or comment: the rest of the text is inside it, so it is the one mark
            report(Range{ cur().a, cur().b }, Msg::Unclosed, { cur().text.rfind(U"/*", 0) == 0 ? "comment" : "string" });
            silent = true;
            return;
        }
        Range r = closer && i > 0 ? Range{ prev().b, prev().b } : Range{ cur().a, cur().b };
        report(r, Msg::Expected, { what });
    }
    bool expect(const char32_t* o, const char* what)
    {
        if (accept(o)) return true;
        bool closer = std::u32string_view(o).find_first_of(U";)]}>,") == 0;
        expected(what, closer);
        return false;
    }
    void expectSemi()
    {
        if (accept(U";")) return;
        bool was = errored;
        expected(";", true);
        if (!was && cur().a.line > prev().b.line) synced = true; // the ';' at a line's end: the next line is read
    }

    // a name where a type goes ("intger count", "intger foo("): one mark, then read on as a declaration of no known type
    void unknownType()
    {
        if (cur().t != T::Ident) return;
        expected("a type", false);
        errored = false;
    }

    // "name(" whose ')' is followed by '{' (a function, its parameters maybe mistyped)
    bool functionHeaderAhead() const
    {
        if (isOp(at(2), U")") || at(2).t == T::KwType) return true;
        int d = 0;
        for (size_t j = i + 1; j < k.size(); ++j)
        {
            const Token& x = k[j];
            if (x.t == T::End || isOp(x, U"{") || isOp(x, U"}") || isOp(x, U";")) return false;
            if (isOp(x, U"(")) ++d;
            else if (isOp(x, U")") && --d == 0) return j + 1 < k.size() && isOp(k[j + 1], U"{");
        }
        return false;
    }

    // a state's header ("default {", "state name {")
    bool stateHeaderAhead() const
    {
        return (cur().t == T::KwDefault && isOp(at(1), U"{")) ||
               (cur().t == T::KwState && at(1).t == T::Ident && isOp(at(2), U"{"));
    }
    // an event's or function's header ("name() {", "name(type", "type name(")
    bool handlerHeaderAhead() const
    {
        if (cur().t == T::KwType && at(1).t == T::Ident && isOp(at(2), U"(")) return true;
        return cur().t == T::Ident && isOp(at(1), U"(") && ((isOp(at(2), U")") && isOp(at(3), U"{")) || at(2).t == T::KwType);
    }

    // after a mistake: on to the end of the statement (a ';' or a closed '{...}' at its depth), stopping before a
    // '}' that closes the body or a header
    void recover()
    {
        int d = 0;
        while (cur().t != T::End)
        {
            if (d == 0 && (stateHeaderAhead() || handlerHeaderAhead())) return;
            if (op(U"{"))
                ++d;
            else if (op(U"}"))
            {
                if (d == 0) return;
                if (--d == 0)
                {
                    advance();
                    return;
                }
            }
            else if (d == 0 && op(U";"))
            {
                advance();
                return;
            }
            advance();
        }
    }

    struct Deeper
    {
        Parser& p;
        bool    ok;
        explicit Deeper(Parser& parser) : p(parser), ok(++parser.depth <= kMaxDepth)
        {
            if (!ok) p.report(Range{ p.cur().a, p.cur().b }, Msg::TooDeep);
        }
        ~Deeper() { --p.depth; }
    };

    // ---- declarations ----

    bool parseParams(int owner)
    {
        if (!expect(U"(", "(")) return false;
        if (accept(U")")) return true;
        while (true)
        {
            if (cur().t == T::Ident && at(1).t == T::Ident)
                unknownType(); // "intger a": the parameter kept, of no known type
            else if (cur().t != T::KwType)
            {
                expected("a type", false);
                return false;
            }
            Type ty = typeOf(cur().text);
            Range from{ cur().a, cur().b };
            advance();
            if (cur().t != T::Ident)
            {
                expected("a name", false);
                return false;
            }
            int p = node(N::Param, Range{ from.a, cur().b });
            t.nodes[p].text = cur().text;
            t.nodes[p].nameAt = Range{ cur().a, cur().b };
            t.nodes[p].type = ty;
            t.nodes[owner].kids.push_back(p);
            advance();
            if (accept(U")")) return true;
            if (!expect(U",", ")")) return false;
        }
    }

    // a header's mistake: on to its body
    void skipToBody()
    {
        while (cur().t != T::End && !op(U"{") && !op(U"}") && !op(U";") && !stateHeaderAhead())
            advance();
    }

    int parseBody(int owner)
    {
        errored = synced = false;
        if (!op(U"{"))
        {
            expected("{", false);
            return -1;
        }
        int b = parseBlock();
        t.nodes[owner].kids.push_back(b);
        return b;
    }

    int parseFunction(bool typed)
    {
        int f = nodeHere(N::Function);
        t.nodes[f].type = typed ? typeOf(cur().text) : Type::Void;
        if (typed)
        {
            t.nodes[f].broken = cur().t != T::KwType;
            unknownType();
            advance();
        }
        t.nodes[f].text = cur().text;
        t.nodes[f].nameAt = Range{ cur().a, cur().b };
        advance();
        if (!parseParams(f))
        {
            t.nodes[f].broken = true;
            skipToBody();
            if (!op(U"{")) return f; // the header's mark is the one
        }
        parseBody(f);
        close(f);
        return f;
    }

    int parseGlobal()
    {
        int g = nodeHere(N::Global);
        t.nodes[g].type = typeOf(cur().text);
        unknownType();
        advance();
        if (cur().t != T::Ident)
        {
            expected("a name", false);
            return g;
        }
        t.nodes[g].text = cur().text;
        t.nodes[g].nameAt = Range{ cur().a, cur().b };
        advance();
        if (accept(U"="))
        {
            int e = parseExpr();
            t.nodes[g].kids.push_back(e);
        }
        if (!errored) expectSemi();
        close(g);
        return g;
    }

    int parseState()
    {
        int s = nodeHere(N::State);
        if (cur().t == T::KwDefault)
        {
            t.nodes[s].text = U"default";
            t.nodes[s].nameAt = Range{ cur().a, cur().b };
            advance();
        }
        else
        {
            advance();
            if (cur().t != T::Ident)
            {
                expected("a state name", false);
                return s;
            }
            t.nodes[s].text = cur().text;
            t.nodes[s].nameAt = Range{ cur().a, cur().b };
            advance();
        }
        if (!expect(U"{", "{")) return s;
        while (true)
        {
            errored = synced = false;
            if (accept(U"}")) break;
            if (cur().t == T::End || stateHeaderAhead())
            {
                if (!unwinding) expected("}", true);
                unwinding = true;
                break;
            }
            if (cur().t == T::Ident && isOp(at(1), U"("))
            {
                unwinding = false;
                addKid(s, parseEvent());
                continue;
            }
            unwinding = false;
            expected("an event", false);
            size_t start = i;
            recover();
            if (i == start) advance();
        }
        close(s);
        return s;
    }

    int parseEvent()
    {
        int e = nodeHere(N::Event);
        t.nodes[e].text = cur().text;
        t.nodes[e].nameAt = Range{ cur().a, cur().b };
        advance();
        if (!parseParams(e))
        {
            t.nodes[e].broken = true;
            skipToBody();
            if (!op(U"{")) return e; // the header's mark is the one
        }
        parseBody(e);
        close(e);
        return e;
    }

    // ---- statements ----

    int parseBlock()
    {
        int b = nodeHere(N::Block);
        advance(); // '{'
        while (true)
        {
            if (accept(U"}")) break;
            if (cur().t == T::End || stateHeaderAhead() || handlerHeaderAhead())
            {
                if (!unwinding)
                {
                    errored = false;
                    expected("}", true);
                }
                unwinding = true;
                break;
            }
            int s = parseStatement();
            if (s >= 0) t.nodes[b].kids.push_back(s);
            if (unwinding) break;
        }
        close(b);
        return b;
    }

    int parseStatement()
    {
        errored = synced = false;
        Deeper d(*this);
        if (!d.ok)
        {
            recover();
            errored = false;
            return -1;
        }
        int s = statement();
        if (errored && !unwinding && !synced) recover();
        errored = synced = false;
        return s;
    }

    int statement()
    {
        const Token& h = cur();
        if (isOp(h, U";"))
        {
            int s = nodeHere(N::Empty);
            advance();
            return s;
        }
        if (isOp(h, U"{")) return parseBlock();
        if (h.t == T::KwType || (h.t == T::Ident && at(1).t == T::Ident))
        {
            int s = nodeHere(N::Decl);
            t.nodes[s].type = typeOf(h.text);
            unknownType();
            advance();
            if (cur().t != T::Ident)
            {
                expected("a name", false);
                return s;
            }
            t.nodes[s].text = cur().text;
            t.nodes[s].nameAt = Range{ cur().a, cur().b };
            advance();
            if (accept(U"="))
            {
                int e = parseExpr();
                t.nodes[s].kids.push_back(e);
            }
            if (!errored) expectSemi();
            close(s);
            return s;
        }
        if (h.t == T::KwIf)
        {
            // an "else if" chain is read in a loop, so a long one does not nest the reading
            std::vector<int> chain;
            while (true)
            {
                int s = nodeHere(N::If);
                if (!chain.empty()) addKid(chain.back(), s);
                chain.push_back(s);
                advance();
                int c = condition();
                if (errored) break;
                addKid(s, c);
                addKid(s, parseStatement());
                if (cur().t != T::KwElse || unwinding) break;
                advance();
                if (cur().t == T::KwIf) continue;
                addKid(s, parseStatement());
                break;
            }
            for (int s : chain)
                close(s);
            return chain.front();
        }
        if (h.t == T::KwWhile)
        {
            int s = nodeHere(N::While);
            advance();
            int c = condition();
            if (errored) return s;
            t.nodes[s].kids.push_back(c);
            addKid(s, parseStatement());
            close(s);
            return s;
        }
        if (h.t == T::KwDo)
        {
            int s = nodeHere(N::Do);
            advance();
            addKid(s, parseStatement());
            if (unwinding) return s;
            if (cur().t != T::KwWhile)
            {
                expected("while", false);
                return s;
            }
            advance();
            int c = condition();
            if (errored) return s;
            t.nodes[s].kids.push_back(c);
            expectSemi();
            close(s);
            return s;
        }
        if (h.t == T::KwFor)
        {
            int s = nodeHere(N::For);
            advance();
            if (!expect(U"(", "(")) return s;
            addKid(s, exprList(U";"));
            if (errored || !expect(U";", ";")) return s;
            if (op(U";")) // (the condition is not optional: "for (;;)" does not compile, confirmed in world)
            {
                expected("an expression", false);
                return s;
            }
            addKid(s, parseExpr());
            if (errored || !expect(U";", ";")) return s;
            addKid(s, exprList(U")"));
            if (errored || !expect(U")", ")")) return s;
            addKid(s, parseStatement());
            close(s);
            return s;
        }
        if (h.t == T::KwJump || isOp(h, U"@"))
        {
            int s = nodeHere(h.t == T::KwJump ? N::Jump : N::Label);
            advance();
            if (cur().t != T::Ident)
            {
                expected("a label", false);
                return s;
            }
            t.nodes[s].text = cur().text;
            t.nodes[s].nameAt = Range{ cur().a, cur().b };
            advance();
            expectSemi();
            close(s);
            return s;
        }
        if (h.t == T::KwReturn)
        {
            int s = nodeHere(N::Return);
            advance();
            if (!op(U";"))
            {
                int e = parseExpr();
                t.nodes[s].kids.push_back(e);
            }
            if (!errored) expectSemi();
            close(s);
            return s;
        }
        if (h.t == T::KwState)
        {
            int s = nodeHere(N::StateChange);
            advance();
            if (cur().t != T::Ident && cur().t != T::KwDefault)
            {
                expected("a state name", false);
                return s;
            }
            t.nodes[s].text = cur().t == T::KwDefault ? std::u32string(U"default") : cur().text;
            t.nodes[s].nameAt = Range{ cur().a, cur().b };
            advance();
            expectSemi();
            close(s);
            return s;
        }
        if (h.t == T::KwElse || h.t == T::KwDefault || h.t == T::KwState || isOp(h, U"}"))
        {
            expected("a statement", false);
            return -1;
        }
        int s = nodeHere(N::ExprStmt);
        int e = parseExpr();
        t.nodes[s].kids.push_back(e);
        if (!errored) expectSemi();
        close(s);
        return s;
    }

    // "( expression )"
    int condition()
    {
        if (!expect(U"(", "(")) return -1;
        int c = parseExpr();
        if (!errored) expect(U")", ")");
        return c;
    }

    // expressions separated by ',' up to `end` (for's parts; may be empty)
    int exprList(const char32_t* end)
    {
        int l = nodeHere(N::List);
        if (op(end)) return l;
        while (!errored)
        {
            addKid(l, parseExpr());
            if (!accept(U",")) break;
        }
        close(l);
        return l;
    }

    // ---- expressions ----

    int parseExpr()
    {
        if (errored) return errorNode();
        size_t start = i;
        int left = parseBinary(0);
        if (errored || !isAssign(cur())) return left;
        // "a = b = c" groups to the right; read in a loop, so a long chain does not nest the reading
        std::vector<int> chain;
        while (!errored && isAssign(cur()))
        {
            int a = node(N::Assign, Range{ k[start].a, cur().b });
            t.nodes[a].text = cur().text;
            t.nodes[a].kids = { left, -1 };
            chain.push_back(a);
            advance();
            start = i;
            left = parseBinary(0);
        }
        for (size_t j = chain.size(); j-- > 0;)
        {
            t.nodes[chain[j]].kids[1] = left;
            close(chain[j]);
            left = chain[j];
        }
        return left;
    }

    int parseBinary(int minPrec)
    {
        if (errored) return errorNode();
        size_t start = i;
        int left = parseUnary();
        while (!errored)
        {
            int p = precedence(cur());
            if (p < minPrec) break;
            if (vecTail && op(U">") && !startsOperand(at(1))) break; // the vector's own '>'
            int b = node(N::Binary, Range{ k[start].a, cur().b });
            t.nodes[b].text = cur().text;
            advance();
            int right = parseBinary(p + 1);
            t.nodes[b].kids = { left, right };
            close(b);
            left = b;
        }
        return left;
    }

    int parseUnary()
    {
        if (errored) return errorNode();
        Deeper d(*this);
        if (!d.ok) return errorNode();
        if (op(U"-") || op(U"!") || op(U"~") || op(U"++") || op(U"--"))
        {
            int u = nodeHere(N::Unary);
            t.nodes[u].text = cur().text;
            advance();
            int x = parseUnary();
            t.nodes[u].kids = { x };
            close(u);
            return u;
        }
        if (op(U"(") && at(1).t == T::KwType && isOp(at(2), U")"))
        {
            int c = nodeHere(N::Cast);
            t.nodes[c].type = typeOf(at(1).text);
            i += 3;
            int x = parseUnary();
            t.nodes[c].kids = { x };
            close(c);
            return c;
        }
        int e = parsePrimary();
        while (!errored)
        {
            if (op(U"."))
            {
                advance();
                if (cur().t != T::Ident)
                {
                    expected("a member", false);
                    break;
                }
                int m = node(N::Member, Range{ t.nodes[e].range.a, cur().b });
                t.nodes[m].text = cur().text;
                t.nodes[m].nameAt = Range{ cur().a, cur().b };
                t.nodes[m].kids = { e };
                advance();
                e = m;
            }
            else if (op(U"++") || op(U"--"))
            {
                int p = node(N::Postfix, Range{ t.nodes[e].range.a, cur().b });
                t.nodes[p].text = cur().text;
                t.nodes[p].kids = { e };
                advance();
                e = p;
            }
            else
                break;
        }
        return e;
    }

    int parsePrimary()
    {
        const Token& h = cur();
        if (h.t == T::Int || h.t == T::Float || h.t == T::Str)
        {
            int n = nodeHere(h.t == T::Int ? N::Int : h.t == T::Float ? N::Float : N::Str);
            t.nodes[n].text = h.text;
            advance();
            return n;
        }
        if (h.t == T::Ident)
        {
            bool call = isOp(at(1), U"(");
            int n = nodeHere(call ? N::Call : N::Name);
            t.nodes[n].text = h.text;
            t.nodes[n].nameAt = Range{ h.a, h.b };
            advance();
            if (call)
            {
                Flat flat(*this);
                advance(); // '('
                t.nodes[n].inner.a = prev().b;
                bool closed = false;
                if (op(U")"))
                    closed = true;
                else
                {
                    while (!errored)
                    {
                        int a = parseExpr();
                        t.nodes[n].kids.push_back(a);
                        if (errored || op(U")"))
                        {
                            closed = !errored;
                            break;
                        }
                        if (op(U",")) t.nodes[n].seps.push_back(cur().a);
                        if (!expect(U",", ")")) break;
                    }
                }
                t.nodes[n].inner.b = std::max(t.nodes[n].inner.a, cur().a);
                t.nodes[n].broken = !closed;
                if (closed) advance();
                close(n);
            }
            return n;
        }
        if (isOp(h, U"("))
        {
            Flat flat(*this);
            int p = nodeHere(N::Paren);
            advance();
            int e = parseExpr();
            t.nodes[p].kids = { e };
            if (!errored) expect(U")", ")");
            close(p);
            return p;
        }
        if (isOp(h, U"<"))
        {
            // <x, y, z> or <x, y, z, s>: in the last element a '>' closes it unless an operand follows (then it compares,
            // as the grammar reads "<1, 2, a > b>")
            Flat flat(*this);
            int v = nodeHere(N::VectorLit);
            advance();
            for (int n = 0; n < 2 && !errored; ++n)
            {
                addKid(v, parseExpr());
                if (!errored) expect(U",", ",");
            }
            if (errored) return v;
            vecTail = true;
            addKid(v, parseBinary(0));
            if (!errored && accept(U","))
            {
                t.nodes[v].kind = N::RotationLit;
                addKid(v, parseBinary(0));
            }
            vecTail = false;
            if (!errored) expect(U">", ">");
            close(v);
            return v;
        }
        if (isOp(h, U"["))
        {
            Flat flat(*this);
            int l = nodeHere(N::ListLit);
            advance();
            if (!accept(U"]"))
            {
                while (!errored)
                {
                    addKid(l, parseExpr());
                    if (errored) break;
                    if (accept(U"]")) break;
                    if (!expect(U",", "]")) break;
                }
            }
            close(l);
            return l;
        }
        expected("an expression", false);
        return errorNode();
    }
};
} // namespace

Tree parse(const std::vector<Token>& tokens, std::vector<Problem>& problems)
{
    if (tokens.empty())
    {
        Tree t;
        t.nodes.push_back(Node{});
        t.nodes[0].kind = N::Script;
        t.root = 0;
        return t;
    }
    return Parser(tokens, problems).run();
}
} // namespace sslsl
