#ifndef BTREE_H
#define BTREE_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <iostream>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

#include "GeneralNode.h"
#include "GeneralIterator.h"
#include "CBTreePage.h"
#include "GeneralContainer.h"
#include "mixins.h"

/**
 * @brief Bidirectional iterator over the entries stored in a B-tree.
 * @tparam keyType Type of the key stored by the tree.
 * @tparam ObjIDType Type of the object identifier associated with a key.
 * @tparam IsConst Whether the iterator provides read-only access.
 *
 * The iterator stores the root page, current page, and entry index. This lets
 * it navigate the page hierarchy without maintaining an auxiliary traversal
 * stack. An iterator is invalidated by structural modifications to its tree.
 */
template <typename keyType, typename ObjIDType, bool IsConst>
class BTreeIterator : public GeneralIterator<
	BTreeIterator<keyType, ObjIDType, IsConst>,
	std::conditional_t<IsConst,
	const BTreeNode<keyType, ObjIDType>,
	BTreeNode<keyType, ObjIDType>>>
{
public:
	using MySelf = BTreeIterator<keyType, ObjIDType, IsConst>;
	using Node = BTreeNode<keyType, ObjIDType>;
	using value_type = Node;
	using NodeRef = std::conditional_t<IsConst, const Node, Node>;
	using Parent = GeneralIterator<MySelf, NodeRef>;
	using iterator_category = std::bidirectional_iterator_tag;
	using BTPage = CBTreePage<keyType, ObjIDType>;
	using PagePointer = std::conditional_t<IsConst, const BTPage*, BTPage*>;
	using pointer = NodeRef*;
	using reference = NodeRef&;

	template <typename, typename, bool>
	friend class BTreeIterator;
	template <typename, typename>
	friend class BTree;
	template <typename, template <typename> typename...>
	friend class BaseBTree;

public:
	/** @brief Constructs a singular iterator. */
	BTreeIterator() : Parent(nullptr) {}

	/**
	 * @brief Converts a mutable iterator to a const iterator.
	 * @tparam OtherConst Enables this constructor only for a const target.
	 * @param other Mutable iterator to copy.
	 */
	template <bool OtherConst = IsConst, typename = std::enable_if_t<OtherConst>>
	BTreeIterator(const BTreeIterator<keyType, ObjIDType, false>& other);

	/** @brief Returns the entry referenced by the iterator. */
	reference operator*() const { return *this->m_ptr; }

	/** @brief Returns a pointer to the entry referenced by the iterator. */
	pointer operator->() const noexcept { return this->m_ptr; }

	/** @brief Advances the iterator to the next entry in in-order traversal. */
	MySelf& operator++();

	/** @brief Returns the current iterator and advances this iterator. */
	MySelf operator++(int);

	/** @brief Moves the iterator to the previous entry in in-order traversal. */
	MySelf& operator--();

	/** @brief Returns the current iterator and moves this iterator backwards. */
	MySelf operator--(int);

	/**
	 * @brief Compares two iterators, including mutable/const combinations.
	 * @tparam OtherConst Constness of the compared iterator.
	 * @param other Iterator to compare with.
	 * @return True when both iterators identify the same tree position.
	 */
	template <bool OtherConst>
	bool operator==(const BTreeIterator<keyType, ObjIDType, OtherConst>& other) const noexcept;

	/**
	 * @brief Tests whether two iterators identify different positions.
	 * @tparam OtherConst Constness of the compared iterator.
	 * @param other Iterator to compare with.
	 * @return True when the iterators are not equal.
	 */
	template <bool OtherConst>
	bool operator!=(const BTreeIterator<keyType, ObjIDType, OtherConst>& other) const noexcept;

private:
	/**
	 * @brief Constructs an iterator at a specific page and entry.
	 * @param root Root page of the owning tree.
	 * @param page Page containing the current entry, or null for end.
	 * @param index Index of the current entry within the page.
	 */
	BTreeIterator(PagePointer root, PagePointer page, std::size_t index = 0) noexcept;

	/** @brief Finds the leftmost page in a subtree. */
	static PagePointer leftmost(PagePointer page) noexcept;

	/** @brief Finds the rightmost page in a subtree. */
	static PagePointer rightmost(PagePointer page) noexcept;

	/** @brief Updates the page, index, and base-iterator pointer together. */
	void set_position(PagePointer page, std::size_t index) noexcept;

private:
	PagePointer m_Root = nullptr;
	PagePointer m_Page = nullptr;
	std::size_t m_Index = 0;
};

