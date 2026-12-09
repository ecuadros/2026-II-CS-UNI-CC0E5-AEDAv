#ifndef GRAPH_H
#define GRAPH_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <functional>
#include <ios>
#include <istream>
#include <limits>
#include <mutex>
#include <optional>
#include <ostream>
#include <queue>
#include <shared_mutex>
#include <stdexcept>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include <iterator>
#include <string>

#include "GeneralContainer.h"
#include "mixins.h"

/**
 * @brief Default A* heuristic. A zero heuristic is admissible for every graph
 *        with non-negative edge weights and makes A* equivalent to Dijkstra.
 * @tparam ValueType Payload stored in each graph node.
 *
 * Specialize this class, or provide another heuristic type through
 * GraphTraits, when the payload contains spatial or domain-specific data.
 */
template <typename ValueType>
struct DefaultGraphHeuristic
{
    template <typename NodeType>
    double operator()(const NodeType&, const NodeType&) const noexcept
    {
        return 0.0;
    }
};

/**
 * @brief Default 3D position accessor used by Graph::WriteVTK().
 * @tparam ValueType Payload stored in each graph node.
 *
 * The default accessor accepts either std::array<double, 3> or an object with
 * public x, y and z members. Specialize it for any other payload layout.
 */
template <typename ValueType>
struct DefaultGraphPosition
{
    std::array<double, 3> operator()(const ValueType& value) const
    {
        if constexpr (requires { value[0]; value[1]; value[2]; })
        {
            return {
                static_cast<double>(value[0]),
                static_cast<double>(value[1]),
                static_cast<double>(value[2])
            };
        }
        else if constexpr (requires { value.x; value.y; value.z; })
        {
            return {
                static_cast<double>(value.x),
                static_cast<double>(value.y),
                static_cast<double>(value.z)
            };
        }
        else
        {
            static_assert(
                requires { value[0]; value[1]; value[2]; } ||
                requires { value.x; value.y; value.z; },
            "Graph payload must expose [0..2] or x/y/z, or provide a custom PositionAccessor");
            return {};
        }
    }
};

/**
 * @brief A graph vertex with a stable address and pointer-based adjacency.
 * @tparam ValueType Vertex payload type.
 * @tparam WeightType Edge weight type.
 *
 * Nodes are individually allocated and are never identified by array indices
 * or user-provided integer IDs. Their addresses remain stable until removal
 * or destruction of the owning graph.
 */
template <typename ValueType, typename WeightType = double>
class GraphNode
{
public:
    using Delim = char;

    const ValueType& getValue() const noexcept { return m_Value; }

    struct Edge
    {
        GraphNode* target = nullptr;
        WeightType weight{};
    };

private:
    ValueType m_Value{};
    std::vector<Edge> m_Edges;
    const void* m_Owner = nullptr;

    template <typename, template <typename> typename...>
    friend class GraphBase;

public:
    /** @brief Constructs an unowned node with the supplied payload. */
    explicit GraphNode(const ValueType& value) : m_Value(value) {}

    /**
     * @brief Returns the payload as a read-only reference.
     * @warning For concurrent access use Graph::value_of(), which copies under
     *          a shared lock; this direct reference is not independently locked.
     */
    const ValueType& value() const noexcept { return m_Value; }
};

template <typename NodeType>
class GraphForwardIterator
{
    const std::vector<NodeType*>* m_Nodes = nullptr;
    std::size_t m_Index = 0;

public:
    using iterator_category = std::forward_iterator_tag;
    using value_type = NodeType;
    using difference_type = std::ptrdiff_t;
    using pointer = const NodeType*;
    using reference = const NodeType&;

    GraphForwardIterator() = default;

    GraphForwardIterator(
        const std::vector<NodeType*>* nodes,
        std::size_t index) noexcept
        : m_Nodes(nodes), m_Index(index) {
    }

    reference operator*() const { return *m_Nodes->at(m_Index); }
    pointer operator->() const { return m_Nodes->at(m_Index); }

    GraphForwardIterator& operator++()
    {
        ++m_Index;
        return *this;
    }

