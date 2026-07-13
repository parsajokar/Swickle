#pragma once

#include <cstddef>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

inline std::span<const std::byte> Bytes(const std::string& s)
{
    return std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(s.data()), s.size());
}

// Takes a span so it also accepts std::vector<std::byte> via implicit conversion.
inline std::string ToString(std::span<const std::byte> bytes)
{
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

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
