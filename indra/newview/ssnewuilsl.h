// #703 The script window's LSL model: the script read into names and problems, our own code, no viewer types, tested
// on the host (scripts/check/test_lsl_model.cpp, check lsl-model). Positions are the editor's (ssedit::Pos: line,
// column in char32 units). One model serves the check while typing (with its types, ssnewuilsltypes.cpp) and every
// IDE feature built on it: completion, hover and argument hints (ssnewuilslassist.h), go to definition, uses and
// rename (ssnewuilslnav.h), the outline (ssnewuilsloutline.h) and folding (Model::folds). Format
// (ssnewuilslformat.h) reads the text's structure itself.
//
// The check is conservative: it reports only what every server compiler (LSO2, Mono, LSL on the Luau VM) rejects, and
// only where the language's behaviour is certain. When in doubt it says nothing.
#pragma once
#include "ssnewuicodeedit.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace sslsl
{
enum class Type : uint8_t
{
    Void,
    Integer,
    Float,
    String,
    Key,
    Vector,
    Rotation,
    List,
    Unknown
};

// "integer", "float", "string", "key", "vector", "rotation"/"quaternion", "list"; "" and "void" are Void; anything
// else Unknown.
Type typeOf(std::u32string_view word);
Type typeOf(std::string_view word);

using Range = ssedit::Range;

// What a problem says; the window turns it into words (strings.xml NewUILsl*) with the problem's arguments.
// The most problems a model keeps (the first ones in the text): past these a script is mostly mistakes, and each one
// shown costs the window its words and a mark.
constexpr size_t kMaxProblems = 500;

enum class Msg : uint8_t
{
    Expected,        // args: what was expected (";", ")", "an expression", "a state", ...)
    TooDeep,         // nested too deeply to read
    UnknownName,     // args: the name
    UnknownFunction, // args: the name
    UnknownState,    // args: the name
    UnknownLabel,    // args: the name
    UnknownEvent,    // args: the name
    Duplicate,       // args: the name
    ArgCount,        // args: the function, the count it takes, the count given
    EventParams,     // args: the event, its parameters as the keyword file has them ("integer NumberOfTouches")
    DuplicateEvent,  // args: the event
    ReturnValue,     // a value returned where nothing can be
    ReturnNoValue,   // no value returned from a function with a type
    NoDefault,       // no default state
    Unclosed,        // a string or block comment never closed: {"string"} or {"comment"}
    // step 2 of the check (ssnewuilsltypes.cpp): types, by their LSL words ("integer" ... "list")
    WrongType,       // args: the type wanted, the type given (an initializer, a plain '=', a return)
    ArgType,         // args: the function, the argument's number from 1, the type wanted, the type given
    NoValue,         // args: the function: a call with no value used as one
    Operands         // args: the operator, the left's type, the right's: a string or key with a number, vector or rotation
};

struct Problem
{
    Range                    at;
    Msg                      msg = Msg::Expected;
    std::vector<std::string> args; // UTF-8
};

// A name of the language (from the region's keyword file): a function, an event or a constant.
struct Builtin
{
    enum class Kind : uint8_t
    {
        Function,
        Event,
        Constant
    } kind = Kind::Function;
    Type                     ret = Type::Void; // a function's return, a constant's type
    std::vector<Type>        params;           // a function's arguments, an event's parameters
    std::vector<std::string> paramNames;
};

class Builtins
{
public:
    void           add(std::string name, Builtin b) { mNames[std::move(name)] = std::move(b); }
    const Builtin* find(std::u32string_view name) const;
    bool           empty() const { return mNames.empty(); }
    // complete: these are all the names the script can use (the region's own list, on Second Life). Only then is a
    // name found nowhere marked unknown; the argument counts of the names known are checked either way.
    void           setComplete(bool c) { mComplete = c; }
    bool           complete() const { return mComplete && !mNames.empty(); }

private:
    std::unordered_map<std::string, Builtin> mNames;
    bool                                     mComplete = true;
};

enum class SymKind : uint8_t
{
    Global,
    Local,
    Param,
    Function,
    State,
    Label,
    Handler, // an event's handler in a state
    Builtin  // a built-in name the script uses
};

struct Symbol
{
    SymKind                  kind = SymKind::Global;
    std::string              name; // UTF-8
    Type                     type = Type::Unknown; // a variable's, a function's return (Void: none)
    Range                    decl;  // its name where declared (empty for a built-in)
    Range                    body;  // a function's, state's or handler's whole extent; empty otherwise
    int                      scope = 0;
    std::vector<Range>       uses;
    std::vector<Type>        params; // a function's or handler's
    std::vector<std::string> paramNames;
    const Builtin*           builtin = nullptr; // a built-in's (and a handler's event) entry
};

struct Scope
{
    int              parent = -1; // scope 0 is the script's
    Range            extent;
    std::vector<int> symbols;
};

// The call around a place: the function (a symbol, -1 unknown), its name, and which argument the place is in.
struct Call
{
    int         symbol = -1;
    std::string name;
    int         arg = 0;
    Range       nameAt;
};

struct OutlineItem
{
    SymKind                  kind = SymKind::Global;
    std::string              name;
    Range                    decl, body;
    std::vector<OutlineItem> children; // a state's handlers
    Type                     type = Type::Unknown; // a global's, a function's return (Void: none)
};

struct Options
{
    bool check = true; // false: no problems (the preprocessor on, the setting off); names and queries still built
};

// The script read: its problems, its names and where they are used. Holds pointers into the Builtins it was built
// with, which must outlive it.
class Model
{
public:
    static Model build(const std::vector<std::u32string>& lines, const Builtins& b, Options o = {});

    const std::vector<Problem>& problems() const { return mProblems; }
    const std::vector<Symbol>&  symbols() const { return mSymbols; }
    const std::vector<Scope>&   scopes() const { return mScopes; }

    // The symbol whose declaration or a use is at p (a name ending at p counts), -1 none.
    int symbolAt(ssedit::Pos p) const;
    // The names in reach at p, innermost first, one per name: parameters, locals declared before p, labels of the
    // function or event, globals, functions, states. Not the built-ins (completion has the keyword file's).
    std::vector<int> visibleAt(ssedit::Pos p) const;
    // The innermost call whose parentheses hold p, and the argument p is in (by the commas before it).
    bool callAt(ssedit::Pos p, Call& c) const;
    // Globals and functions, then states with their events, in the text's order.
    std::vector<OutlineItem> outline() const;
    // What can fold: functions, states, events and blocks over two lines or more, one a starting line (the outer).
    std::vector<Range> folds() const;

private:
    friend class ModelBuilder;
    struct CallSite
    {
        int                      symbol = -1;
        std::string              name;
        Range                    nameAt, inner;
        std::vector<ssedit::Pos> seps;
    };
    std::vector<Problem>  mProblems;
    std::vector<Symbol>   mSymbols;
    std::vector<Scope>    mScopes;
    std::vector<CallSite> mCalls;
};
} // namespace sslsl