    GraphForwardIterator operator++(int)
    {
        auto copy = *this;
        ++(*this);
        return copy;
    }

    bool operator==(const GraphForwardIterator& other) const noexcept
    {
        return m_Nodes == other.m_Nodes && m_Index == other.m_Index;
    }

    bool operator!=(const GraphForwardIterator& other) const noexcept
    {
        return !(*this == other);
    }
};

template <typename ValueType, typename WeightType = double,
    typename HeuristicType = DefaultGraphHeuristic<ValueType>, typename PositionAccessor = DefaultGraphPosition<ValueType>>
    struct GraphTraits
{
    using value_type = ValueType;
    using weight_type = WeightType;
    using Heuristic = HeuristicType;
    using Position = PositionAccessor;

    using Node = GraphNode<ValueType, WeightType>;
    using ForwardIterator = GraphForwardIterator<Node>;
};

/**
 * @brief Sparse directed weighted graph with pointer-identified vertices.
 * @tparam Traits GraphTraits specialization defining payload, weights,
 *         A* heuristic and VTK position access.
 *
 * The adjacency representation is a list of outgoing edges per vertex. The
 * graph owns every node allocated by insert_node() and deletes it on removal
 * or destruction. Edge weights must be finite and non-negative.
 *
 * Read-only operations use shared locking; mutations use exclusive locking.
 * Raw Node pointers remain valid across insertion, but not after their node is
 * removed. Iterators are invalidated by structural changes and must not be
 * used concurrently with mutations. Use nodes_snapshot() for a stable list of
 * pointers, while still respecting node-removal lifetime rules.
 */
template <typename Traits, template <typename> typename... Mixins>
class GraphBase : public GeneralContainer<Traits, Mixins...>
{
public:
    using Core = GeneralContainer<Traits, Mixins...>;
    using CoreIterator = typename Traits::ForwardIterator;
    using MySelf = GraphBase<Traits, Mixins...>;
    using value_type = typename Traits::value_type;
    using weight_type = typename Traits::weight_type;
    using Node = GraphNode<value_type, weight_type>;
    using NodePtr = Node*;
    using Heuristic = typename Traits::Heuristic;
    using Position = typename Traits::Position;

    struct Path
    {
        std::vector<NodePtr> nodes;
        weight_type cost{};
        bool found = false;

        explicit operator bool() const noexcept { return found; }
    };

private:
    mutable std::shared_mutex m_Mutex;
    std::vector<NodePtr> m_Nodes;
    std::size_t m_EdgeCount = 0;

    bool owns_unlocked(const Node* node) const noexcept { return node && node->m_Owner == this; }

    static bool valid_weight(const weight_type& weight);

    void swap_state_unlocked(MySelf& other) noexcept;

public:
    /** @brief Constructs an empty directed graph. */
    GraphBase() = default;
    GraphBase(const GraphBase&) = delete;
    GraphBase& operator=(const GraphBase&) = delete;

    /** @brief Deletes all vertices and their owned adjacency storage. */
    ~GraphBase() { clear(); }

    /**
     * @brief Allocates and inserts a vertex.
     * @param value Payload copied into the new vertex.
     * @return Stable pointer identifying the inserted vertex.
     */
    NodePtr insert_node(const value_type& value);

    /** @brief Returns an iterator to the first vertex. */
    CoreIterator begin() const override { return CoreIterator(&m_Nodes, 0); }

    /** @brief Returns the past-the-end vertex iterator. */
    CoreIterator end() const override { return CoreIterator(&m_Nodes, m_Nodes.size()); }

    /** @brief pushes a node */
    void push_back(const value_type& value, Ref) override { insert_node(value); }

    /** @brief Capitalized alias for insert_node(). */
    NodePtr InsertNode(const value_type& value) { return insert_node(value); }

    /**
     * @brief Inserts or replaces a directed edge source -> target.
     * @param source Source vertex owned by this graph.
     * @param target Destination vertex owned by this graph.
     * @param weight Finite, non-negative edge weight.
     * @return True when a new edge was inserted; false when an edge existed
     *         and its weight was replaced.
     * @throws std::invalid_argument for foreign/null vertices or invalid weights.
     */
    bool insert_edge(NodePtr source, NodePtr target, const weight_type& weight);