/**
 * @brief Type and comparison traits used by the B-tree container.
 * @tparam keyType Type of the key stored by the tree.
 * @tparam ObjIDType Type of the object identifier stored with each key.
 */
template <typename keyType, typename ObjIDType>
struct BTreeTraits
{
	using key_type = keyType;
	using object_id_type = ObjIDType;
	using value_type = tagObjectInfo<keyType, ObjIDType>;
	using Node = BTreeNode<keyType, ObjIDType>;
	using NodePtr = Node*;
	using ForwardIterator = BTreeIterator<keyType, ObjIDType, false>;
	using BackwardIterator = std::reverse_iterator<ForwardIterator>;
	using ConstIterator = BTreeIterator<keyType, ObjIDType, true>;
	using ConstBackwardIterator = std::reverse_iterator<ConstIterator>;
	using SizeType = std::size_t;

	/** @brief Strict ordering of entries by key and then object identifier. */
	struct Compare
	{
		/**
		 * @brief Compares two entries lexicographically.
		 * @param left Left entry.
		 * @param right Right entry.
		 * @return True when @p left precedes @p right.
		 */
		bool operator()(const value_type& left, const value_type& right) const;
	};
};

/** @brief Convenience alias for the standard mixin-enabled B-tree container. */
template <typename Traits>
using BTreeContainer = BaseBTree<Traits,
	Callable,
	Applicable,
	Searchable,
	ReverseCallable,
	Printable,
	Readable>;

/**
 * @brief Generic B-tree container using the supplied traits and mixins.
 * @tparam Traits Traits defining keys, values, nodes, and iterators.
 * @tparam Mixins Container mixins inherited through GeneralContainer.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseBTree : public GeneralContainer<Traits, Mixins...>
{
public:
	using MySelf = BaseBTree<Traits, Mixins...>;
	using Parent = GeneralContainer<Traits, Mixins...>;
	using typename Parent::value_type;
	using typename Parent::Node;
	using typename Parent::NodePtr;
	using typename Parent::ForwardIterator;
	using BackwardIterator = typename Traits::BackwardIterator;
	using ConstIterator = typename Traits::ConstIterator;
	using ConstBackwardIterator = typename Traits::ConstBackwardIterator;
	using Compare = typename Traits::Compare;

	using key_type = typename Traits::key_type;
	using object_id_type = typename Traits::object_id_type;
	using ObjectInfo = value_type;
	using BTPage = CBTreePage<key_type, object_id_type>;

	using lpfnForEach2 = typename BTPage::lpfnForEach2;
	using lpfnForEach3 = typename BTPage::lpfnForEach3;
	using lpfnFirstThat2 = typename BTPage::lpfnFirstThat2;
	using lpfnFirstThat3 = typename BTPage::lpfnFirstThat3;

	/** @brief Makes the generic Searchable overloads visible. */
	using Parent::FirstThat;

protected:
	using Parent::m_mutex;
	BTPage m_Root;
	int m_Order = DEFAULT_BTREE_ORDER;
	int m_Height = 1;
	std::size_t m_NumKeys = 0;
	bool m_Unique = true;

