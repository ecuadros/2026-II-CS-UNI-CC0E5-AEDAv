#ifndef RTREE_H
#define RTREE_H

#include <algorithm>
#include <cmath>
#include <array>
#include <cstddef>
#include <fstream>
#include <ios>
#include <iterator>
#include <limits>
#include <istream>
#include <mutex>
#include <memory>
#include <ostream>
#include <shared_mutex>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "GeneralContainer.h"
#include "mixins.h"
/**
 * @brief Axis-aligned bounding box in an arbitrary number of dimensions.
 * @tparam Dimensions Number of spatial dimensions.
 */
template <std::size_t Dimensions>
struct RTreeBox
{
    static_assert(Dimensions > 0);
    std::array<double, Dimensions> min{};
    std::array<double, Dimensions> max{};

    /** @brief Tests whether every minimum coordinate is <= its maximum. */
    friend std::ostream& operator<<(std::ostream& os, const RTreeBox& box)
    {
        for (std::size_t i = 0; i < Dimensions; ++i)
            os << box.min[i] << ' ' << box.max[i] << ' ';
        return os;
    }

    friend std::istream& operator>>(std::istream& is, RTreeBox& box)
    {
        for (std::size_t i = 0; i < Dimensions; ++i)
            is >> box.min[i] >> box.max[i];
        return is;
    }

    bool valid() const noexcept
    {
        for (std::size_t i = 0; i < Dimensions; ++i)
            if (!std::isfinite(min[i]) || !std::isfinite(max[i]) || min[i] > max[i])
                return false;
        return true;
    }

    /** @brief Returns true when this box intersects another box, including borders. */
    bool intersects(const RTreeBox& other) const noexcept
    {
        for (std::size_t i = 0; i < Dimensions; ++i)
            if (max[i] < other.min[i] || other.max[i] < min[i])
                return false;
        return true;
    }

    /** @brief Returns true when this box contains another box. */
    bool contains(const RTreeBox& other) const noexcept
    {
        for (std::size_t i = 0; i < Dimensions; ++i)
            if (min[i] > other.min[i] || max[i] < other.max[i])
                return false;
        return true;
    }
};

/**
 * @brief Default adapter for geometries exposing public min/max coordinates.
 * @tparam Geometry Geometry value type.
 * @tparam Dimensions Number of dimensions.
 *
 * Specialize this adapter when a geometry uses another representation. The
 * adapter must provide static bounds(const Geometry&) -> RTreeBox<Dimensions>.
 */
template <typename Geometry, std::size_t Dimensions>
struct DefaultRTreeGeometryAdapter
{
    using Box = RTreeBox<Dimensions>;

    static Box bounds(const Geometry& geometry)
    {
        Box box;
        for (std::size_t i = 0; i < Dimensions; ++i)
        {
            box.min[i] = static_cast<double>(geometry.min[i]);
            box.max[i] = static_cast<double>(geometry.max[i]);
        }
        if (!box.valid())
            throw std::invalid_argument("RTree geometry has an invalid bounding box");
        return box;
    }
};

template <std::size_t Dimensions>
struct DefaultRTreeGeometryAdapter<RTreeBox<Dimensions>, Dimensions>
{
    using Box = RTreeBox<Dimensions>;
    static Box bounds(const Box& geometry)
    {
        if (!geometry.valid())
            throw std::invalid_argument("RTreeBox is invalid");
        return geometry;
    }
};


template <typename T>
struct RTreeCoreNode
{
    using Delim = char;

    const T* value = nullptr;
    Ref ref{};

    RTreeCoreNode() = default;

    RTreeCoreNode(const T* value, Ref ref = {})
        : value(value), ref(ref) {
    }

    const T& getValue() const { return *value; }
    Ref getRef() const { return ref; }

    friend std::ostream& operator<<(std::ostream& os, const RTreeCoreNode& node)
    {
        return os << node.getValue();
    }

    friend std::istream& operator>>(std::istream& is, RTreeCoreNode& node)
    {
        // La lectura directa de un nodo proxy no está soportada.
        return is;
    }
};

template <typename T>
class RTreeForwardIterator
{
public:
    using Node = RTreeCoreNode<T>;
    using Storage = std::vector<Node>;

