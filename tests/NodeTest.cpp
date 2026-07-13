#include "Swickle/Node.h"

#include <gtest/gtest.h>

#include "TestSupport.h"

#include <span>
#include <string>

using namespace Swickle;

namespace {

bool LeafPut(Node& leaf, Key key, const std::string& value)
{
    std::uint16_t index = 0;
    leaf.FindKey(key, index); // Duplicate keys aren't expected here.
    return leaf.LeafInsert(index, key, Bytes(value));
}

} // namespace

TEST(Leaf, InitIsEmptyLeaf)
{
    Page page {};
    Node::InitLeaf(page);
    Node leaf(page);

    EXPECT_TRUE(leaf.IsLeaf());
    EXPECT_EQ(leaf.KeyCount(), 0);
    EXPECT_EQ(leaf.NextLeaf(), k_InvalidPage);
}

TEST(Leaf, InsertKeepsKeysSortedRegardlessOfInsertionOrder)
{
    Page page {};
    Node::InitLeaf(page);
    Node leaf(page);

    ASSERT_TRUE(LeafPut(leaf, 50, "fifty"));
    ASSERT_TRUE(LeafPut(leaf, 10, "ten"));
    ASSERT_TRUE(LeafPut(leaf, 30, "thirty"));
    ASSERT_TRUE(LeafPut(leaf, 20, "twenty"));

    ASSERT_EQ(leaf.KeyCount(), 4);
    EXPECT_EQ(leaf.KeyAt(0), 10u);
    EXPECT_EQ(leaf.KeyAt(1), 20u);
    EXPECT_EQ(leaf.KeyAt(2), 30u);
    EXPECT_EQ(leaf.KeyAt(3), 50u);

    EXPECT_EQ(ToString(leaf.ValueAt(0)), "ten");
    EXPECT_EQ(ToString(leaf.ValueAt(1)), "twenty");
    EXPECT_EQ(ToString(leaf.ValueAt(2)), "thirty");
    EXPECT_EQ(ToString(leaf.ValueAt(3)), "fifty");
}

TEST(Leaf, FindKeyReportsHitsAndMisses)
{
    Page page {};
    Node::InitLeaf(page);
    Node leaf(page);
    LeafPut(leaf, 10, "a");
    LeafPut(leaf, 20, "b");
    LeafPut(leaf, 30, "c");

    std::uint16_t index = 0;
    EXPECT_TRUE(leaf.FindKey(20, index));
    EXPECT_EQ(index, 1);

    EXPECT_FALSE(leaf.FindKey(25, index));
    EXPECT_EQ(index, 2);

    EXPECT_FALSE(leaf.FindKey(5, index));
    EXPECT_EQ(index, 0);

    EXPECT_FALSE(leaf.FindKey(99, index));
    EXPECT_EQ(index, 3);
}

TEST(Leaf, ReportsFullWhenPageCannotFitCell)
{
    Page page {};
    Node::InitLeaf(page);
    Node leaf(page);

    const std::string big(3000, 'x'); // Two of these overflow a 4 KB page.
    EXPECT_TRUE(LeafPut(leaf, 1, big));
    EXPECT_FALSE(LeafPut(leaf, 2, big));
    EXPECT_EQ(leaf.KeyCount(), 1); // Failed insert left the node untouched.
}

TEST(Leaf, NextLeafPointerRoundTrips)
{
    Page page {};
    Node::InitLeaf(page);
    Node leaf(page);

    leaf.SetNextLeaf(42);
    EXPECT_EQ(leaf.NextLeaf(), 42u);
}

TEST(Leaf, RemoveShiftsRemainingKeysDown)
{
    Page page {};
    Node::InitLeaf(page);
    Node leaf(page);
    LeafPut(leaf, 10, "a");
    LeafPut(leaf, 20, "b");
    LeafPut(leaf, 30, "c");

    leaf.LeafRemove(1); // Remove key 20.

    ASSERT_EQ(leaf.KeyCount(), 2);
    EXPECT_EQ(leaf.KeyAt(0), 10u);
    EXPECT_EQ(leaf.KeyAt(1), 30u);
    EXPECT_EQ(ToString(leaf.ValueAt(0)), "a");
    EXPECT_EQ(ToString(leaf.ValueAt(1)), "c");

    std::uint16_t index = 0;
    EXPECT_FALSE(leaf.FindKey(20, index));
}

TEST(Internal, FindChildRoutesBySeparators)
{
    Page page {};
    Node::InitInternal(page);
    Node node(page);

    // children:  [c100] 10 [c200] 20 [c300] 30 [c400]
    node.SetFirstChild(100);
    node.InternalInsert(0, 10, 200);
    node.InternalInsert(1, 20, 300);
    node.InternalInsert(2, 30, 400);

    ASSERT_EQ(node.KeyCount(), 3);
    EXPECT_FALSE(node.IsLeaf());

    EXPECT_EQ(node.ChildAt(node.FindChild(5)), 100u); // < 10
    EXPECT_EQ(node.ChildAt(node.FindChild(10)), 200u); // == separator -> right
    EXPECT_EQ(node.ChildAt(node.FindChild(15)), 200u); // 10..20
    EXPECT_EQ(node.ChildAt(node.FindChild(25)), 300u); // 20..30
    EXPECT_EQ(node.ChildAt(node.FindChild(30)), 400u); // == last separator
    EXPECT_EQ(node.ChildAt(node.FindChild(99)), 400u); // beyond all keys
}

TEST(Internal, RemoveDropsSeparatorAndItsRightChild)
{
    Page page {};
    Node::InitInternal(page);
    Node node(page);

    node.SetFirstChild(100);
    node.InternalInsert(0, 10, 200);
    node.InternalInsert(1, 20, 300);
    node.InternalInsert(2, 30, 400);

    node.InternalRemove(1); // Drop key 20 / child 300.

    ASSERT_EQ(node.KeyCount(), 2);
    EXPECT_EQ(node.KeyAt(0), 10u);
    EXPECT_EQ(node.KeyAt(1), 30u);
    EXPECT_EQ(node.ChildAt(0), 100u);
    EXPECT_EQ(node.ChildAt(1), 200u);
    EXPECT_EQ(node.ChildAt(2), 400u);
}

TEST(Internal, SetKeyRewritesSeparatorInPlace)
{
    Page page {};
    Node::InitInternal(page);
    Node node(page);

    node.SetFirstChild(100);
    node.InternalInsert(0, 10, 200);
    node.InternalInsert(1, 20, 300);

    node.InternalSetKey(0, 15);

    EXPECT_EQ(node.KeyAt(0), 15u);
    EXPECT_EQ(node.KeyAt(1), 20u);
    EXPECT_EQ(node.ChildAt(0), 100u);
    EXPECT_EQ(node.ChildAt(1), 200u);
    EXPECT_EQ(node.ChildAt(2), 300u);
}

TEST(Internal, HasSpaceGoesFalseExactlyAtMaxInternalKeys)
{
    Page page {};
    Node::InitInternal(page);
    Node node(page);
    node.SetFirstChild(1);

    std::uint16_t max = Node::MaxInternalKeys();
    for (std::uint16_t i = 0; i < max - 1; i++) {
        ASSERT_TRUE(node.InternalHasSpace());
        node.InternalInsert(i, i, i + 2);
    }

    EXPECT_TRUE(node.InternalHasSpace());
    node.InternalInsert(static_cast<std::uint16_t>(max - 1), max - 1, max + 1);

    ASSERT_EQ(node.KeyCount(), max);
    EXPECT_FALSE(node.InternalHasSpace());
}
