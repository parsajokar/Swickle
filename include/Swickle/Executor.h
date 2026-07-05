#pragma once

#include "Swickle/Ast.h"
#include "Swickle/Catalog.h"
#include "Swickle/Pager.h"
#include "Swickle/Value.h"

#include <string>
#include <vector>

namespace Swickle {

// The rows and column headers produced by a SELECT.
struct ResultSet {
    std::vector<std::string> columns;
    std::vector<std::vector<Value>> rows;
};

// The outcome of executing one statement. `isQuery` is true only for SELECT, in
// which case `result` holds the rows; otherwise `message` describes the effect.
struct ExecResult {
    bool isQuery = false;
    ResultSet result;
    std::string message;
};

// Executes parsed statements against a catalog and its data trees. Throws
// SqlError for semantic problems (no such table/column, type errors, etc.).
class Executor {
public:
    Executor(Pager& pager, Catalog& catalog)
        : m_Pager(pager)
        , m_Catalog(catalog)
    {
    }

    ExecResult Execute(const Statement& stmt);

private:
    ExecResult ExecCreateTable(const CreateTableStmt& stmt);
    ExecResult ExecDropTable(const DropTableStmt& stmt);
    ExecResult ExecInsert(const InsertStmt& stmt);
    ExecResult ExecSelect(const SelectStmt& stmt);
    ExecResult ExecUpdate(const UpdateStmt& stmt);
    ExecResult ExecDelete(const DeleteStmt& stmt);

    Pager& m_Pager;
    Catalog& m_Catalog;
};

} // namespace Swickle