    using iterator_category = std::forward_iterator_tag;
    using value_type = Node;
    using difference_type = std::ptrdiff_t;
    using pointer = const Node*;
    using reference = const Node&;

private:
    std::shared_ptr<const Storage> m_Storage;
    std::size_t m_Index = 0;

public:
    RTreeForwardIterator() = default;

    RTreeForwardIterator(
        std::shared_ptr<const Storage> storage,
        std::size_t index)
        : m_Storage(std::move(storage)), m_Index(index) {
    }

    reference operator*() const { return (*m_Storage)[m_Index]; }
    pointer operator->() const { return &(*m_Storage)[m_Index]; }

    RTreeForwardIterator& operator++()
    {
        ++m_Index;
        return *this;
    }

    RTreeForwardIterator operator++(int)
    {
        auto copy = *this;
        ++(*this);
        return copy;
    }

    friend bool operator==(
        const RTreeForwardIterator& lhs,
        const RTreeForwardIterator& rhs)
    {
        return lhs.m_Storage == rhs.m_Storage &&
            lhs.m_Index == rhs.m_Index;
    }

    friend bool operator!=(
        const RTreeForwardIterator& lhs,
        const RTreeForwardIterator& rhs)
    {
        return !(lhs == rhs);
    }
};

template <typename Geometry, std::size_t Dimensions, typename GeometryAdapter = DefaultRTreeGeometryAdapter<Geometry, Dimensions>>
struct RTreeTraits
{
    using geometry_type = Geometry;
    using value_type = Geometry;
    using box_type = RTreeBox<Dimensions>;
    using GeometryAdapterType = GeometryAdapter;

    using Node = RTreeCoreNode<Geometry>;
    using ForwardIterator = RTreeForwardIterator<Geometry>;

    static constexpr std::size_t dimensions = Dimensions;
};

/**
 * @brief Generic R-tree storing geometry objects in leaf entries.
 * @tparam Traits RTreeTraits describing geometry, dimensions and bounds adapter.
 * @tparam MaxEntries Maximum entries/children in a node before splitting.
 * @tparam MinEntries Minimum entries/children maintained by a split.
 *
 * Internal nodes own child nodes through raw pointers. Leaf nodes own Entry
 * objects, and each Entry stores the original geometry value as well as its
 * minimum bounding rectangle. Insertion uses subtree selection by minimum
 * volume enlargement and a linear split heuristic (widest center axis, median
 * partition). This implementation intentionally does not reduce geometries
 * to integer IDs.
 *
 * Queries use shared locking and insertion/clear use exclusive locking.
 * Pointers returned by search_intersects() refer to internal geometry values
 * and are invalidated by clear(), destruction, or future erase support.
 */
template <typename Traits, std::size_t MaxEntries = 8, std::size_t MinEntries = MaxEntries / 2, template <typename> typename... Mixins>
class RTreeBase : public GeneralContainer<Traits, Mixins...>
{
    static_assert(MaxEntries >= 4, "R-tree nodes need at least four entries");
    static_assert(MinEntries >= 2 && MinEntries <= MaxEntries / 2, "R-tree MinEntries must be >= 2 and <= MaxEntries / 2");

public:
    using MySelf = RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>;
    using geometry_type = typename Traits::geometry_type;
    using Box = typename Traits::box_type;
    using GeometryAdapter = typename Traits::GeometryAdapterType;
    static constexpr std::size_t Dimensions = Traits::dimensions;

    struct Entry
    {
        geometry_type geometry;
        Box bounds;
        Ref ref{};
    };

    struct Node
    {
        bool leaf = true;
        bool has_bounds = false;
        Box bounds{};
        Node* parent = nullptr;
        std::vector<Node*> children;
        std::vector<Entry*> entries;

        explicit Node(bool isLeaf = true) : leaf(isLeaf)
        {
            if (leaf)
                entries.reserve(MaxEntries + 1);
            else
                children.reserve(MaxEntries + 2);
        }
    };

private:
    mutable std::shared_mutex m_Mutex;
    Node* m_Root = new Node(true);
    std::size_t m_Size = 0;
    std::size_t m_Height = 1;

