#pragma once

#include "Swickle/Ast.h"
#include "Swickle/Column.h"
#include "Swickle/Value.h"

#include <string>
#include <vector>

namespace Swickle {

// Pure expression evaluation over a decoded row (no storage access). NULL uses
// SQL three-valued logic: "unknown" propagates through operators, and a WHERE
// filter treats anything not definitely true as a miss.

// -1 if the schema has no such column.
int ColumnIndex(const std::vector<Column>& cols, const std::string& name);

// Throws SqlError on unknown columns, type mismatches, or division by zero.
Value Eval(const Expr* expr, const std::vector<Column>& cols,
    const std::vector<Value>& row);

// A null `where` matches every row.
bool WherePasses(const Expr* where, const std::vector<Column>& cols,
    const std::vector<Value>& row);

} // namespace Swickle