public:
	/**
	 * @brief Constructs an empty B-tree.
	 * @param order Maximum number of keys in an ordinary page.
	 * @param unique When true, duplicate keys are rejected.
	 */
	explicit BaseBTree(int order = DEFAULT_BTREE_ORDER, bool unique = true);

	/** @brief Constructs a deep copy of another B-tree. */
	BaseBTree(const BaseBTree& other);

	/** @brief Transfers the contents of another B-tree. */
	BaseBTree(BaseBTree&& other);

	/** @brief Destroys the tree and its owned pages. */
	~BaseBTree() override = default;

	/**
	 * @brief Inserts a key/object-identifier pair.
	 * @param key Key to insert.
	 * @param objectId Object identifier associated with the key.
	 * @return True if insertion succeeds; false for a duplicate or failed insertion.
	 */
	bool Insert(const key_type& key, const object_id_type& objectId);

	/**
	 * @brief Removes a specific key/object-identifier pair.
	 * @param key Key to remove.
	 * @param objectId Object identifier associated with the key.
	 * @return True if the pair was found and removed.
	 */
	bool Remove(const key_type& key, const object_id_type& objectId);

	/**
	 * @brief Finds an object identifier associated with a key.
	 * @param key Key to search for.
	 * @return The found object identifier, or std::nullopt when absent.
	 */
	std::optional<object_id_type> Search(const key_type& key);

	/**
	 * @brief Finds an object identifier associated with a key.
	 * @param key Key to search for.
	 * @param objectId Receives the matching object identifier.
	 * @return True when the key exists.
	 */
	bool Search(const key_type& key, object_id_type& objectId);

	/** @brief Lowercase alias for Insert(). */
	bool insert(const key_type& key, const object_id_type& objectId)
	{
		return Insert(key, objectId);
	}

	/** @brief Lowercase alias for Remove(). */
	bool remove(const key_type& key, const object_id_type& objectId)
	{
		return Remove(key, objectId);
	}

	/** @brief Lowercase alias for Search(). */
	std::optional<object_id_type> search(const key_type& key)
	{
		return Search(key);
	}

	/** @brief Returns the number of stored entries. */
	std::size_t size() const;

	/** @brief Tests whether the tree contains no entries. */
	bool empty() const override;

	/** @brief Returns the current number of page levels. */
	int height() const;

	/** @brief Returns the configured ordinary-page key capacity. */
	int GetOrder() const;

	/** @brief Lowercase alias for GetOrder(). */
	int get_order() const { return GetOrder(); }

	/** @brief Returns whether duplicate keys are rejected. */
	bool unique() const;

	/** @brief Removes every entry and restores the empty-tree height. */
	void clear() override;

	/** @brief Inserts a value supplied through the GeneralContainer interface. */
	void push_back(const value_type& value, Ref) override;

	/** @brief Prints the tree using the page formatter. */
	void Print(std::ostream& os) const;

	/** @brief Visits every entry with a two-argument callback. */
	void ForEach(lpfnForEach2 function, void* extra1);

	/** @brief Visits every entry with a three-argument callback. */
	void ForEach(lpfnForEach3 function, void* extra1, void* extra2);

	/** @brief Returns the first entry accepted by a two-argument predicate. */
	ObjectInfo* FirstThat(lpfnFirstThat2 function, void* extra1);

	/** @brief Returns the first entry accepted by a three-argument predicate. */
	ObjectInfo* FirstThat(lpfnFirstThat3 function, void* extra1, void* extra2);

	/** @brief Returns an iterator to the first entry. */
	ForwardIterator begin() const override;

	/** @brief Returns the past-the-end iterator. */
	ForwardIterator end() const override;

	/** @brief Returns a reverse iterator to the last entry. */
	BackwardIterator rbegin() const;

	/** @brief Returns the reverse past-the-beginning iterator. */
	BackwardIterator rend() const;

	/** @brief Returns a const iterator to the first entry. */
	ConstIterator cbegin() const;

	/** @brief Returns a const past-the-end iterator. */
	ConstIterator cend() const;

	/** @brief Replaces this tree with a deep copy of another tree. */
	BaseBTree& operator=(const BaseBTree& other);

	/** @brief Replaces this tree by transferring another tree's contents. */
	BaseBTree& operator=(BaseBTree&& other);

	/** @brief Prints a human-readable representation to standard output. */
	void visualize() const;

	/**
	 * @brief Serializes a B-tree to a stream.
	 * @param os Destination stream.
	 * @param tree Tree to serialize.
	 * @return The destination stream.
	 */
	static std::ostream& write(std::ostream& os, const BaseBTree& tree);

	/**
	 * @brief Deserializes a B-tree from a stream.
	 * @param is Source stream.
	 * @param tree Tree to replace after successful deserialization.
	 * @return The source stream.
	 */
	static std::istream& read(std::istream& is, BaseBTree& tree);

	/** @brief Stream insertion operator for B-tree serialization. */
	friend std::ostream& operator<<(std::ostream& os, const BaseBTree& tree)
	{
		return write(os, tree);
	}

	/** @brief Stream extraction operator for B-tree deserialization. */
	friend std::istream& operator>>(std::istream& is, BaseBTree& tree)
	{
		return read(is, tree);
	}

