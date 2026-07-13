#pragma once

#include "Swickle/Node.h"
#include "Swickle/Pager.h"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace Swickle {

enum class InsertResult {
    k_Inserted,
    k_Updated,
    k_NeedsSplit,
};

class BTree;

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
    PageNo m_LeafNo = k_InvalidPage;
    std::uint16_t m_Index = 0;
    Page m_Page {};
};

class BTree {
public:
    explicit BTree(Pager& pager, PageNo root = k_InvalidPage)
        : m_Pager(pager)
        , m_Root(root)
    {
    }

    PageNo RootPage() const { return m_Root; }

    std::optional<std::vector<std::byte>> Search(Key key);
    InsertResult Insert(Key key, std::span<const std::byte> value);
    bool Delete(Key key);

    BTreeCursor SeekFirst();
    BTreeCursor Seek(Key key);

private:
    PageNo FindLeaf(Key key, Page& out, std::vector<PageNo>* path = nullptr);

    PageNo SplitInternal(PageNo pageNo, Page& page, std::uint16_t at, Key key,
        PageNo rightChild, Key& promotedKey);

    bool RebalanceLeaf(PageNo curNo, Page& curPage, PageNo parentNo,
        Page& parentPage, std::uint16_t ci);
    bool RebalanceInternal(PageNo curNo, Page& curPage, PageNo parentNo,
        Page& parentPage, std::uint16_t ci);

    void FreePage(PageNo no);

    Pager& m_Pager;
    PageNo m_Root;
};

} // namespace Swickle
