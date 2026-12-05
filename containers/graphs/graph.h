/**
 * @file graph.h
 * @ingroup graphs
 * @brief Grafo genérico y thread-safe: lista de adyacencia con vértices y aristas de cualquier tipo.
 *
 * Un `Vertex` con nombre se traduce a un índice con una `HashTable` (solo en la entrada);
 * por dentro todo trabaja con índices sobre un `Vector`.
 */

#ifndef __GRAPH_H__
#define __GRAPH_H__
#include <ostream>
#include <istream>
#include <utility>
#include "../core/general_container.h"
#include "../core/mixins.h"
#include "../vector.h"
#include "../hash_table.h"
#include "../lists/linked_list.h"
#include "../lists/deque.h"
#include "../trees/heap.h"

/**
 * @brief Vértice del grafo: su dato y la lista de sus aristas.
 *
 * Cada nodo de `edges` es una arista: `value` = dato de la arista, `ref` = índice del destino.
 */
template <typename V, typename E>
struct GraphVertex {
    using Edges = LinkedList<LinkedListAscTraits<E>>;
    V     value{};
    Edges edges;

    GraphVertex() = default;
    GraphVertex(const V& v) : value(v) {}

    /** @brief Formato `valor [(arista,destino),...]`. */
    friend std::ostream& operator<<(std::ostream& os, const GraphVertex& v) {
        return os << streamValue(v.value) << " " << v.edges;
    }
    friend std::istream& operator>>(std::istream& is, GraphVertex& v) {
        return is >> streamValue(v.value) >> v.edges;
    }
};

/**
 * @brief Rasgos del grafo.
 * @tparam V Tipo del vértice (debe compararse con `<=>` y tener `<<` / `>>`).
 * @tparam E Tipo del dato de la arista (debe tener `<<` / `>>`).
 */
template <typename V, typename E>
struct GraphTraits : public AscendingTraits<GraphVertex<V, E>> {
    using Vertex          = V;
    using Edge            = E;
    using Node            = GeneralNode<GraphVertex<V, E>>;
    using ForwardIterator = VectorForwardIterator<Node>;
};

template <typename Traits, template <typename> typename... Mixins>
class BaseGraph;

/** @brief Grafo con sus mixins. */
template <typename Traits>
using Graph = BaseGraph<Traits, Callable, Searchable>;

/**
 * @brief Grafo dirigido o no dirigido sobre lista de adyacencia.
 * @tparam Traits `GraphTraits<V, E>`.
 * @tparam Mixins Mixins del contenedor.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseGraph : public GeneralContainer<Traits, Mixins...> {
public:
    using Parent  = GeneralContainer<Traits, Mixins...>;
    using typename Parent::value_type;          // GraphVertex<V, E>
    using typename Parent::Node;
    using typename Parent::ForwardIterator;
    using Vertex  = typename Traits::Vertex;
    using Edge    = typename Traits::Edge;
    using Edges   = typename value_type::Edges;
protected:
    using Parent::m_mutex;
    bool m_directed = false;
    HashTable<HashTableTraits<Vertex, size_t>> m_index;    // Vertex → índice
    Vector<VectorAscTraits<value_type>>        m_vertices; // índice → vértice y sus aristas
    using Visited = Vector<VectorAscTraits<bool>>;

    /** @brief Un `false` por vértice. */
    void startVisited(Visited& visited) const {
        for (size_t i = 0; i < m_vertices.size(); ++i)
            visited.push_back(false, i);
    }

    template <typename Func, typename... Args>
    void dfsVisit(size_t u, Visited& visited, Func& func, Args&... args) const;

