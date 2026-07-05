#include "Swickle/BTree.h"

#include <algorithm>
#include <cassert>
#include <utility>

namespace Swickle {

namespace {

// A leaf's (key, value) pair pulled into memory during a split.
struct LeafEntry {
    Key key;
    std::vector<std::byte> value;
};

// Copy every entry out of a leaf, in key order.
std::vector<LeafEntry> GatherLeaf(Node& leaf)
{
    std::vector<LeafEntry> out;
    std::uint16_t n = leaf.KeyCount();
    out.reserve(n);
    for (std::uint16_t i = 0; i < n; ++i) {
        std::span<const std::byte> v = leaf.ValueAt(i);
        out.push_back({ leaf.KeyAt(i), std::vector<std::byte>(v.begin(), v.end()) });
    }
    return out;
}

// Total bytes an entry costs in a leaf: slot(2) + cell header(10) + value.
std::size_t CellFootprint(const LeafEntry& e)
{
    return 2 + 10 + e.value.size();
}

// Write entries [begin, end) into a fresh leaf page with the given next-leaf
// link. Both halves of a split fit by construction.
void FillLeaf(Page& page, const LeafEntry* begin, const LeafEntry* end, PageNo next)
{
    Node::InitLeaf(page);
    Node leaf(page);
    std::uint16_t i = 0;
    for (const LeafEntry* e = begin; e != end; ++e) {
        bool ok = leaf.LeafInsert(i++, e->key, e->value);
        assert(ok && "each split half must fit in a page");
        (void)ok;
    }
    leaf.SetNextLeaf(next);
}

// Build an internal node from keys[a, b) with children kids[a .. b] (b-a+1 of
// them). Used to rebuild the surviving node after a merge/redistribute.
void BuildInternal(Page& page, const std::vector<Key>& keys,
    const std::vector<PageNo>& kids, std::size_t a, std::size_t b)
{
    Node::InitInternal(page);
    Node node(page);
    node.SetFirstChild(kids[a]);
    for (std::size_t j = a; j < b; ++j) {
        node.InternalInsert(static_cast<std::uint16_t>(j - a), keys[j], kids[j + 1]);
    }
}

bool LeafUnderfull(Page& page)
{
    return Node(page).LeafUsedBytes() < k_PageSize / 2;
}

bool InternalUnderfull(Page& page)
{
    return Node(page).KeyCount() < Node::MaxInternalKeys() / 2;
}

} // namespace

PageNo BTree::FindLeaf(Key key, Page& out, std::vector<PageNo>* path)
{
    PageNo no = m_Root;
    while (no != k_InvalidPage) {
        m_Pager.ReadPage(no, out);
        Node node(out);
        if (node.IsLeaf()) {
            return no;
        }
        if (path != nullptr) {
            path->push_back(no);
        }
        no = node.ChildAt(node.FindChild(key));
    }
    return k_InvalidPage;
}

std::optional<std::vector<std::byte>> BTree::Search(Key key)
{
    Page page {};
    PageNo leaf = FindLeaf(key, page);
    if (leaf == k_InvalidPage) {
        return std::nullopt; // Empty tree.
    }

    Node node(page);
    std::uint16_t index = 0;
    if (!node.FindKey(key, index)) {
        return std::nullopt;
    }

    std::span<const std::byte> value = node.ValueAt(index);
    return std::vector<std::byte>(value.begin(), value.end());
}

InsertResult BTree::Insert(Key key, std::span<const std::byte> value)
{
    // Empty tree: the first insert creates a leaf and makes it the root.
    if (m_Root == k_InvalidPage) {
        PageNo no = m_Pager.AllocatePage();
        Page page {};
        Node::InitLeaf(page);
        Node leaf(page);
        leaf.LeafInsert(0, key, value); // Always fits an empty page.
        m_Pager.WritePage(no, page);
        m_Root = no;
        return InsertResult::k_Inserted;
    }

    std::vector<PageNo> path;
    Page leafPage {};
    PageNo leafNo = FindLeaf(key, leafPage, &path);
    Node leaf(leafPage);

    std::uint16_t index = 0;
    bool exists = leaf.FindKey(key, index);
    if (exists) {
        leaf.LeafRemove(index); // Replace: drop the old cell first.
    }

    if (leaf.LeafInsert(index, key, value)) {
        m_Pager.WritePage(leafNo, leafPage);
        return exists ? InsertResult::k_Updated : InsertResult::k_Inserted;
    }

    // The insert failed -- but the leaf may just be fragmented with dead space
    // left by earlier removes/updates rather than genuinely full. Compact it
    // (rebuild from live entries) and retry before committing to a split.
    {
        PageNo savedNext = leaf.NextLeaf();
        std::vector<LeafEntry> live = GatherLeaf(leaf);
        FillLeaf(leafPage, live.data(), live.data() + live.size(), savedNext);
        leaf.FindKey(key, index);
        if (leaf.LeafInsert(index, key, value)) {
            m_Pager.WritePage(leafNo, leafPage);
            return exists ? InsertResult::k_Updated : InsertResult::k_Inserted;
        }
    }

    // ---- Leaf is genuinely full: split it. ----
    // Rebuild the entry set (this also compacts away dead space from updates),
    // with the incoming key placed in sorted order.
    std::vector<LeafEntry> entries = GatherLeaf(leaf);
    LeafEntry incoming { key, std::vector<std::byte>(value.begin(), value.end()) };
    auto pos = std::lower_bound(entries.begin(), entries.end(), key,
        [](const LeafEntry& e, Key k) { return e.key < k; });
    entries.insert(pos, std::move(incoming));

    // Split by accumulated size so each half is ~half a page.
    std::size_t total = 0;
    for (const auto& e : entries) {
        total += CellFootprint(e);
    }
    std::size_t acc = 0;
    std::size_t splitIdx = 0;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        acc += CellFootprint(entries[i]);
        if (acc >= total / 2) {
            splitIdx = i + 1;
            break;
        }
    }
    splitIdx = std::clamp<std::size_t>(splitIdx, 1, entries.size() - 1);

