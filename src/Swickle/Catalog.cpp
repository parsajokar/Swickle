#include "Swickle/Catalog.h"

#include <cstring>

namespace Swickle {

namespace {

// --- Minimal little-endian record codec for catalog entries. A fuller record
// codec for table rows arrives with the query engine; this covers the fixed
// shape of a TableInfo. ---

void PutU16(std::vector<std::byte>& buf, std::uint16_t v)
{
    buf.push_back(static_cast<std::byte>(v & 0xFF));
    buf.push_back(static_cast<std::byte>((v >> 8) & 0xFF));
}

void PutU32(std::vector<std::byte>& buf, std::uint32_t v)
{
    for (int i = 0; i < 4; ++i) {
        buf.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFF));
    }
}

void PutU64(std::vector<std::byte>& buf, std::uint64_t v)
{
    for (int i = 0; i < 8; ++i) {
        buf.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFF));
    }
}

void PutStr(std::vector<std::byte>& buf, const std::string& s)
{
    PutU16(buf, static_cast<std::uint16_t>(s.size()));
    const auto* p = reinterpret_cast<const std::byte*>(s.data());
    buf.insert(buf.end(), p, p + s.size());
}

// Sequential reader over a byte span.
class Reader {
public:
    explicit Reader(std::span<const std::byte> bytes)
        : m_Bytes(bytes)
    {
    }

    std::uint16_t U16()
    {
        std::uint16_t v = static_cast<std::uint16_t>(m_Bytes[m_Pos])
            | (static_cast<std::uint16_t>(m_Bytes[m_Pos + 1]) << 8);
        m_Pos += 2;
        return v;
    }

    std::uint32_t U32()
    {
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            v |= static_cast<std::uint32_t>(m_Bytes[m_Pos + i]) << (8 * i);
        }
        m_Pos += 4;
        return v;
    }

    std::uint64_t U64()
    {
        std::uint64_t v = 0;
        for (int i = 0; i < 8; ++i) {
            v |= static_cast<std::uint64_t>(m_Bytes[m_Pos + i]) << (8 * i);
        }
        m_Pos += 8;
        return v;
    }

    std::uint8_t U8() { return static_cast<std::uint8_t>(m_Bytes[m_Pos++]); }

    std::string Str()
    {
        std::uint16_t len = U16();
        std::string s(reinterpret_cast<const char*>(&m_Bytes[m_Pos]), len);
        m_Pos += len;
        return s;
    }

private:
    std::span<const std::byte> m_Bytes;
    std::size_t m_Pos = 0;
};

std::vector<std::byte> EncodeTable(const TableInfo& t)
{
    std::vector<std::byte> buf;
    PutStr(buf, t.name);
    PutU32(buf, t.root);
    PutU64(buf, t.nextRowid);
    PutU16(buf, static_cast<std::uint16_t>(t.columns.size()));
    for (const Column& c : t.columns) {
        PutStr(buf, c.name);
        buf.push_back(static_cast<std::byte>(c.type));
    }
    buf.push_back(static_cast<std::byte>(t.primaryKey.has_value() ? 1 : 0));
    if (t.primaryKey) {
        PutStr(buf, *t.primaryKey);
    }
    return buf;
}

// `id` comes from the catalog key, so it isn't stored in the value.
TableInfo DecodeTable(std::uint64_t id, std::span<const std::byte> bytes)
{
    Reader r(bytes);
    TableInfo t;
    t.id = id;
    t.name = r.Str();
    t.root = r.U32();
    t.nextRowid = r.U64();
    std::uint16_t n = r.U16();
    t.columns.reserve(n);
    for (std::uint16_t i = 0; i < n; ++i) {
        Column c;
        c.name = r.Str();
        c.type = static_cast<ColumnType>(r.U8());
        t.columns.push_back(std::move(c));
    }
    if (r.U8() != 0) {
        t.primaryKey = r.Str();
    }
    return t;
}

} // namespace

Catalog::Catalog(Pager& pager)
    : m_Pager(pager)
    , m_Tree(pager, pager.RootPage())
{
}

void Catalog::PersistRoot()
{
    m_Pager.SetRootPage(m_Tree.RootPage());
}

std::optional<TableInfo> Catalog::CreateTable(const std::string& name,
    const std::vector<Column>& columns, const std::optional<std::string>& primaryKey)
{
    if (FindTable(name)) {
        return std::nullopt; // Name already in use.
    }

    // Assign the next free id (one past the current maximum).
    std::uint64_t id = 1;
    for (BTreeCursor c = m_Tree.SeekFirst(); c.Valid(); c.Next()) {
        if (c.CurrentKey() >= id) {
            id = c.CurrentKey() + 1;
        }
    }

    TableInfo info;
    info.id = id;
    info.name = name;
    info.root = k_InvalidPage; // Empty table -> no data tree yet.
    info.nextRowid = 1;
    info.columns = columns;
    info.primaryKey = primaryKey;

    std::vector<std::byte> record = EncodeTable(info);
    m_Tree.Insert(id, record);
    PersistRoot();
    return info;
}

std::optional<TableInfo> Catalog::FindTable(const std::string& name)
{
    for (BTreeCursor c = m_Tree.SeekFirst(); c.Valid(); c.Next()) {
        TableInfo t = DecodeTable(c.CurrentKey(), c.CurrentValue());
        if (t.name == name) {
            return t;
        }
    }
    return std::nullopt;
}

void Catalog::UpdateTable(const TableInfo& info)
{
    std::vector<std::byte> record = EncodeTable(info);
    m_Tree.Insert(info.id, record); // Overwrites the existing entry.
    PersistRoot();
}

bool Catalog::DropTable(const std::string& name)
{
    std::optional<TableInfo> t = FindTable(name);
    if (!t) {
        return false;
    }
    m_Tree.Delete(t->id);
    PersistRoot();
    return true;
}

std::vector<TableInfo> Catalog::ListTables()
{
    std::vector<TableInfo> tables;
    for (BTreeCursor c = m_Tree.SeekFirst(); c.Valid(); c.Next()) {
        tables.push_back(DecodeTable(c.CurrentKey(), c.CurrentValue()));
    }
    return tables;
}

} // namespace Swickle
