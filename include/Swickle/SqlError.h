#pragma once

#include <stdexcept>
#include <string>

namespace Swickle {

class SqlError : public std::runtime_error {
public:
    explicit SqlError(const std::string& message)
        : std::runtime_error(message)
    {
    }
};

} // namespace Swickle
