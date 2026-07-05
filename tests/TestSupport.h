#pragma once

// Small helpers shared across the test executables: a scratch database file
// that cleans itself up, and byte<->string converters for exercising the raw
// storage layer.

#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

// View a string's bytes as a span, for feeding values into the storage layer.
inline std::span<const std::byte> Bytes(const std::string& s)
{
    return std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(s.data()), s.size());
}

// Render raw bytes back to a string. Takes a span so it accepts both spans and
// std::vector<std::byte> (via implicit conversion).
inline std::string ToString(std::span<const std::byte> bytes)
{
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

// A database path that is removed on construction and destruction, so each test
// starts from a clean file and leaves nothing behind.
class ScopedDb {
public:
    explicit ScopedDb(std::string path)
        : m_Path(std::move(path))
    {
        std::remove(m_Path.c_str());
    }
    ~ScopedDb() { std::remove(m_Path.c_str()); }
    const std::string& Path() const { return m_Path; }

private:
    std::string m_Path;
};
