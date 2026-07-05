#pragma once

#include "Swickle/BTree.h"
#include "Swickle/Column.h"
#include "Swickle/Pager.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Swickle {

// Everything the catalog records about one table. `id` is the catalog key;
// `root` is the root page of the table's own data B+tree (k_InvalidPage while the
// table is empty). `root` and `nextRowid` change as rows are added, so they are
// written back via Catalog::UpdateTable.
struct TableInfo {
    std::uint64_t id = 0;
    std::string name;
    PageNo root = k_InvalidPage;
    std::uint64_t nextRowid = 1;
    std::vector<Column> columns;
    std::optional<std::string> primaryKey; // INTEGER PRIMARY KEY column, if any
};

// The system catalog: a rowid table (keyed by table id) that maps table names
// to their metadata. It is itself a B+tree rooted in the pager's meta page, so
// it persists with the file. Tables are found by scanning; there are few of
// them, so a linear scan is fine.
class Catalog {
public:
    explicit Catalog(Pager& pager);

    // Create a table. Returns its info, or nullopt if the name already exists.
    std::optional<TableInfo> CreateTable(const std::string& name,
        const std::vector<Column>& columns,
        const std::optional<std::string>& primaryKey = std::nullopt);

    // Find a table by name.
    std::optional<TableInfo> FindTable(const std::string& name);

    // Persist mutated fields (root, nextRowid) of an existing table.
    void UpdateTable(const TableInfo& info);

    // Drop a table by name. Returns true if it existed. (The table's data pages
    // are not reclaimed yet.)
    bool DropTable(const std::string& name);

    // All tables, in ascending id order.
    std::vector<TableInfo> ListTables();

private:
    void PersistRoot(); // Write the catalog tree's (possibly moved) root to meta.

    Pager& m_Pager;
    BTree m_Tree;
};

} // namespace Swickle
