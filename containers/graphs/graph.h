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
 * La posición (x, y) es opcional: la usa la heurística de A* y se guarda con el grafo.
 * @tparam C Tipo de la coordenada (entero para una malla, real para un mapa).
 */
template <typename V, typename E, typename C>
struct GraphVertex {
    using Edges = LinkedList<LinkedListAscTraits<E>>;   ///< Aristas: `(dato, índice del destino)`.
    V      value{};            ///< Valor del vértice (por ejemplo, el nombre de la ciudad).
    Edges  edges;              ///< Aristas que salen de este vértice.
    C      x{};                ///< Posición x (si `placed`).
    C      y{};                ///< Posición y (si `placed`).
    bool   placed = false;     ///< `true` si tiene posición.

    GraphVertex() = default;
    /** @brief Vértice `v` sin aristas ni posición. */
    GraphVertex(const V& v) : value(v) {}

    /** @brief Formato `valor [(arista,destino),...]`, o `valor @(x,y) [...]` si tiene posición. */
    friend std::ostream& operator<<(std::ostream& os, const GraphVertex& v) {
        os << streamValue(v.value) << " ";
        if (v.placed) os << "@(" << v.x << "," << v.y << ") ";
        return os << v.edges;
    }
    /** @brief Lee el formato de `<<`; falla si un delimitador de la posición no coincide. */
    friend std::istream& operator>>(std::istream& is, GraphVertex& v) {
        if (!(is >> streamValue(v.value) >> std::ws)) return is;
        v.placed = is.peek() == '@';
        if (v.placed && !(readDelim(is, '@') && readDelim(is, '(') && is >> v.x &&
                          readDelim(is, ',') && is >> v.y && readDelim(is, ')')))
            return is;
        return is >> v.edges;
    }
};


/**
 * @brief Rasgos del grafo.
 * @tparam V Tipo del vértice (debe compararse con `<=>` y tener `<<` / `>>`).
 * @tparam E Tipo del dato de la arista (debe tener `<<` / `>>`).
 * @tparam C Tipo de la coordenada de la posición (por defecto `double`: una coordenada es un real).
 */
template <typename V, typename E, typename C = double>
struct GraphTraits : public AscendingTraits<GraphVertex<V, E, C>> {
    using Vertex          = V;                                 ///< Tipo del vértice.
    using Edge            = E;                                 ///< Tipo del dato de la arista (peso).
    using Coord           = C;                                 ///< Tipo de la coordenada.
    using Node            = GeneralNode<GraphVertex<V, E, C>>; ///< Nodo que guarda un vértice.
    using ForwardIterator = VectorForwardIterator<Node>;    ///< Recorre los vértices.
};

template <typename Traits, template <typename> typename... Mixins>
class BaseGraph;

/** @brief Grafo con sus mixins. */
template <typename Traits>
using Graph = BaseGraph<Traits, Callable, Searchable>;

/**
 * @brief Grafo dirigido o no dirigido sobre lista de adyacencia.
 * @tparam Traits `GraphTraits<V, E, C>`.
 * @tparam Mixins Mixins del contenedor.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseGraph : public GeneralContainer<Traits, Mixins...> {
public:
    using Parent  = GeneralContainer<Traits, Mixins...>;   ///< Contenedor base.
    /** @brief `GraphVertex<V, E, C>`. */
    using typename Parent::value_type;
    /** @brief Nodo que guarda un vértice. */
    using typename Parent::Node;
    /** @brief Recorre los vértices. */
    using typename Parent::ForwardIterator;
    using Vertex  = typename Traits::Vertex;               ///< Tipo del vértice.
    using Edge    = typename Traits::Edge;                 ///< Tipo del dato de la arista.
    using Coord   = typename Traits::Coord;                ///< Tipo de la coordenada.
    using Edges   = typename value_type::Edges;            ///< Lista de aristas de un vértice.
