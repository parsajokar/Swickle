#include "Swickle/BTree.h"
#include "Swickle/Node.h"
#include "Swickle/Pager.h"

#include <gtest/gtest.h>

#include "TestSupport.h"

#include <algorithm>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace Swickle;

namespace {

// Assumes rows are already key-sorted.
PageNo MakeLeaf(Pager& pager, const std::vector<std::pair<Key, std::string>>& rows)
{
    PageNo no = pager.AllocatePage();
    Page page {};
    Node::InitLeaf(page);
    Node leaf(page);
    std::uint16_t index = 0;
    for (const auto& [key, value] : rows) {
        leaf.LeafInsert(index++, key, Bytes(value));
    }
    pager.WritePage(no, page);
    return no;
}

} // namespace

TEST(BTreeSearch, EmptyTreeReturnsNothing)
{
    ScopedDb db("btree_empty.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    EXPECT_FALSE(tree.Search(1).has_value());
}

TEST(BTreeSearch, SingleLeafRoot)
{
    ScopedDb db("btree_leaf.swk");
    Pager pager(db.Path());

    PageNo root = MakeLeaf(pager, { { 10, "ten" }, { 20, "twenty" }, { 30, "thirty" } });

    BTree tree(pager, root);
    ASSERT_TRUE(tree.Search(20).has_value());
    EXPECT_EQ(ToString(*tree.Search(20)), "twenty");
    EXPECT_EQ(ToString(*tree.Search(10)), "ten");
    EXPECT_EQ(ToString(*tree.Search(30)), "thirty");

    EXPECT_FALSE(tree.Search(15).has_value());
    EXPECT_FALSE(tree.Search(99).has_value());
}

TEST(BTreeSearch, DescendsTwoLevelTree)
{
    ScopedDb db("btree_twolevel.swk");
    Pager pager(db.Path());

    PageNo left = MakeLeaf(pager, { { 10, "ten" }, { 20, "twenty" } });
    PageNo right = MakeLeaf(pager, { { 30, "thirty" }, { 40, "forty" } });

    PageNo root = pager.AllocatePage();
    {
        Page page {};
        Node::InitInternal(page);
        Node node(page);
        node.SetFirstChild(left);
        node.InternalInsert(0, 30, right);
        pager.WritePage(root, page);
    }

    BTree tree(pager, root);
    EXPECT_EQ(ToString(*tree.Search(10)), "ten");
    EXPECT_EQ(ToString(*tree.Search(20)), "twenty");
    EXPECT_EQ(ToString(*tree.Search(30)), "thirty");
    EXPECT_EQ(ToString(*tree.Search(40)), "forty");

    EXPECT_FALSE(tree.Search(25).has_value());
    EXPECT_FALSE(tree.Search(50).has_value());
}

TEST(BTreeInsert, IntoEmptyTreeCreatesRootLeaf)
{
    ScopedDb db("btree_ins_empty.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    EXPECT_EQ(tree.RootPage(), k_InvalidPage);
    EXPECT_EQ(tree.Insert(10, Bytes("ten")), InsertResult::k_Inserted);
    EXPECT_NE(tree.RootPage(), k_InvalidPage);

    ASSERT_TRUE(tree.Search(10).has_value());
    EXPECT_EQ(ToString(*tree.Search(10)), "ten");
}

TEST(BTreeMultiTree, TwoIndependentTreesShareOneFile)
{
    ScopedDb db("btree_multi.swk");
    Pager pager(db.Path());

    // Two trees over the same pager, each with its own root. This is what the
    // SQL catalog will rely on: a table == a tree identified by its root page.
    BTree a(pager);
    BTree b(pager);

    for (Key k = 1; k <= 200; k++) {
        a.Insert(k, Bytes("a" + std::to_string(k)));
        b.Insert(k, Bytes("b" + std::to_string(k)));
    }

    EXPECT_NE(a.RootPage(), b.RootPage());

    for (Key k = 1; k <= 200; k++) {
        ASSERT_TRUE(a.Search(k).has_value());
        ASSERT_TRUE(b.Search(k).has_value());
        EXPECT_EQ(ToString(*a.Search(k)), "a" + std::to_string(k));
        EXPECT_EQ(ToString(*b.Search(k)), "b" + std::to_string(k));
    }

    for (Key k = 1; k <= 200; k++) {
        a.Delete(k);
    }
    for (Key k = 1; k <= 200; k++) {
        EXPECT_FALSE(a.Search(k).has_value());
        EXPECT_TRUE(b.Search(k).has_value()) << "b lost key " << k;
    }
}

TEST(BTreeCursor, EmptyTreeYieldsInvalidCursor)
{
    ScopedDb db("btree_cur_empty.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    EXPECT_FALSE(tree.SeekFirst().Valid());
    EXPECT_FALSE(tree.Seek(1).Valid());
}

TEST(BTreeCursor, SeekFirstWalksAllKeysInOrder)
{
    ScopedDb db("btree_cur_walk.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    // ~200-byte values across scrambled inserts -> multiple leaves.
    const std::string value(200, 'c');
    const Key n = 500;
    std::vector<Key> order;
    for (Key k = 1; k <= n; k++) {
        order.push_back(k);
    }
    for (std::size_t i = 0; i < order.size(); i++) {
        std::swap(order[i], order[(i * 89 + 11) % order.size()]);
    }
    for (Key k : order) {
        tree.Insert(k, Bytes("v" + std::to_string(k)));
    }

    std::vector<Key> seen;
    for (BTreeCursor c = tree.SeekFirst(); c.Valid(); c.Next()) {
        seen.push_back(c.CurrentKey());
        EXPECT_EQ(ToString(c.CurrentValue()), "v" + std::to_string(c.CurrentKey()));
    }

    ASSERT_EQ(seen.size(), static_cast<std::size_t>(n));
    for (std::size_t i = 0; i < seen.size(); i++) {
        EXPECT_EQ(seen[i], static_cast<Key>(i + 1));
    }
}

TEST(BTreeCursor, SeekPositionsAtFirstKeyAtOrAfter)
{
    ScopedDb db("btree_cur_seek.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    const std::string value(200, 's');
    for (Key k = 2; k <= 200; k += 2) {
        tree.Insert(k, Bytes(value));
    }

    EXPECT_EQ(tree.Seek(50).CurrentKey(), 50u);
    EXPECT_EQ(tree.Seek(51).CurrentKey(), 52u);
    EXPECT_EQ(tree.Seek(1).CurrentKey(), 2u);
    EXPECT_FALSE(tree.Seek(201).Valid());

    std::vector<Key> range;
    for (BTreeCursor c = tree.Seek(100); c.Valid() && c.CurrentKey() <= 150; c.Next()) {
        range.push_back(c.CurrentKey());
    }
    EXPECT_EQ(range, (std::vector<Key> { 100, 102, 104, 106, 108, 110, 112, 114, 116, 118, 120, 122, 124, 126, 128, 130, 132, 134, 136, 138, 140, 142, 144, 146, 148, 150 }));
}

TEST(BTreeInsert, ManyKeysInScrambledOrderAreAllFound)
{
    ScopedDb db("btree_ins_many.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    const int keys[] = { 50, 10, 40, 20, 30, 5, 45, 15 };
    for (int k : keys) {
        ASSERT_EQ(tree.Insert(k, Bytes("v" + std::to_string(k))),
            InsertResult::k_Inserted);
    }
    for (int k : keys) {
        ASSERT_TRUE(tree.Search(k).has_value());
        EXPECT_EQ(ToString(*tree.Search(k)), "v" + std::to_string(k));
    }
    EXPECT_FALSE(tree.Search(999).has_value());
}

TEST(BTreeInsert, DuplicateKeyUpdatesValue)
{
    ScopedDb db("btree_ins_update.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    EXPECT_EQ(tree.Insert(7, Bytes("first")), InsertResult::k_Inserted);
    EXPECT_EQ(tree.Insert(7, Bytes("second-longer")), InsertResult::k_Updated);

    ASSERT_TRUE(tree.Search(7).has_value());
    EXPECT_EQ(ToString(*tree.Search(7)), "second-longer");
}

TEST(BTreeInsert, PersistsAcrossReopen)
{
    ScopedDb db("btree_ins_persist.swk");
    {
        Pager pager(db.Path());
        BTree tree(pager);
        tree.Insert(1, Bytes("one"));
        tree.Insert(2, Bytes("two"));
        pager.SetRootPage(tree.RootPage()); // Owner persists the root.
        pager.Flush();
    }
    {
        Pager pager(db.Path());
        BTree tree(pager, pager.RootPage());
        ASSERT_TRUE(tree.Search(2).has_value());
        EXPECT_EQ(ToString(*tree.Search(2)), "two");
        EXPECT_EQ(ToString(*tree.Search(1)), "one");
    }
}

std::vector<Key> ScanLeafChain(Pager& pager, PageNo root)
{
    std::vector<Key> keys;
    PageNo no = root;
    if (no == k_InvalidPage) {
        return keys;
    }

    Page page {};
    while (true) {
        pager.ReadPage(no, page);
        Node node(page);
        if (node.IsLeaf()) {
            break;
        }
        no = node.ChildAt(0);
    }

    while (no != k_InvalidPage) {
        pager.ReadPage(no, page);
        Node leaf(page);
        for (std::uint16_t i = 0; i < leaf.KeyCount(); i++) {
            keys.push_back(leaf.KeyAt(i));
        }
        no = leaf.NextLeaf();
    }
    return keys;
}

// Number of levels from root to leaf (leaf-only tree == 1).
int TreeHeight(Pager& pager, PageNo root)
{
    PageNo no = root;
    if (no == k_InvalidPage) {
        return 0;
    }
    int height = 0;
    Page page {};
    while (true) {
        pager.ReadPage(no, page);
        Node node(page);
        height++;
        if (node.IsLeaf()) {
            break;
        }
        no = node.ChildAt(0);
    }
    return height;
}

TEST(BTreeSplit, RootLeafSplitGrowsHeight)
{
    ScopedDb db("btree_split_root.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    // ~500-byte values: a handful overflow the single root leaf and force a
    // split, turning the root into an internal node.
    const std::string value(500, 'x');
    for (Key k = 1; k <= 20; k++) {
        ASSERT_NE(tree.Insert(k, Bytes(value)), InsertResult::k_NeedsSplit);
    }

    Page root {};
    pager.ReadPage(tree.RootPage(), root);
    EXPECT_FALSE(Node(root).IsLeaf());

    for (Key k = 1; k <= 20; k++) {
        ASSERT_TRUE(tree.Search(k).has_value());
    }
}

TEST(BTreeSplit, ManySplitsKeepAllKeysAndLeafChainOrdered)
{
    ScopedDb db("btree_split_many.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    // Insert 300 keys in scrambled order with ~100-byte values -> many leaves.
    std::vector<Key> order;
    for (Key k = 1; k <= 300; k++) {
        order.push_back(k);
    }
    for (std::size_t i = 0; i < order.size(); i++) {
        std::swap(order[i], order[(i * 97 + 13) % order.size()]);
    }

    const std::string value(100, 'y');
    for (Key k : order) {
        ASSERT_NE(tree.Insert(k, Bytes(value)), InsertResult::k_NeedsSplit);
    }

    for (Key k = 1; k <= 300; k++) {
        ASSERT_TRUE(tree.Search(k).has_value()) << "missing key " << k;
    }

    std::vector<Key> scanned = ScanLeafChain(pager, tree.RootPage());
    ASSERT_EQ(scanned.size(), 300u);
    EXPECT_TRUE(std::is_sorted(scanned.begin(), scanned.end()));
    for (std::size_t i = 0; i < scanned.size(); i++) {
        EXPECT_EQ(scanned[i], static_cast<Key>(i + 1));
    }
}

TEST(BTreeCascade, InternalSplitsGrowThirdLevelAndKeepAllKeys)
{
    ScopedDb db("btree_cascade.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    // ~2600-byte values: two won't share a 4 KB page, so every leaf holds a
    // single entry. A few thousand rows therefore create thousands of leaves,
    // overflowing the root internal node and forcing internal splits (height 3+)
    // without needing tens of thousands of inserts.
    const std::string value(2600, 'q');
    const Key n = 3000;
    for (Key k = 1; k <= n; k++) {
        ASSERT_NE(tree.Insert(k, Bytes(value)), InsertResult::k_NeedsSplit);
    }

    EXPECT_GE(TreeHeight(pager, tree.RootPage()), 3);

    for (Key k = 1; k <= n; k++) {
        ASSERT_TRUE(tree.Search(k).has_value()) << "missing key " << k;
    }

    std::vector<Key> scanned = ScanLeafChain(pager, tree.RootPage());
    ASSERT_EQ(scanned.size(), static_cast<std::size_t>(n));
    EXPECT_TRUE(std::is_sorted(scanned.begin(), scanned.end()));
    for (std::size_t i = 0; i < scanned.size(); i++) {
        EXPECT_EQ(scanned[i], static_cast<Key>(i + 1));
    }
}

TEST(BTreeCascade, ScrambledInsertsBuildTallTreeCorrectly)
{
    ScopedDb db("btree_cascade_scrambled.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    std::vector<Key> order;
    for (Key k = 1; k <= 3000; k++) {
        order.push_back(k);
    }
    for (std::size_t i = 0; i < order.size(); i++) {
        std::swap(order[i], order[(i * 131 + 7) % order.size()]);
    }

    const std::string value(2600, 'w');
    for (Key k : order) {
        ASSERT_NE(tree.Insert(k, Bytes(value)), InsertResult::k_NeedsSplit);
    }

    EXPECT_GE(TreeHeight(pager, tree.RootPage()), 3);
    std::vector<Key> scanned = ScanLeafChain(pager, tree.RootPage());
    ASSERT_EQ(scanned.size(), 3000u);
    for (std::size_t i = 0; i < scanned.size(); i++) {
        ASSERT_EQ(scanned[i], static_cast<Key>(i + 1)) << "at position " << i;
    }
}

TEST(BTreeDelete, ReturnsFalseForMissingKey)
{
    ScopedDb db("btree_del_missing.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    EXPECT_FALSE(tree.Delete(1));
    tree.Insert(1, Bytes("one"));
    EXPECT_FALSE(tree.Delete(2));
    EXPECT_TRUE(tree.Delete(1));
    EXPECT_FALSE(tree.Search(1).has_value());
}

TEST(BTreeDelete, MissingKeyOnMultiLevelTreeLeavesTreeIntact)
{
    ScopedDb db("btree_del_missing_tall.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    const std::string value(2600, 'k');
    const Key n = 500;
    for (Key k = 1; k <= n; k++) {
        tree.Insert(k, Bytes(value));
    }
    int heightBefore = TreeHeight(pager, tree.RootPage());
    ASSERT_GE(heightBefore, 3);

    EXPECT_FALSE(tree.Delete(n + 1));
    EXPECT_FALSE(tree.Delete(0));

    EXPECT_EQ(TreeHeight(pager, tree.RootPage()), heightBefore);
    for (Key k = 1; k <= n; k++) {
        ASSERT_TRUE(tree.Search(k).has_value()) << "missing key " << k;
    }
}

TEST(BTreeDelete, RemovesFromSingleLeafRoot)
{
    ScopedDb db("btree_del_leaf.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    for (Key k = 1; k <= 5; k++) {
        tree.Insert(k, Bytes("v" + std::to_string(k)));
    }
    EXPECT_TRUE(tree.Delete(3));
    EXPECT_FALSE(tree.Search(3).has_value());
    for (Key k : { 1, 2, 4, 5 }) {
        ASSERT_TRUE(tree.Search(k).has_value());
        EXPECT_EQ(ToString(*tree.Search(k)), "v" + std::to_string(k));
    }
}

TEST(BTreeDelete, MergeShrinksTreeAndKeepsRemainingKeys)
{
    ScopedDb db("btree_del_merge.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    const std::string value(2600, 'm');
    const Key n = 400;
    for (Key k = 1; k <= n; k++) {
        tree.Insert(k, Bytes(value));
    }
    int tallHeight = TreeHeight(pager, tree.RootPage());
    ASSERT_GE(tallHeight, 3);

    for (Key k = 1; k <= n - 5; k++) {
        ASSERT_TRUE(tree.Delete(k)) << "deleting " << k;
    }

    for (Key k = n - 4; k <= n; k++) {
        ASSERT_TRUE(tree.Search(k).has_value()) << "missing key " << k;
    }
    EXPECT_LT(TreeHeight(pager, tree.RootPage()), tallHeight);
    std::vector<Key> scanned = ScanLeafChain(pager, tree.RootPage());
    ASSERT_EQ(scanned.size(), 5u);
    for (std::size_t i = 0; i < scanned.size(); i++) {
        EXPECT_EQ(scanned[i], static_cast<Key>(n - 4 + i));
    }
}

TEST(BTreeDelete, BorrowRedistributesWhenSiblingsCannotMerge)
{
    ScopedDb db("btree_del_borrow.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    // ~1500-byte values: two fit a leaf, three don't. A pair of neighbouring
    // leaves together exceed one page, so an underfull leaf must borrow rather
    // than merge.
    const std::string value(1500, 'b');
    const Key n = 60;
    for (Key k = 1; k <= n; k++) {
        tree.Insert(k, Bytes(value));
    }

    for (Key k = 2; k <= n; k += 3) {
        ASSERT_TRUE(tree.Delete(k)) << "deleting " << k;
    }

    for (Key k = 1; k <= n; k++) {
        bool deleted = (k >= 2) && ((k - 2) % 3 == 0);
        EXPECT_EQ(tree.Search(k).has_value(), !deleted) << "key " << k;
    }

    std::vector<Key> scanned = ScanLeafChain(pager, tree.RootPage());
    EXPECT_TRUE(std::is_sorted(scanned.begin(), scanned.end()));
    std::vector<Key> expected;
    for (Key k = 1; k <= n; k++) {
        if (!((k >= 2) && ((k - 2) % 3 == 0))) {
            expected.push_back(k);
        }
    }
    EXPECT_EQ(scanned, expected);
}

TEST(BTreeDelete, DeleteEverythingThenReinsert)
{
    ScopedDb db("btree_del_all.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    const std::string value(300, 'd');
    for (Key k = 1; k <= 200; k++) {
        tree.Insert(k, Bytes(value));
    }
    for (Key k = 1; k <= 200; k++) {
        ASSERT_TRUE(tree.Delete(k)) << "deleting " << k;
    }
    for (Key k = 1; k <= 200; k++) {
        EXPECT_FALSE(tree.Search(k).has_value());
    }
    EXPECT_TRUE(ScanLeafChain(pager, tree.RootPage()).empty());

    tree.Insert(42, Bytes("reborn"));
    ASSERT_TRUE(tree.Search(42).has_value());
    EXPECT_EQ(ToString(*tree.Search(42)), "reborn");
}

TEST(BTreeDelete, MergedPagesAreReusedByLaterInserts)
{
    ScopedDb db("btree_del_reuse.swk");
    Pager pager(db.Path());
    BTree tree(pager);

    const std::string value(300, 'r');
    for (Key k = 1; k <= 300; k++) {
        tree.Insert(k, Bytes(value));
    }
    PageNo afterFirstFill = pager.PageCount();

    for (Key k = 1; k <= 300; k++) {
        ASSERT_TRUE(tree.Delete(k));
    }

    // Refill: these inserts should reuse freed pages, not balloon the file.
    for (Key k = 1; k <= 300; k++) {
        tree.Insert(k, Bytes(value));
    }
    PageNo afterRefill = pager.PageCount();

    // Without a free list the file would roughly double; with it, growth is
    // marginal. Assert we stayed well under 1.5x the first fill.
    EXPECT_LT(afterRefill, afterFirstFill + afterFirstFill / 2)
        << "first=" << afterFirstFill << " refill=" << afterRefill;

    for (Key k = 1; k <= 300; k++) {
        ASSERT_TRUE(tree.Search(k).has_value()) << "missing key " << k;
    }
}

TEST(BTreeDelete, SurvivesReopenAfterDeletes)
{
    ScopedDb db("btree_del_persist.swk");
    const std::string value(400, 'p');
    {
        Pager pager(db.Path());
        BTree tree(pager);
        for (Key k = 1; k <= 100; k++) {
            tree.Insert(k, Bytes(value));
        }
        for (Key k = 1; k <= 100; k += 2) {
            tree.Delete(k);
        }
        pager.SetRootPage(tree.RootPage());
        pager.Flush();
    }
    {
        Pager pager(db.Path());
        BTree tree(pager, pager.RootPage());
        for (Key k = 1; k <= 100; k++) {
            EXPECT_EQ(tree.Search(k).has_value(), (k % 2 == 0)) << "key " << k;
        }
    }
}

TEST(BTreeSplit, SurvivesReopenAfterSplits)
{
    ScopedDb db("btree_split_persist.swk");
    const std::string value(400, 'z');
    {
        Pager pager(db.Path());
        BTree tree(pager);
        for (Key k = 1; k <= 40; k++) {
            tree.Insert(k, Bytes(value));
        }
        pager.SetRootPage(tree.RootPage());
        pager.Flush();
    }
    {
        Pager pager(db.Path());
        BTree tree(pager, pager.RootPage());
        for (Key k = 1; k <= 40; k++) {
            ASSERT_TRUE(tree.Search(k).has_value()) << "missing key " << k;
        }
    }
}
