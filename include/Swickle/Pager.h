#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>

namespace Swickle {

constexpr std::size_t k_PageSize = 4096;

using PageNo = std::uint32_t;

// Page 0 is always the meta page, so no node ever lives there. We reuse 0 as
// the "null child" sentinel for leaves / empty slots.
constexpr PageNo k_InvalidPage = 0;

using Page = std::array<std::byte, k_PageSize>;

class Pager {
public:
    explicit Pager(const std::string& path);

    bool IsOpen() const { return m_Open; }

    PageNo RootPage() const { return m_Root; }
    void SetRootPage(PageNo root);

    PageNo AllocatePage();
    void FreePage(PageNo no);

    PageNo PageCount() const { return m_PageCount; }

    void ReadPage(PageNo no, Page& out);
    void WritePage(PageNo no, const Page& in);

    void Flush();

private:
    void InitMeta();
    void LoadMeta();
    void WriteMeta();

    std::fstream m_File;
    bool m_Open = false;
    PageNo m_PageCount = 0;
    PageNo m_Root = k_InvalidPage;
    PageNo m_FreeHead = k_InvalidPage;
};

} // namespace Swickle
