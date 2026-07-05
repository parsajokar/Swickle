#pragma once

#include <cstdint>
#include <string>
#include <utility>

namespace Swickle {

// The runtime type of a single cell. Mirrors ColumnType but adds Null, which
// any column may hold regardless of its declared type.
enum class ValueType : std::uint8_t {
    k_Null = 0,
    k_Integer = 1,
    k_Text = 2,
};

// A single SQL value: NULL, a 64-bit signed integer, or text.
class Value {
public:
    Value()
        : m_Type(ValueType::k_Null)
    {
    }

    static Value Null() { return Value(); }

    static Value Integer(std::int64_t v)
    {
        Value x;
        x.m_Type = ValueType::k_Integer;
        x.m_Int = v;
        return x;
    }

    static Value Text(std::string v)
    {
        Value x;
        x.m_Type = ValueType::k_Text;
        x.m_Text = std::move(v);
        return x;
    }

    ValueType Type() const { return m_Type; }
    bool IsNull() const { return m_Type == ValueType::k_Null; }
    std::int64_t AsInteger() const { return m_Int; }
    const std::string& AsText() const { return m_Text; }

    // Human-readable form for display (NULL renders as "NULL").
    std::string ToString() const
    {
        switch (m_Type) {
        case ValueType::k_Null:
            return "NULL";
        case ValueType::k_Integer:
            return std::to_string(m_Int);
        case ValueType::k_Text:
            return m_Text;
        }
        return {};
    }

    // Structural equality (NULL == NULL here). SQL's three-valued logic for
    // NULL comparisons is a query-evaluation concern handled by the executor,
    // not this value-level operator.
    bool operator==(const Value& other) const
    {
        if (m_Type != other.m_Type) {
            return false;
        }
        switch (m_Type) {
        case ValueType::k_Null:
            return true;
        case ValueType::k_Integer:
            return m_Int == other.m_Int;
        case ValueType::k_Text:
            return m_Text == other.m_Text;
        }
        return false;
    }

private:
    ValueType m_Type;
    std::int64_t m_Int = 0;
    std::string m_Text;
};

} // namespace Swickle
