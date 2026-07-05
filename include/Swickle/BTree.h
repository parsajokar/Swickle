#pragma once

#include "Swickle/Node.h"
#include "Swickle/Pager.h"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace Swickle {

// Outcome of an Insert. NeedsSplit is temporary: once node splitting exists,
// Insert will always resolve to Inserted or Updated.
enum class InsertResult {
    k_Inserted,   // New key added.
    k_Updated,    // Existing key's value replaced.
    k_NeedsSplit, // Target leaf is full; splitting not implemented yet.
};

class BTree;

// A forward, in-order iterator over a tree's key/value pairs, walking the
// linked leaf chain. Obtain one from BTree::SeekFirst() or BTree::Seek(); it
// snapshots the current leaf page, so it is not live against concurrent edits.
class BTreeCursor {
public:
    bool Valid() const { return m_LeafNo != k_InvalidPage; }
    Key CurrentKey();
    std::vector<std::byte> CurrentValue();
    void Next();

private:
    friend class BTree;
    explicit BTreeCursor(Pager& pager)
        : m_Pager(&pager)
    {
    }

    Pager* m_Pager;
    PageNo m_LeafNo = k_InvalidPage; // k_InvalidPage == past the end / empty.
    std::uint16_t m_Index = 0;
    Page m_Page {}; // Buffer of the current leaf.
};

// A B+tree over pages handed out by a Pager. Internal nodes route by key;
// leaves hold the actual values and are chained for ordered scans.
//
// A tree is identified solely by its root page number, so many independent
// trees (tables, indexes, the catalog) can share one Pager/file. The tree
// tracks its own root -- it never touches the pager's meta root -- and the
// owner is responsible for persisting RootPage() wherever it records this tree.
class BTree {
public:
    // Open a tree rooted at `root`. Pass k_InvalidPage for a new, empty tree; the
    // first Insert then allocates a real root, observable via RootPage().
    explicit BTree(Pager& pager, PageNo root = k_InvalidPage)
        : m_Pager(pager)
        , m_Root(root)
    {
    }

    // The tree's current root page. Changes when the root splits or the tree
    // shrinks/empties, so re-read it after any mutation to persist it.
    PageNo RootPage() const { return m_Root; }

    // Look up `key`. Returns the value bytes, or nullopt if absent.
    std::optional<std::vector<std::byte>> Search(Key key);

    // Insert `key` -> `value`, or replace the value if `key` already exists.
    InsertResult Insert(Key key, std::span<const std::byte> value);

    // Remove `key`. Returns true if it was present.
    bool Delete(Key key);

    // Cursor at the first entry (smallest key), or invalid if the tree is empty.
    BTreeCursor SeekFirst();
    // Cursor at the first entry with key >= `key`, or invalid if none.
    BTreeCursor Seek(Key key);

private:
    // Descend from the root to the leaf that would hold `key`, leaving that
    // leaf's page in `out`. Returns the leaf's page number, or k_InvalidPage if
    // the tree is empty. If `path` is given, it receives the page numbers of
    // the internal nodes visited on the way down (root first, leaf excluded) --
    // needed to push a split's separator back up to the parent.
    PageNo FindLeaf(Key key, Page& out, std::vector<PageNo>* path = nullptr);

    // Insert (key, rightChild) into the full internal page `page` (numbered
    // `pageNo`) at entry position `at`, splitting it. Rewrites `page` as the
    // left half in place and writes it, allocates and writes the right half,
    // and returns the new right page number; `promotedKey` receives the median
    // key that must move up to the parent.
    PageNo SplitInternal(PageNo pageNo, Page& page, std::uint16_t at, Key key,
        PageNo rightChild, Key& promotedKey);

    // Restore occupancy for an underfull leaf/internal node by merging with or
    // borrowing from an adjacent sibling. `ci` is the node's child index in the
    // parent. Returns true if a merge occurred (parent lost a child, so it may
    // now underflow too); false if a borrow/redistribute settled it. Both cases
    // update `parentPage` in memory; the caller writes it.
    bool RebalanceLeaf(PageNo curNo, Page& curPage, PageNo parentNo,
        Page& parentPage, std::uint16_t ci);
    bool RebalanceInternal(PageNo curNo, Page& curPage, PageNo parentNo,
        Page& parentPage, std::uint16_t ci);

    // Release a page no longer referenced by the tree, returning it to the
    // pager's free list for reuse.
    void FreePage(PageNo no);

    Pager& m_Pager;
    PageNo m_Root; // This tree's root page (k_InvalidPage when empty).
};

} // namespace Swickle
