#pragma once

#include "Swickle/Value.h"

#include <cstddef>
#include <span>
#include <vector>

namespace Swickle {

std::vector<std::byte> EncodeRow(const std::vector<Value>& row);
std::vector<Value> DecodeRow(std::span<const std::byte> bytes);

} // namespace Swickle
