#pragma once

#include "Swickle/Ast.h"

#include <string>

namespace Swickle {

// Parse exactly one SQL statement (an optional trailing ';' is allowed).
// Throws SqlError on any lexical or grammatical error.
Statement ParseStatement(const std::string& sql);

} // namespace Swickle