    /** @brief Capitalized alias for insert_edge(). */
    bool InsertEdge(NodePtr source, NodePtr target, const weight_type& weight) { return insert_edge(source, target, weight); }

    /** @brief Removes the directed edge source -> target, if present. */
    bool remove_edge(NodePtr source, NodePtr target);

    /** @brief Capitalized alias for remove_edge(). */
    bool RemoveEdge(NodePtr source, NodePtr target) { return remove_edge(source, target); }

    /**
     * @brief Removes a vertex and every incoming or outgoing edge incident to it.
     * @param node Vertex to remove.
     * @return True when the vertex belonged to this graph.
     * @warning All pointers to the removed vertex become invalid.
     */
    bool remove_node(NodePtr node);

    /** @brief Capitalized alias for remove_node(). */
    bool RemoveNode(NodePtr node) { return remove_node(node); }

    /** @brief Returns a copy of a node payload under a shared lock. */
    std::optional<value_type> value_of(NodePtr node) const;

    /** @brief Returns a copy of the outgoing adjacency list under a shared lock. */
    std::vector<typename Node::Edge> out_edges(NodePtr node) const;

    /** @brief Returns a vertex's outgoing degree under a shared lock. */
    std::size_t out_degree(NodePtr node) const;

    /** @brief Returns the number of vertices. */
    std::size_t node_count() const;

    /** @brief Returns the number of directed edges. */
    std::size_t edge_count() const;

    /** @brief Tests whether the graph has no vertices. */
    bool empty() const;

    /** @brief Returns a snapshot of the currently owned vertex pointers. */
    std::vector<NodePtr> nodes_snapshot() const;

    /**
     * @brief Computes a shortest path with A* using the configured default heuristic.
     * @param start Start vertex.
     * @param goal Goal vertex.
     * @return Ordered vertices from start to goal, total cost and found flag.
     * @note The default heuristic is zero, preserving optimality for arbitrary
     *       non-negative weights. A custom heuristic must be admissible for an
     *       optimal result.
     */
    Path AStar(NodePtr start, NodePtr goal) const { return AStar(start, goal, Heuristic{}); }

    /**
     * @brief Computes a shortest path with a caller-supplied A* heuristic.
     * @tparam HeuristicFunction Callable as h(const Node&, const Node&).
     */
    template <typename HeuristicFunction>
    Path AStar(NodePtr start, NodePtr goal, HeuristicFunction heuristic) const;

    /**
     * @brief Updates a vertex payload while holding the graph write lock.
     * @tparam Function Callable receiving ValueType&.
     * @return False when the node does not belong to this graph.
     */
    template <typename Function>
    bool update_node(NodePtr node, Function&& function);

    /** @brief Deletes every vertex and every edge. */
    void clear() noexcept;

    /**
     * @brief Exports vertices and directed edges as VTK legacy POLYDATA.
     * @param filename Destination .vtk file.
     * @return True when the complete file was written.
     * @note Vertex coordinates are provided by Traits::Position. This exports
     *       graph topology, not arbitrary payload fields.
     */
    bool WriteVTK(const char* filename) const;

    /** @brief Serializes the graph payloads and pointer-based edges. */
    static std::ostream& write(std::ostream& os, const MySelf& graph);

    /**
     * @brief Loads a graph transactionally; existing state is preserved on failure.
     * @note Deserialized edge endpoints are re-established as Node pointers.
     */
    static std::istream& read(std::istream& is, MySelf& graph);

    /** @brief Writes the persistent graph format to a stream. */
    friend std::ostream& operator<<(std::ostream& os, const MySelf& graph) { return write(os, graph); }

    /** @brief Reads the persistent graph format from a stream. */
    friend std::istream& operator>>(std::istream& is, MySelf& graph) { return read(is, graph); }
};

