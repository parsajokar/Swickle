#include "Swickle/Node.h"

#include <cstring>

namespace Swickle {

namespace {

// ---- Common header ----
constexpr std::size_t k_TypeOffset = 0;      // u8
constexpr std::size_t k_KeyCountOffset = 2;  // u16

// ---- Leaf header ----
constexpr std::size_t k_NextLeafOffset = 4;         // u32
constexpr std::size_t k_CellContentStartOffset = 8; // u16: offset of lowest cell
constexpr std::size_t k_LeafSlotsOffset = 12;       // start of the slot array
constexpr std::size_t k_CellHeaderSize = 10;        // key(8) + valueLen(2)

// ---- Internal header ----
constexpr std::size_t k_FirstChildOffset = 8;    // u32
constexpr std::size_t k_EntriesOffset = 12;      // start of (key,child) entries
constexpr std::size_t k_EntrySize = 12;          // key(8) + child(4)

// Little-endian serialisation helpers over a raw page.
void PutU16(Page& p, std::size_t off, std::uint16_t v)
{
    p[off + 0] = static_cast<std::byte>(v & 0xFF);
    p[off + 1] = static_cast<std::byte>((v >> 8) & 0xFF);
}

std::uint16_t GetU16(const Page& p, std::size_t off)
{
    return static_cast<std::uint16_t>(p[off + 0])
        | (static_cast<std::uint16_t>(p[off + 1]) << 8);
}

void PutU32(Page& p, std::size_t off, std::uint32_t v)
{
    for (std::size_t i = 0; i < 4; ++i) {
        p[off + i] = static_cast<std::byte>((v >> (8 * i)) & 0xFF);
    }
}

std::uint32_t GetU32(const Page& p, std::size_t off)
{
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        v |= static_cast<std::uint32_t>(p[off + i]) << (8 * i);
    }
    return v;
}

void PutU64(Page& p, std::size_t off, std::uint64_t v)
{
    for (std::size_t i = 0; i < 8; ++i) {
        p[off + i] = static_cast<std::byte>((v >> (8 * i)) & 0xFF);
    }
}

std::uint64_t GetU64(const Page& p, std::size_t off)
{
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        v |= static_cast<std::uint64_t>(p[off + i]) << (8 * i);
    }
    return v;
}

} // namespace

void Node::InitLeaf(Page& page)
{
    page.fill(std::byte { 0 });
    page[k_TypeOffset] = static_cast<std::byte>(NodeType::k_Leaf);
    PutU16(page, k_KeyCountOffset, 0);
    PutU32(page, k_NextLeafOffset, k_InvalidPage);
    PutU16(page, k_CellContentStartOffset, static_cast<std::uint16_t>(k_PageSize));
}

void Node::InitInternal(Page& page)
{
    page.fill(std::byte { 0 });
    page[k_TypeOffset] = static_cast<std::byte>(NodeType::k_Internal);
    PutU16(page, k_KeyCountOffset, 0);
    PutU32(page, k_FirstChildOffset, k_InvalidPage);
}

NodeType Node::Type() const
{
    return static_cast<NodeType>(m_Page[k_TypeOffset]);
}

std::uint16_t Node::KeyCount() const
{
    return GetU16(m_Page, k_KeyCountOffset);
}

void Node::SetKeyCount(std::uint16_t count)
{
    PutU16(m_Page, k_KeyCountOffset, count);
}

std::uint16_t Node::SlotOffset(std::uint16_t index) const
{
    return GetU16(m_Page, k_LeafSlotsOffset + static_cast<std::size_t>(index) * 2);
}

Key Node::KeyAt(std::uint16_t index) const
{
    if (IsLeaf()) {
        return GetU64(m_Page, SlotOffset(index));
    }
    return GetU64(m_Page, k_EntriesOffset + static_cast<std::size_t>(index) * k_EntrySize);
}

bool Node::FindKey(Key key, std::uint16_t& index) const
{
    std::uint16_t lo = 0;
    std::uint16_t hi = KeyCount();
    while (lo < hi) {
        std::uint16_t mid = static_cast<std::uint16_t>(lo + (hi - lo) / 2);
        Key k = KeyAt(mid);
        if (k == key) {
            index = mid;
            return true;
        }
        if (k < key) {
            lo = static_cast<std::uint16_t>(mid + 1);
        } else {
            hi = mid;
        }
    }
    index = lo;
    return false;
}

// ---- Leaf ----

PageNo Node::NextLeaf() const
{
    return GetU32(m_Page, k_NextLeafOffset);
}

void Node::SetNextLeaf(PageNo next)
{
    PutU32(m_Page, k_NextLeafOffset, next);
}

std::span<const std::byte> Node::ValueAt(std::uint16_t index) const
{
    std::uint16_t off = SlotOffset(index);
    std::uint16_t len = GetU16(m_Page, off + 8);
    return std::span<const std::byte>(m_Page.data() + off + k_CellHeaderSize, len);
}