    PageNo oldNext = leaf.NextLeaf();

    // Right half -> a freshly allocated page; it inherits the old next-link.
    PageNo rightNo = m_Pager.AllocatePage();
    Page rightPage {};
    FillLeaf(rightPage, entries.data() + splitIdx,
        entries.data() + entries.size(), oldNext);
    m_Pager.WritePage(rightNo, rightPage);

    // Left half -> rewritten in place, now pointing at the new right leaf.
    FillLeaf(leafPage, entries.data(), entries.data() + splitIdx, rightNo);
    m_Pager.WritePage(leafNo, leafPage);

    // The smallest key of the right half becomes the separator pushed upward.
    Key separator = entries[splitIdx].key;
    InsertResult result = exists ? InsertResult::k_Updated : InsertResult::k_Inserted;

    // ---- Promote the separator up the path, splitting any full internal node
    // along the way, and growing a new root if the promotion reaches the top. --
    Key sepKey = separator;
    PageNo leftChild = leafNo;   // Left side of the pending promotion.
    PageNo rightChild = rightNo; // New right child to attach under sepKey.

    while (!path.empty()) {
        PageNo parentNo = path.back();
        path.pop_back();

        Page parentPage {};
        m_Pager.ReadPage(parentNo, parentPage);
        Node parent(parentPage);

        std::uint16_t at = 0;
        parent.FindKey(sepKey, at); // Sorted insert position for the new child.

        if (parent.InternalHasSpace()) {
            parent.InternalInsert(at, sepKey, rightChild);
            m_Pager.WritePage(parentNo, parentPage);
            return result; // Promotion absorbed; nothing more to push up.
        }

        // Parent is full: split it and keep promoting its median upward.
        Key promoted = 0;
        PageNo newRight = SplitInternal(parentNo, parentPage, at, sepKey, rightChild, promoted);
        sepKey = promoted;
        leftChild = parentNo; // The left half stays at the parent's page number.
        rightChild = newRight;
    }

    // Promotion reached the top: grow a new internal root over the two halves.
    // This is the only way the tree gains height (leaf-root split lands here too,
    // with leftChild == the original leaf page).
    PageNo rootNo = m_Pager.AllocatePage();
    Page rootPage {};
    Node::InitInternal(rootPage);
    Node root(rootPage);
    root.SetFirstChild(leftChild);
    root.InternalInsert(0, sepKey, rightChild);
    m_Pager.WritePage(rootNo, rootPage);
    m_Root = rootNo;
    return result;
}

