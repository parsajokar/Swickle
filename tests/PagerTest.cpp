#include "Swickle/Pager.h"

#include <gtest/gtest.h>

#include "TestSupport.h"

#include <algorithm>
#include <string>

using namespace Swickle;

namespace {

void FillPattern(Page& page, std::uint8_t seed)
{
    for (std::size_t i = 0; i < k_PageSize; i++) {
        page[i] = static_cast<std::byte>((seed + i) & 0xFF);
    }
}

bool MatchesPattern(const Page& page, std::uint8_t seed)
{
    for (std::size_t i = 0; i < k_PageSize; i++) {
        if (page[i] != static_cast<std::byte>((seed + i) & 0xFF)) {
            return false;
        }
    }
    return true;
}

} // namespace

TEST(Pager, FreshFileHasNoRoot)
{
    ScopedDb db("pager_fresh.swk");
    Pager pager(db.Path());

    ASSERT_TRUE(pager.IsOpen());
    EXPECT_EQ(pager.RootPage(), k_InvalidPage);
}

TEST(Pager, AllocatesSequentiallyAndSkipsMetaPage)
{
    ScopedDb db("pager_alloc.swk");
    Pager pager(db.Path());

    PageNo first = pager.AllocatePage();
    PageNo second = pager.AllocatePage();

    EXPECT_NE(first, k_InvalidPage);
    EXPECT_EQ(second, first + 1);
}

TEST(Pager, FreedPagesAreReusedInsteadOfGrowing)
{
    ScopedDb db("pager_freelist.swk");
    Pager pager(db.Path());

    PageNo a = pager.AllocatePage();
    PageNo b = pager.AllocatePage();
    PageNo c = pager.AllocatePage();
    PageNo countAfterThree = pager.PageCount();

    // Free two; the next allocations must reuse them (LIFO) without growing.
    pager.FreePage(b);
    pager.FreePage(c);
    EXPECT_EQ(pager.AllocatePage(), c);
    EXPECT_EQ(pager.AllocatePage(), b);
    EXPECT_EQ(pager.PageCount(), countAfterThree);

    PageNo d = pager.AllocatePage();
    EXPECT_EQ(d, countAfterThree);
    EXPECT_EQ(pager.PageCount(), countAfterThree + 1);
    EXPECT_NE(a, d);
}

TEST(Pager, FreeListSurvivesReopen)
{
    ScopedDb db("pager_freelist_persist.swk");
    PageNo freed = k_InvalidPage;
    PageNo countBefore = 0;
    {
        Pager pager(db.Path());
        pager.AllocatePage();
        freed = pager.AllocatePage();
        pager.AllocatePage();
        pager.FreePage(freed);
        countBefore = pager.PageCount();
        pager.Flush();
    }
    {
        Pager pager(db.Path());
        EXPECT_EQ(pager.AllocatePage(), freed);
        EXPECT_EQ(pager.PageCount(), countBefore);
    }
}

TEST(Pager, PersistsPagesAndRootAcrossReopen)
{
    ScopedDb db("pager_roundtrip.swk");

    PageNo first = k_InvalidPage;
    PageNo second = k_InvalidPage;

    {
        Pager pager(db.Path());
        first = pager.AllocatePage();
        second = pager.AllocatePage();

        Page a {};
        Page b {};
        FillPattern(a, 0x11);
        FillPattern(b, 0xA5);
        pager.WritePage(first, a);
        pager.WritePage(second, b);

        pager.SetRootPage(first);
        pager.Flush();
    }

    {
        Pager pager(db.Path());
        ASSERT_TRUE(pager.IsOpen());
        EXPECT_EQ(pager.RootPage(), first);

        Page a {};
        Page b {};
        pager.ReadPage(first, a);
        pager.ReadPage(second, b);
        EXPECT_TRUE(MatchesPattern(a, 0x11));
        EXPECT_TRUE(MatchesPattern(b, 0xA5));

        // A page allocated now must not collide with the session-1 pages,
        // proving the page count persisted through the meta page.
        PageNo third = pager.AllocatePage();
        EXPECT_EQ(third, second + 1);
    }
}

TEST(Pager, ReadingBeyondEndOfFileLeavesAZeroedBufferZeroed)
{
    ScopedDb db("pager_read_eof.swk");
    Pager pager(db.Path());

    // A short read past EOF must not put the stream in a state that later
    // reads/writes can't recover from.
    Page page {};
    pager.ReadPage(50, page);
    for (std::byte b : page) {
        ASSERT_EQ(b, std::byte { 0 });
    }

    PageNo no = pager.AllocatePage();
    Page written {};
    FillPattern(written, 0x77);
    pager.WritePage(no, written);

    Page readBack {};
    pager.ReadPage(no, readBack);
    EXPECT_TRUE(std::equal(written.begin(), written.end(), readBack.begin()));
}
