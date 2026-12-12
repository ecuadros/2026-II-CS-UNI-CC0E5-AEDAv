/**
 * @file graph.h
 * @ingroup containers
 * @brief Implementacion de Grafo 3D ponderado (`BaseGraph` / `Graph`) con busqueda A* y exportacion VTK.
 */

#ifndef __GRAPH_H__
#define __GRAPH_H__

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <mutex>
#include <optional>
#include <queue>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "GeneralContainer.h"
#include "GeneralIterator.h"
#include "GeneralNode.h"
#include "mixins.h"

/**
 * @struct WeightedEdge
 * @brief Arista ponderada dirigida hacia un vertice destino.
 */
struct WeightedEdge {
    size_t to     = 0;
    Real weight = 0.0;

    bool operator==(const WeightedEdge& other) const noexcept = default;
};

/**
 * @struct VertexRecord
 * @brief Registro de vertice con payload `GeneralNode<T>`, coordenadas 3D y lista de adyacencia.
 * @tparam T Tipo de dato identificador o carga del vertice.
 */
template <typename T>
struct VertexRecord {
    GeneralNode<T>            node{};
    Real                    x = 0.0;
    Real                    y = 0.0;
    Real                    z = 0.0;
    std::vector<WeightedEdge> edges{};

    bool operator==(const VertexRecord& other) const {
        return node.getValue() == other.node.getValue()
            && node.getRef() == other.node.getRef()
            && x == other.x && y == other.y && z == other.z
            && edges == other.edges;
    }
};

/**
 * @struct GraphPathResult
 * @brief Resultado de una consulta de ruta optima mediante A*.
 */
struct GraphPathResult {
    bool                found     = false;
    Real              totalCost = 0.0;
    std::vector<size_t> vertexIndices{};
};

/**
 * @class GraphForwardIterator
 * @brief Iterador secuencial sobre los `GeneralNode<T>` almacenados en vertices contiguos `VertexRecord<T>`.
 * @tparam T Tipo de dato de cada vertice.
 */
template <typename T>
class GraphForwardIterator : public GeneralIterator<GraphForwardIterator<T>, GeneralNode<T>> {
public:
    using Node   = GeneralNode<T>;
    using Vertex = VertexRecord<T>;
    using MySelf = GraphForwardIterator<T>;
    using Parent = GeneralIterator<MySelf, Node>;

private:
    Vertex* m_curr = nullptr;
    Vertex* m_end  = nullptr;

    void syncPtr() noexcept {
        this->m_ptr = (m_curr && m_curr < m_end) ? &m_curr->node : nullptr;
    }

public:
    /**
     * @brief Construye un iterador sobre el rango `[curr, end)` de registros de vertice.
     * @param curr Puntero al vertice actual o `nullptr` para sentinela.
     * @param end Puntero uno mas alla del ultimo vertice.
     */
    explicit GraphForwardIterator(Vertex* curr = nullptr, Vertex* end = nullptr) noexcept
        : Parent(nullptr), m_curr(curr), m_end(end) {
        syncPtr();
    }

    /** @brief Avanza al siguiente vertice actualizando el puntero `GeneralNode<T>*`. */
    MySelf& operator++() noexcept {
        if (m_curr && m_curr < m_end) {
            ++m_curr;
        }
        syncPtr();
        return *this;
    }
};

/**
 * @struct GraphTraits
 * @brief Rasgos estructurales para `BaseGraph` parametrizados por direccionalidad.
 * @tparam T Tipo de etiqueta de vertice.
 * @tparam Directed `true` para grafo dirigido, `false` para grafo no dirigido.
 */
template <typename T, bool Directed = true>
struct GraphTraits {
    using value_type      = T;
    using Node            = GeneralNode<T>;
    using Vertex          = VertexRecord<T>;
    using ForwardIterator = GraphForwardIterator<T>;
    static constexpr bool IsDirected = Directed;
};