PageNo BTree::SplitInternal(PageNo pageNo, Page& page, std::uint16_t at, Key key,
    PageNo rightChild, Key& promotedKey)
{
    Node node(page);
    std::uint16_t n = node.KeyCount();

    // Explode the node into parallel key/child arrays (n keys, n+1 children).
    std::vector<Key> keys;
    std::vector<PageNo> kids;
    keys.reserve(n + 1);
    kids.reserve(n + 2);
    kids.push_back(node.ChildAt(0));
    for (std::uint16_t i = 0; i < n; ++i) {
        keys.push_back(node.KeyAt(i));
        kids.push_back(node.ChildAt(i + 1));
    }

    // Splice in the incoming separator and its right child.
    keys.insert(keys.begin() + at, key);
    kids.insert(kids.begin() + at + 1, rightChild);

    // The median key moves UP -- unlike a leaf split, it stays in neither half.
    std::size_t mid = keys.size() / 2;
    promotedKey = keys[mid];

    // Left half -> rewritten in place: children [0, mid], keys [0, mid).
    Node::InitInternal(page);
    Node left(page);
    left.SetFirstChild(kids[0]);
    for (std::size_t j = 0; j < mid; ++j) {
        left.InternalInsert(static_cast<std::uint16_t>(j), keys[j], kids[j + 1]);
    }
    m_Pager.WritePage(pageNo, page);

    // Right half -> new page: children [mid+1, end], keys (mid, end).
    PageNo rightNo = m_Pager.AllocatePage();
    Page rightPage {};
    Node::InitInternal(rightPage);
    Node right(rightPage);
    right.SetFirstChild(kids[mid + 1]);
    for (std::size_t j = mid + 1; j < keys.size(); ++j) {
        right.InternalInsert(static_cast<std::uint16_t>(j - (mid + 1)), keys[j],
            kids[j + 1]);
    }
    m_Pager.WritePage(rightNo, rightPage);

    return rightNo;
}

void BTree::FreePage(PageNo no)
{
    // Return the page to the pager's free list so a later AllocatePage reuses it.
    m_Pager.FreePage(no);
}

Key BTreeCursor::CurrentKey()
{
    return Node(m_Page).KeyAt(m_Index);
}

std::vector<std::byte> BTreeCursor::CurrentValue()
{
    std::span<const std::byte> value = Node(m_Page).ValueAt(m_Index);
    return std::vector<std::byte>(value.begin(), value.end());
}

void BTreeCursor::Next()
{
    if (m_LeafNo == k_InvalidPage) {
        return;
    }
    ++m_Index;
    if (m_Index < Node(m_Page).KeyCount()) {
        return; // Still within the current leaf.
    }
    // Advance to the next non-empty leaf along the chain.
    PageNo next = Node(m_Page).NextLeaf();
    while (next != k_InvalidPage) {
        m_Pager->ReadPage(next, m_Page);
        if (Node(m_Page).KeyCount() > 0) {
            m_LeafNo = next;
            m_Index = 0;
            return;
        }
        next = Node(m_Page).NextLeaf();
    }
    m_LeafNo = k_InvalidPage; // Reached the end.
}

BTreeCursor BTree::SeekFirst()
{
    BTreeCursor cursor(m_Pager);
    if (m_Root == k_InvalidPage) {
        return cursor;
    }

    // Descend to the leftmost leaf.
    PageNo no = m_Root;
    Page page {};
    for (;;) {
        m_Pager.ReadPage(no, page);
        if (Node(page).IsLeaf()) {
            break;
        }
        no = Node(page).ChildAt(0);
    }

    // Skip any empty leaves (a leaf can be legitimately empty, e.g. an empty
    // root) to land on the first real entry.
    while (no != k_InvalidPage) {
        m_Pager.ReadPage(no, page);
        if (Node(page).KeyCount() > 0) {
            cursor.m_LeafNo = no;
            cursor.m_Index = 0;
            cursor.m_Page = page;
            return cursor;
        }
        no = Node(page).NextLeaf();
    }
    return cursor; // Every leaf empty -> invalid cursor.
}