protected:
    using Parent::m_mutex;
    bool m_directed = false;                               ///< `true` si las aristas tienen sentido.
    HashTable<HashTableTraits<Vertex, size_t>> m_index;    ///< Vértice → índice.
    Vector<VectorAscTraits<value_type>>        m_vertices; ///< Índice → vértice y sus aristas.
    using Visited = Vector<VectorAscTraits<bool>>;         ///< Marca por vértice (BFS, DFS, A*).

    /** @brief Un `false` por vértice. */
    void startVisited(Visited& visited) const {
        for (size_t i = 0; i < m_vertices.size(); ++i)
            visited.push_back(false, i);
    }

    /** @brief DFS recursivo desde el índice `u`. */
    template <typename Func, typename... Args>
    void dfsVisit(size_t u, Visited& visited, Func& func, Args&... args) const;

public:
    /** @brief Grafo vacío, dirigido o no. */
    BaseGraph(bool directed = false) : m_directed(directed) {}
    /** @brief Copia profunda. */
    BaseGraph(const BaseGraph& other) : m_directed(other.m_directed) { this->copy_from(other); }
    /** @brief Mueve los vértices de `other`; `other` queda vacío. */
    BaseGraph(BaseGraph&& other) noexcept : m_directed(other.m_directed) { *this = std::move(other); }
    virtual ~BaseGraph() { clear(); }

    /** @brief Copia profunda. */
    BaseGraph& operator=(const BaseGraph& other) {
        if (this != &other) {
            m_directed = other.m_directed;
            this->copy_from(other);
        }
        return *this;
    }
    /** @brief Mueve los vértices de `other`; `other` queda vacío. */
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
    /**
     * @brief Agrega la arista `a → b` (y `b → a` si no es dirigido); crea los vértices que falten.
     * @return `false` si el peso es negativo (Dijkstra y A* dejarían de ser correctos): no agrega nada.
     */
    bool addEdge(const Vertex& a, const Vertex& b, const Edge& e);
    /** @brief Busca el índice de `v`. */
    bool indexOf(const Vertex& v, size_t& i) const { return m_index.find(v, i); }
    /** @brief `true` si el vértice existe. */
    bool contains(const Vertex& v) const { size_t i; return indexOf(v, i); }
    /** @brief Fija la posición (x, y) de `v`; `false` si no existe. */
    bool place(const Vertex& v, Coord x, Coord y);
    /** @brief Posición de `v`; `false` si no existe o no tiene posición. */
    bool position(const Vertex& v, Coord& x, Coord& y) const;

    /** @brief Agrega un vértice completo con sus aristas (lo usan la copia y la lectura). */
    void push_back(const value_type& vertex, Ref ref = 0) override;

    void clear() override {
        std::lock_guard lock(m_mutex);
        m_index.clear();
        m_vertices.clear();
    }

    /** @brief `true` si es dirigido. */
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
     * @param closed Si no es `nullptr`, los vértices expandidos (cerrados), en orden.
     * @return `false` si algún vértice no existe o no hay camino.
     */
    template <typename CostFunc, typename Heuristic, typename C>
    bool aStar(const Vertex& from, const Vertex& to, CostFunc costo, Heuristic h,
               Vector<VectorAscTraits<Vertex>>& path, C& total, size_t* expanded = nullptr,
               Vector<VectorAscTraits<Vertex>>* closed = nullptr) const;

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
        size_t directed = 0;   // 0 = no dirigido, 1 = dirigido
        typename Node::Delim d;
        BaseGraph staged(false);
        size_t read = 0;
        bool ok = (is >> directed >> d) && directed <= 1 && d == '[' && (is >> d);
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
                else if constexpr (requires { edge.getValue() < Edge{}; })
                    if (edge.getValue() < Edge{}) ok = false;   // peso negativo
        if (!ok) {
            is.setstate(std::ios::failbit);
            return is;
        }
        staged.m_directed = directed == 1;
        graph = std::move(staged);
        return is;
    }

    /**
     * @brief Guarda el grafo en `path` con el formato de `operator<<`, de forma atómica.
     * @param path Archivo destino.
     * @param why Si no es `nullptr`, recibe el motivo cuando falla.
     * @return `true` si se guardó; `false` si no se pudo escribir (el archivo anterior queda intacto).
     */
    [[nodiscard]] bool save(const std::string& path, std::string* why = nullptr) const {
        return writeAtomically(path, [&](std::ostream& out) { out << *this; }, why);
    }
    /**
     * @brief Lee el grafo desde `path`; si falla, el grafo no cambia.
     * @param path Archivo a leer.
     * @param why Si no es `nullptr`, recibe el motivo cuando falla.
     * @return `true` si se leyó; `false` si el archivo no existe o es inválido.
     */
    [[nodiscard]] bool load(const std::string& path, std::string* why = nullptr) {
        std::ifstream in(path);
        if (!in) return failWith(why, "no se puede abrir " + path);
        if (!(in >> *this)) return failWith(why, path + ": formato invalido");
        return true;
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
bool BaseGraph<Traits, Mixins...>::addEdge(const Vertex& a, const Vertex& b, const Edge& e) {
    if constexpr (requires { e < Edge{}; })   // solo pesos que se comparan (Tramo no)
        if (e < Edge{}) return false;
    std::lock_guard lock(m_mutex);
    addVertex(a);
    addVertex(b);
    size_t ia, ib;
    indexOf(a, ia);
    indexOf(b, ib);
    m_vertices[ia].value().edges.push_back(e, ib);
    if (!m_directed && ia != ib)
        m_vertices[ib].value().edges.push_back(e, ia);
    return true;
}

template <typename Traits, template <typename> typename... Mixins>
bool BaseGraph<Traits, Mixins...>::place(const Vertex& v, Coord x, Coord y) {
    std::lock_guard lock(m_mutex);
    size_t i;
    if (!indexOf(v, i)) return false;
    auto& vertex = m_vertices[i].value();
    vertex.x = x;
    vertex.y = y;
    vertex.placed = true;
    return true;
}

template <typename Traits, template <typename> typename... Mixins>
bool BaseGraph<Traits, Mixins...>::position(const Vertex& v, Coord& x, Coord& y) const {
    std::lock_guard lock(m_mutex);
    size_t i;
    if (!indexOf(v, i) || !m_vertices[i].value().placed) return false;
    x = m_vertices[i].value().x;
    y = m_vertices[i].value().y;
    return true;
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
                                         Vector<VectorAscTraits<Vertex>>& path, C& total, size_t* expanded,
                                         Vector<VectorAscTraits<Vertex>>* closed) const {
    std::lock_guard lock(m_mutex);
    path.clear();
    if (expanded) *expanded = 0;
    if (closed) closed->clear();
    size_t s, t;
    if (!indexOf(from, s) || !indexOf(to, t)) return false;

    Vector<VectorAscTraits<C>>      g;       // mejor costo conocido desde `from`
    Vector<VectorAscTraits<size_t>> parent;  // de dónde se llegó
    Visited known, done;
    for (size_t i = 0; i < m_vertices.size(); ++i) {
        g.push_back(C{}, i);
        parent.push_back(i, i);
    }
    startVisited(known);
    startVisited(done);

    Heap<HeapAscTraits<C>> open;             // value = f = g + h, ref = vértice
    known[s].value() = true;
    open.push(h(from, to), s);
    while (open.size() > 0) {
        size_t u = (size_t)open.pop().getRef();
        if (done[u].value()) continue;       // entrada vieja: ya se expandió con menor f
        done[u].value() = true;
        if (expanded) ++*expanded;
        if (closed) closed->push_back(vertex(u), u);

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
            if (done[v].value()) continue;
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
