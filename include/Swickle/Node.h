#pragma once

#include "Swickle/Pager.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace Swickle {

using Key = std::uint64_t;

enum class NodeType : std::uint8_t {
    k_Internal = 0,
    k_Leaf = 1,
};

// Leaf layout (slotted page):
//   [ header | slot0 slot1 ... ->        <- ... cell1 cell0 ]
//   slots are u16 byte-offsets kept in key order; cells grow down from the end.
//   cell = [ key:u64 | valueLen:u16 | value bytes ]
//
// Internal layout (packed, fixed-size entries):
//   [ header | child0:u32 | (key0:u64 child1:u32) (key1 child2) ... ]
//   key i separates child i (keys < key_i) from child i+1 (keys >= key_i).
class Node {
public:
    explicit Node(Page& page)
        : m_Page(page)
    {
    }

    static void InitLeaf(Page& page);
    static void InitInternal(Page& page);

    NodeType Type() const;
    bool IsLeaf() const { return Type() == NodeType::k_Leaf; }
    std::uint16_t KeyCount() const;

    Key KeyAt(std::uint16_t index) const;

    bool FindKey(Key key, std::uint16_t& index) const;

    PageNo NextLeaf() const;
    void SetNextLeaf(PageNo next);
    std::span<const std::byte> ValueAt(std::uint16_t index) const;
    bool LeafInsert(std::uint16_t index, Key key, std::span<const std::byte> value);
    void LeafRemove(std::uint16_t index);
    std::size_t FreeSpace() const;
    std::size_t LeafUsedBytes() const;

    PageNo ChildAt(std::uint16_t index) const;
    void SetFirstChild(PageNo child);
    void InternalInsert(std::uint16_t index, Key key, PageNo rightChild);
    bool InternalHasSpace() const;
    void InternalRemove(std::uint16_t index);
    void InternalSetKey(std::uint16_t index, Key key);
    static std::uint16_t MaxInternalKeys();
    std::uint16_t FindChild(Key key) const;

private:
    void SetKeyCount(std::uint16_t count);
    std::uint16_t SlotOffset(std::uint16_t index) const;

    Page& m_Page;
};

} // namespace Swickle
