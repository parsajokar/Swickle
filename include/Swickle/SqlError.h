#pragma once

#include <stdexcept>
#include <string>

namespace Swickle {

// Thrown by the SQL front-end (lexer, parser) and semantic checks on bad input.
// The REPL catches it and prints the message rather than crashing.
class SqlError : public std::runtime_error {
public:
    explicit SqlError(const std::string& message)
        : std::runtime_error(message)
    {
    }
};

} // namespace Swickle