BTreeCursor BTree::Seek(Key key)
{
    BTreeCursor cursor(m_Pager);
    if (m_Root == k_InvalidPage) {
        return cursor;
    }

    Page page {};
    PageNo leafNo = FindLeaf(key, page);
    std::uint16_t index = 0;
    Node(page).FindKey(key, index); // Position of key, or where it would go.

    // If the insert position ran off the end of this leaf, walk forward to the
    // next non-empty leaf; its first key is the first entry >= key.
    for (;;) {
        if (index < Node(page).KeyCount()) {
            cursor.m_LeafNo = leafNo;
            cursor.m_Index = index;
            cursor.m_Page = page;
            return cursor;
        }
        PageNo next = Node(page).NextLeaf();
        if (next == k_InvalidPage) {
            return cursor; // Past the last key.
        }
        leafNo = next;
        m_Pager.ReadPage(leafNo, page);
        index = 0;
    }
}

bool BTree::Delete(Key key)
{
    if (m_Root == k_InvalidPage) {
        return false; // Empty tree.
    }

    // Descend to the leaf, recording each internal node and the child index we
    // took (needed to locate siblings and separators on the way back up).
    std::vector<std::pair<PageNo, std::uint16_t>> path;
    Page curPage {};
    PageNo curNo = m_Root;
    for (;;) {
        m_Pager.ReadPage(curNo, curPage);
        Node node(curPage);
        if (node.IsLeaf()) {
            break;
        }
        std::uint16_t ci = node.FindChild(key);
        path.push_back({ curNo, ci });
        curNo = node.ChildAt(ci);
    }

    // Remove the key from the leaf; bail out if it isn't there.
    {
        Node leaf(curPage);
        std::uint16_t index = 0;
        if (!leaf.FindKey(key, index)) {
            return false;
        }
        leaf.LeafRemove(index);
    }

    // Walk back up, fixing underflow as we go.
    bool curIsLeaf = true;
    for (;;) {
        if (path.empty()) {
            // `curPage` is the root. An internal root with no separators left
            // has a single child: make that child the new root (tree shrinks).
            if (!curIsLeaf && Node(curPage).KeyCount() == 0) {
                PageNo onlyChild = Node(curPage).ChildAt(0);
                m_Root = onlyChild;
                FreePage(curNo);
                return true;
            }
            m_Pager.WritePage(curNo, curPage);
            return true;
        }

        bool underfull = curIsLeaf ? LeafUnderfull(curPage) : InternalUnderfull(curPage);
        if (!underfull) {
            m_Pager.WritePage(curNo, curPage);
            return true;
        }

        auto [parentNo, ci] = path.back();
        Page parentPage {};
        m_Pager.ReadPage(parentNo, parentPage);

        bool merged = curIsLeaf
            ? RebalanceLeaf(curNo, curPage, parentNo, parentPage, ci)
            : RebalanceInternal(curNo, curPage, parentNo, parentPage, ci);

        if (!merged) {
            // Borrow/redistribute: the parent's child count is unchanged, only a
            // separator was rewritten. Persist the parent and we're done.
            m_Pager.WritePage(parentNo, parentPage);
            return true;
        }

        // Merge: the parent lost a child and may now underflow itself. Continue
        // the fix one level up, treating the parent as the current node.
        path.pop_back();
        curNo = parentNo;
        curPage = parentPage;
        curIsLeaf = false;
    }
}