protected:
	/**
	 * @brief Inserts an entry while the caller already holds the tree mutex.
	 * @param key Entry key.
	 * @param objectId Associated object identifier.
	 * @param useCounter Initial usage counter restored from serialized data.
	 * @return True when insertion succeeds.
	 */
	bool insert_unlocked(const key_type& key, const object_id_type& objectId, uint64_t useCounter = 0);

	/**
	 * @brief Removes an entry while the caller already holds the tree mutex.
	 * @param key Entry key.
	 * @param objectId Associated object identifier.
	 * @return True when removal succeeds.
	 */
	bool remove_unlocked(const key_type& key, const object_id_type& objectId);

	/** @brief Recomputes the cached height from the root page. */
	void update_height_unlocked() noexcept;

	/** @brief Computes the height of a page subtree. */
	static int page_height(const BTPage& page) noexcept;

private:
	/** @brief Creates the end iterator while the caller already holds the mutex. */
	ForwardIterator end_unlocked() const;

	/** @brief Writes all entries in in-order traversal, including use counters. */
	static void write_entries_unlocked(std::ostream& os, const BTPage& page);
};

/**
 * @brief Conventional B-tree specialization with the library's standard mixins.
 * @tparam keyType Type of the key stored by the tree.
 * @tparam ObjIDType Type of the object identifier (defaults to long).
 */
template <typename keyType, typename ObjIDType = long>
class BTree : public BTreeContainer<BTreeTraits<keyType, ObjIDType>>
{
public:
	using MySelf = BTree<keyType, ObjIDType>;
	using Traits = BTreeTraits<keyType, ObjIDType>;
	using Parent = BTreeContainer<Traits>;
	using BTPage = CBTreePage<keyType, ObjIDType>;
	using ObjectInfo = tagObjectInfo<keyType, ObjIDType>;
	using typename Parent::value_type;
	using typename Parent::Node;
	using typename Parent::NodePtr;
	using typename Parent::ForwardIterator;
	using typename Parent::BackwardIterator;
	using typename Parent::ConstIterator;
	using typename Parent::ConstBackwardIterator;
	using lpfnForEach2 = typename Parent::lpfnForEach2;
	using lpfnForEach3 = typename Parent::lpfnForEach3;
	using lpfnFirstThat2 = typename Parent::lpfnFirstThat2;
	using lpfnFirstThat3 = typename Parent::lpfnFirstThat3;

	using Applicable<Traits>::ApplyFunction;
	using Parent::FirstThat;
	using Searchable<Traits>::FirstThat;
	using Parent::Parent;

	/** @brief Constructs an empty B-tree using the default configuration. */
	BTree() = default;

	/** @brief Constructs a deep copy of another B-tree. */
	BTree(const BTree& other);

	/** @brief Transfers the contents of another B-tree. */
	BTree(BTree&& other);

	/** @brief Copy-assigns the base B-tree state. */
	BTree& operator=(const BTree& other);

	/** @brief Move-assigns the base B-tree state. */
	BTree& operator=(BTree&& other);

	/** @brief Serializes the tree using the base-container format. */
	friend std::ostream& operator<<(std::ostream& os, const BTree& tree)
	{
		return Parent::write(os, tree);
	}

	/** @brief Deserializes the tree using the base-container format. */
	friend std::istream& operator>>(std::istream& is, BTree& tree)
	{
		return Parent::read(is, tree);
	}
};

template <typename keyType, typename ObjIDType, bool IsConst>
template <bool OtherConst, typename>
BTreeIterator<keyType, ObjIDType, IsConst>::BTreeIterator(
	const BTreeIterator<keyType, ObjIDType, false>& other)
	: Parent(other.m_ptr),
	m_Root(other.m_Root),
	m_Page(other.m_Page),
	m_Index(other.m_Index)
{
}

template <typename keyType, typename ObjIDType, bool IsConst>
BTreeIterator<keyType, ObjIDType, IsConst>::BTreeIterator(
	PagePointer root, PagePointer page, std::size_t index) noexcept
	: Parent(page&& index < page->size() ? &page->NodeAt(index) : nullptr),
	m_Root(root),
	m_Page(page),
	m_Index(index)
{
}