public:
    BaseGraph(bool directed = false) : m_directed(directed) {}
    BaseGraph(const BaseGraph& other) : m_directed(other.m_directed) { this->copy_from(other); }
    BaseGraph(BaseGraph&& other) noexcept : m_directed(other.m_directed) { *this = std::move(other); }
    virtual ~BaseGraph() { clear(); }

    BaseGraph& operator=(const BaseGraph& other) {
        if (this != &other) {
            m_directed = other.m_directed;
            this->copy_from(other);
        }
        return *this;
    }
    BaseGraph& operator=(BaseGraph&& other) noexcept {
        this->move_from(other, [&] {
            m_directed = other.m_directed;
            m_index    = std::move(other.m_index);
            m_vertices = std::move(other.m_vertices);
        });
        return *this;
    }

    /** @brief Agrega un vértice; `false` si ya existía. */
    bool addVertex(const Vertex& v);
    /** @brief Agrega la arista `a → b` (y `b → a` si no es dirigido); crea los vértices que falten. */
    void addEdge(const Vertex& a, const Vertex& b, const Edge& e);
    /** @brief Busca el índice de `v`. */
    bool indexOf(const Vertex& v, size_t& i) const { return m_index.find(v, i); }
    bool contains(const Vertex& v) const { size_t i; return indexOf(v, i); }

    /** @brief Agrega un vértice completo con sus aristas (lo usan la copia y la lectura). */
    void push_back(const value_type& vertex, Ref ref = 0) override;

    void clear() override {
        std::lock_guard lock(m_mutex);
        m_index.clear();
        m_vertices.clear();
    }

    bool   directed() const { return m_directed; }
    /** @brief Número de vértices. */
    size_t size() const { std::lock_guard lock(m_mutex); return m_vertices.size(); }
    /** @brief Número de aristas. */
    size_t edges() const;

    /** @brief Dato del vértice `i`. */
    const Vertex& vertex(size_t i) const { return m_vertices[i].value().value; }
    /** @brief Aristas del vértice `i`. */
    const Edges&  edgesOf(size_t i) const { return m_vertices[i].value().edges; }

    /**
     * @brief Recorrido en anchura (por niveles) desde `start`, con una `Queue`.
     *
     * Llama `func(vertice, args...)` en cada vértice alcanzable; `false` si `start` no existe.
     */
    template <typename Func, typename... Args>
    bool bfs(const Vertex& start, Func func, Args&&... args) const;

    /**
     * @brief Recorrido en profundidad (recursivo) desde `start`.
     *
     * Llama `func(vertice, args...)` en cada vértice alcanzable; `false` si `start` no existe.
     */
    template <typename Func, typename... Args>
    bool dfs(const Vertex& start, Func func, Args&&... args) const;

    /**
     * @brief A*: camino de menor costo de `from` a `to`.
     *
     * Con `h` = 0 es Dijkstra. Los costos no deben ser negativos y `h` no debe sobreestimar.
     * @param from Vértice de inicio.
     * @param to Vértice destino.
     * @param costo `costo(arista) → C`: define la prioridad.
     * @param h `h(vertice, destino) → C`: heurística.
     * @param path Vértices del camino, de `from` a `to`.
     * @param total Costo del camino.
     * @param expanded Si no es `nullptr`, cuántos vértices se expandieron.
     * @return `false` si algún vértice no existe o no hay camino.
     */
    template <typename CostFunc, typename Heuristic, typename C>
    bool aStar(const Vertex& from, const Vertex& to, CostFunc costo, Heuristic h,
               Vector<VectorAscTraits<Vertex>>& path, C& total, size_t* expanded = nullptr) const;

    /** @brief Persistencia: `dirigido [(vertice,indice),...]`, con `dirigido` = 0 o 1. */
    friend std::ostream& operator<<(std::ostream& os, const BaseGraph& graph) {
        std::lock_guard lock(graph.m_mutex);
        os << (graph.m_directed ? 1 : 0) << " [";
        for (size_t i = 0; i < graph.m_vertices.size(); ++i)
            os << (i ? "," : "") << graph.m_vertices[i];
        return os << "]";
    }
    /**
     * @brief Lee el formato de `operator<<`, incluido si es dirigido.
     *
     * Lee en un grafo aparte y solo lo publica si el formato es válido, no hay vértices
     * repetidos y cada arista apunta a un vértice que existe. Si no, deja `is` en fallo
     * y el grafo sin cambios.
     */
    friend std::istream& operator>>(std::istream& is, BaseGraph& graph) {
        int directed = 0;
        typename Node::Delim d;
        BaseGraph staged(false);
        size_t read = 0;
        bool ok = (is >> directed >> d) && d == '[' && (is >> d);
        if (ok && d != ']') {
            is.unget();
            ok = false;
            Node node;
            while (is >> node >> d && (d == ',' || d == ']')) {
                staged.push_back(node.getValue(), node.getRef());
                ++read;
                if (d == ']') { ok = true; break; }
            }
        }
        ok = ok && staged.size() == read;   // un vértice repetido movería los índices
        for (size_t i = 0; ok && i < staged.size(); ++i)
            for (const auto& edge : staged.edgesOf(i))
                if ((size_t)edge.getRef() >= staged.size()) ok = false;
        if (!ok) {
            is.setstate(std::ios::failbit);
            return is;
        }
        staged.m_directed = directed != 0;
        graph = std::move(staged);
        return is;
    }

    /** @brief Guarda el grafo en `path` con el formato de `operator<<`, de forma atómica. @throws std::runtime_error si no se puede escribir. */
    void save(const std::string& path) const {
        writeAtomically(path, [&](std::ostream& out) { out << *this; });
    }
    /** @brief Lee el grafo desde `path`; si falla no cambia. @throws std::runtime_error si no existe o es inválido. */
    void load(const std::string& path) {
        std::ifstream in = openInput(path);
        if (!(in >> *this)) throw std::runtime_error(path + ": formato invalido");
    }

    /** @brief Una línea por vértice: `Lima -> Ica(300) Cusco(1100)`. */
    std::ostream& print_graph(std::ostream& os) const;

    ForwardIterator begin() const override { return m_vertices.begin(); }
    ForwardIterator end()   const override { return m_vertices.end(); }
};

