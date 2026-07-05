#include "Swickle/Pager.h"

#include <cstring>

namespace Swickle {

namespace {

// Meta page (page 0) byte layout.
constexpr std::size_t k_MetaMagicOffset = 0;   // 4 bytes: "SWKL"
constexpr std::size_t k_MetaVersionOffset = 4; // 1 byte
constexpr std::size_t k_MetaPageCountOffset = 8;  // u32
constexpr std::size_t k_MetaRootOffset = 12;      // u32
constexpr std::size_t k_MetaFreeHeadOffset = 16;  // u32: head of the free list

// A freed page stores the next free page number in its first 4 bytes.
constexpr std::size_t k_FreeNextOffset = 0;

constexpr char k_Magic[4] = { 'S', 'W', 'K', 'L' };
constexpr std::uint8_t k_Version = 1;

// Little-endian helpers so the on-disk format is stable across machines.
void PutU32(Page& page, std::size_t offset, std::uint32_t value)
{
    for (std::size_t i = 0; i < 4; ++i) {
        page[offset + i] = static_cast<std::byte>((value >> (8 * i)) & 0xFF);
    }
}

std::uint32_t GetU32(const Page& page, std::size_t offset)
{
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        value |= static_cast<std::uint32_t>(page[offset + i]) << (8 * i);
    }
    return value;
}

} // namespace

Pager::Pager(const std::string& path)
{
    // Try to open an existing file for read+write; if that fails, create one.
    m_File.open(path, std::ios::in | std::ios::out | std::ios::binary);

    bool created = false;
    if (!m_File.is_open()) {
        m_File.clear();
        m_File.open(path, std::ios::out | std::ios::binary);
        m_File.close();
        m_File.open(path, std::ios::in | std::ios::out | std::ios::binary);
        created = true;
    }

    if (!m_File.is_open()) {
        return; // IsOpen() stays false.
    }

    m_Open = true;

    if (created) {
        InitMeta();
    } else {
        LoadMeta();
    }
}

void Pager::InitMeta()
{
    m_PageCount = 1; // Just the meta page for now.
    m_Root = k_InvalidPage;

    Page meta {};
    std::memcpy(&meta[k_MetaMagicOffset], k_Magic, sizeof(k_Magic));
    meta[k_MetaVersionOffset] = static_cast<std::byte>(k_Version);
    PutU32(meta, k_MetaPageCountOffset, m_PageCount);
    PutU32(meta, k_MetaRootOffset, m_Root);
    PutU32(meta, k_MetaFreeHeadOffset, m_FreeHead);

    WritePage(0, meta);
}

void Pager::LoadMeta()
{
    Page meta {};
    ReadPage(0, meta);
    m_PageCount = GetU32(meta, k_MetaPageCountOffset);
    m_Root = GetU32(meta, k_MetaRootOffset);
    m_FreeHead = GetU32(meta, k_MetaFreeHeadOffset);
}

void Pager::WriteMeta()
{
    Page meta {};
    ReadPage(0, meta); // Preserve magic/version already on disk.
    PutU32(meta, k_MetaPageCountOffset, m_PageCount);
    PutU32(meta, k_MetaRootOffset, m_Root);
    PutU32(meta, k_MetaFreeHeadOffset, m_FreeHead);
    WritePage(0, meta);
}

void Pager::SetRootPage(PageNo root)
{
    m_Root = root;
    WriteMeta();
}

PageNo Pager::AllocatePage()
{
    Page empty {};

    if (m_FreeHead != k_InvalidPage) {
        // Reuse a freed page: pop it off the free list.
        PageNo no = m_FreeHead;
        Page page {};
        ReadPage(no, page);
        m_FreeHead = GetU32(page, k_FreeNextOffset);
        WritePage(no, empty); // Hand back a clean, zeroed page.
        WriteMeta();          // Persist the updated free-list head.
        return no;
    }

    // Free list empty: grow the file by one page.
    PageNo no = m_PageCount;
    ++m_PageCount;
    WritePage(no, empty); // Extend the file so the page physically exists.
    WriteMeta();          // Persist the new page count.
    return no;
}

void Pager::FreePage(PageNo no)
{
    // Push the page onto the free list: it points at the previous head.
    Page page {};
    PutU32(page, k_FreeNextOffset, m_FreeHead);
    WritePage(no, page);
    m_FreeHead = no;
    WriteMeta();
}

void Pager::ReadPage(PageNo no, Page& out)
{
    m_File.seekg(static_cast<std::streamoff>(no) * k_PageSize, std::ios::beg);
    m_File.read(reinterpret_cast<char*>(out.data()), k_PageSize);
    m_File.clear(); // A short read past EOF sets failbit; treat as zeroed.
}

void Pager::WritePage(PageNo no, const Page& in)
{
    m_File.seekp(static_cast<std::streamoff>(no) * k_PageSize, std::ios::beg);
    m_File.write(reinterpret_cast<const char*>(in.data()), k_PageSize);
    // No per-write flush: writes stay in the stream buffer and are pushed out
    // by Flush() or when the file is closed. Reads see them because we always
    // reposition (seekg/seekp) when switching direction on the stream.
}

void Pager::Flush()
{
    m_File.flush();
}

} // namespace Swickle