bool BTree::RebalanceLeaf(PageNo curNo, Page& curPage, PageNo /*parentNo*/,
    Page& parentPage, std::uint16_t ci)
{
    Node parent(parentPage);

    // Pair the current leaf with an adjacent sibling: prefer the right one.
    bool useRight = ci < parent.KeyCount();
    PageNo leftNo;
    PageNo rightNo;
    std::uint16_t sepIndex;
    if (useRight) {
        leftNo = curNo;
        rightNo = parent.ChildAt(ci + 1);
        sepIndex = ci;
    } else {
        leftNo = parent.ChildAt(ci - 1);
        rightNo = curNo;
        sepIndex = static_cast<std::uint16_t>(ci - 1);
    }

    Page leftPage {};
    Page rightPage {};
    if (leftNo == curNo) {
        leftPage = curPage;
        m_Pager.ReadPage(rightNo, rightPage);
    } else {
        rightPage = curPage;
        m_Pager.ReadPage(leftNo, leftPage);
    }
    Node left(leftPage);
    Node right(rightPage);

    // Gather both leaves' entries in order (all left keys precede all right).
    std::vector<LeafEntry> entries = GatherLeaf(left);
    for (auto& e : GatherLeaf(right)) {
        entries.push_back(std::move(e));
    }
    std::size_t combined = 0;
    for (const auto& e : entries) {
        combined += CellFootprint(e);
    }
    PageNo rightNext = right.NextLeaf();

    // Page need = 12-byte leaf header + combined slot/cell footprints.
    if (12 + combined <= k_PageSize) {
        // Everything fits in one page -> MERGE into the left leaf.
        FillLeaf(leftPage, entries.data(), entries.data() + entries.size(), rightNext);
        m_Pager.WritePage(leftNo, leftPage);
        FreePage(rightNo);
        parent.InternalRemove(sepIndex); // Drops separator + the right child.
        return true;
    }

    // Too big for one page -> REDISTRIBUTE (borrow) evenly by size.
    std::size_t acc = 0;
    std::size_t splitIdx = 0;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        acc += CellFootprint(entries[i]);
        if (acc >= combined / 2) {
            splitIdx = i + 1;
            break;
        }
    }
    splitIdx = std::clamp<std::size_t>(splitIdx, 1, entries.size() - 1);

    FillLeaf(leftPage, entries.data(), entries.data() + splitIdx, rightNo);
    FillLeaf(rightPage, entries.data() + splitIdx, entries.data() + entries.size(),
        rightNext);
    m_Pager.WritePage(leftNo, leftPage);
    m_Pager.WritePage(rightNo, rightPage);
    parent.InternalSetKey(sepIndex, entries[splitIdx].key); // New boundary key.
    return false;
}

bool BTree::RebalanceInternal(PageNo curNo, Page& curPage, PageNo /*parentNo*/,
    Page& parentPage, std::uint16_t ci)
{
    Node parent(parentPage);

    bool useRight = ci < parent.KeyCount();
    PageNo leftNo;
    PageNo rightNo;
    std::uint16_t sepIndex;
    if (useRight) {
        leftNo = curNo;
        rightNo = parent.ChildAt(ci + 1);
        sepIndex = ci;
    } else {
        leftNo = parent.ChildAt(ci - 1);
        rightNo = curNo;
        sepIndex = static_cast<std::uint16_t>(ci - 1);
    }

    Page leftPage {};
    Page rightPage {};
    if (leftNo == curNo) {
        leftPage = curPage;
        m_Pager.ReadPage(rightNo, rightPage);
    } else {
        rightPage = curPage;
        m_Pager.ReadPage(leftNo, leftPage);
    }
    Node left(leftPage);
    Node right(rightPage);

    // Combined sequence: left keys, the parent separator (pulled down), then
    // right keys; children concatenate directly.
    std::vector<Key> keys;
    std::vector<PageNo> kids;
    std::uint16_t ln = left.KeyCount();
    kids.push_back(left.ChildAt(0));
    for (std::uint16_t i = 0; i < ln; ++i) {
        keys.push_back(left.KeyAt(i));
        kids.push_back(left.ChildAt(i + 1));
    }
    keys.push_back(parent.KeyAt(sepIndex));
    std::uint16_t rn = right.KeyCount();
    kids.push_back(right.ChildAt(0));
    for (std::uint16_t i = 0; i < rn; ++i) {
        keys.push_back(right.KeyAt(i));
        kids.push_back(right.ChildAt(i + 1));
    }

    if (keys.size() <= Node::MaxInternalKeys()) {
        // MERGE everything into the left node.
        BuildInternal(leftPage, keys, kids, 0, keys.size());
        m_Pager.WritePage(leftNo, leftPage);
        FreePage(rightNo);
        parent.InternalRemove(sepIndex);
        return true;
    }

    // REDISTRIBUTE: the median rises back up as the new separator.
    std::size_t mid = keys.size() / 2;
    Key promoted = keys[mid];
    BuildInternal(leftPage, keys, kids, 0, mid);
    BuildInternal(rightPage, keys, kids, mid + 1, keys.size());
    m_Pager.WritePage(leftNo, leftPage);
    m_Pager.WritePage(rightNo, rightPage);
    parent.InternalSetKey(sepIndex, promoted);
    return false;
}

} // namespace Swickle