template <typename Traits, template <typename> typename... Mixins>
bool BaseGraph<Traits, Mixins...>::addVertex(const Vertex& v) {
    std::lock_guard lock(m_mutex);
    if (contains(v)) return false;
    size_t i = m_vertices.size();
    m_index[v] = i;
    m_vertices.push_back(value_type(v), i);
    return true;
}

template <typename Traits, template <typename> typename... Mixins>
void BaseGraph<Traits, Mixins...>::addEdge(const Vertex& a, const Vertex& b, const Edge& e) {
    std::lock_guard lock(m_mutex);
    addVertex(a);
    addVertex(b);
    size_t ia, ib;
    indexOf(a, ia);
    indexOf(b, ib);
    m_vertices[ia].value().edges.push_back(e, ib);
    if (!m_directed && ia != ib)
        m_vertices[ib].value().edges.push_back(e, ia);
}

template <typename Traits, template <typename> typename... Mixins>
void BaseGraph<Traits, Mixins...>::push_back(const value_type& vertex, Ref ref) {
    (void)ref;
    std::lock_guard lock(m_mutex);
    if (contains(vertex.value)) return;
    size_t i = m_vertices.size();
    m_index[vertex.value] = i;
    m_vertices.push_back(vertex, i);
}

template <typename Traits, template <typename> typename... Mixins>
size_t BaseGraph<Traits, Mixins...>::edges() const {
    std::lock_guard lock(m_mutex);
    size_t count = 0;
    for (size_t i = 0; i < m_vertices.size(); ++i)
        for (const auto& edge : edgesOf(i))
            count += (!m_directed && (size_t)edge.getRef() == i) ? 2 : 1; // lazo: una sola vez
    return m_directed ? count : count / 2;
}

