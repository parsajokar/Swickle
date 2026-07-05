#pragma once

#include "Swickle/Value.h"

#include <cstddef>
#include <span>
#include <vector>

namespace Swickle {

// Encode a row (an ordered list of column values) into a self-describing byte
// blob suitable for storing as a B+tree value. Each value carries its own type
// tag, so decoding needs no external schema.
std::vector<std::byte> EncodeRow(const std::vector<Value>& row);

// Decode a blob produced by EncodeRow back into its values.
std::vector<Value> DecodeRow(std::span<const std::byte> bytes);

} // namespace Swickle
