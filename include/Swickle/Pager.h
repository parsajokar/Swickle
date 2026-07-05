#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>

namespace Swickle {

// Every node in the B+tree occupies exactly one page of this size.
constexpr std::size_t k_PageSize = 4096;

// A page number is an index into the file: byte offset == PageNo * k_PageSize.
using PageNo = std::uint32_t;

// Page 0 is always the meta page, so no node ever lives there. We reuse 0 as
// the "null child" sentinel for leaves / empty slots.
constexpr PageNo k_InvalidPage = 0;

// A raw, fixed-size page buffer. Nodes are just typed views over one of these.
using Page = std::array<std::byte, k_PageSize>;

// The Pager owns the file and hands out fixed-size pages by number. It knows
// nothing about B+tree semantics -- it only reads/writes pages and tracks the
// meta page (page count + which page is the tree root).
class Pager {
public:
    explicit Pager(const std::string& path);

    bool IsOpen() const { return m_Open; }

    PageNo RootPage() const { return m_Root; }
    void SetRootPage(PageNo root);

    // Return a zero-initialised page: pop one off the free list if available,
    // otherwise grow the file by one page.
    PageNo AllocatePage();

    // Return a page to the free list for later reuse by AllocatePage.
    void FreePage(PageNo no);

    // Total pages in the file, including the meta page. (Mainly for tests.)
    PageNo PageCount() const { return m_PageCount; }

    void ReadPage(PageNo no, Page& out);
    void WritePage(PageNo no, const Page& in);

    void Flush();

private:
    void InitMeta(); // Brand-new file: write a fresh meta page.
    void LoadMeta(); // Existing file: read the meta page back.
    void WriteMeta();

    std::fstream m_File;
    bool m_Open = false;
    PageNo m_PageCount = 0;         // Total pages in the file, including meta.
    PageNo m_Root = k_InvalidPage;    // Root node page, or k_InvalidPage if empty.
    PageNo m_FreeHead = k_InvalidPage; // Head of the free-page list, or Invalid.
};

} // namespace Swickle