/** @brief Conventional graph specialization using GraphTraits defaults. */
template <typename ValueType, typename WeightType = double, typename HeuristicType = DefaultGraphHeuristic<ValueType>, typename PositionAccessor = DefaultGraphPosition<ValueType>>
using Graph = GraphBase<GraphTraits<ValueType, WeightType, HeuristicType, PositionAccessor>, Callable, Applicable, Searchable>;

// implementations

template <typename Traits, template <typename> typename... Mixins>
bool GraphBase<Traits, Mixins...>::valid_weight(const weight_type& weight)
{
    if constexpr (std::is_floating_point_v<weight_type>)
        return std::isfinite(weight) && weight >= weight_type{};
    else
        return weight >= weight_type{};
}

template <typename Traits, template <typename> typename... Mixins>
void GraphBase<Traits, Mixins...>::swap_state_unlocked(MySelf& other) noexcept
{
    m_Nodes.swap(other.m_Nodes);
    std::swap(m_EdgeCount, other.m_EdgeCount);
    for (NodePtr node : m_Nodes)
        node->m_Owner = this;
    for (NodePtr node : other.m_Nodes)
        node->m_Owner = &other;
}

template <typename Traits, template <typename> typename... Mixins>
auto GraphBase<Traits, Mixins...>::insert_node(const value_type& value) -> NodePtr
{
    std::unique_lock lock(m_Mutex);
    NodePtr node = new Node(value);
    try
    {
        node->m_Owner = this;
        m_Nodes.push_back(node);
    }
    catch (...)
    {
        delete node;
        throw;
    }
    return node;
}

template <typename Traits, template <typename> typename... Mixins>
bool GraphBase<Traits, Mixins...>::insert_edge(NodePtr source, NodePtr target, const weight_type& weight)
{
    if (!valid_weight(weight))
        throw std::invalid_argument("Graph edge weight must be finite and non-negative");

    std::unique_lock lock(m_Mutex);
    if (!owns_unlocked(source) || !owns_unlocked(target))
        throw std::invalid_argument("Graph edge endpoints must belong to this graph");

    for (typename Node::Edge& edge : source->m_Edges)
    {
        if (edge.target == target)
        {
            edge.weight = weight;
            return false;
        }
    }

    source->m_Edges.push_back({ target, weight });
    ++m_EdgeCount;
    return true;
}

template <typename Traits, template <typename> typename... Mixins>
bool GraphBase<Traits, Mixins...>::remove_node(NodePtr node)
{
    std::unique_lock lock(m_Mutex);
    if (!owns_unlocked(node))
        return false;

    for (NodePtr current : m_Nodes)
    {
        auto& edges = current->m_Edges;
        const std::size_t oldSize = edges.size();
        edges.erase(std::remove_if(edges.begin(), edges.end(),
            [node](const typename Node::Edge& edge) { return edge.target == node; }), edges.end());
        m_EdgeCount -= oldSize - edges.size();
    }

    m_EdgeCount -= node->m_Edges.size();
    auto it = std::find(m_Nodes.begin(), m_Nodes.end(), node);
    m_Nodes.erase(it);
    node->m_Owner = nullptr;
    delete node;
    return true;
}

template <typename Traits, template <typename> typename... Mixins>
auto GraphBase<Traits, Mixins...>::value_of(NodePtr node) const -> std::optional<value_type>
{
    std::shared_lock lock(m_Mutex);
    if (!owns_unlocked(node))
        return std::nullopt;
    return node->m_Value;
}

template <typename Traits, template <typename> typename... Mixins>
auto GraphBase<Traits, Mixins...>::out_edges(NodePtr node) const -> std::vector<typename Node::Edge>
{
    std::shared_lock lock(m_Mutex);
    if (!owns_unlocked(node))
        return {};
    return node->m_Edges;
}

template <typename Traits, template <typename> typename... Mixins>
std::size_t GraphBase<Traits, Mixins...>::out_degree(NodePtr node) const
{
    std::shared_lock lock(m_Mutex);
    if (!owns_unlocked(node))
        return 0;
    return node->m_Edges.size();
}

template <typename Traits, template <typename> typename... Mixins>
std::size_t GraphBase<Traits, Mixins...>::node_count() const
{
    std::shared_lock lock(m_Mutex);
    return m_Nodes.size();
}

