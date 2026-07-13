#include "Swickle/Record.h"

namespace Swickle {

namespace {

// On-disk value layout, per column:
//   tag:u8  (0 = NULL, 1 = INTEGER, 2 = TEXT)
//   NULL    -> nothing more
//   INTEGER -> i64 (8 bytes, little-endian two's complement)
//   TEXT    -> len:u32 then that many raw bytes

void PutU32(std::vector<std::byte>& buf, std::uint32_t v)
{
    for (int i = 0; i < 4; i++) {
        buf.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFF));
    }
}

void PutU64(std::vector<std::byte>& buf, std::uint64_t v)
{
    for (int i = 0; i < 8; i++) {
        buf.push_back(static_cast<std::byte>((v >> (8 * i)) & 0xFF));
    }
}

std::uint32_t GetU32(std::span<const std::byte> b, std::size_t& pos)
{
    std::uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
        v |= static_cast<std::uint32_t>(b[pos + i]) << (8 * i);
    }
    pos += 4;
    return v;
}

std::uint64_t GetU64(std::span<const std::byte> b, std::size_t& pos)
{
    std::uint64_t v = 0;
    for (int i = 0; i < 8; i++) {
        v |= static_cast<std::uint64_t>(b[pos + i]) << (8 * i);
    }
    pos += 8;
    return v;
}

} // namespace

std::vector<std::byte> EncodeRow(const std::vector<Value>& row)
{
    std::vector<std::byte> buf;
    for (const Value& v : row) {
        buf.push_back(static_cast<std::byte>(v.Type()));
        switch (v.Type()) {
        case ValueType::k_Null:
            break;
        case ValueType::k_Integer:
            PutU64(buf, static_cast<std::uint64_t>(v.AsInteger()));
            break;
        case ValueType::k_Text: {
            const std::string& s = v.AsText();
            PutU32(buf, static_cast<std::uint32_t>(s.size()));
            const auto* p = reinterpret_cast<const std::byte*>(s.data());
            buf.insert(buf.end(), p, p + s.size());
            break;
        }
        }
    }
    return buf;
}

std::vector<Value> DecodeRow(std::span<const std::byte> bytes)
{
    std::vector<Value> row;
    std::size_t pos = 0;
    while (pos < bytes.size()) {
        auto tag = static_cast<ValueType>(bytes[pos++]);
        switch (tag) {
        case ValueType::k_Null:
            row.push_back(Value::Null());
            break;
        case ValueType::k_Integer:
            row.push_back(Value::Integer(static_cast<std::int64_t>(GetU64(bytes, pos))));
            break;
        case ValueType::k_Text: {
            std::uint32_t len = GetU32(bytes, pos);
            // bytes.data() + pos, not &bytes[pos]: an empty trailing string has
            // pos == size(), where indexing the span trips a bounds check.
            std::string s(reinterpret_cast<const char*>(bytes.data() + pos), len);
            pos += len;
            row.push_back(Value::Text(std::move(s)));
            break;
        }
        }
    }
    return row;
}

} // namespace Swickle
