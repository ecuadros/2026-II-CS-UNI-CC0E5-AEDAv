#ifndef BPLUS_TREE_H
#define BPLUS_TREE_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <ios>
#include <iostream>
#include <iterator>
#include <mutex>
#include <optional>
#include <ostream>
#include <istream>
#include <shared_mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "GeneralContainer.h"

/**
 * @brief Value stored in a B+ tree leaf.
 * @tparam KeyType Key type.
 * @tparam ObjIDType Associated object reference type.
 *
 * The value shape intentionally follows the key/ObjID/UseCounter convention
 * used by the existing BTree implementation.
 */
template <typename KeyType, typename ObjIDType>
struct BPlusTreeValue
{
    KeyType key{};
    ObjIDType ObjID{};
    std::uint64_t UseCounter = 0;

    friend std::ostream& operator<<(std::ostream& os, const BPlusTreeValue& value)
    {
        return os << value.key << ' ' << value.ObjID << ' ' << value.UseCounter;
    }

    friend std::istream& operator>>(std::istream& is, BPlusTreeValue& value)
    {
        return is >> value.key >> value.ObjID >> value.UseCounter;
    }
};

template <typename Entry>
struct BPlusTreePage;

template <typename Entry, bool IsConst>
class BPlusTreeIterator
{
public:
    using Page = BPlusTreePage<Entry>;
    using PagePointer = Page*;
    using MySelf = BPlusTreeIterator<Entry, IsConst>;
    using iterator_category = std::bidirectional_iterator_tag;
    using difference_type = std::ptrdiff_t;
    using value_type = Entry;
    using reference = std::conditional_t<IsConst, const Entry&, Entry&>;
    using pointer = std::conditional_t<IsConst, const Entry*, Entry*>;

private:
    PagePointer m_Leaf = nullptr;
    PagePointer m_LastLeaf = nullptr;
    std::size_t m_Index = 0;
    const void* m_Owner = nullptr;

    template <typename, bool>
    friend class BPlusTreeIterator;
    template <typename, std::size_t, template <typename> typename...>
    friend class BPlusTreeBase;

    BPlusTreeIterator(PagePointer leaf, PagePointer lastLeaf,
        std::size_t index, const void* owner) noexcept
        : m_Leaf(leaf), m_LastLeaf(lastLeaf), m_Index(index), m_Owner(owner) {
    }

public:
    /** @brief Constructs a singular iterator. */
    BPlusTreeIterator() = default;

    /** @brief Dereferences the current leaf value. */
    reference operator*() const { return m_Leaf->entries.at(m_Index); }

    /** @brief Returns a pointer to the current leaf value. */
    pointer operator->() const { return &m_Leaf->entries.at(m_Index); }

    /** @brief Advances to the next value, crossing to the next linked leaf. */
    MySelf& operator++()
    {
        if (!m_Leaf)
            return *this;
        if (m_Index + 1 < m_Leaf->entries.size())
            ++m_Index;
        else
        {
            m_Leaf = m_Leaf->next;
            m_Index = 0;
        }
        return *this;
    }

    /** @brief Returns the current iterator and advances it. */
    MySelf operator++(int) { MySelf copy = *this; ++(*this); return copy; }

    /** @brief Moves to the previous value, crossing to the previous linked leaf. */
    MySelf& operator--()
    {
        if (!m_Leaf)
        {
            m_Leaf = m_LastLeaf;
            if (m_Leaf && !m_Leaf->entries.empty())
                m_Index = m_Leaf->entries.size() - 1;
            return *this;
        }
        if (m_Index > 0)
            --m_Index;
        else if (m_Leaf->prev)
        {
            m_Leaf = m_Leaf->prev;
            m_Index = m_Leaf->entries.empty() ? 0 : m_Leaf->entries.size() - 1;
        }
        else
        {
            m_Leaf = nullptr;
            m_Index = 0;
        }
        return *this;
    }

    /** @brief Returns the current iterator and moves it backwards. */
    MySelf operator--(int) { MySelf copy = *this; --(*this); return copy; }

