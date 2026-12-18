// #703 The LSL model's parser (checks while typing): the tokens read into a small tree, with the syntax problems.
// Hand-written recursive descent. After a mistake it reports once and skips to the end of that statement (the next
// ';' or a closing '}' at its own depth), so one mistake gives one mark; an event, function or state header met
// inside a body that was never closed ends that body (one "Expected }" mark) and is read as what it is.
#pragma once
#include "ssnewuilsl.h"
#include "ssnewuilsllex.h"

#include <vector>

namespace sslsl
{
enum class N : uint8_t
{
    Script,      // kids: globals, functions, states in text order
    Global,      // text name, type; kids: [initializer]
    Function,    // text name, type (Void: none); kids: params..., body (Block)
    Param,       // text name, type
    State,       // text name ("default" for the default state); kids: events
    Event,       // text name; kids: params..., body (Block)
    Block,       // kids: statements
    Decl,        // a local: text name, type; kids: [initializer]
    If,          // kids: condition, then, [else]
    For,         // kids: init (List), condition, step (List), body
    While,       // kids: condition, body
    Do,          // kids: body, condition
    Jump,        // text label
    Label,       // text label
    Return,      // kids: [value]
    StateChange, // text the state ("default")
    ExprStmt,    // kids: expression
    Empty,       // ';'
    List,        // an expression list (for's init and step): kids
    // expressions
    Name,     // text
    Int,      // text
    Float,    // text
    Str,      // text (with its quotes)
    VectorLit,   // kids: 3
    RotationLit, // kids: 4
    ListLit,     // kids: elements
    Call,        // text the name; kids: arguments
    Member,      // text the member (x, y, z, s); kids: the variable
    Unary,       // text the operator (- ! ~ ++ --); kids: operand
    Postfix,     // text the operator (++ --); kids: operand
    Binary,      // text the operator; kids: left, right
    Assign,      // text the operator (= += -= *= /= %=); kids: target, value
    Cast,        // type; kids: operand
    Paren,       // kids: expression
    Error        // where a mistake was
};

struct Node
{
    N                kind = N::Error;
    Range            range;  // the whole construct
    Range            nameAt; // its name's token (declarations, calls, names, labels, state changes)
    std::u32string   text;
    Type             type = Type::Unknown; // declared type (Global, Function, Param, Decl, Cast)
    std::vector<int> kids;                 // -1: an optional part left out
    // a call's: from after its '(' to its ')' (or, unclosed, to where reading stopped), and its commas
    Range                    inner;
    std::vector<ssedit::Pos> seps;
    // a mistake in it: a function's header (its parameters or type not known), a call's arguments (or a call never
    // closed). Its argument count and returns are not checked.
    bool broken = false;
};

struct Tree
{
    std::vector<Node> nodes;
    int               root = -1; // a Script node
};

// The depth past which nesting is reported (Msg::TooDeep) instead of read.
constexpr int kMaxDepth = 256;

Tree parse(const std::vector<Token>& tokens, std::vector<Problem>& problems);

// Step 2 of the check (ssnewuilsltypes.cpp): the types of values where one is needed. nodeSymbol[node] is the symbol a
// Name or Call node resolved to (-1: none, or a call to a function whose header is broken). Only what every compiler
// refuses; a type not known (Type::Unknown) never gives a mark.
void checkTypes(const Tree& t, const std::vector<int>& nodeSymbol, const std::vector<Symbol>& symbols, std::vector<Problem>& out);
} // namespace sslsl
