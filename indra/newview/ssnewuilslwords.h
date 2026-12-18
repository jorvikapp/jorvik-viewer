// #703 The LSL model's built-in names (checks while typing) from the script editor's words (sswords: the region's
// keyword file once it arrived, the viewer's default before).
#pragma once
#include "ssnewuilsl.h"
#include "ssnewuiscriptwords.h"

#include <string>

namespace sslsl
{
// Each function (its return and argument types and names), event (its parameters) and constant (its type).
Builtins builtinsOf(const sswords::Set& words);
// builtinsOf(the LSL words), made again when sswords::version() moves. A Model holds pointers into it: one kept
// past a change of the words is built again.
const Builtins& lslBuiltins();
// A check's problem in the script window's words (strings.xml NewUILsl*): the script window's marks, the Upload window's
// script pane.
std::string lslProblemWords(const Problem& p);
} // namespace sslsl
