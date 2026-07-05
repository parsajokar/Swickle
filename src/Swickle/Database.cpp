#include "Swickle/Database.h"

#include "Swickle/Parser.h"

namespace Swickle {

Database::Database(const std::string& path)
    : m_Path(path)
    , m_Pager(path)
    , m_Catalog(m_Pager)
    , m_Executor(m_Pager, m_Catalog)
{
    // Members are declared in dependency order: the pager opens the file and
    // loads the meta page, the catalog binds to it, then the executor to both.
}

bool Database::IsOpen() const
{
    return m_Pager.IsOpen();
}

ExecResult Database::ExecuteSql(const std::string& sql)
{
    return m_Executor.Execute(ParseStatement(sql));
}

std::vector<std::string> Database::TableNames()
{
    std::vector<std::string> names;
    for (const TableInfo& t : m_Catalog.ListTables()) {
        names.push_back(t.name);
    }
    return names;
}

void Database::Flush()
{
    m_Pager.Flush();
}

} // namespace Swickle