template <typename Traits, template <typename> typename... Mixins>
std::size_t GraphBase<Traits, Mixins...>::edge_count() const
{
    std::shared_lock lock(m_Mutex);
    return m_EdgeCount;
}

template <typename Traits, template <typename> typename... Mixins>
bool GraphBase<Traits, Mixins...>::empty() const
{
    std::shared_lock lock(m_Mutex);
    return m_Nodes.empty();
}

template <typename Traits, template <typename> typename... Mixins>
auto GraphBase<Traits, Mixins...>::nodes_snapshot() const -> std::vector<NodePtr>
{
    std::shared_lock lock(m_Mutex);
    return m_Nodes;
}

template <typename Traits, template <typename> typename... Mixins>
template <typename HeuristicFunction>
auto GraphBase<Traits, Mixins...>::AStar(NodePtr start, NodePtr goal, HeuristicFunction heuristic) const -> Path
{
    std::shared_lock lock(m_Mutex);
    Path result;
    if (!owns_unlocked(start) || !owns_unlocked(goal))
        return result;
    if (start == goal)
    {
        result.nodes.push_back(start);
        result.found = true;
        return result;
    }

    struct OpenEntry
    {
        NodePtr node;
        weight_type f{};
        weight_type g{};
        std::uint64_t sequence = 0;
    };
    struct Greater
    {
        bool operator()(const OpenEntry& left, const OpenEntry& right) const
        {
            if (left.f != right.f)
                return left.f > right.f;
            return left.sequence > right.sequence;
        }
    };

    std::priority_queue<OpenEntry, std::vector<OpenEntry>, Greater> open;
    std::unordered_map<NodePtr, weight_type> gScore;
    std::unordered_map<NodePtr, NodePtr> cameFrom;
    std::unordered_set<NodePtr> closed;
    std::uint64_t sequence = 0;

    gScore.emplace(start, weight_type{});
    open.push({ start, static_cast<weight_type>(heuristic(start->m_Value, goal->m_Value)), weight_type{}, sequence++ });

    while (!open.empty())
    {
        const OpenEntry currentEntry = open.top();
        open.pop();
        NodePtr current = currentEntry.node;

        auto currentScore = gScore.find(current);
        if (currentScore == gScore.end() || currentEntry.g != currentScore->second)
            continue;
        if (current == goal)
        {
            result.cost = currentScore->second;
            result.found = true;
            break;
        }
        if (!closed.insert(current).second)
            continue;

        for (const typename Node::Edge& edge : current->m_Edges)
        {
            const weight_type tentative = currentScore->second + edge.weight;
            auto known = gScore.find(edge.target);
            if (known == gScore.end() || tentative < known->second)
            {
                cameFrom[edge.target] = current;
                gScore[edge.target] = tentative;
                closed.erase(edge.target);
                const weight_type h = static_cast<weight_type>(heuristic(edge.target->m_Value, goal->m_Value));
                open.push({ edge.target, tentative + h, tentative, sequence++ });
            }
        }
    }

    if (!result.found)
        return result;

    for (NodePtr current = goal; current;)
    {
        result.nodes.push_back(current);
        if (current == start)
            break;
        auto previous = cameFrom.find(current);
        current = previous == cameFrom.end() ? nullptr : previous->second;
    }
    if (result.nodes.empty() || result.nodes.back() != start)
    {
        result.nodes.clear();
        result.found = false;
        return result;
    }
    std::reverse(result.nodes.begin(), result.nodes.end());
    return result;
}

template <typename Traits, template <typename> typename... Mixins>
template <typename Function>
bool GraphBase<Traits, Mixins...>::update_node(NodePtr node, Function&& function)
{
    std::unique_lock lock(m_Mutex);
    if (!owns_unlocked(node))
        return false;
    std::invoke(std::forward<Function>(function), node->m_Value);
    return true;
}

template <typename Traits, template <typename> typename... Mixins>
void GraphBase<Traits, Mixins...>::clear() noexcept
{
    std::unique_lock lock(m_Mutex);
    for (NodePtr node : m_Nodes)
    {
        node->m_Owner = nullptr;
        delete node;
    }
    m_Nodes.clear();
    m_EdgeCount = 0;
}

