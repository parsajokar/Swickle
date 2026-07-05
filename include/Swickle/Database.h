#pragma once

#include "Swickle/Catalog.h"
#include "Swickle/Executor.h"
#include "Swickle/Pager.h"

#include <string>
#include <vector>

namespace Swickle {

// A SQL database backed by a single file: a Pager over the file, the system
// catalog, and an executor. Statements go in as text and come out as results.
class Database {
public:
    explicit Database(const std::string& path);

    bool IsOpen() const;
    const std::string& Path() const { return m_Path; }

    // Parse and execute one SQL statement. Throws SqlError on any error.
    ExecResult ExecuteSql(const std::string& sql);

    // Names of all tables, for REPL introspection.
    std::vector<std::string> TableNames();

    // Flush buffered writes to the underlying file.
    void Flush();

private:
    std::string m_Path;
    Pager m_Pager;
    Catalog m_Catalog;
    Executor m_Executor;
};

} // namespace Swickle
