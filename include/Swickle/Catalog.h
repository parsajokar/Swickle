#pragma once

#include "Swickle/BTree.h"
#include "Swickle/Column.h"
#include "Swickle/Pager.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Swickle {

struct TableInfo {
    std::uint64_t id = 0;
    std::string name;
    PageNo root = k_InvalidPage;
    std::uint64_t nextRowid = 1;
    std::vector<Column> columns;
    std::optional<std::string> primaryKey;
};

class Catalog {
public:
    explicit Catalog(Pager& pager);

    std::optional<TableInfo> CreateTable(const std::string& name,
        const std::vector<Column>& columns,
        const std::optional<std::string>& primaryKey = std::nullopt);

    std::optional<TableInfo> FindTable(const std::string& name);
    void UpdateTable(const TableInfo& info);

    bool DropTable(const std::string& name);

    std::vector<TableInfo> ListTables();

private:
    void PersistRoot();

    Pager& m_Pager;
    BTree m_Tree;
};

} // namespace Swickle