    mutable std::mutex m_CacheMutex;
    mutable std::shared_ptr<typename Traits::ForwardIterator::Storage> m_IteratorCache;

    static void collect_iterator_nodes(const Node* node, typename Traits::ForwardIterator::Storage& result);
    auto iterator_snapshot() const -> std::shared_ptr<const typename Traits::ForwardIterator::Storage>;

    static double volume(const Box& box) noexcept;
    static Box unite(const Box& left, const Box& right) noexcept;
    static double enlargement(const Box& current, const Box& added) noexcept { return volume(unite(current, added)) - volume(current); }
    static double center(const Box& box, std::size_t axis) noexcept { return (box.min[axis] + box.max[axis]) * 0.5; }

    static void destroy_node(Node* node) noexcept;
    static void recalculate(Node* node) noexcept;
    static Node* choose_subtree(Node* node, const Box& bounds);

    static std::size_t widest_axis(const std::vector<Box>& boxes);

    /**
     * @brief Splits an overflowing node and returns the new sibling.
     * @note The existing node becomes the left half; returned node is the right half.
     */
    static Node* split_node(Node* node);
    static Node* insert_recursive(Node* node, Entry* entry);
    static void search_recursive(const Node* node, const Box& query, std::vector<const geometry_type*>& result);
    static std::size_t calculate_height(const Node* node) noexcept;
    void swap_state_unlocked(MySelf& other) noexcept;
    static void write_entries(std::ostream& os, const Node* node);
    static bool same_box(const Box& left, const Box& right) noexcept;
    static bool validate_node(const Node* node, const Node* parent, bool root);

    struct VisualBox
    {
        Box bounds;
        int kind = 0; // 0 = page MBR, 1 = indexed geometry MBR
    };

    static void collect_boxes(const Node* node, std::vector<VisualBox>& boxes);

public:
    using Core = GeneralContainer<Traits, Mixins...>;
    using CoreValue = typename Traits::value_type;
    using CoreIterator = typename Traits::ForwardIterator;


    /** @brief Constructs an empty R-tree. */
    RTreeBase() = default;
    RTreeBase(const MySelf&) = delete;
    MySelf& operator=(const MySelf&) = delete;

    /** @brief Releases every node and stored geometry. */
    ~RTreeBase()
    {
        destroy_node(m_Root);
        m_Root = nullptr;
    }

    /** @brief Lowercase alias for Insert(). */
    void push_back(const CoreValue& value, Ref ref) override { Insert(value, ref); }

    /** @brief Returns an iterator. */
    CoreIterator begin() const override;

    /** @brief Returns an iterator. */
    CoreIterator end() const override;

    /**
     * @brief Inserts a geometry by value and indexes its adapter-provided bounds.
     * @param geometry Geometry to store in the leaf level.
     * @return True when insertion succeeds.
     */
    bool Insert(const geometry_type& geometry);

    /**
     * @brief Inserts a geometry by value and indexes its adapter-provided bounds.
     * @param geometry Geometry to store in the leaf level.
     * @param ref Reference.
     * @return True when insertion succeeds.
     */
    bool Insert(const geometry_type& geometry, Ref ref);

    /** @brief Lowercase alias for Insert(). */
    bool insert(const geometry_type& geometry) { return Insert(geometry); }


    /**
     * @brief Returns geometries whose indexed bounds intersect the query box.
     * @param query Query axis-aligned bounding box.
     * @return Pointers to stored geometries; no geometry copies are made.
     */
    std::vector<const geometry_type*> search_intersects(const Box& query) const;

    /** @brief Checks parent links, occupancy and exact subtree MBR invariants. */
    bool Validate() const;

    /** @brief Returns the number of indexed geometries. */
    std::size_t size() const;

    /** @brief Returns the number of levels, with an empty tree having height one. */
    std::size_t height() const;

    /** @brief Tests whether the tree contains no geometries. */
    bool empty() const;

    /** @brief Deletes all geometries and restores an empty leaf root. */
    void clear();

