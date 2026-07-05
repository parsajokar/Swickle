// Tests for the row record codec: encoding typed column values to bytes and
// decoding them back.

#include "Swickle/Record.h"
#include "Swickle/Value.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

using namespace Swickle;

namespace {

std::vector<Value> RoundTrip(const std::vector<Value>& row)
{
    return DecodeRow(EncodeRow(row));
}

} // namespace

TEST(Record, EmptyRow)
{
    std::vector<Value> row;
    std::vector<std::byte> bytes = EncodeRow(row);
    EXPECT_TRUE(bytes.empty());
    EXPECT_TRUE(DecodeRow(bytes).empty());
}

TEST(Record, MixedRowRoundTrips)
{
    std::vector<Value> row = {
        Value::Integer(42),
        Value::Text("hello"),
        Value::Null(),
        Value::Integer(-7),
    };
    EXPECT_EQ(RoundTrip(row), row);
}

TEST(Record, IntegerExtremes)
{
    std::vector<Value> row = {
        Value::Integer(0),
        Value::Integer(std::numeric_limits<std::int64_t>::min()),
        Value::Integer(std::numeric_limits<std::int64_t>::max()),
        Value::Integer(-1),
    };
    std::vector<Value> decoded = RoundTrip(row);
    ASSERT_EQ(decoded.size(), row.size());
    EXPECT_EQ(decoded[1].AsInteger(), std::numeric_limits<std::int64_t>::min());
    EXPECT_EQ(decoded[2].AsInteger(), std::numeric_limits<std::int64_t>::max());
    EXPECT_EQ(decoded, row);
}

TEST(Record, TextEdgeCases)
{
    std::vector<Value> row = {
        Value::Text(""),                       // Empty string, not NULL.
        Value::Text(std::string("a\0b", 3)),   // Embedded NUL byte.
        Value::Text(std::string(5000, 'x')),   // Larger than a page.
    };
    std::vector<Value> decoded = RoundTrip(row);
    ASSERT_EQ(decoded.size(), 3u);
    EXPECT_EQ(decoded[0].Type(), ValueType::k_Text);
    EXPECT_FALSE(decoded[0].IsNull());
    EXPECT_EQ(decoded[0].AsText(), "");
    EXPECT_EQ(decoded[1].AsText(), std::string("a\0b", 3));
    EXPECT_EQ(decoded[2].AsText().size(), 5000u);
}

TEST(Record, AllNulls)
{
    std::vector<Value> row = { Value::Null(), Value::Null(), Value::Null() };
    std::vector<Value> decoded = RoundTrip(row);
    ASSERT_EQ(decoded.size(), 3u);
    for (const Value& v : decoded) {
        EXPECT_TRUE(v.IsNull());
    }
}

TEST(Record, PreservesColumnOrder)
{
    std::vector<Value> row = {
        Value::Text("first"),
        Value::Integer(2),
        Value::Text("third"),
    };
    std::vector<Value> decoded = RoundTrip(row);
    ASSERT_EQ(decoded.size(), 3u);
    EXPECT_EQ(decoded[0].AsText(), "first");
    EXPECT_EQ(decoded[1].AsInteger(), 2);
    EXPECT_EQ(decoded[2].AsText(), "third");
}
