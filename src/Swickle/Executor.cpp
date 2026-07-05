#include "Swickle/Executor.h"

#include "Swickle/BTree.h"
#include "Swickle/Evaluator.h"
#include "Swickle/Record.h"
#include "Swickle/SqlError.h"

#include <optional>
#include <string>
#include <unordered_set>
#include <utility>

namespace Swickle {

namespace {

// -1 if the table has no primary key.
int PrimaryKeyIndex(const TableInfo& info)
{
    if (!info.primaryKey) {
        return -1;
    }
    return ColumnIndex(info.columns, *info.primaryKey);
}

// The primary key is not stored in the record (it would duplicate the rowid and
// could drift from it); it is reconstructed from the tree key here.
std::vector<Value> MaterializeRow(std::span<const std::byte> bytes,
    const TableInfo& info, Key rowid)
{
    std::vector<Value> row = DecodeRow(bytes);
    row.resize(info.columns.size()); // Missing trailing columns become NULL.
    int pk = PrimaryKeyIndex(info);
    if (pk >= 0) {
        row[static_cast<std::size_t>(pk)]
            = Value::Integer(static_cast<std::int64_t>(rowid));
    }
    return row;
}

TableInfo RequireTable(Catalog& catalog, const std::string& name)
{
    std::optional<TableInfo> t = catalog.FindTable(name);
    if (!t) {
        throw SqlError("no such table: " + name);
    }
    return *t;
}

} // namespace

ExecResult Executor::Execute(const Statement& stmt)
{
    if (auto* s = std::get_if<CreateTableStmt>(&stmt)) {
        return ExecCreateTable(*s);
    }
    if (auto* s = std::get_if<DropTableStmt>(&stmt)) {
        return ExecDropTable(*s);
    }
    if (auto* s = std::get_if<InsertStmt>(&stmt)) {
        return ExecInsert(*s);
    }
    if (auto* s = std::get_if<SelectStmt>(&stmt)) {
        return ExecSelect(*s);
    }
    if (auto* s = std::get_if<UpdateStmt>(&stmt)) {
        return ExecUpdate(*s);
    }
    return ExecDelete(std::get<DeleteStmt>(stmt));
}

ExecResult Executor::ExecCreateTable(const CreateTableStmt& stmt)
{
    std::optional<TableInfo> created
        = m_Catalog.CreateTable(stmt.table, stmt.columns, stmt.primaryKey);
    if (!created) {
        throw SqlError("table already exists: " + stmt.table);
    }
    return { false, {}, "table '" + stmt.table + "' created" };
}

ExecResult Executor::ExecDropTable(const DropTableStmt& stmt)
{
    if (!m_Catalog.DropTable(stmt.table)) {
        throw SqlError("no such table: " + stmt.table);
    }
    return { false, {}, "table '" + stmt.table + "' dropped" };
}

ExecResult Executor::ExecInsert(const InsertStmt& stmt)
{
    TableInfo info = RequireTable(m_Catalog, stmt.table);
    const std::vector<Column>& cols = info.columns;

    std::vector<Value> row(cols.size(), Value::Null());
    const std::vector<Value> emptyRow; // INSERT values can't reference columns.

    if (stmt.columns) {
        if (stmt.columns->size() != stmt.values.size()) {
            throw SqlError("column count does not match value count");
        }
        for (std::size_t i = 0; i < stmt.columns->size(); ++i) {
            int idx = ColumnIndex(cols, (*stmt.columns)[i]);
            if (idx < 0) {
                throw SqlError("no such column: " + (*stmt.columns)[i]);
            }
            row[static_cast<std::size_t>(idx)] = Eval(stmt.values[i].get(), cols, emptyRow);
        }
    } else {
        if (stmt.values.size() != cols.size()) {
            throw SqlError("table " + info.name + " has "
                + std::to_string(cols.size()) + " columns but "
                + std::to_string(stmt.values.size()) + " values supplied");
        }
        for (std::size_t i = 0; i < stmt.values.size(); ++i) {
            row[i] = Eval(stmt.values[i].get(), cols, emptyRow);
        }
    }

    std::uint64_t rowid;
    if (info.primaryKey) {
        int pk = ColumnIndex(cols, *info.primaryKey);
        Value& pkv = row[static_cast<std::size_t>(pk)];
        if (pkv.IsNull()) {
            rowid = info.nextRowid;
        } else if (pkv.Type() == ValueType::k_Integer) {
            rowid = static_cast<std::uint64_t>(pkv.AsInteger());
        } else {
            throw SqlError("primary key '" + *info.primaryKey + "' must be an integer");
        }
        pkv = Value::Null(); // The PK is the rowid; don't store it twice.
    } else {
        rowid = info.nextRowid;
    }

    BTree data(m_Pager, info.root);
    if (info.primaryKey && data.Search(rowid).has_value()) {
        throw SqlError("duplicate primary key: " + std::to_string(rowid));
    }

    std::vector<std::byte> record = EncodeRow(row);
    data.Insert(rowid, record);

    info.root = data.RootPage();
    if (rowid >= info.nextRowid) {
        info.nextRowid = rowid + 1;
    }
    m_Catalog.UpdateTable(info);

    return { false, {}, "1 row inserted" };
}

ExecResult Executor::ExecSelect(const SelectStmt& stmt)
{
    TableInfo info = RequireTable(m_Catalog, stmt.table);
    const std::vector<Column>& cols = info.columns;

    std::vector<int> outIdx;
    ResultSet rs;
    if (stmt.star) {
        for (std::size_t i = 0; i < cols.size(); ++i) {
            outIdx.push_back(static_cast<int>(i));
            rs.columns.push_back(cols[i].name);
        }
    } else {
        for (const std::string& name : stmt.columns) {
            int idx = ColumnIndex(cols, name);
            if (idx < 0) {
                throw SqlError("no such column: " + name);
            }
            outIdx.push_back(idx);
            rs.columns.push_back(name);
        }
    }

    BTree data(m_Pager, info.root);
    for (BTreeCursor c = data.SeekFirst(); c.Valid(); c.Next()) {
        std::vector<Value> row = MaterializeRow(c.CurrentValue(), info, c.CurrentKey());
        if (!WherePasses(stmt.where.get(), cols, row)) {
            continue;
        }
        std::vector<Value> out;
        out.reserve(outIdx.size());
        for (int idx : outIdx) {
            out.push_back(row[static_cast<std::size_t>(idx)]);
        }
        rs.rows.push_back(std::move(out));
    }

    ExecResult result;
    result.isQuery = true;
    result.result = std::move(rs);
    return result;
}

ExecResult Executor::ExecUpdate(const UpdateStmt& stmt)
{
    TableInfo info = RequireTable(m_Catalog, stmt.table);
    const std::vector<Column>& cols = info.columns;

    std::vector<int> targets;
    for (const auto& [name, expr] : stmt.assignments) {
        int idx = ColumnIndex(cols, name);
        if (idx < 0) {
            throw SqlError("no such column: " + name);
        }
        targets.push_back(idx);
    }

    BTree data(m_Pager, info.root);
    int pk = PrimaryKeyIndex(info);

    // Collect edits first; mutating the tree mid-scan would invalidate cursors.
    // Assigning the PK column relocates the row to a new rowid.
    struct Edit {
        Key oldKey;
        Key newKey;
        std::vector<std::byte> record;
    };
    std::vector<Edit> edits;
    for (BTreeCursor c = data.SeekFirst(); c.Valid(); c.Next()) {
        std::vector<Value> row = MaterializeRow(c.CurrentValue(), info, c.CurrentKey());
        if (!WherePasses(stmt.where.get(), cols, row)) {
            continue;
        }
        std::vector<Value> updated = row; // RHS evaluates against the old row.
        for (std::size_t i = 0; i < stmt.assignments.size(); ++i) {
            updated[static_cast<std::size_t>(targets[i])]
                = Eval(stmt.assignments[i].second.get(), cols, row);
        }

        // A changed PK value relocates the row to that rowid.
        Key newKey = c.CurrentKey();
        if (pk >= 0) {
            Value& pkv = updated[static_cast<std::size_t>(pk)];
            if (pkv.Type() != ValueType::k_Integer) {
                throw SqlError("primary key '" + *info.primaryKey + "' must be an integer");
            }
            newKey = static_cast<Key>(pkv.AsInteger());
            pkv = Value::Null();
        }
        edits.push_back({ c.CurrentKey(), newKey, EncodeRow(updated) });
    }

    // Reject primary-key collisions before touching the tree. A relocation's
    // target must be free: not claimed by another edit, and not an existing row
    // that is staying put.
    std::unordered_set<Key> movedFrom;
    for (const Edit& e : edits) {
        if (e.newKey != e.oldKey) {
            movedFrom.insert(e.oldKey);
        }
    }
    std::unordered_set<Key> claimed;
    for (const Edit& e : edits) {
        if (e.newKey == e.oldKey) {
            continue;
        }
        bool occupied = data.Search(e.newKey).has_value() && movedFrom.count(e.newKey) == 0;
        if (occupied || !claimed.insert(e.newKey).second) {
            throw SqlError("duplicate primary key: " + std::to_string(e.newKey));
        }
    }

    // Apply in three passes so shifts and swaps (e.g. id = id + 1) don't clobber:
    // overwrite in place, then vacate every relocated old key, then insert anew.
    for (const Edit& e : edits) {
        if (e.newKey == e.oldKey) {
            data.Insert(e.oldKey, e.record);
        }
    }
    for (const Edit& e : edits) {
        if (e.newKey != e.oldKey) {
            data.Delete(e.oldKey);
        }
    }
    for (const Edit& e : edits) {
        if (e.newKey != e.oldKey) {
            data.Insert(e.newKey, e.record);
            if (e.newKey >= info.nextRowid) {
                info.nextRowid = e.newKey + 1;
            }
        }
    }

    info.root = data.RootPage();
    m_Catalog.UpdateTable(info);
    return { false, {}, std::to_string(edits.size()) + " row(s) updated" };
}

ExecResult Executor::ExecDelete(const DeleteStmt& stmt)
{
    TableInfo info = RequireTable(m_Catalog, stmt.table);
    const std::vector<Column>& cols = info.columns;

    BTree data(m_Pager, info.root);

    std::vector<Key> toDelete;
    for (BTreeCursor c = data.SeekFirst(); c.Valid(); c.Next()) {
        std::vector<Value> row = MaterializeRow(c.CurrentValue(), info, c.CurrentKey());
        if (WherePasses(stmt.where.get(), cols, row)) {
            toDelete.push_back(c.CurrentKey());
        }
    }

    for (Key key : toDelete) {
        data.Delete(key);
    }

    info.root = data.RootPage();
    m_Catalog.UpdateTable(info);
    return { false, {}, std::to_string(toDelete.size()) + " row(s) deleted" };
}

} // namespace Swickle
