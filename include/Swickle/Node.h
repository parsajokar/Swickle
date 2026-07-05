#pragma once

#include "Swickle/Pager.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace Swickle {

// Keys are fixed 64-bit integers (SQLite-style rowids); values are raw bytes.
using Key = std::uint64_t;

enum class NodeType : std::uint8_t {
    k_Internal = 0,
    k_Leaf = 1,
};

// A typed view over a single page buffer. A Node does NOT own its page: the
// caller reads a page via the Pager, inspects/mutates it through a Node, then
// writes it back. All multi-byte fields are stored little-endian on disk.
//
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

    // Reset a page buffer into an empty node of the given kind.
    static void InitLeaf(Page& page);
    static void InitInternal(Page& page);

    NodeType Type() const;
    bool IsLeaf() const { return Type() == NodeType::k_Leaf; }
    std::uint16_t KeyCount() const;

    // The key at slot/entry `index` (valid for both node kinds).
    Key KeyAt(std::uint16_t index) const;

    // Binary-search for `key`. Sets `index` to the matching position, or where
    // the key would be inserted; returns true iff an exact match exists.
    bool FindKey(Key key, std::uint16_t& index) const;

    // ---- Leaf only ----
    PageNo NextLeaf() const;
    void SetNextLeaf(PageNo next);
    std::span<const std::byte> ValueAt(std::uint16_t index) const;
    // Insert (key, value) so that slot `index` becomes its position. Returns
    // false (leaving the node unchanged) if the page cannot fit the new cell.
    bool LeafInsert(std::uint16_t index, Key key, std::span<const std::byte> value);
    // Remove the slot at `index`. The cell bytes become dead space, reclaimed
    // only on compaction; the slot array and key count shrink immediately.
    void LeafRemove(std::uint16_t index);
    std::size_t FreeSpace() const;
    // Bytes actually occupied by live slots + cells + header (ignores the dead
    // space left by removes/updates). Used to gauge leaf underflow.
    std::size_t LeafUsedBytes() const;

    // ---- Internal only ----
    PageNo ChildAt(std::uint16_t index) const; // index in [0, KeyCount()]
    void SetFirstChild(PageNo child);
    // Insert separator `key` with `rightChild` at entry position `index`.
    void InternalInsert(std::uint16_t index, Key key, PageNo rightChild);
    // Whether one more separator entry would still fit on the page.
    bool InternalHasSpace() const;
    // Remove separator `index` together with its right child pointer.
    void InternalRemove(std::uint16_t index);
    // Overwrite separator `index` in place (children unchanged).
    void InternalSetKey(std::uint16_t index, Key key);
    // Maximum separators an internal node can hold.
    static std::uint16_t MaxInternalKeys();
    // Index of the child to descend into when looking for `key`.
    std::uint16_t FindChild(Key key) const;

private:
    void SetKeyCount(std::uint16_t count);
    std::uint16_t SlotOffset(std::uint16_t index) const; // leaf: byte offset of cell

    Page& m_Page;
};

} // namespace Swickle