template <typename keyType, typename ObjIDType, bool IsConst>
auto BTreeIterator<keyType, ObjIDType, IsConst>::leftmost(PagePointer page) noexcept
-> PagePointer
{
	while (page && page->ChildAt(0))
		page = page->ChildAt(0);
	return page;
}

template <typename keyType, typename ObjIDType, bool IsConst>
auto BTreeIterator<keyType, ObjIDType, IsConst>::rightmost(PagePointer page) noexcept
-> PagePointer
{
	while (page && page->ChildAt(page->size()))
		page = page->ChildAt(page->size());
	return page;
}

template <typename keyType, typename ObjIDType, bool IsConst>
void BTreeIterator<keyType, ObjIDType, IsConst>::set_position(
	PagePointer page, std::size_t index) noexcept
{
	m_Page = page;
	m_Index = index;
	this->m_ptr = page && index < page->size() ? &page->NodeAt(index) : nullptr;
}

template <typename keyType, typename ObjIDType, bool IsConst>
auto BTreeIterator<keyType, ObjIDType, IsConst>::operator++() -> MySelf&
{
	if (!m_Page)
		return *this;

	// the successor of key[i] is the minimum of child[i + 1], when present
	if (PagePointer child = m_Page->ChildAt(m_Index + 1))
	{
		PagePointer page = leftmost(child);
		set_position(page, 0);
		return *this;
	}

	if (m_Index + 1 < m_Page->size())
	{
		set_position(m_Page, m_Index + 1);
		return *this;
	}

	PagePointer current = m_Page;
	PagePointer parent = current->Parent();
	while (parent)
	{
		const std::size_t childIndex = parent->ChildIndex(current);
		if (childIndex < parent->size())
		{
			set_position(parent, childIndex);
			return *this;
		}
		current = parent;
		parent = current->Parent();
	}

	set_position(nullptr, 0);
	return *this;
}

template <typename keyType, typename ObjIDType, bool IsConst>
auto BTreeIterator<keyType, ObjIDType, IsConst>::operator++(int) -> MySelf
{
	MySelf copy = *this;
	++(*this);
	return copy;
}

template <typename keyType, typename ObjIDType, bool IsConst>
auto BTreeIterator<keyType, ObjIDType, IsConst>::operator--() -> MySelf&
{
	if (!m_Page)
	{
		PagePointer page = rightmost(m_Root);
		if (page && !page->empty())
			set_position(page, page->size() - 1);
		return *this;
	}

	if (PagePointer child = m_Page->ChildAt(m_Index))
	{
		PagePointer page = rightmost(child);
		if (page && !page->empty())
			set_position(page, page->size() - 1);
		return *this;
	}

	if (m_Index > 0)
	{
		set_position(m_Page, m_Index - 1);
		return *this;
	}

	PagePointer current = m_Page;
	PagePointer parent = current->Parent();
	while (parent)
	{
		const std::size_t childIndex = parent->ChildIndex(current);
		if (childIndex > 0)
		{
			set_position(parent, childIndex - 1);
			return *this;
		}
		current = parent;
		parent = current->Parent();
	}

	set_position(nullptr, 0);
	return *this;
}

template <typename keyType, typename ObjIDType, bool IsConst>
auto BTreeIterator<keyType, ObjIDType, IsConst>::operator--(int) -> MySelf
{
	MySelf copy = *this;
	--(*this);
	return copy;
}

template <typename keyType, typename ObjIDType, bool IsConst>
template <bool OtherConst>
bool BTreeIterator<keyType, ObjIDType, IsConst>::operator==(
	const BTreeIterator<keyType, ObjIDType, OtherConst>& other) const noexcept
{
	return m_Root == other.m_Root && m_Page == other.m_Page && m_Index == other.m_Index;
}

template <typename keyType, typename ObjIDType, bool IsConst>
template <bool OtherConst>
bool BTreeIterator<keyType, ObjIDType, IsConst>::operator!=(
	const BTreeIterator<keyType, ObjIDType, OtherConst>& other) const noexcept
{
	return !(*this == other);
}

template <typename keyType, typename ObjIDType>
bool BTreeTraits<keyType, ObjIDType>::Compare::operator()(
	const value_type& left, const value_type& right) const
{
	if (std::less<keyType>{}(left.key, right.key))
		return true;
	if (std::less<keyType>{}(right.key, left.key))
		return false;
	return std::less<ObjIDType>{}(left.ObjID, right.ObjID);
}