template <typename Traits, template <typename> typename... Mixins>
template <typename Func, typename... Args>
bool BaseGraph<Traits, Mixins...>::bfs(const Vertex& start, Func func, Args&&... args) const {
    std::lock_guard lock(m_mutex);
    size_t s;
    if (!indexOf(start, s)) return false;
    Visited visited;
    startVisited(visited);

    Queue<DequeTraits<size_t>> queue;
    visited[s].value() = true;
    queue.push_back(s, s);
    while (queue.size() > 0) {
        size_t u = queue.pop().getValue();
        func(vertex(u), args...);
        for (const auto& edge : edgesOf(u)) {
            size_t v = (size_t)edge.getRef();
            if (!visited[v].value()) {
                visited[v].value() = true;
                queue.push_back(v, v);
            }
        }
    }
    return true;
}

template <typename Traits, template <typename> typename... Mixins>
template <typename Func, typename... Args>
bool BaseGraph<Traits, Mixins...>::dfs(const Vertex& start, Func func, Args&&... args) const {
    std::lock_guard lock(m_mutex);
    size_t s;
    if (!indexOf(start, s)) return false;
    Visited visited;
    startVisited(visited);
    dfsVisit(s, visited, func, args...);
    return true;
}

template <typename Traits, template <typename> typename... Mixins>
template <typename Func, typename... Args>
void BaseGraph<Traits, Mixins...>::dfsVisit(size_t u, Visited& visited, Func& func, Args&... args) const {
    visited[u].value() = true;
    func(vertex(u), args...);
    for (const auto& edge : edgesOf(u)) {
        size_t v = (size_t)edge.getRef();
        if (!visited[v].value())
            dfsVisit(v, visited, func, args...);
    }
}

template <typename Traits, template <typename> typename... Mixins>
template <typename CostFunc, typename Heuristic, typename C>
bool BaseGraph<Traits, Mixins...>::aStar(const Vertex& from, const Vertex& to, CostFunc costo, Heuristic h,
                                         Vector<VectorAscTraits<Vertex>>& path, C& total, size_t* expanded) const {
    std::lock_guard lock(m_mutex);
    path.clear();
    if (expanded) *expanded = 0;
    size_t s, t;
    if (!indexOf(from, s) || !indexOf(to, t)) return false;

    Vector<VectorAscTraits<C>>      g;       // mejor costo conocido desde `from`
    Vector<VectorAscTraits<size_t>> parent;  // de dónde se llegó
    Visited known, closed;
    for (size_t i = 0; i < m_vertices.size(); ++i) {
        g.push_back(C{}, i);
        parent.push_back(i, i);
    }
    startVisited(known);
    startVisited(closed);

    Heap<HeapAscTraits<C>> open;             // value = f = g + h, ref = vértice
    known[s].value() = true;
    open.push(h(from, to), s);
    while (open.size() > 0) {
        size_t u = (size_t)open.pop().getRef();
        if (closed[u].value()) continue;     // entrada vieja: ya se expandió con menor f
        closed[u].value() = true;
        if (expanded) ++*expanded;

        if (u == t) {
            total = g[t].value();
            Stack<DequeTraits<size_t>> back;
            for (size_t v = t; v != s; v = parent[v].value())
                back.push_back(v, v);
            back.push_back(s, s);
            while (back.size() > 0)
                path.push_back(vertex(back.pop().getValue()), 0);
            return true;
        }
        for (const auto& edge : edgesOf(u)) {
            size_t v = (size_t)edge.getRef();
            if (closed[v].value()) continue;
            C nuevo = g[u].value() + costo(edge.getValue());
            if (!known[v].value() || nuevo < g[v].value()) {
                known[v].value()  = true;
                g[v].value()      = nuevo;
                parent[v].value() = u;
                open.push(nuevo + h(vertex(v), to), v);
            }
        }
    }
    return false;
}

template <typename Traits, template <typename> typename... Mixins>
std::ostream& BaseGraph<Traits, Mixins...>::print_graph(std::ostream& os) const {
    std::lock_guard lock(m_mutex);
    for (size_t i = 0; i < m_vertices.size(); ++i) {
        os << vertex(i) << " ->";
        for (const auto& edge : edgesOf(i))
            os << " " << vertex(edge.getRef()) << "(" << edge.getValue() << ")";
        os << "\n";
    }
    return os;
}

#endif // __GRAPH_H__
