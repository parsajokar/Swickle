#include "Swickle/Catalog.h"
#include "Swickle/BTree.h"
#include "Swickle/Pager.h"

#include <gtest/gtest.h>

#include "TestSupport.h"

#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace Swickle;

namespace {

std::vector<Column> UserColumns()
{
    return { { "id", ColumnType::k_Integer }, { "name", ColumnType::k_Text } };
}

} // namespace

TEST(Catalog, CreateAndFindTable)
{
    ScopedDb db("cat_create.swk");
    Pager pager(db.Path());
    Catalog catalog(pager);

    EXPECT_FALSE(catalog.FindTable("users").has_value());

    std::optional<TableInfo> created = catalog.CreateTable("users", UserColumns());
    ASSERT_TRUE(created.has_value());
    EXPECT_EQ(created->name, "users");
    EXPECT_EQ(created->root, k_InvalidPage);
    EXPECT_EQ(created->nextRowid, 1u);
    ASSERT_EQ(created->columns.size(), 2u);
    EXPECT_EQ(created->columns[1].name, "name");
    EXPECT_EQ(created->columns[1].type, ColumnType::k_Text);

    std::optional<TableInfo> found = catalog.FindTable("users");
    ASSERT_TRUE(found.has_value());
    EXPECT_EQ(found->id, created->id);
    EXPECT_EQ(found->columns.size(), 2u);
}

TEST(Catalog, DuplicateNameRejected)
{
    ScopedDb db("cat_dup.swk");
    Pager pager(db.Path());
    Catalog catalog(pager);

    ASSERT_TRUE(catalog.CreateTable("t", UserColumns()).has_value());
    EXPECT_FALSE(catalog.CreateTable("t", UserColumns()).has_value());
}

TEST(Catalog, MultipleTablesGetDistinctIds)
{
    ScopedDb db("cat_multi.swk");
    Pager pager(db.Path());
    Catalog catalog(pager);

    auto a = catalog.CreateTable("a", UserColumns());
    auto b = catalog.CreateTable("b", UserColumns());
    auto c = catalog.CreateTable("c", UserColumns());
    ASSERT_TRUE(a && b && c);
    EXPECT_NE(a->id, b->id);
    EXPECT_NE(b->id, c->id);

    std::vector<TableInfo> all = catalog.ListTables();
    ASSERT_EQ(all.size(), 3u);
    EXPECT_EQ(all[0].name, "a");
    EXPECT_EQ(all[1].name, "b");
    EXPECT_EQ(all[2].name, "c");
}

TEST(Catalog, DropRemovesTable)
{
    ScopedDb db("cat_drop.swk");
    Pager pager(db.Path());
    Catalog catalog(pager);

    catalog.CreateTable("keep", UserColumns());
    catalog.CreateTable("gone", UserColumns());

    EXPECT_TRUE(catalog.DropTable("gone"));
    EXPECT_FALSE(catalog.DropTable("gone"));
    EXPECT_FALSE(catalog.FindTable("gone").has_value());
    EXPECT_TRUE(catalog.FindTable("keep").has_value());
}

TEST(Catalog, ListTablesOnEmptyCatalogReturnsEmpty)
{
    ScopedDb db("cat_empty.swk");
    Pager pager(db.Path());
    Catalog catalog(pager);

    EXPECT_TRUE(catalog.ListTables().empty());
}

TEST(Catalog, DroppedIdIsNotReusedWhileOtherTablesRemain)
{
    ScopedDb db("cat_id_reuse.swk");
    Pager pager(db.Path());
    Catalog catalog(pager);

    catalog.CreateTable("a", UserColumns());
    TableInfo b = *catalog.CreateTable("b", UserColumns());
    TableInfo c = *catalog.CreateTable("c", UserColumns());

    ASSERT_TRUE(catalog.DropTable("b"));

    TableInfo d = *catalog.CreateTable("d", UserColumns());
    EXPECT_NE(d.id, b.id);
    EXPECT_GT(d.id, c.id);

    std::vector<TableInfo> all = catalog.ListTables();
    ASSERT_EQ(all.size(), 3u);
    EXPECT_EQ(all[0].name, "a");
    EXPECT_EQ(all[1].name, "c");
    EXPECT_EQ(all[2].name, "d");
}

TEST(Catalog, UpdateTablePersistsRootAndRowid)
{
    ScopedDb db("cat_update.swk");
    Pager pager(db.Path());
    Catalog catalog(pager);

    TableInfo t = *catalog.CreateTable("t", UserColumns());
    t.root = 123;
    t.nextRowid = 99;
    catalog.UpdateTable(t);

    std::optional<TableInfo> reloaded = catalog.FindTable("t");
    ASSERT_TRUE(reloaded.has_value());
    EXPECT_EQ(reloaded->root, 123u);
    EXPECT_EQ(reloaded->nextRowid, 99u);
}

TEST(Catalog, TableDataTreeRoundTripsAcrossReopen)
{
    ScopedDb db("cat_data.swk");

    {
        Pager pager(db.Path());
        Catalog catalog(pager);
        TableInfo t = *catalog.CreateTable("nums", { { "n", ColumnType::k_Integer } });

        BTree data(pager, t.root);
        for (Key k = 1; k <= 100; k++) {
            data.Insert(k, Bytes("row" + std::to_string(k)));
        }

        t.root = data.RootPage(); // A tree's root can move; the owner must persist it.
        t.nextRowid = 101;
        catalog.UpdateTable(t);
        pager.Flush();
    }

    {
        Pager pager(db.Path());
        Catalog catalog(pager);
        std::optional<TableInfo> t = catalog.FindTable("nums");
        ASSERT_TRUE(t.has_value());
        EXPECT_NE(t->root, k_InvalidPage);
        EXPECT_EQ(t->nextRowid, 101u);

        BTree data(pager, t->root);
        for (Key k = 1; k <= 100; k++) {
            std::optional<std::vector<std::byte>> v = data.Search(k);
            ASSERT_TRUE(v.has_value()) << "missing row " << k;
            std::string s(reinterpret_cast<const char*>(v->data()), v->size());
            EXPECT_EQ(s, "row" + std::to_string(k));
        }
    }
}

TEST(Catalog, TwoTablesKeepSeparateData)
{
    ScopedDb db("cat_two_data.swk");
    Pager pager(db.Path());
    Catalog catalog(pager);

    TableInfo a = *catalog.CreateTable("a", { { "n", ColumnType::k_Integer } });
    TableInfo b = *catalog.CreateTable("b", { { "n", ColumnType::k_Integer } });

    BTree ta(pager, a.root);
    BTree tb(pager, b.root);
    for (Key k = 1; k <= 50; k++) {
        ta.Insert(k, Bytes("A" + std::to_string(k)));
        tb.Insert(k, Bytes("B" + std::to_string(k)));
    }
    a.root = ta.RootPage();
    b.root = tb.RootPage();
    catalog.UpdateTable(a);
    catalog.UpdateTable(b);

    EXPECT_NE(a.root, b.root);
    std::optional<std::vector<std::byte>> va = ta.Search(25);
    std::optional<std::vector<std::byte>> vb = tb.Search(25);
    ASSERT_TRUE(va && vb);
    std::string sa(reinterpret_cast<const char*>(va->data()), va->size());
    std::string sb(reinterpret_cast<const char*>(vb->data()), vb->size());
    EXPECT_EQ(sa, "A25");
    EXPECT_EQ(sb, "B25");
}