template <typename Traits, template <typename> typename... Mixins>
bool GraphBase<Traits, Mixins...>::WriteVTK(const char* filename) const
{
    std::shared_lock lock(m_Mutex);
    std::ofstream os(filename);
    if (!os)
        return false;

    std::unordered_map<NodePtr, std::size_t> index;
    index.reserve(m_Nodes.size());
    for (std::size_t i = 0; i < m_Nodes.size(); ++i)
        index.emplace(m_Nodes[i], i);

    os << "# vtk DataFile Version 3.0\n"
        << "Sparse directed graph\nASCII\nDATASET POLYDATA\n"
        << "POINTS " << m_Nodes.size() << " double\n";
    for (NodePtr node : m_Nodes)
    {
        const auto point = Position{}(node->m_Value);
        os << point[0] << ' ' << point[1] << ' ' << point[2] << '\n';
    }

    os << "LINES " << m_EdgeCount << ' ' << m_EdgeCount * 3 << "\n";
    for (NodePtr node : m_Nodes)
    {
        for (const typename Node::Edge& edge : node->m_Edges)
            os << "2 " << index.at(node) << ' ' << index.at(edge.target) << '\n';
    }
    os << "CELL_DATA " << m_EdgeCount << "\nSCALARS edge_weight double 1\nLOOKUP_TABLE default\n";
    for (NodePtr node : m_Nodes)
        for (const typename Node::Edge& edge : node->m_Edges)
            os << edge.weight << '\n';
    return static_cast<bool>(os);
}

template <typename Traits, template <typename> typename... Mixins>
std::ostream& GraphBase<Traits, Mixins...>::write(std::ostream& os, const MySelf& graph)
{
    std::shared_lock lock(graph.m_Mutex);
    std::unordered_map<NodePtr, std::size_t> index;
    index.reserve(graph.m_Nodes.size());
    for (std::size_t i = 0; i < graph.m_Nodes.size(); ++i)
        index.emplace(graph.m_Nodes[i], i);

    os << "GRAPH 1 " << graph.m_Nodes.size() << ' ' << graph.m_EdgeCount << '\n';
    for (NodePtr node : graph.m_Nodes)
        os << node->m_Value << '\n';
    for (NodePtr node : graph.m_Nodes)
    {
        for (const typename Node::Edge& edge : node->m_Edges)
            os << index.at(node) << ' ' << index.at(edge.target) << ' ' << edge.weight << '\n';
    }
    return os;
}

template <typename Traits, template <typename> typename... Mixins>
std::istream& GraphBase<Traits, Mixins...>::read(std::istream& is, MySelf& graph)
{
    std::string magic;
    int version = 0;
    std::size_t nodeCount = 0;
    std::size_t edgeCount = 0;
    if (!(is >> magic >> version >> nodeCount >> edgeCount))
        return is;
    if (magic != "GRAPH" || version != 1)
    {
        is.setstate(std::ios::failbit);
        return is;
    }

    MySelf temporary;
    std::vector<NodePtr> nodes;
    nodes.reserve(nodeCount);
    for (std::size_t i = 0; i < nodeCount; ++i)
    {
        value_type value{};
        if (!(is >> value))
            return is;
        nodes.push_back(temporary.insert_node(value));
    }
    for (std::size_t i = 0; i < edgeCount; ++i)
    {
        std::size_t source = 0;
        std::size_t target = 0;
        weight_type weight{};
        if (!(is >> source >> target >> weight))
            return is;
        if (source >= nodes.size() || target >= nodes.size() || !valid_weight(weight))
        {
            is.setstate(std::ios::failbit);
            return is;
        }
        if (!temporary.insert_edge(nodes[source], nodes[target], weight))
        {
            is.setstate(std::ios::failbit);
            return is;
        }
    }

    std::scoped_lock lock(graph.m_Mutex, temporary.m_Mutex);
    graph.swap_state_unlocked(temporary);
    return is;
}
#endif // GRAPH_H