    /**
     * @brief Exports R-tree node MBRs and indexed geometry MBRs as VTK hexahedra.
     * @param filename Destination .vtk file.
     * @return True when the file is written successfully.
     * @note This generic exporter visualizes bounding boxes, not the exact
     *       surface mesh of an arbitrary Geometry type. Exact geometry export
     *       requires a geometry-specific VTK adapter.
     */
    bool WriteVTK(const char* filename) const;

    /** @brief Writes geometries in leaf traversal order with a versioned header. */
    static std::ostream& write(std::ostream& os, const MySelf& tree);

    /**
     * @brief Deserializes geometries transactionally and rebuilds the index.
     * @note Geometry must support stream extraction and insertion.
     */
    static std::istream& read(std::istream& is, MySelf& tree);

    /** @brief Writes the persistent R-tree format to a stream. */
    friend std::ostream& operator<<(std::ostream& os, const MySelf& tree) { return write(os, tree); }

    /** @brief Reads the persistent R-tree format from a stream. */
    friend std::istream& operator>>(std::istream& is, MySelf& tree) { return read(is, tree); }
};

/** @brief Conventional R-tree alias with configurable geometry adapter and node capacity. */
template <typename Geometry,
    std::size_t Dimensions,
    typename GeometryAdapter = DefaultRTreeGeometryAdapter<Geometry, Dimensions>,
    std::size_t MaxEntries = 8,
    std::size_t MinEntries = MaxEntries / 2>
using RTree = RTreeBase<RTreeTraits<Geometry, Dimensions, GeometryAdapter>, MaxEntries, MinEntries, Callable, Applicable, Searchable>;