template <typename Traits, template <typename> typename... Mixins>
BaseBTree<Traits, Mixins...>::BaseBTree(int order, bool unique)
	: m_Root(order, unique, true),
	m_Order(order),
	m_Unique(unique)
{
}

template <typename Traits, template <typename> typename... Mixins>
BaseBTree<Traits, Mixins...>::BaseBTree(const BaseBTree& other)
	: Parent(),
	m_Root(DEFAULT_BTREE_ORDER, true, true)
{
	std::lock_guard lock(other.m_mutex);
	m_Root = other.m_Root;
	m_Order = other.m_Order;
	m_Height = other.m_Height;
	m_NumKeys = other.m_NumKeys;
	m_Unique = other.m_Unique;
}

template <typename Traits, template <typename> typename... Mixins>
BaseBTree<Traits, Mixins...>::BaseBTree(BaseBTree&& other)
	: Parent(),
	m_Root(DEFAULT_BTREE_ORDER, true, true)
{
	std::lock_guard lock(other.m_mutex);
	m_Root = std::move(other.m_Root);
	m_Order = other.m_Order;
	m_Height = other.m_Height;
	m_NumKeys = other.m_NumKeys;
	m_Unique = other.m_Unique;
	other.m_NumKeys = 0;
	other.m_Height = 1;
}

template <typename Traits, template <typename> typename... Mixins>
bool BaseBTree<Traits, Mixins...>::Insert(
	const key_type& key, const object_id_type& objectId)
{
	std::lock_guard lock(m_mutex);
	return insert_unlocked(key, objectId);
}

template <typename Traits, template <typename> typename... Mixins>
bool BaseBTree<Traits, Mixins...>::Remove(
	const key_type& key, const object_id_type& objectId)
{
	std::lock_guard lock(m_mutex);
	return remove_unlocked(key, objectId);
}

template <typename Traits, template <typename> typename... Mixins>
std::optional<typename BaseBTree<Traits, Mixins...>::object_id_type>
BaseBTree<Traits, Mixins...>::Search(const key_type& key)
{
	std::lock_guard lock(m_mutex);
	object_id_type objectId{};
	if (!m_Root.Search(key, objectId))
		return std::nullopt;
	return objectId;
}

template <typename Traits, template <typename> typename... Mixins>
bool BaseBTree<Traits, Mixins...>::Search(
	const key_type& key, object_id_type& objectId)
{
	std::lock_guard lock(m_mutex);
	return m_Root.Search(key, objectId);
}

template <typename Traits, template <typename> typename... Mixins>
std::size_t BaseBTree<Traits, Mixins...>::size() const
{
	std::lock_guard lock(m_mutex);
	return m_NumKeys;
}

template <typename Traits, template <typename> typename... Mixins>
bool BaseBTree<Traits, Mixins...>::empty() const
{
	std::lock_guard lock(m_mutex);
	return m_NumKeys == 0;
}

template <typename Traits, template <typename> typename... Mixins>
int BaseBTree<Traits, Mixins...>::height() const
{
	std::lock_guard lock(m_mutex);
	return m_Height;
}

template <typename Traits, template <typename> typename... Mixins>
int BaseBTree<Traits, Mixins...>::GetOrder() const
{
	std::lock_guard lock(m_mutex);
	return m_Order;
}

template <typename Traits, template <typename> typename... Mixins>
bool BaseBTree<Traits, Mixins...>::unique() const
{
	std::lock_guard lock(m_mutex);
	return m_Unique;
}

template <typename Traits, template <typename> typename... Mixins>
void BaseBTree<Traits, Mixins...>::clear()
{
	std::lock_guard lock(m_mutex);
	m_Root.clear();
	m_NumKeys = 0;
	m_Height = 1;
}

template <typename Traits, template <typename> typename... Mixins>
void BaseBTree<Traits, Mixins...>::push_back(const value_type& value, Ref)
{
	Insert(value.key, value.ObjID);
}

template <typename Traits, template <typename> typename... Mixins>
void BaseBTree<Traits, Mixins...>::Print(std::ostream& os) const
{
	std::lock_guard lock(m_mutex);
	m_Root.Print(os);
}

