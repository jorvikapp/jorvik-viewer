// #703 The script window's help with the script's own names (board 29, decision 28): completion that knows the
// script's functions, globals, locals and states, a name's signature for pointing and argument hints. Standard C++
// only, on the script model (ssnewuilsl.h), tested by scripts/check/test_lsl_model.cpp.
#pragma once

#include "ssnewuilsl.h"

#include <string>
#include <string_view>
#include <vector>

namespace sslsl
{
// A type's LSL word ("integer" ... "list"); "" for Void and Unknown.
const char* typeWord(Type t);

// How a name reads: a function's "vector colourAt(integer i, float fade)" (no return word when it gives no value), a
// variable's "integer gDelay".
std::string signature(const Symbol& s);

// One of the script's own names offered while typing.
struct NameRow
{
    int         symbol = -1;
    std::string name;
    SymKind     kind = SymKind::Global;
    Type        type = Type::Unknown;
    std::string params; // a function's "(float fade)"
    size_t      line = 0; // its declaration's, 0-based
};

// The script's own names in reach at `at` that start with `prefix` (case kept, as LSL is), nearest first: parameters
// and locals, then globals, functions, states; at most `most`. No labels, handlers or built-ins (the keyword file's
// list has those).
std::vector<NameRow> ownCompletions(const Model& m, ssedit::Pos at, std::string_view prefix, size_t most);

// Argument hints: the call around the caret, read from the text (a bounded scan, no model per keystroke).
struct CallHere
{
    std::string name;      // the function's
    int         arg = 0;   // the argument the place is in, from 0
    ssedit::Pos nameAt;    // where its name starts
};
// The innermost open call before `p`: read from 50 lines above it, strings and comments left out, with a stack of
// '(' (and the word before it), '[', '{' and a vector's '<' (a '<' where an expression starts: after '(', ',', '[',
// '=', return, an operator or a line's start); the commas at the call's own depth count its argument. A '(' with no
// name before it, or a control word's (if, for, while), is not a call. False when there is none.
bool callBefore(const std::vector<std::u32string>& lines, ssedit::Pos p, CallHere& out);

// A signature cut around the argument being typed: "vector colourAt(integer i, " + "float fade" + ")". Past the last
// argument nothing is marked.
struct SigParts
{
    std::string before, arg, after;
};
SigParts signatureParts(Type ret, std::string_view name, const std::vector<Type>& params, const std::vector<std::string>& names, int arg);
} // namespace sslsl
