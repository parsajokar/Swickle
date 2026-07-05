// Round-trip tests for the Pager: allocate pages, write patterns, close,
// reopen, and confirm everything (including the meta page's root and page
// count) survived.

#include "Swickle/Pager.h"

#include <gtest/gtest.h>

#include "TestSupport.h"

#include <string>

using namespace Swickle;

namespace {

// Fill a page with a deterministic pattern derived from a seed.
void FillPattern(Page& page, std::uint8_t seed)
{
    for (std::size_t i = 0; i < k_PageSize; ++i) {
        page[i] = static_cast<std::byte>((seed + i) & 0xFF);
    }
}

bool MatchesPattern(const Page& page, std::uint8_t seed)
{
    for (std::size_t i = 0; i < k_PageSize; ++i) {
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

    EXPECT_NE(first, k_InvalidPage); // Page 0 is reserved for meta.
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
    EXPECT_EQ(pager.AllocatePage(), c); // Last freed, first reused.
    EXPECT_EQ(pager.AllocatePage(), b);
    EXPECT_EQ(pager.PageCount(), countAfterThree); // No file growth.

    // Free list now empty again -> a fresh allocation grows the file.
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
        // The freed page must still be first in line after reopen.
        EXPECT_EQ(pager.AllocatePage(), freed);
        EXPECT_EQ(pager.PageCount(), countBefore); // Reused, not grown.
    }
}

TEST(Pager, PersistsPagesAndRootAcrossReopen)
{
    ScopedDb db("pager_roundtrip.swk");

    PageNo first = k_InvalidPage;
    PageNo second = k_InvalidPage;

    // Session 1: allocate, write patterns, record the root.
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

    // Session 2: reopen and verify everything survived.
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