    /** @brief Compares owner, leaf and leaf-local index. */
    bool operator==(const MySelf& other) const noexcept
    {
        return m_Owner == other.m_Owner && m_Leaf == other.m_Leaf && m_Index == other.m_Index;
    }
    bool operator!=(const MySelf& other) const noexcept { return !(*this == other); }
};

/**
 * @brief B+ tree traits derived from the existing BTreeTraits.
 * @tparam KeyType Key type.
 * @tparam ObjIDType Object identifier/reference type.
 *
 * This reuses the B-tree key and object-id type contract while substituting
 * B+ tree pages and linked-leaf iterators. The concrete BTree page/iterator
 * aliases are deliberately replaced because their invariants differ.
 */
template <typename KeyType, typename ObjIDType>
struct BPlusTreeTraits : BTreeTraits<KeyType, ObjIDType>
{
    using key_type = KeyType;
    using object_id_type = ObjIDType;
    using value_type = BPlusTreeValue<KeyType, ObjIDType>;
    using Node = BPlusTreePage<value_type>;
    using NodePtr = Node*;
    using ForwardIterator = BPlusTreeIterator<value_type, false>;
    using BackwardIterator = std::reverse_iterator<ForwardIterator>;
    using ConstIterator = BPlusTreeIterator<value_type, true>;
    using ConstBackwardIterator = std::reverse_iterator<ConstIterator>;
    using SizeType = std::size_t;

    /** @brief Lexicographic ordering by key, then by object identifier. */
    struct Compare
    {
        bool operator()(const value_type& left, const value_type& right) const
        {
            if (std::less<KeyType>{}(left.key, right.key))
                return true;
            if (std::less<KeyType>{}(right.key, left.key))
                return false;
            return std::less<ObjIDType>{}(left.ObjID, right.ObjID);
        }
    };
};

/**
 * @brief B+ tree page. Internal pages contain separators and child pointers;
 *        leaf pages contain full values and are linked in sorted order.
 * @tparam Entry Stored leaf value type.
 */
template <typename Entry>
struct BPlusTreePage
{
    using Delim = Entry;
    bool leaf = true;
    BPlusTreePage* parent = nullptr;
    BPlusTreePage* prev = nullptr;
    BPlusTreePage* next = nullptr;
    std::vector<Entry> entries;
    std::vector<Entry> separators;
    std::vector<BPlusTreePage*> children;

    explicit BPlusTreePage(bool isLeaf = true) : leaf(isLeaf) {}
};

/**
 * @brief Generic B+ tree with linked leaves and key/object-reference values.
 * @tparam Traits Traits providing key, object-id, comparator and iterator types.
 * @tparam Order Maximum number of keys per leaf/internal page before splitting.
 *
 * All records are stored in leaves. Internal pages only contain separator
 * values, each equal to the smallest value in the child immediately to its
 * right. Leaf pages are connected through prev/next pointers, providing
 * efficient sequential and range traversal.
 *
 * The tree uses shared locking for searches/iteration creation and exclusive
 * locking for structural mutations. Iterators are invalidated by structural
 * modifications and must not race with writers.
 *
 * @note This class reuses BTreeTraits' type contract and comparison convention,
 *       but does not derive from the concrete BTree class. The existing BTree
 *       owns CBTreePage pages and BTreeIterator navigation state; inheriting
 *       those concrete algorithms would violate B+ tree leaf-only storage.
 */
template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
class BPlusTreeBase : public GeneralContainer<Traits, Mixins...>
{
    static_assert(Order >= 3, "B+ tree order must be at least three");

public:
    using MySelf = BPlusTreeBase<Traits, Order, Mixins...>;
    using key_type = typename Traits::key_type;
    using object_id_type = typename Traits::object_id_type;
    using value_type = typename Traits::value_type;
    using Node = typename Traits::Node;
    using NodePtr = typename Traits::NodePtr;
    using ForwardIterator = typename Traits::ForwardIterator;
    using BackwardIterator = typename Traits::BackwardIterator;
    using ConstIterator = typename Traits::ConstIterator;
    using ConstBackwardIterator = typename Traits::ConstBackwardIterator;
    using Compare = typename Traits::Compare;

private:
    mutable std::shared_mutex m_Mutex;
    Node* m_Root = new Node(true);
    Node* m_FirstLeaf = m_Root;
    Node* m_LastLeaf = m_Root;
    std::size_t m_NumEntries = 0;
    std::size_t m_Height = 1;
    bool m_Unique = true;
    std::size_t m_Order = Order;