template <typename Traits, template <typename> typename... Mixins>
void BaseBTree<Traits, Mixins...>::ForEach(lpfnForEach2 function, void* extra1)
{
	std::lock_guard lock(m_mutex);
	m_Root.ForEach(function, 0, extra1);
}

template <typename Traits, template <typename> typename... Mixins>
void BaseBTree<Traits, Mixins...>::ForEach(
	lpfnForEach3 function, void* extra1, void* extra2)
{
	std::lock_guard lock(m_mutex);
	m_Root.ForEach(function, 0, extra1, extra2);
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseBTree<Traits, Mixins...>::FirstThat(
	lpfnFirstThat2 function, void* extra1) -> ObjectInfo*
{
	std::lock_guard lock(m_mutex);
	return m_Root.FirstThat(function, 0, extra1);
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseBTree<Traits, Mixins...>::FirstThat(
	lpfnFirstThat3 function, void* extra1, void* extra2) -> ObjectInfo*
{
	std::lock_guard lock(m_mutex);
	return m_Root.FirstThat(function, 0, extra1, extra2);
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseBTree<Traits, Mixins...>::begin() const -> ForwardIterator
{
	std::lock_guard lock(m_mutex);
	if (m_Root.empty())
		return end_unlocked();

	BTPage* page = const_cast<BTPage*>(&m_Root);
	while (page->ChildAt(0))
		page = page->ChildAt(0);
	return ForwardIterator(const_cast<BTPage*>(&m_Root), page, 0);
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseBTree<Traits, Mixins...>::end() const -> ForwardIterator
{
	std::lock_guard lock(m_mutex);
	return end_unlocked();
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseBTree<Traits, Mixins...>::rbegin() const -> BackwardIterator
{
	return BackwardIterator(end());
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseBTree<Traits, Mixins...>::rend() const -> BackwardIterator
{
	return BackwardIterator(begin());
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseBTree<Traits, Mixins...>::cbegin() const -> ConstIterator
{
	std::lock_guard lock(m_mutex);
	if (m_Root.empty())
		return ConstIterator(&m_Root, nullptr, 0);

	const BTPage* page = &m_Root;
	while (page->ChildAt(0))
		page = page->ChildAt(0);
	return ConstIterator(&m_Root, page, 0);
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseBTree<Traits, Mixins...>::cend() const -> ConstIterator
{
	return ConstIterator(&m_Root, nullptr, 0);
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseBTree<Traits, Mixins...>::operator=(const BaseBTree& other) -> BaseBTree&
{
	if (this == &other)
		return *this;

	std::scoped_lock lock(m_mutex, other.m_mutex);
	m_Root = other.m_Root;
	m_Order = other.m_Order;
	m_Height = other.m_Height;
	m_NumKeys = other.m_NumKeys;
	m_Unique = other.m_Unique;
	return *this;
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseBTree<Traits, Mixins...>::operator=(BaseBTree&& other) -> BaseBTree&
{
	if (this == &other)
		return *this;

	std::scoped_lock lock(m_mutex, other.m_mutex);
	m_Root = std::move(other.m_Root);
	m_Order = other.m_Order;
	m_Height = other.m_Height;
	m_NumKeys = other.m_NumKeys;
	m_Unique = other.m_Unique;
	other.m_NumKeys = 0;
	other.m_Height = 1;
	return *this;
}

template <typename Traits, template <typename> typename... Mixins>
void BaseBTree<Traits, Mixins...>::visualize() const
{
	std::lock_guard lock(m_mutex);
	if (m_Root.empty())
	{
		std::cout << "(empty B-tree)\n";
		return;
	}
	std::cout << m_Root.format();
}

template <typename Traits, template <typename> typename... Mixins>
std::ostream& BaseBTree<Traits, Mixins...>::write(
	std::ostream& os, const BaseBTree& tree)
{
	std::lock_guard lock(tree.m_mutex);
	os << "BTREE 2 "
		<< tree.m_Order << ' '
		<< (tree.m_Unique ? 1 : 0) << ' '
		<< tree.m_NumKeys << '\n';
	tree.write_entries_unlocked(os, tree.m_Root);
	return os;
}

template <typename Traits, template <typename> typename... Mixins>
std::istream& BaseBTree<Traits, Mixins...>::read(
	std::istream& is, BaseBTree& tree)
{
	std::string magic;
	int version = 0;
	int order = DEFAULT_BTREE_ORDER;
	int uniqueFlag = 1;
	std::size_t count = 0;

	if (!(is >> magic >> version >> order >> uniqueFlag >> count))
		return is;

	if (magic != "BTREE" || version != 2 || order < 3 ||
		(uniqueFlag != 0 && uniqueFlag != 1))
	{
		is.setstate(std::ios::failbit);
		return is;
	}

	BaseBTree temporary(order, uniqueFlag != 0);
	for (std::size_t i = 0; i < count; ++i)
	{
		key_type key{};
		object_id_type objectId{};
		uint64_t useCounter = 0;
		if (!(is >> key >> objectId >> useCounter))
			return is;

		if (!temporary.insert_unlocked(key, objectId, useCounter))
		{
			is.setstate(std::ios::failbit);
			return is;
		}
	}

	std::scoped_lock lock(tree.m_mutex, temporary.m_mutex);
	tree.m_Root = std::move(temporary.m_Root);
	tree.m_Order = temporary.m_Order;
	tree.m_Height = temporary.m_Height;
	tree.m_NumKeys = temporary.m_NumKeys;
	tree.m_Unique = temporary.m_Unique;
	return is;
}

template <typename Traits, template <typename> typename... Mixins>
bool BaseBTree<Traits, Mixins...>::insert_unlocked(
	const key_type& key,
	const object_id_type& objectId,
	uint64_t useCounter)
{
	const bt_ErrorCode result = m_Root.Insert(key, objectId, useCounter);
	if (result == bt_duplicate)
		return false;

	if (result == bt_overflow && !m_Root.SplitRoot())
		return false;

	if (result != bt_ok && result != bt_overflow)
		return false;

	++m_NumKeys;
	update_height_unlocked();
	return true;
}

template <typename Traits, template <typename> typename... Mixins>
bool BaseBTree<Traits, Mixins...>::remove_unlocked(
	const key_type& key, const object_id_type& objectId)
{
	const bt_ErrorCode result = m_Root.Remove(key, objectId);
	if (result != bt_ok && result != bt_rootmerged)
		return false;

	if (m_NumKeys)
		--m_NumKeys;
	update_height_unlocked();
	return true;
}

template <typename Traits, template <typename> typename... Mixins>
void BaseBTree<Traits, Mixins...>::update_height_unlocked() noexcept
{
	m_Height = page_height(m_Root);
}

template <typename Traits, template <typename> typename... Mixins>
int BaseBTree<Traits, Mixins...>::page_height(const BTPage& page) noexcept
{
	if (page.IsLeaf())
		return 1;
	const BTPage* firstChild = page.ChildAt(0);
	return firstChild ? 1 + page_height(*firstChild) : 1;
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseBTree<Traits, Mixins...>::end_unlocked() const -> ForwardIterator
{
	return ForwardIterator(const_cast<BTPage*>(&m_Root), nullptr, 0);
}

template <typename Traits, template <typename> typename... Mixins>
void BaseBTree<Traits, Mixins...>::write_entries_unlocked(
	std::ostream& os, const BTPage& page)
{
	for (std::size_t i = 0; i < page.m_Keys.size(); ++i)
	{
		if (!page.m_SubPages.empty())
			write_entries_unlocked(os, *page.m_SubPages[i]);

		const ObjectInfo entry = page.entry_at(i);
		os << entry.key << ' ' << entry.ObjID << ' '
			<< entry.UseCounter << '\n';
	}

	if (!page.m_SubPages.empty())
		write_entries_unlocked(os, *page.m_SubPages.back());
}

template <typename keyType, typename ObjIDType>
BTree<keyType, ObjIDType>::BTree(const BTree& other)
	: Parent(other)
{
}

template <typename keyType, typename ObjIDType>
BTree<keyType, ObjIDType>::BTree(BTree&& other)
	: Parent(std::move(other))
{
}

template <typename keyType, typename ObjIDType>
auto BTree<keyType, ObjIDType>::operator=(const BTree& other) -> BTree&
{
	Parent::operator=(other);
	return *this;
}

template <typename keyType, typename ObjIDType>
auto BTree<keyType, ObjIDType>::operator=(BTree&& other) -> BTree&
{
	Parent::operator=(std::move(other));
	return *this;
}

#endif // BTREE_H