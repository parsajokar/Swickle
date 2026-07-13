#pragma once

#include "Swickle/Ast.h"

#include <string>

namespace Swickle {

Statement ParseStatement(const std::string& sql);

} // namespace Swickle