    static constexpr std::size_t min_leaf_entries(std::size_t order) noexcept { return (order + 1) / 2; }

    static constexpr std::size_t min_internal_children(std::size_t order) noexcept { return (order + 2) / 2; }

    static bool key_equal(const key_type& left, const key_type& right)
    {
        return !std::less<key_type>{}(left, right) && !std::less<key_type>{}(right, left);
    }

    static const value_type& minimum_value(const Node* page);
    static void destroy_page(Node* page) noexcept;

    Node* find_leaf(const value_type& value) const;
    Node* find_leaf_by_key(const key_type& key) const;
    static std::size_t lower_bound_value(const Node* leaf, const value_type& value);

    static void refresh_separators(Node* page);
    static void refresh_to_root(Node* page);

    void update_height_unlocked() noexcept;
    void insert_parent(Node* left, const value_type& separator, Node* right);
    void split_leaf(Node* leaf);
    void split_internal(Node* page);
    bool insert_unlocked(const key_type& key, const object_id_type& objectId, std::uint64_t useCounter);
    void remove_child(Node* parent, std::size_t childIndex);
    void collapse_root();
    void rebalance_internal(Node* page);
    void rebalance_leaf(Node* leaf);
    bool remove_unlocked(const key_type& key, const object_id_type& objectId);
    void swap_state_unlocked(MySelf& other) noexcept;

    static void write_entries(std::ostream& os, const Node* leaf);

public:
    /**
     * @brief Constructs an empty B+ tree.
     * @param order Maximum number of values/separators per page (minimum 3).
     * @param unique If true, each key can occur at most once; otherwise distinct
     *               object references may share a key.
     */
    explicit BPlusTreeBase(std::size_t order = Order, bool unique = true) : m_Unique(unique), m_Order(static_cast<std::size_t>(order))
    {
        if (order < 3)
            throw std::invalid_argument("B+ tree order must be at least three");
    }

    BPlusTreeBase(const MySelf&) = delete;
    MySelf& operator=(const MySelf&) = delete;

    /** @brief Destroys all pages and their leaf values. */
    ~BPlusTreeBase() { destroy_page(m_Root); }

    /** @brief Inserts a key/object-reference pair. */
    bool Insert(const key_type& key, const object_id_type& objectId)
    {
        std::unique_lock lock(m_Mutex);
        return insert_unlocked(key, objectId, 0);
    }

    /** @brief Lowercase alias for Insert(). */
    bool insert(const key_type& key, const object_id_type& objectId)
    {
        return Insert(key, objectId);
    }

    /** @brief Removes an exact key/object-reference pair and rebalances pages. */
    bool Remove(const key_type& key, const object_id_type& objectId)
    {
        std::unique_lock lock(m_Mutex);
        return remove_unlocked(key, objectId);
    }

    /** @brief Lowercase alias for Remove(). */
    bool remove(const key_type& key, const object_id_type& objectId)
    {
        return Remove(key, objectId);
    }

    /** @brief Implement ContainerCore */
    void push_back(const value_type& value, Ref ref) override { Insert(value.key, static_cast<object_id_type>(ref)); }

    /** @brief Finds the first object reference associated with a key. */
    std::optional<object_id_type> Search(const key_type& key) const;

    /** @brief Finds an exact key/object pair and optionally returns its counter. */
    bool Search(const key_type& key, const object_id_type& objectId, std::uint64_t* useCounter = nullptr) const;

    /** @brief Returns all values in the inclusive key interval [low, high]. */
    std::vector<value_type> Range(const key_type& low, const key_type& high) const;

    /** @brief Returns the number of leaf values. */
    std::size_t size() const;

    /** @brief Tests whether the tree has no values. */
    bool empty() const;

    /** @brief Returns the number of page levels. */
    std::size_t height() const;

