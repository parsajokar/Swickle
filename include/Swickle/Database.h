#pragma once

#include "Swickle/Catalog.h"
#include "Swickle/Executor.h"
#include "Swickle/Pager.h"

#include <string>
#include <vector>

namespace Swickle {

class Database {
public:
    explicit Database(const std::string& path);

    bool IsOpen() const;
    const std::string& Path() const { return m_Path; }

    ExecResult ExecuteSql(const std::string& sql);
    std::vector<std::string> TableNames();
    void Flush();

private:
    std::string m_Path;
    Pager m_Pager;
    Catalog m_Catalog;
    Executor m_Executor;
};

} // namespace Swickle
