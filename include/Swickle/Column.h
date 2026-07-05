#pragma once

#include <cstdint>
#include <string>

namespace Swickle {

// The column value types supported so far.
enum class ColumnType : std::uint8_t {
    k_Integer = 0,
    k_Text = 1,
};

struct Column {
    std::string name;
    ColumnType type;
};

} // namespace Swickle