    /** @brief Returns the configured page order. */
    std::size_t GetOrder() const;

    /** @brief Returns whether duplicate keys are rejected. */
    bool unique() const;

    /** @brief Removes all values and restores a single empty leaf root. */
    void clear();

    /** @brief Returns an iterator to the smallest key/object pair. */
    ForwardIterator begin();

    /** @brief Returns the past-the-end iterator. */
    ForwardIterator end();

    /** @brief Returns a const iterator to the smallest value. */
    ForwardIterator begin() const override;

    /** @brief Returns a const past-the-end iterator. */
    ForwardIterator end() const override;

    /** @brief Returns a reverse iterator to the greatest value. */
    BackwardIterator rbegin() { return BackwardIterator(end()); }

    /** @brief Returns the reverse past-the-beginning iterator. */
    BackwardIterator rend() { return BackwardIterator(begin()); }

    /** @brief Returns a const reverse iterator to the greatest value. */
    BackwardIterator rbegin() const { return BackwardIterator(end()); }

    /** @brief Returns a const reverse past-the-beginning iterator. */
    BackwardIterator rend() const { return BackwardIterator(begin()); }

    /** @brief Prints values in sorted order. */
    void Print(std::ostream& os) const;

    /** @brief Serializes the tree in sorted leaf traversal order. */
    static std::ostream& write(std::ostream& os, const MySelf& tree);

    /** @brief Deserializes transactionally by rebuilding a temporary B+ tree. */
    static std::istream& read(std::istream& is, MySelf& tree);

    /** @brief Writes the persistent B+ tree representation. */
    friend std::ostream& operator<<(std::ostream& os, const MySelf& tree) { return write(os, tree); }

    /** @brief Reads the persistent B+ tree representation. */
    friend std::istream& operator>>(std::istream& is, MySelf& tree) { return read(is, tree); }

private:
    ForwardIterator end_unlocked() const { return ForwardIterator(nullptr, m_LastLeaf, 0, this); }
};

/** @brief B+ tree specialization using the inherited BTreeTraits contract. */
template <typename KeyType, typename ObjIDType = long, std::size_t Order = DEFAULT_BTREE_ORDER>
using BPlusTree = BPlusTreeBase<BPlusTreeTraits<KeyType, ObjIDType>, Order, Callable, Applicable, Searchable, ReverseCallable>;