std::size_t Node::FreeSpace() const
{
    std::size_t contentStart = GetU16(m_Page, k_CellContentStartOffset);
    std::size_t slotsEnd = k_LeafSlotsOffset + static_cast<std::size_t>(KeyCount()) * 2;
    return contentStart - slotsEnd;
}

std::size_t Node::LeafUsedBytes() const
{
    std::uint16_t count = KeyCount();
    std::size_t used = k_LeafSlotsOffset + static_cast<std::size_t>(count) * 2;
    for (std::uint16_t i = 0; i < count; ++i) {
        used += k_CellHeaderSize + GetU16(m_Page, SlotOffset(i) + 8);
    }
    return used;
}

bool Node::LeafInsert(std::uint16_t index, Key key, std::span<const std::byte> value)
{
    std::size_t cellSize = k_CellHeaderSize + value.size();
    std::size_t needed = 2 /* new slot */ + cellSize;
    if (FreeSpace() < needed) {
        return false;
    }

    // Carve the cell out of the free region growing down from the end.
    std::size_t contentStart = GetU16(m_Page, k_CellContentStartOffset);
    std::size_t cellOffset = contentStart - cellSize;
    PutU64(m_Page, cellOffset, key);
    PutU16(m_Page, cellOffset + 8, static_cast<std::uint16_t>(value.size()));
    std::memcpy(m_Page.data() + cellOffset + k_CellHeaderSize, value.data(), value.size());
    PutU16(m_Page, k_CellContentStartOffset, static_cast<std::uint16_t>(cellOffset));

    // Open a gap in the key-ordered slot array and point it at the new cell.
    std::uint16_t count = KeyCount();
    std::byte* slots = m_Page.data() + k_LeafSlotsOffset;
    std::memmove(slots + (index + 1) * 2, slots + index * 2, (count - index) * 2);
    PutU16(m_Page, k_LeafSlotsOffset + static_cast<std::size_t>(index) * 2,
        static_cast<std::uint16_t>(cellOffset));
    SetKeyCount(static_cast<std::uint16_t>(count + 1));
    return true;
}

void Node::LeafRemove(std::uint16_t index)
{
    std::uint16_t count = KeyCount();
    std::byte* slots = m_Page.data() + k_LeafSlotsOffset;
    std::memmove(slots + index * 2, slots + (index + 1) * 2,
        (count - index - 1) * 2);
    SetKeyCount(static_cast<std::uint16_t>(count - 1));
    // The cell's bytes below CellContentStart are now dead space; a later
    // compaction pass reclaims them.
}

// ---- Internal ----

PageNo Node::ChildAt(std::uint16_t index) const
{
    if (index == 0) {
        return GetU32(m_Page, k_FirstChildOffset);
    }
    return GetU32(m_Page,
        k_EntriesOffset + static_cast<std::size_t>(index - 1) * k_EntrySize + 8);
}

void Node::SetFirstChild(PageNo child)
{
    PutU32(m_Page, k_FirstChildOffset, child);
}

void Node::InternalInsert(std::uint16_t index, Key key, PageNo rightChild)
{
    std::uint16_t count = KeyCount();
    std::byte* base = m_Page.data() + k_EntriesOffset;
    std::memmove(base + (index + 1) * k_EntrySize, base + index * k_EntrySize,
        (count - index) * k_EntrySize);
    PutU64(m_Page, k_EntriesOffset + static_cast<std::size_t>(index) * k_EntrySize, key);
    PutU32(m_Page, k_EntriesOffset + static_cast<std::size_t>(index) * k_EntrySize + 8,
        rightChild);
    SetKeyCount(static_cast<std::uint16_t>(count + 1));
}

bool Node::InternalHasSpace() const
{
    return k_EntriesOffset + (static_cast<std::size_t>(KeyCount()) + 1) * k_EntrySize
        <= k_PageSize;
}

void Node::InternalRemove(std::uint16_t index)
{
    std::uint16_t count = KeyCount();
    std::byte* base = m_Page.data() + k_EntriesOffset;
    std::memmove(base + index * k_EntrySize, base + (index + 1) * k_EntrySize,
        (count - index - 1) * k_EntrySize);
    SetKeyCount(static_cast<std::uint16_t>(count - 1));
}

void Node::InternalSetKey(std::uint16_t index, Key key)
{
    PutU64(m_Page, k_EntriesOffset + static_cast<std::size_t>(index) * k_EntrySize, key);
}

std::uint16_t Node::MaxInternalKeys()
{
    return static_cast<std::uint16_t>((k_PageSize - k_EntriesOffset) / k_EntrySize);
}

std::uint16_t Node::FindChild(Key key) const
{
    std::uint16_t i = 0;
    std::uint16_t count = KeyCount();
    while (i < count && key >= KeyAt(i)) {
        ++i;
    }
    return i;
}

} // namespace Swickle