// implementations

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
auto RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::collect_iterator_nodes(const Node* node, typename Traits::ForwardIterator::Storage& result) -> void
{
    if (!node)
        return;

    if (node->leaf)
    {
        for (const Entry* entry : node->entries)
            result.emplace_back(&entry->geometry, entry->ref);
    }
    else
    {
        for (const Node* child : node->children)
            collect_iterator_nodes(child, result);
    }
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
auto RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::iterator_snapshot() const-> std::shared_ptr<const typename Traits::ForwardIterator::Storage>
{
    std::shared_lock treeLock(m_Mutex);
    std::lock_guard cacheLock(m_CacheMutex);

    if (!m_IteratorCache)
    {
        m_IteratorCache =
            std::make_shared<typename Traits::ForwardIterator::Storage>();

        m_IteratorCache->reserve(m_Size);
        collect_iterator_nodes(m_Root, *m_IteratorCache);
    }

    return m_IteratorCache;
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
auto RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::begin() const-> CoreIterator
{
    auto storage = iterator_snapshot();
    return CoreIterator(storage, 0);
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
auto RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::end() const-> CoreIterator
{
    auto storage = iterator_snapshot();
    return CoreIterator(storage, storage->size());
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
bool RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::Insert(const geometry_type& geometry)
{
    return Insert(geometry, Ref{});
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
bool RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::Insert(const geometry_type& geometry, Ref ref)
{
    Box bounds = GeometryAdapter::bounds(geometry);

    if (!bounds.valid())
        throw std::invalid_argument("RTree geometry adapter returned invalid bounds");

    std::unique_lock lock(m_Mutex);

    Entry* entry = new Entry{ geometry, bounds, ref };

    try
    {
        Node* sibling = insert_recursive(m_Root, entry);

        if (sibling)
        {
            Node* newRoot = new Node(false);
            newRoot->children.push_back(m_Root);
            newRoot->children.push_back(sibling);

            m_Root->parent = newRoot;
            sibling->parent = newRoot;
            m_Root = newRoot;

            recalculate(m_Root);
        }

        ++m_Size;
        m_Height = calculate_height(m_Root);

        {
            std::lock_guard cacheLock(m_CacheMutex);
            m_IteratorCache.reset();
        }

        return true;
    }
    catch (...)
    {
        throw;
    }
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
auto RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::search_intersects(const Box& query) const -> std::vector<const geometry_type*>
{
    if (!query.valid())
        throw std::invalid_argument("RTree query box is invalid");
    std::shared_lock lock(m_Mutex);
    std::vector<const geometry_type*> result;
    if (m_Root)
        search_recursive(m_Root, query, result);
    return result;
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
bool RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::Validate() const
{
    std::shared_lock lock(m_Mutex);
    return validate_node(m_Root, nullptr, true);
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
std::size_t RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::size() const
{
    std::shared_lock lock(m_Mutex);
    return m_Size;
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
std::size_t RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::height() const
{
    std::shared_lock lock(m_Mutex);
    return m_Height;
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
bool RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::empty() const
{
    std::shared_lock lock(m_Mutex);
    return m_Size == 0;
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
void RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::clear()
{
    std::unique_lock lock(m_Mutex);

    Node* newRoot = new Node(true);

    destroy_node(m_Root);
    m_Root = newRoot;

    m_Size = 0;
    m_Height = 1;

    {
        std::lock_guard cacheLock(m_CacheMutex);
        m_IteratorCache.reset();
    }
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
bool RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::WriteVTK(const char* filename) const
{
    static_assert(Dimensions == 3, "RTree::WriteVTK currently exports 3D boxes only");
    std::shared_lock lock(m_Mutex);
    std::ofstream os(filename);
    if (!os)
        return false;

    std::vector<VisualBox> boxes;
    collect_boxes(m_Root, boxes);
    const std::size_t numberOfCells = boxes.size();
    os << "# vtk DataFile Version 3.0\nR-tree bounds\nASCII\nDATASET UNSTRUCTURED_GRID\n";
    os << "POINTS " << numberOfCells * 8 << " double\n";
    for (const VisualBox& visual : boxes)
    {
        const Box& box = visual.bounds;
        for (unsigned int corner = 0; corner < 8; ++corner)
        {
            os << ((corner & 1U) ? box.max[0] : box.min[0]) << ' '
                << ((corner & 2U) ? box.max[1] : box.min[1]) << ' '
                << ((corner & 4U) ? box.max[2] : box.min[2]) << '\n';
        }
    }
    os << "CELLS " << numberOfCells << ' ' << numberOfCells * 9 << '\n';
    for (std::size_t i = 0; i < numberOfCells; ++i)
    {
        const std::size_t base = i * 8;
        os << "8 " << base << ' ' << base + 1 << ' ' << base + 3 << ' ' << base + 2
            << ' ' << base + 4 << ' ' << base + 5 << ' ' << base + 7 << ' ' << base + 6 << '\n';
    }
    os << "CELL_TYPES " << numberOfCells << '\n';
    for (std::size_t i = 0; i < numberOfCells; ++i)
        os << "12\n"; // VTK_HEXAHEDRON
    os << "CELL_DATA " << numberOfCells << "\nSCALARS box_kind int 1\nLOOKUP_TABLE default\n";
    for (const VisualBox& visual : boxes)
        os << visual.kind << '\n';
    return static_cast<bool>(os);
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
std::ostream& RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::write(std::ostream& os, const MySelf& tree)
{
    std::shared_lock lock(tree.m_Mutex);
    os << "RTREE 1 " << Dimensions << ' ' << tree.m_Size << '\n';
    write_entries(os, tree.m_Root);
    return os;
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
std::istream& RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::read(std::istream& is, MySelf& tree)
{
    std::string magic;
    int version = 0;
    std::size_t dimensions = 0;
    std::size_t count = 0;
    if (!(is >> magic >> version >> dimensions >> count))
        return is;
    if (magic != "RTREE" || version != 1 || dimensions != Dimensions)
    {
        is.setstate(std::ios::failbit);
        return is;
    }

    MySelf temporary;
    for (std::size_t i = 0; i < count; ++i)
    {
        geometry_type geometry{};
        if (!(is >> geometry))
            return is;
        temporary.Insert(geometry);
    }
    std::scoped_lock lock(tree.m_Mutex, temporary.m_Mutex);
    tree.swap_state_unlocked(temporary);
    return is;
}

// private impl

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
double RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::volume(const Box& box) noexcept
{
    double result = 1.0;
    for (std::size_t i = 0; i < Dimensions; ++i)
        result *= std::max(0.0, box.max[i] - box.min[i]);
    return result;
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
auto RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::unite(const Box& left, const Box& right) noexcept -> Box
{
    Box result;
    for (std::size_t i = 0; i < Dimensions; ++i)
    {
        result.min[i] = std::min(left.min[i], right.min[i]);
        result.max[i] = std::max(left.max[i], right.max[i]);
    }
    return result;
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
void RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::destroy_node(Node* node) noexcept
{
    if (!node)
        return;
    for (Node* child : node->children)
        destroy_node(child);
    for (Entry* entry : node->entries)
        delete entry;
    delete node;
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
void RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::recalculate(Node* node) noexcept
{
    node->has_bounds = false;
    if (node->leaf)
    {
        for (Entry* entry : node->entries)
        {
            if (!node->has_bounds)
            {
                node->bounds = entry->bounds;
                node->has_bounds = true;
            }
            else
                node->bounds = unite(node->bounds, entry->bounds);
        }
    }
    else
    {
        for (Node* child : node->children)
        {
            if (!child->has_bounds)
                continue;
            if (!node->has_bounds)
            {
                node->bounds = child->bounds;
                node->has_bounds = true;
            }
            else
                node->bounds = unite(node->bounds, child->bounds);
        }
    }
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
auto RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::choose_subtree(Node* node, const Box& bounds) -> Node*
{
    std::size_t bestIndex = 0;
    double bestEnlargement = std::numeric_limits<double>::max();
    double bestVolume = std::numeric_limits<double>::max();
    for (std::size_t i = 0; i < node->children.size(); ++i)
    {
        const Node* child = node->children[i];
        const double added = enlargement(child->bounds, bounds);
        const double current = volume(child->bounds);
        if (added < bestEnlargement ||
            (added == bestEnlargement && current < bestVolume))
        {
            bestIndex = i;
            bestEnlargement = added;
            bestVolume = current;
        }
    }
    return node->children[bestIndex];
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
std::size_t RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::widest_axis(const std::vector<Box>& boxes)
{
    std::size_t bestAxis = 0;
    double bestSpread = -1.0;
    for (std::size_t axis = 0; axis < Dimensions; ++axis)
    {
        double low = std::numeric_limits<double>::max();
        double high = std::numeric_limits<double>::lowest();
        for (const Box& box : boxes)
        {
            const double value = center(box, axis);
            low = std::min(low, value);
            high = std::max(high, value);
        }
        if (high - low > bestSpread)
        {
            bestSpread = high - low;
            bestAxis = axis;
        }
    }
    return bestAxis;
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
auto RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::split_node(Node* node) -> Node*
{
    Node* sibling = new Node(node->leaf);
    try
    {
        if (node->leaf)
        {
            std::vector<Box> boxes;
            boxes.reserve(node->entries.size());
            for (Entry* entry : node->entries)
                boxes.push_back(entry->bounds);
            const std::size_t axis = widest_axis(boxes);
            std::sort(node->entries.begin(), node->entries.end(),
                [axis](const Entry* left, const Entry* right)
                {
                    return center(left->bounds, axis) < center(right->bounds, axis);
                });
            const std::size_t middle = node->entries.size() / 2;
            sibling->entries.assign(node->entries.begin() + static_cast<std::ptrdiff_t>(middle), node->entries.end());
            node->entries.erase(node->entries.begin() + static_cast<std::ptrdiff_t>(middle), node->entries.end());
        }
        else
        {
            std::vector<Box> boxes;
            boxes.reserve(node->children.size());
            for (Node* child : node->children)
                boxes.push_back(child->bounds);
            const std::size_t axis = widest_axis(boxes);
            std::sort(node->children.begin(), node->children.end(),
                [axis](const Node* left, const Node* right)
                {
                    return center(left->bounds, axis) < center(right->bounds, axis);
                });
            const std::size_t middle = node->children.size() / 2;
            sibling->children.assign(node->children.begin() + static_cast<std::ptrdiff_t>(middle), node->children.end());
            node->children.erase(node->children.begin() + static_cast<std::ptrdiff_t>(middle), node->children.end());
            for (Node* child : sibling->children)
                child->parent = sibling;
        }
        sibling->parent = node->parent;
        recalculate(node);
        recalculate(sibling);
        return sibling;
    }
    catch (...)
    {
        // Pointers remain owned by node if assignment did not complete.
        // If some pointers were transferred, restore them before releasing sibling.
        if (node->leaf)
        {
            for (Entry* entry : sibling->entries)
                node->entries.push_back(entry);
            sibling->entries.clear();
        }
        else
        {
            for (Node* child : sibling->children)
            {
                child->parent = node;
                node->children.push_back(child);
            }
            sibling->children.clear();
        }
        delete sibling;
        recalculate(node);
        throw;
    }
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
auto RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::insert_recursive(Node* node, Entry* entry) -> Node*
{
    if (node->leaf)
        node->entries.push_back(entry);
    else
    {
        Node* child = choose_subtree(node, entry->bounds);
        Node* sibling = insert_recursive(child, entry);
        if (sibling)
        {
            sibling->parent = node;
            node->children.push_back(sibling);
        }
    }
    recalculate(node);
    const std::size_t count = node->leaf ? node->entries.size() : node->children.size();
    return count > MaxEntries ? split_node(node) : nullptr;
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
void RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::search_recursive(const Node* node, const Box& query, std::vector<const geometry_type*>& result)
{
    if (!node->has_bounds || !node->bounds.intersects(query))
        return;
    if (node->leaf)
    {
        for (const Entry* entry : node->entries)
            if (entry->bounds.intersects(query))
                result.push_back(&entry->geometry);
        return;
    }
    for (const Node* child : node->children)
        search_recursive(child, query, result);
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
std::size_t RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::calculate_height(const Node* node) noexcept
{
    if (!node || node->leaf)
        return node ? 1 : 0;
    return 1 + calculate_height(node->children.front());
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
void RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::swap_state_unlocked(MySelf& other) noexcept
{
    std::swap(m_Root, other.m_Root);
    std::swap(m_Size, other.m_Size);
    std::swap(m_Height, other.m_Height);
    if (m_Root)
        m_Root->parent = nullptr;
    if (other.m_Root)
        other.m_Root->parent = nullptr;

    {
        std::lock_guard cacheLock(m_CacheMutex);
        m_IteratorCache.reset();
    }

    {
        std::lock_guard cacheLock(other.m_CacheMutex);
        other.m_IteratorCache.reset();
    }
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
void RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::write_entries(std::ostream& os, const Node* node)
{
    if (node->leaf)
    {
        for (const Entry* entry : node->entries)
            os << entry->geometry << '\n';
        return;
    }
    for (const Node* child : node->children)
        write_entries(os, child);
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
bool RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::same_box(const Box& left, const Box& right) noexcept
{
    for (std::size_t i = 0; i < Dimensions; ++i)
        if (left.min[i] != right.min[i] || left.max[i] != right.max[i])
            return false;
    return true;
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
bool RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::validate_node(const Node* node, const Node* parent, bool root)
{
    if (!node || node->parent != parent)
        return false;
    if (node->leaf)
    {
        if (!node->children.empty() || (!root && node->entries.size() < MinEntries) ||
            node->entries.size() > MaxEntries)
            return false;
    }
    else
    {
        if (!node->entries.empty() || node->children.size() < (root ? 2U : MinEntries) ||
            node->children.size() > MaxEntries)
            return false;
        for (const Node* child : node->children)
            if (!validate_node(child, node, false))
                return false;
    }
    Node copy = *node;
    recalculate(&copy);
    return copy.has_bounds == node->has_bounds &&
        (!copy.has_bounds || same_box(copy.bounds, node->bounds));
}

template <typename Traits, std::size_t MaxEntries, std::size_t MinEntries, template <typename> typename... Mixins>
void RTreeBase<Traits, MaxEntries, MinEntries, Mixins...>::collect_boxes(const Node* node, std::vector<VisualBox>& boxes)
{
    if (!node)
        return;
    if (node->has_bounds)
        boxes.push_back({ node->bounds, 0 });
    if (node->leaf)
    {
        for (const Entry* entry : node->entries)
            boxes.push_back({ entry->bounds, 1 });
    }
    else
    {
        for (const Node* child : node->children)
            collect_boxes(child, boxes);
    }
}
#endif // RTREE_H