/** @brief Rasgos para grafo 3D dirigido ponderado. */
template <typename T>
using DirectedGraphTraits = GraphTraits<T, true>;

/** @brief Rasgos para grafo 3D no dirigido ponderado. */
template <typename T>
using UndirectedGraphTraits = GraphTraits<T, false>;

/**
 * @class BaseGraph
 * @brief Grafo ponderado 3D integrado con `GeneralContainer`, heuristica A* euclidiana, persistencia `.txt` y exportacion `.vtk`.
 *
 * @tparam Traits Rasgos del grafo (`DirectedGraphTraits` o `UndirectedGraphTraits`).
 * @tparam Mixins Lista de mixins de consulta/mutacion sobre vertices (`Callable`, `Applicable`, `Searchable`).
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseGraph : public GeneralContainer<Traits, Mixins...> {
public:
    using MySelf          = BaseGraph;
    using Parent          = GeneralContainer<Traits, Mixins...>;
    using typename Parent::value_type;
    using typename Parent::Node;
    using typename Parent::ForwardIterator;
    using Vertex          = typename Traits::Vertex;

    static constexpr bool IsDirected = Traits::IsDirected;

protected:
    using Parent::m_mutex;

    std::vector<VertexRecord<value_type>> m_vertices{};
    size_t                                m_edgeCount = 0;

    static Real euclideanDistance(const Vertex& a, const Vertex& b) noexcept {
        const Real dx = a.x - b.x;
        const Real dy = a.y - b.y;
        const Real dz = a.z - b.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    }

    static bool isFiniteCoord(Real v) noexcept {
        return std::isfinite(v);
    }

    std::optional<size_t> findVertexIndexUnlocked(const value_type& val) const {
        for (size_t i = 0; i < m_vertices.size(); ++i) {
            if (m_vertices[i].node.getValue() == val) return i;
        }
        return std::nullopt;
    }

public:
    /** @brief Construye un grafo 3D vacio. */
    BaseGraph() : ContainerCore<Traits>(), Parent() {}

    /** @brief Constructor de copia profunda preservando coordenadas 3D y listas de adyacencia. */
    BaseGraph(const BaseGraph& another) : ContainerCore<Traits>(), Parent() {
        std::lock_guard lock(another.m_mutex);
        m_vertices  = another.m_vertices;
        m_edgeCount = another.m_edgeCount;
    }

    /** @brief Constructor de movimiento seguro transfiriendo vertices y aristas. */
    BaseGraph(BaseGraph&& another) noexcept : ContainerCore<Traits>(), Parent() {
        *this = std::move(another);
    }

    /** @brief Destructor virtual por defecto. */
    ~BaseGraph() override = default;

    /** @brief Asignacion por copia thread-safe preservando topologia y coordenadas 3D. */
    BaseGraph& operator=(const BaseGraph& another) {
        if (this == &another) return *this;
        std::scoped_lock lock(m_mutex, another.m_mutex);
        std::vector<Vertex> copyVerts = another.m_vertices;
        m_vertices  = std::move(copyVerts);
        m_edgeCount = another.m_edgeCount;
        return *this;
    }

    /** @brief Asignacion por movimiento seguro mediante `ContainerCore::move_from`. */
    BaseGraph& operator=(BaseGraph&& another) noexcept {
        this->move_from(another, [&] {
            m_vertices  = std::move(another.m_vertices);
            m_edgeCount = std::exchange(another.m_edgeCount, 0);
        });
        return *this;
    }

    /**
     * @brief Agrega un vertice 3D al grafo y retorna su indice base-0.
     * @param value Valor o etiqueta del vertice.
     * @param x Coordenada espacial X.
     * @param y Coordenada espacial Y.
     * @param z Coordenada espacial Z.
     * @param ref Referencia numerica asociada en `GeneralNode<T>`.
     * @return Indice asignado al nuevo vertice.
     */
    size_t addVertex(const value_type& value, Real x = 0.0, Real y = 0.0, Real z = 0.0, Ref ref = Ref{}) {
        if (!isFiniteCoord(x) || !isFiniteCoord(y) || !isFiniteCoord(z)) {
            throw std::invalid_argument("BaseGraph::addVertex: coordenadas no finitas");
        }
        std::lock_guard lock(m_mutex);
        Vertex v;
        v.node = Node(value, ref);
        v.x    = x;
        v.y    = y;
        v.z    = z;
        m_vertices.push_back(std::move(v));
        return m_vertices.size() - 1;
    }

    /** @brief Inserta un vertice en el origen `(0,0,0)` via `ContainerCore`. */
    void push_back(const value_type& value, Ref ref = Ref{}) override {
        addVertex(value, 0.0, 0.0, 0.0, ref);
    }

    /**
     * @brief Agrega una arista ponderada por indices (`u -> v`, y `v -> u` si es no dirigido).
     * @param u Indice del vertice origen.
     * @param v Indice del vertice destino.
     * @param weight Peso no negativo y finito de la arista.
     * @copydetails graph_add_edge_doc
     */
    void addEdge(size_t u, size_t v, Real weight) {
        if (!std::isfinite(weight) || weight < 0.0) {
            throw std::invalid_argument("BaseGraph::addEdge: peso negativo o invalido");
        }
        std::lock_guard lock(m_mutex);
        if (u >= m_vertices.size() || v >= m_vertices.size()) {
            throw std::out_of_range("BaseGraph::addEdge: indice de vertice fuera de rango");
        }
        m_vertices[u].edges.push_back(WeightedEdge{v, weight});
        if constexpr (!IsDirected) {
            if (u != v) {
                m_vertices[v].edges.push_back(WeightedEdge{u, weight});
            }
        }
        ++m_edgeCount;
    }

    /**
     * @brief Agrega una arista buscando los vertices por su valor `T`.
     * @param fromVal Valor del vertice origen.
     * @param toVal Valor del vertice destino.
     * @param weight Peso no negativo y finito.
     * @return `true` si ambos vertices existen y la arista fue agregada.
     */
    bool addEdgeByValue(const value_type& fromVal, const value_type& toVal, Real weight) {
        if (!std::isfinite(weight) || weight < 0.0) {
            throw std::invalid_argument("BaseGraph::addEdgeByValue: peso negativo o invalido");
        }
        std::lock_guard lock(m_mutex);
        auto u = findVertexIndexUnlocked(fromVal);
        auto v = findVertexIndexUnlocked(toVal);
        if (!u || !v) return false;
        addEdge(*u, *v, weight);
        return true;
    }

    /**
     * @brief Elimina una arista entre los vertices `u` y `v` (y la inversa si es no dirigido).
     * @param u Indice del vertice origen.
     * @param v Indice del vertice destino.
     * @return `true` si la arista existia y fue eliminada, `false` en caso contrario.
     */
    bool removeEdge(size_t u, size_t v) {
        std::lock_guard lock(m_mutex);
        if (u >= m_vertices.size() || v >= m_vertices.size()) {
            throw std::out_of_range("BaseGraph::removeEdge: indice de vertice fuera de rango");
        }
        auto eraseFirstTo = [](std::vector<WeightedEdge>& edges, size_t target) {
            for (auto it = edges.begin(); it != edges.end(); ++it) {
                if (it->to == target) {
                    edges.erase(it);
                    return true;
                }
            }
            return false;
        };
        if (!eraseFirstTo(m_vertices[u].edges, v)) return false;
        if constexpr (!IsDirected) {
            if (u != v) {
                eraseFirstTo(m_vertices[v].edges, u);
            }
        }
        --m_edgeCount;
        return true;
    }

    /**
     * @brief Elimina una arista buscando los vertices por su valor `T`.
     * @param fromVal Valor del vertice origen.
     * @param toVal Valor del vertice destino.
     * @return `true` si ambos vertices existian y la arista fue eliminada.
     */
    bool removeEdgeByValue(const value_type& fromVal, const value_type& toVal) {
        std::lock_guard lock(m_mutex);
        auto u = findVertexIndexUnlocked(fromVal);
        auto v = findVertexIndexUnlocked(toVal);
        if (!u || !v) return false;
        return removeEdge(*u, *v);
    }

    /** @brief Busca el indice del primer vertice cuyo valor coincide con `val`. */
    std::optional<size_t> findVertexIndex(const value_type& val) const {
        std::lock_guard lock(m_mutex);
        return findVertexIndexUnlocked(val);
    }

    /** @brief Indica si existe al menos un vertice con valor `val`. */
    bool hasVertex(const value_type& val) const {
        return findVertexIndex(val).has_value();
    }

    /** @brief Indica si existe la arista dirigida (o par incidente en no dirigido) `(u, v)`. */
    bool hasEdge(size_t u, size_t v) const {
        std::lock_guard lock(m_mutex);
        if (u >= m_vertices.size() || v >= m_vertices.size()) return false;
        for (const auto& edge : m_vertices[u].edges) {
            if (edge.to == v) return true;
        }
        return false;
    }

    /** @brief Retorna la cantidad de vertices almacenados. */
    size_t vertexCount() const noexcept {
        std::lock_guard lock(m_mutex);
        return m_vertices.size();
    }

    /** @brief Retorna la cantidad de aristas logicas (pares unicos en grafo no dirigido). */
    size_t edgeCount() const noexcept {
        std::lock_guard lock(m_mutex);
        return m_edgeCount;
    }

    /** @brief Accede de forma segura a los datos completos del vertice `idx`. */
    const Vertex& vertexAt(size_t idx) const {
        std::lock_guard lock(m_mutex);
        if (idx >= m_vertices.size()) throw std::out_of_range("BaseGraph::vertexAt: indice fuera de rango");
        return m_vertices[idx];
    }

    /** @brief Vacia vertices y aristas del grafo. */
    void clear() override {
        std::lock_guard lock(m_mutex);
        m_vertices.clear();
        m_edgeCount = 0;
    }

    /**
     * @brief Ejecuta busqueda informada A* por indices de vertice usando distancia euclidiana 3D como heuristica.
     * @note La optimalidad de costo minimo se garantiza cuando cada arista cumple `weight >= ||u - v||_2`.
     * @param startIdx Indice de inicio.
     * @param goalIdx Indice objetivo.
     * @return `GraphPathResult` con bandera `found`, costo total y secuencia de indices.
     * @copydetails graph_astar_idx_doc
     */
    GraphPathResult aStar(size_t startIdx, size_t goalIdx) const {
        std::lock_guard lock(m_mutex);
        GraphPathResult res;
        const size_t n = m_vertices.size();
        if (startIdx >= n || goalIdx >= n) return res;

        constexpr Real kInf = std::numeric_limits<Real>::infinity();
        std::vector<Real> gScore(n, kInf);
        std::vector<size_t> cameFrom(n, n);
        std::vector<bool>   closed(n, false);

        struct QueueNode {
            Real f;
            size_t idx;
            bool operator>(const QueueNode& other) const noexcept { return f > other.f; }
        };
        std::priority_queue<QueueNode, std::vector<QueueNode>, std::greater<QueueNode>> open;

        gScore[startIdx] = 0.0;
        open.push(QueueNode{euclideanDistance(m_vertices[startIdx], m_vertices[goalIdx]), startIdx});

        while (!open.empty()) {
            const QueueNode top = open.top();
            open.pop();
            const size_t u = top.idx;
            if (closed[u]) continue;
            closed[u] = true;

            if (u == goalIdx) {
                res.found     = true;
                res.totalCost = gScore[goalIdx];
                for (size_t cur = goalIdx; cur < n; cur = cameFrom[cur]) {
                    res.vertexIndices.push_back(cur);
                    if (cur == startIdx) break;
                }
                std::reverse(res.vertexIndices.begin(), res.vertexIndices.end());
                return res;
            }

            for (const auto& edge : m_vertices[u].edges) {
                if (closed[edge.to]) continue;
                const Real tentativeG = gScore[u] + edge.weight;
                if (tentativeG < gScore[edge.to]) {
                    gScore[edge.to]   = tentativeG;
                    cameFrom[edge.to] = u;
                    const Real f    = tentativeG + euclideanDistance(m_vertices[edge.to], m_vertices[goalIdx]);
                    open.push(QueueNode{f, edge.to});
                }
            }
        }
        return res;
    }

    /**
     * @brief Ejecuta A* localizando origen y destino por su primera coincidencia de valor `T`.
     * @param startVal Valor del vertice origen.
     * @param goalVal Valor del vertice destino.
     * @return `GraphPathResult` con el camino hallado o `found == false`.
     * @copydetails graph_astar_val_doc
     */
    GraphPathResult aStar(const value_type& startVal, const value_type& goalVal) const {
        std::lock_guard lock(m_mutex);
        auto startIdx = findVertexIndexUnlocked(startVal);
        auto goalIdx  = findVertexIndexUnlocked(goalVal);
        if (!startIdx || !goalIdx) return GraphPathResult{};
        return aStar(*startIdx, *goalIdx);
    }

    /**
     * @brief Compara topologia, coordenadas 3D y pesos para validar persistencia.
     * @param other Grafo a comparar.
     * @return `true` si ambos grafos poseen exactamente los mismos vertices y aristas.
     */
    bool equals(const BaseGraph& other) const {
        if (this == &other) return true;
        std::scoped_lock lock(m_mutex, other.m_mutex);
        if (m_edgeCount != other.m_edgeCount || m_vertices.size() != other.m_vertices.size()) {
            return false;
        }
        auto edgeLess = [](const WeightedEdge& a, const WeightedEdge& b) {
            return a.to < b.to || (a.to == b.to && a.weight < b.weight);
        };
        for (size_t i = 0; i < m_vertices.size(); ++i) {
            const Vertex& a = m_vertices[i];
            const Vertex& b = other.m_vertices[i];
            if (!(a.node.getValue() == b.node.getValue()) || a.node.getRef() != b.node.getRef()
                || a.x != b.x || a.y != b.y || a.z != b.z) {
                return false;
            }
            if (a.edges.size() != b.edges.size()) return false;
            std::vector<WeightedEdge> ea = a.edges;
            std::vector<WeightedEdge> eb = b.edges;
            std::sort(ea.begin(), ea.end(), edgeLess);
            std::sort(eb.begin(), eb.end(), edgeLess);
            if (!(ea == eb)) return false;
        }
        return true;
    }

    /**
     * @brief Serializa el grafo en formato `.txt` con `std::locale::classic()`.
     * @param os Flujo de salida destino.
     * @param graph Grafo origen a escribir.
     * @return Referencia al flujo de salida.
     */
    friend std::ostream& operator<<(std::ostream& os, const BaseGraph& graph) {
        std::lock_guard lock(graph.m_mutex);
        const std::locale oldLoc = os.getloc();
        os.imbue(std::locale::classic());
        const auto oldFlags = os.flags();
        const auto oldPrec  = os.precision();
        os << std::setprecision(17);

        os << "GRAPH " << (IsDirected ? "DIRECTED" : "UNDIRECTED") << "\n";
        os << "VERTICES " << graph.m_vertices.size() << "\n";
        for (const auto& v : graph.m_vertices) {
            os << v.node << " " << v.x << " " << v.y << " " << v.z << "\n";
        }
        os << "EDGES " << graph.m_edgeCount << "\n";
        for (size_t u = 0; u < graph.m_vertices.size(); ++u) {
            for (const auto& e : graph.m_vertices[u].edges) {
                if constexpr (!IsDirected) {
                    if (u > e.to) continue;
                }
                os << u << " " << e.to << " " << e.weight << "\n";
            }
        }

        os.precision(oldPrec);
        os.flags(oldFlags);
        os.imbue(oldLoc);
        return os;
    }

    /**
     * @brief Deserializa el grafo de forma atomica validando cabecera, indices y pesos no negativos.
     * @param is Flujo de entrada `.txt`.
     * @param graph Grafo destino (permanece intacto ante error).
     * @return Referencia al flujo de entrada.
     * @copydetails graph_deserialize_doc
     */
    friend std::istream& operator>>(std::istream& is, BaseGraph& graph) {
        const std::locale oldLoc = is.getloc();
        is.imbue(std::locale::classic());

        auto failStream = [&]() -> std::istream& {
            is.imbue(oldLoc);
            is.setstate(std::ios::failbit);
            return is;
        };

        std::string tag, mode, vertTag, edgeTag;
        size_t numVertices = 0;
        size_t numEdges    = 0;

        if (!(is >> tag >> mode) || tag != "GRAPH") return failStream();
        if (mode != "DIRECTED" && mode != "UNDIRECTED") return failStream();
        if ((mode == "DIRECTED") != IsDirected) return failStream();

        if (!(is >> vertTag >> numVertices) || vertTag != "VERTICES") return failStream();

        std::vector<Vertex> parsedVerts;
        parsedVerts.reserve(numVertices);
        for (size_t i = 0; i < numVertices; ++i) {
            Vertex v;
            if (!(is >> v.node >> v.x >> v.y >> v.z)) return failStream();
            if (!isFiniteCoord(v.x) || !isFiniteCoord(v.y) || !isFiniteCoord(v.z)) return failStream();
            parsedVerts.push_back(std::move(v));
        }

        if (!(is >> edgeTag >> numEdges) || edgeTag != "EDGES") return failStream();

        for (size_t i = 0; i < numEdges; ++i) {
            size_t u = 0, v = 0;
            Real w = 0.0;
            if (!(is >> u >> v >> w)) return failStream();
            if (u >= numVertices || v >= numVertices || !std::isfinite(w) || w < 0.0) return failStream();
            parsedVerts[u].edges.push_back(WeightedEdge{v, w});
            if constexpr (!IsDirected) {
                if (u != v) {
                    parsedVerts[v].edges.push_back(WeightedEdge{u, w});
                }
            }
        }

        is.imbue(oldLoc);
        std::lock_guard lock(graph.m_mutex);
        graph.m_vertices  = std::move(parsedVerts);
        graph.m_edgeCount = numEdges;
        return is;
    }

    /** @brief Iterador inicial sobre los `GeneralNode<T>` de vertices. */
    ForwardIterator begin() const override {
        std::lock_guard lock(m_mutex);
        if (m_vertices.empty()) return ForwardIterator(nullptr, nullptr);
        Vertex* base = const_cast<Vertex*>(m_vertices.data());
        return ForwardIterator(base, base + m_vertices.size());
    }

    /** @brief Iterador sentinela de fin de vertices. */
    ForwardIterator end() const override {
        return ForwardIterator(nullptr, nullptr);
    }
};

/** @brief Alias estandar de Grafo 3D integrado con `Callable`, `Applicable` y `Searchable`. */
template <typename Traits>
using Graph = BaseGraph<Traits, Callable, Applicable, Searchable>;

/** @brief Alias de conveniencia para Grafo 3D dirigido ponderado. */
template <typename T>
using DirectedGraph = Graph<DirectedGraphTraits<T>>;

/** @brief Alias de conveniencia para Grafo 3D no dirigido ponderado. */
template <typename T>
using UndirectedGraph = Graph<UndirectedGraphTraits<T>>;

#endif