// implementations
template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
auto BPlusTreeBase<Traits, Order, Mixins...>::minimum_value(const Node* page) -> const typename BPlusTreeBase<Traits, Order, Mixins...>::value_type&
{
    while (!page->leaf)
        page = page->children.front();
    return page->entries.front();
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::destroy_page(Node* page) noexcept
{
    if (!page)
        return;
    for (Node* child : page->children)
        destroy_page(child);
    delete page;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
auto BPlusTreeBase<Traits, Order, Mixins...>::find_leaf(const value_type& value) const -> Node*
{
    Node* page = m_Root;
    while (!page->leaf)
    {
        const auto it = std::upper_bound(page->separators.begin(), page->separators.end(), value,
            [](const value_type& target, const value_type& separator)
            {
                return Compare{}(target, separator);
            });
        page = page->children[static_cast<std::size_t>(it - page->separators.begin())];
    }
    return page;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
auto BPlusTreeBase<Traits, Order, Mixins...>::find_leaf_by_key(const key_type& key) const -> Node*
{
    Node* page = m_Root;
    while (!page->leaf)
    {
        std::size_t index = 0;
        while (index < page->separators.size() &&
            std::less<key_type>{}(page->separators[index].key, key))
            ++index;
        page = page->children[index];
    }
    return page;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
std::size_t BPlusTreeBase<Traits, Order, Mixins...>::lower_bound_value(const Node* leaf, const value_type& value)
{
    return static_cast<std::size_t>(std::lower_bound(
        leaf->entries.begin(), leaf->entries.end(), value, Compare{}) - leaf->entries.begin());
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::refresh_separators(Node* page)
{
    if (!page || page->leaf)
        return;
    page->separators.clear();
    page->separators.reserve(page->children.size() - 1);
    for (std::size_t i = 1; i < page->children.size(); ++i)
        page->separators.push_back(minimum_value(page->children[i]));
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::refresh_to_root(Node* page)
{
    while (page)
    {
        refresh_separators(page);
        page = page->parent;
    }
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::update_height_unlocked() noexcept
{
    m_Height = 1;
    for (Node* page = m_Root; page && !page->leaf; page = page->children.front())
        ++m_Height;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::insert_parent(Node* left, const value_type& separator, Node* right)
{
    Node* parent = left->parent;
    if (!parent)
    {
        Node* root = new Node(false);
        root->separators.push_back(separator);
        root->children.push_back(left);
        root->children.push_back(right);
        left->parent = root;
        right->parent = root;
        m_Root = root;
        return;
    }

    const auto child = std::find(parent->children.begin(), parent->children.end(), left);
    if (child == parent->children.end())
        throw std::logic_error("B+ tree parent/child relationship is inconsistent");
    const std::size_t index = static_cast<std::size_t>(child - parent->children.begin());
    parent->separators.insert(parent->separators.begin() + static_cast<std::ptrdiff_t>(index), separator);
    parent->children.insert(parent->children.begin() + static_cast<std::ptrdiff_t>(index + 1), right);
    right->parent = parent;

    if (parent->separators.size() > m_Order)
        split_internal(parent);
    else
        refresh_to_root(parent);
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::split_leaf(Node* leaf)
{
    Node* right = new Node(true);
    const std::size_t middle = leaf->entries.size() / 2;
    right->entries.assign(
        std::make_move_iterator(leaf->entries.begin() + static_cast<std::ptrdiff_t>(middle)),
        std::make_move_iterator(leaf->entries.end()));
    leaf->entries.erase(leaf->entries.begin() + static_cast<std::ptrdiff_t>(middle), leaf->entries.end());

    right->next = leaf->next;
    right->prev = leaf;
    if (leaf->next)
        leaf->next->prev = right;
    else
        m_LastLeaf = right;
    leaf->next = right;
    right->parent = leaf->parent;

    insert_parent(leaf, right->entries.front(), right);
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::split_internal(Node* page)
{
    Node* right = new Node(false);
    const std::size_t middle = page->separators.size() / 2;
    const value_type promoted = page->separators[middle];

    right->separators.assign(
        page->separators.begin() + static_cast<std::ptrdiff_t>(middle + 1),
        page->separators.end());
    right->children.assign(
        page->children.begin() + static_cast<std::ptrdiff_t>(middle + 1),
        page->children.end());
    page->separators.erase(
        page->separators.begin() + static_cast<std::ptrdiff_t>(middle), page->separators.end());
    page->children.erase(
        page->children.begin() + static_cast<std::ptrdiff_t>(middle + 1), page->children.end());
    for (Node* child : right->children)
        child->parent = right;
    right->parent = page->parent;
    insert_parent(page, promoted, right);
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
bool BPlusTreeBase<Traits, Order, Mixins...>::insert_unlocked(const key_type& key, const object_id_type& objectId, std::uint64_t useCounter)
{
    value_type value{ key, objectId, useCounter };
    if (m_Unique)
    {
        Node* page = find_leaf_by_key(key);
        for (; page; page = page->next)
        {
            for (const value_type& current : page->entries)
            {
                if (key_equal(current.key, key))
                    return false;
                if (std::less<key_type>{}(key, current.key))
                    break;
            }
            if (!page->entries.empty() && std::less<key_type>{}(key, page->entries.back().key))
                break;
        }
    }

    Node* leaf = find_leaf(value);
    const std::size_t index = lower_bound_value(leaf, value);
    if (index < leaf->entries.size() && !Compare{}(value, leaf->entries[index]) &&
        !Compare{}(leaf->entries[index], value))
        return false;

    leaf->entries.insert(leaf->entries.begin() + static_cast<std::ptrdiff_t>(index), value);
    ++m_NumEntries;
    if (leaf->entries.size() > m_Order)
        split_leaf(leaf);
    else
        refresh_to_root(leaf->parent);
    update_height_unlocked();
    return true;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::remove_child(Node* parent, std::size_t childIndex)
{
    parent->children.erase(parent->children.begin() + static_cast<std::ptrdiff_t>(childIndex));
    if (!parent->separators.empty())
    {
        const std::size_t separatorIndex = childIndex == 0 ? 0 : childIndex - 1;
        parent->separators.erase(parent->separators.begin() + static_cast<std::ptrdiff_t>(separatorIndex));
    }
    refresh_separators(parent);
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::collapse_root()
{
    if (!m_Root->leaf && m_Root->children.size() == 1)
    {
        Node* oldRoot = m_Root;
        m_Root = oldRoot->children.front();
        m_Root->parent = nullptr;
        oldRoot->children.clear();
        delete oldRoot;
    }
    else if (!m_Root->leaf && m_Root->children.empty())
    {
        delete m_Root;
        m_Root = new Node(true);
        m_FirstLeaf = m_LastLeaf = m_Root;
    }
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::rebalance_internal(Node* page)
{
    if (page == m_Root)
    {
        collapse_root();
        return;
    }

    Node* parent = page->parent;
    const std::size_t pageIndex = static_cast<std::size_t>(
        std::find(parent->children.begin(), parent->children.end(), page) - parent->children.begin());
    Node* left = pageIndex > 0 ? parent->children[pageIndex - 1] : nullptr;
    Node* right = pageIndex + 1 < parent->children.size() ? parent->children[pageIndex + 1] : nullptr;
    const std::size_t minimum = min_internal_children(m_Order);

    if (left && left->children.size() > minimum)
    {
        Node* borrowed = left->children.back();
        left->children.pop_back();
        page->children.insert(page->children.begin(), borrowed);
        borrowed->parent = page;
        refresh_separators(left);
        refresh_separators(page);
        refresh_to_root(parent);
        return;
    }
    if (right && right->children.size() > minimum)
    {
        Node* borrowed = right->children.front();
        right->children.erase(right->children.begin());
        page->children.push_back(borrowed);
        borrowed->parent = page;
        refresh_separators(right);
        refresh_separators(page);
        refresh_to_root(parent);
        return;
    }

    if (left)
    {
        for (Node* child : page->children)
        {
            left->children.push_back(child);
            child->parent = left;
        }
        page->children.clear();
        remove_child(parent, pageIndex);
        delete page;
        refresh_separators(left);
    }
    else if (right)
    {
        for (Node* child : right->children)
        {
            page->children.push_back(child);
            child->parent = page;
        }
        right->children.clear();
        remove_child(parent, pageIndex + 1);
        delete right;
        refresh_separators(page);
    }
    refresh_separators(parent);
    rebalance_internal(parent);
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::rebalance_leaf(Node* leaf)
{
    if (leaf == m_Root)
        return;
    Node* parent = leaf->parent;
    const std::size_t leafIndex = static_cast<std::size_t>(
        std::find(parent->children.begin(), parent->children.end(), leaf) - parent->children.begin());
    Node* left = leafIndex > 0 ? parent->children[leafIndex - 1] : nullptr;
    Node* right = leafIndex + 1 < parent->children.size() ? parent->children[leafIndex + 1] : nullptr;
    const std::size_t minimum = min_leaf_entries(m_Order);

    if (left && left->entries.size() > minimum)
    {
        leaf->entries.insert(leaf->entries.begin(), std::move(left->entries.back()));
        left->entries.pop_back();
        refresh_to_root(parent);
        return;
    }
    if (right && right->entries.size() > minimum)
    {
        leaf->entries.push_back(std::move(right->entries.front()));
        right->entries.erase(right->entries.begin());
        refresh_to_root(parent);
        return;
    }

    if (left)
    {
        left->entries.insert(left->entries.end(),
            std::make_move_iterator(leaf->entries.begin()), std::make_move_iterator(leaf->entries.end()));
        left->next = leaf->next;
        if (leaf->next)
            leaf->next->prev = left;
        else
            m_LastLeaf = left;
        leaf->entries.clear();
        remove_child(parent, leafIndex);
        delete leaf;
    }
    else if (right)
    {
        leaf->entries.insert(leaf->entries.end(),
            std::make_move_iterator(right->entries.begin()), std::make_move_iterator(right->entries.end()));
        leaf->next = right->next;
        if (right->next)
            right->next->prev = leaf;
        else
            m_LastLeaf = leaf;
        right->entries.clear();
        remove_child(parent, leafIndex + 1);
        delete right;
    }
    refresh_separators(parent);
    rebalance_internal(parent);
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
bool BPlusTreeBase<Traits, Order, Mixins...>::remove_unlocked(const key_type& key, const object_id_type& objectId)
{
    const value_type value{ key, objectId, 0 };
    Node* leaf = find_leaf(value);
    const std::size_t index = lower_bound_value(leaf, value);
    if (index >= leaf->entries.size() || Compare{}(value, leaf->entries[index]) ||
        Compare{}(leaf->entries[index], value))
        return false;

    leaf->entries.erase(leaf->entries.begin() + static_cast<std::ptrdiff_t>(index));
    --m_NumEntries;
    if (leaf == m_Root)
    {
        if (leaf->entries.empty())
            m_FirstLeaf = m_LastLeaf = leaf;
        return true;
    }

    if (leaf->entries.size() < min_leaf_entries(m_Order))
        rebalance_leaf(leaf);
    else
        refresh_to_root(leaf->parent);
    update_height_unlocked();
    return true;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::swap_state_unlocked(MySelf& other) noexcept
{
    std::swap(m_Root, other.m_Root);
    std::swap(m_FirstLeaf, other.m_FirstLeaf);
    std::swap(m_LastLeaf, other.m_LastLeaf);
    std::swap(m_NumEntries, other.m_NumEntries);
    std::swap(m_Height, other.m_Height);
    std::swap(m_Unique, other.m_Unique);
    std::swap(m_Order, other.m_Order);
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::write_entries(std::ostream& os, const Node* leaf)
{
    for (; leaf; leaf = leaf->next)
        for (const value_type& value : leaf->entries)
            os << value << '\n';
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
auto BPlusTreeBase<Traits, Order, Mixins...>::Search(const key_type& key) const -> std::optional<object_id_type>
{
    std::shared_lock lock(m_Mutex);
    Node* leaf = find_leaf_by_key(key);
    for (; leaf; leaf = leaf->next)
    {
        for (const value_type& value : leaf->entries)
        {
            if (key_equal(value.key, key))
                return value.ObjID;
            if (std::less<key_type>{}(key, value.key))
                return std::nullopt;
        }
        if (!leaf->entries.empty() && std::less<key_type>{}(key, leaf->entries.back().key))
            return std::nullopt;
    }
    return std::nullopt;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
bool BPlusTreeBase<Traits, Order, Mixins...>::Search(const key_type& key, const object_id_type& objectId, std::uint64_t* useCounter) const
{
    std::shared_lock lock(m_Mutex);
    const value_type target{ key, objectId, 0 };
    Node* leaf = find_leaf(target);
    const std::size_t index = lower_bound_value(leaf, target);
    if (index >= leaf->entries.size() || Compare{}(target, leaf->entries[index]) ||
        Compare{}(leaf->entries[index], target))
        return false;
    if (useCounter)
        *useCounter = leaf->entries[index].UseCounter;
    return true;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
auto BPlusTreeBase<Traits, Order, Mixins...>::Range(const key_type& low, const key_type& high) const -> std::vector<value_type>
{
    if (std::less<key_type>{}(high, low))
        throw std::invalid_argument("B+ tree range has high < low");
    std::shared_lock lock(m_Mutex);
    std::vector<value_type> result;
    Node* leaf = find_leaf_by_key(low);
    for (; leaf; leaf = leaf->next)
    {
        for (const value_type& value : leaf->entries)
        {
            if (std::less<key_type>{}(value.key, low))
                continue;
            if (std::less<key_type>{}(high, value.key))
                return result;
            result.push_back(value);
        }
    }
    return result;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
std::size_t BPlusTreeBase<Traits, Order, Mixins...>::size() const
{
    std::shared_lock lock(m_Mutex);
    return m_NumEntries;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
bool BPlusTreeBase<Traits, Order, Mixins...>::empty() const
{
    std::shared_lock lock(m_Mutex);
    return m_NumEntries == 0;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
std::size_t BPlusTreeBase<Traits, Order, Mixins...>::height() const
{
    std::shared_lock lock(m_Mutex);
    return m_Height;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
std::size_t BPlusTreeBase<Traits, Order, Mixins...>::GetOrder() const
{
    std::shared_lock lock(m_Mutex);
    return m_Order;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
bool BPlusTreeBase<Traits, Order, Mixins...>::unique() const
{
    std::shared_lock lock(m_Mutex);
    return m_Unique;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::clear()
{
    std::unique_lock lock(m_Mutex);
    destroy_page(m_Root);
    m_Root = new Node(true);
    m_FirstLeaf = m_LastLeaf = m_Root;
    m_NumEntries = 0;
    m_Height = 1;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
auto BPlusTreeBase<Traits, Order, Mixins...>::begin() -> ForwardIterator
{
    std::shared_lock lock(m_Mutex);
    if (m_NumEntries == 0)
        return end_unlocked();
    return ForwardIterator(m_FirstLeaf, m_LastLeaf, 0, this);
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
auto BPlusTreeBase<Traits, Order, Mixins...>::end() -> ForwardIterator
{
    std::shared_lock lock(m_Mutex);
    return end_unlocked();
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
auto BPlusTreeBase<Traits, Order, Mixins...>::begin() const -> ForwardIterator
{
    std::shared_lock lock(m_Mutex);
    if (m_NumEntries == 0)
        return ForwardIterator(nullptr, m_LastLeaf, 0, this);
    return ForwardIterator(m_FirstLeaf, m_LastLeaf, 0, this);
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
auto BPlusTreeBase<Traits, Order, Mixins...>::end() const -> ForwardIterator
{
    std::shared_lock lock(m_Mutex);
    return ForwardIterator(nullptr, m_LastLeaf, 0, this);
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
void BPlusTreeBase<Traits, Order, Mixins...>::Print(std::ostream& os) const
{
    std::shared_lock lock(m_Mutex);
    os << '[';
    bool first = true;
    for (Node* leaf = m_FirstLeaf; leaf; leaf = leaf->next)
    {
        for (const value_type& value : leaf->entries)
        {
            if (!first)
                os << ", ";
            os << '(' << value.key << ',' << value.ObjID << ')';
            first = false;
        }
    }
    os << ']';
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
std::ostream& BPlusTreeBase<Traits, Order, Mixins...>::write(std::ostream& os, const MySelf& tree)
{
    std::shared_lock lock(tree.m_Mutex);
    os << "BPTREE 1 " << tree.m_Order << ' '
        << (tree.m_Unique ? 1 : 0) << ' ' << tree.m_NumEntries << '\n';
    write_entries(os, tree.m_FirstLeaf);
    return os;
}

template <typename Traits, std::size_t Order, template <typename> typename... Mixins>
std::istream& BPlusTreeBase<Traits, Order, Mixins...>::read(std::istream& is, MySelf& tree)
{
    std::string magic;
    int version = 0;
    std::size_t order = Order;
    int uniqueFlag = 1;
    std::size_t count = 0;
    if (!(is >> magic >> version >> order >> uniqueFlag >> count))
        return is;
    if (magic != "BPTREE" || version != 1 || order < 3 ||
        (uniqueFlag != 0 && uniqueFlag != 1))
    {
        is.setstate(std::ios::failbit);
        return is;
    }

    MySelf temporary(order, uniqueFlag != 0);
    for (std::size_t i = 0; i < count; ++i)
    {
        value_type value;
        if (!(is >> value))
            return is;
        if (!temporary.insert_unlocked(value.key, value.ObjID, value.UseCounter))
        {
            is.setstate(std::ios::failbit);
            return is;
        }
    }

    std::scoped_lock lock(tree.m_Mutex, temporary.m_Mutex);
    tree.swap_state_unlocked(temporary);
    return is;
}

#endif // BPLUS_TREE_H