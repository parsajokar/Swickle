#pragma once

#include "Swickle/Ast.h"
#include "Swickle/Column.h"
#include "Swickle/Value.h"

#include <string>
#include <vector>

namespace Swickle {

int ColumnIndex(const std::vector<Column>& cols, const std::string& name);

Value Eval(const Expr* expr, const std::vector<Column>& cols,
    const std::vector<Value>& row);

bool WherePasses(const Expr* where, const std::vector<Column>& cols,
    const std::vector<Value>& row);

} // namespace Swickle
