/**
 * @file graph.h
 * @brief Grafo genérico dirigido/no dirigido con lista de adyacencia.
 *
 * El contenedor asocia a cada vértice un valor, una referencia, una posición
 * tridimensional y una lista de aristas ponderadas. Incluye recorrido por
 * orden de inserción, búsqueda A* y Dijkstra, persistencia en texto y
 * exportación a VTK/VTP para su visualización.
 */

#ifndef __GRAPH_H__
#define __GRAPH_H__
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <mutex>
#include <queue>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "../types.h"
#include "GeneralContainer.h"
#include "GeneralIterator.h"
#include "GeneralNode.h"
#include "mixins.h"

/**
 * @brief Arista tal como se expone hacia afuera del grafo.
 *
 * Se utiliza para impresión, exportación VTK y consultas de solo lectura.
 *
 * @tparam T Tipo del valor almacenado en los vértices.
 */
template <typename T>
struct GraphEdge {
    T  from;                ///< Valor del vértice origen.
    T  to;                  ///< Valor del vértice destino.
    TD weight   = 1.0;      ///< Peso de la arista.
    TB directed = false;    ///< `true` si la arista es dirigida.
};

/**
 * @brief Resultado de una búsqueda A* o Dijkstra.
 *
 * @tparam T Tipo del valor almacenado en los vértices.
 */
template <typename T>
struct GraphPath {
    TB found = false;                               ///< `true` si se encontró un camino.
    TD cost  = std::numeric_limits<TD>::infinity(); ///< Costo total del camino.
    std::vector<T> vertices;                        ///< Vértices en orden origen-destino.

    /**
     * @brief Imprime el camino y su costo.
     * @param os Flujo de salida.
     * @param path Camino que se desea imprimir.
     * @return El flujo de salida actualizado.
     */
    friend std::ostream& operator<<(std::ostream& os, const GraphPath& path) {
        if (!path.found) return os << "[sin camino]";
        os << "[";
        for (TS i = 0; i < path.vertices.size(); ++i) {
            if (i) os << " -> ";
            os << path.vertices[i];
        }
        return os << "] costo " << path.cost;
    }
};

/**
 * @brief Vértice del grafo.
 *
 * Hereda el valor y la referencia de GeneralNode y agrega:
 * - una posición tridimensional usada por las heurísticas y por VTK;
 * - una lista de adyacencia con punteros a los nodos destino.
 *
 * Las aristas guardan punteros a los vértices, por lo que siguen siendo
 * válidas aunque el valor del nodo cambie.
 *
 * @tparam T Tipo del valor almacenado.
 * @tparam _Ref Tipo de la referencia asociada.
 */
template <typename T, typename _Ref>
class GraphVertexNode : public GeneralNode<T, _Ref> {
public:
    using MySelf        = GraphVertexNode<T, _Ref>; ///< Tipo de esta clase.
    using Parent        = GeneralNode<T, _Ref>;     ///< Clase base.
    using Node          = MySelf;                   ///< Alias del tipo de nodo.
    using NodePtr       = Node*;                    ///< Puntero a un nodo.
    using value_type    = T;                        ///< Tipo del valor almacenado.
    using Ref           = _Ref;                     ///< Tipo de la referencia.

    /**
     * @brief Arista interna de la lista de adyacencia.
     */
    struct Adjacency {
        NodePtr target;     ///< Nodo destino.
        TD weight;          ///< Peso de la arista.
        TB directed;        ///< `false`: arista no dirigida (se guarda en ambos sentidos).
    };

    using AdjacencyList = std::vector<Adjacency>; ///< Contenedor de aristas salientes.

private:
    TD m_x = 0.0;          ///< Coordenada X del vértice.
    TD m_y = 0.0;          ///< Coordenada Y del vértice.
    TD m_z = 0.0;          ///< Coordenada Z del vértice.
    AdjacencyList m_adjacency; ///< Aristas salientes del vértice.

public:
    /**
     * @brief Construye un vértice vacío en el origen de coordenadas.
     */
    GraphVertexNode() : Parent(T{}, Ref{}) {}

    /**
     * @brief Construye un vértice con valor, referencia y posición.
     * @param value Valor que se almacenará en el vértice.
     * @param ref Referencia asociada al valor.
     * @param x Coordenada X (por defecto 0).
     * @param y Coordenada Y (por defecto 0).
     * @param z Coordenada Z (por defecto 0).
     */
    GraphVertexNode(const T& value, Ref ref, TD x = 0.0,
                    TD y = 0.0, TD z = 0.0)
        : Parent(value, ref), m_x(x), m_y(y), m_z(z) {}

    TD x() const { return m_x; } ///< Devuelve la coordenada X.
    TD y() const { return m_y; } ///< Devuelve la coordenada Y.
    TD z() const { return m_z; } ///< Devuelve la coordenada Z.

    /**
     * @brief Actualiza la posición tridimensional del vértice.
     * @param x Nueva coordenada X.
     * @param y Nueva coordenada Y.
     * @param z Nueva coordenada Z.
     */
    void setPosition(TD x, TD y, TD z) {
        m_x = x;
        m_y = y;
        m_z = z;
    }

    /**
     * @brief Agrega o actualiza una arista hacia @p target.
     *
     * Si ya existe una arista hacia el mismo destino, solo se actualizan su
     * peso y su condición de dirigida.
     *
     * @param target Nodo destino.
     * @param weight Peso de la arista.
     * @param directed `true` para una arista dirigida.
     */
    void setArc(NodePtr target, TD weight, TB directed) {
        for (auto& arc : m_adjacency) {
            if (arc.target == target) {
                arc.weight   = weight;
                arc.directed = directed;
                return;
            }
        }
        m_adjacency.push_back({target, weight, directed});
    }

    /**
     * @brief Elimina la arista que apunta a @p target, si existe.
     * @param target Nodo destino.
     * @return `true` si se eliminó alguna arista.
     */
    TB removeArc(NodePtr target) {
        const auto oldSize = m_adjacency.size();
        m_adjacency.erase(
            std::remove_if(m_adjacency.begin(), m_adjacency.end(),
                           [target](const Adjacency& arc) { return arc.target == target; }),
            m_adjacency.end());
        return m_adjacency.size() != oldSize;
    }

    /**
     * @brief Comprueba si existe una arista hacia @p target.
     * @param target Nodo destino.
     * @return `true` si la arista existe.
     */
    TB hasArc(NodePtr target) const {
        return std::any_of(m_adjacency.begin(), m_adjacency.end(),
                           [target](const Adjacency& arc) { return arc.target == target; });
    }

    /**
     * @brief Devuelve la lista de adyacencia del vértice.
     * @return Referencia constante a las aristas salientes.
     */
    const AdjacencyList& adjacency() const { return m_adjacency; }
};

/**
 * @brief Iterador de solo avance sobre los vértices del grafo.
 *
 * Recorre el vector de orden de inserción mantenido por el grafo, por lo que
 * no necesita que el nodo tenga punteros `next`/`prev`. El orden de recorrido
 * es el orden en que se agregaron los vértices.
 *
 * @tparam T Tipo del valor almacenado en los vértices.
 * @tparam _Ref Tipo de la referencia asociada.
 */
template <typename T, typename _Ref>
class GraphForwardIterator {
public:
    using Node              = GraphVertexNode<T, _Ref>; ///< Tipo de nodo recorrido.
    using iterator_category = std::forward_iterator_tag; ///< Categoría del iterador.
    using difference_type   = TP;                       ///< Tipo de diferencia.
    using value_type        = Node;                     ///< Tipo del valor.
    using pointer           = Node*;                    ///< Tipo del puntero.
    using reference         = Node&;                    ///< Tipo de referencia.
    using InnerIterator     = typename std::vector<Node*>::const_iterator; ///< Iterador interno.

private:
    InnerIterator m_it; ///< Posición actual dentro del vector de vértices.

public:
    /**
     * @brief Construye un iterador no asociado a ningún grafo.
     */
    GraphForwardIterator() = default;

    /**
     * @brief Construye un iterador a partir de un iterador interno.
     * @param it Iterador del vector de punteros a vértices.
     */
    explicit GraphForwardIterator(InnerIterator it) : m_it(it) {}

    reference operator*()  const { return **m_it; }   ///< Desreferencia el vértice actual.
    pointer   operator->() const { return *m_it; }    ///< Accede a los miembros del vértice actual.

    /**
     * @brief Avanza al siguiente vértice.
     * @return Referencia a este iterador.
     */
    GraphForwardIterator& operator++() {
        ++m_it;
        return *this;
    }

    /**
     * @brief Avanza al siguiente vértice conservando el valor anterior.
     * @return Copia del iterador antes del avance.
     */
    GraphForwardIterator operator++(int) {
        auto copy = *this;
        ++(*this);
        return copy;
    }

    /**
     * @brief Compara dos iteradores por posición.
     * @param a Primer iterador.
     * @param b Segundo iterador.
     * @return `true` si apuntan a la misma posición.
     */
    friend TB operator==(const GraphForwardIterator& a, const GraphForwardIterator& b) {
        return a.m_it == b.m_it;
    }

    /**
     * @brief Compara dos iteradores por desigualdad.
     * @param a Primer iterador.
     * @param b Segundo iterador.
     * @return `true` si apuntan a posiciones distintas.
     */
    friend TB operator!=(const GraphForwardIterator& a, const GraphForwardIterator& b) {
        return !(a == b);
    }
};

/**
 * @brief Tipos asociados a un grafo.
 * @tparam T Tipo del valor almacenado en los vértices.
 * @tparam _Ref Tipo de la referencia asociada.
 */
template <typename T, typename _Ref>
struct GraphTraits {
    using Node              = GraphVertexNode<T, _Ref>;      ///< Tipo de nodo del grafo.
    using ForwardIterator   = GraphForwardIterator<T, _Ref>; ///< Iterador de vértices.
};

/**
 * @brief Traits para un grafo con orden ascendente.
 * @tparam T Tipo del valor almacenado.
 * @tparam _Ref Tipo de la referencia asociada.
 */
template <typename T, typename _Ref>
struct GraphAscTraits : public AscendingTraits<T, _Ref>, public GraphTraits<T, _Ref> {};

/**
 * @brief Traits para un grafo con orden descendente.
 * @tparam T Tipo del valor almacenado.
 * @tparam _Ref Tipo de la referencia asociada.
 */
template <typename T, typename _Ref>
struct GraphDescTraits : public DescendingTraits<T, _Ref>, public GraphTraits<T, _Ref> {};

// Declaración adelantada de la implementación base del grafo.
template <typename Traits, template <typename> typename... Mixins>
class BaseGraph;

/**
 * @brief Grafo con lista de adyacencia y los mixins estándar del proyecto.
 * @tparam Traits Política de comparación y tipos asociados.
 */
template <typename Traits>
using Graph = BaseGraph<Traits, Callable, Applicable, Searchable, Printable, Readable>;

/**
 * @brief Grafo con lista de adyacencia.
 *
 * Mantiene un índice valor -> vértice, un vector con el orden de inserción y
 * aristas ponderadas dirigidas o no dirigidas. Los vértices pueden tener una
 * posición tridimensional para usar heurísticas geométricas y para exportar
 * el grafo a VTK legacy o VTP XML.
 *
 * Los métodos públicos de modificación y consulta toman el mutex recursivo
 * heredado de ContainerCore, de modo que una misma instancia puede
 * compartirse entre varios hilos. Los iteradores de begin()/end() recorren
 * el orden de inserción y no toman el mutex durante el recorrido.
 *
 * @tparam Traits Política de comparación y tipos asociados.
 * @tparam Mixins Mixins adicionales heredados de GeneralContainer.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseGraph : public GeneralContainer<Traits, Mixins...> {
public:
    using MySelf            = BaseGraph;                      ///< Tipo de esta clase.
    using Parent            = GeneralContainer<Traits, Mixins...>; ///< Clase base.
    using typename Parent::value_type;                        ///< Tipo del valor de los vértices.
    using typename Parent::Ref;                               ///< Tipo de la referencia.
    using typename Parent::Node;                              ///< Tipo de nodo.
    using NodePtr           = Node*;                          ///< Puntero a un vértice.
    using ForwardIterator   = typename Traits::ForwardIterator; ///< Iterador de vértices.
    using Compare           = typename Traits::Compare;       ///< Comparador de valores.
    using Edge              = GraphEdge<value_type>;          ///< Arista pública.
    using EdgeList          = std::vector<Edge>;              ///< Lista de aristas públicas.
    using Path              = GraphPath<value_type>;          ///< Resultado de una búsqueda.
    using VertexMap         = std::map<value_type, NodePtr, Compare>; ///< Índice valor -> vértice.

protected:
    using Parent::m_mutex;

    Compare   m_comp;              ///< Comparador usado para ordenar e indexar los vértices.
    VertexMap m_vertices;          ///< Índice valor -> vértice.
    std::vector<NodePtr> m_order;  ///< Orden de inserción usado por begin()/end().

    /**
     * @brief Determina si dos valores son equivalentes según el comparador.
     * @param a Primer valor.
     * @param b Segundo valor.
     * @return `true` si ninguno es menor que el otro.
     */
    TB sameValue(const value_type& a, const value_type& b) const {
        return !m_comp(a, b) && !m_comp(b, a);
    }

    /**
     * @brief Busca un vértice en el índice sin tomar el mutex.
     * @param value Valor del vértice buscado.
     * @return Puntero al vértice o `nullptr` si no existe.
     * @note Debe llamarse con el mutex del grafo bloqueado.
     */
    NodePtr findVertexUnlocked(const value_type& value) const {
        auto it = m_vertices.find(value);
        return it == m_vertices.end() ? nullptr : it->second;
    }

    /**
     * @brief Agrega o actualiza un vértice sin tomar el mutex.
     *
     * Si el valor ya existe se actualizan su referencia y su posición; el
     * vértice no se duplica.
     *
     * @param value Valor del vértice.
     * @param ref Referencia asociada.
     * @param x Coordenada X.
     * @param y Coordenada Y.
     * @param z Coordenada Z.
     * @return Puntero al vértice creado o actualizado.
     * @note Debe llamarse con el mutex del grafo bloqueado.
     */
    NodePtr addVertexUnlocked(const value_type& value, Ref ref,
                              TD x = 0.0, TD y = 0.0, TD z = 0.0) {
        auto it = m_vertices.find(value);
        if (it != m_vertices.end()) {
            // Si ya existe se actualiza su contenido; no se duplica el vértice.
            it->second->value() = value;
            it->second->ref()   = ref;
            it->second->setPosition(x, y, z);
            return it->second;
        }
        auto node = new Node(value, ref, x, y, z);
        m_vertices.emplace(value, node);
        m_order.push_back(node);
        return node;
    }

    /**
     * @brief Agrega una arista no dirigida sin tomar el mutex.
     * @param from Valor del vértice origen.
     * @param to Valor del vértice destino.
     * @param weight Peso de la arista.
     * @throws std::runtime_error Si alguno de los vértices no existe.
     * @note Debe llamarse con el mutex del grafo bloqueado.
     */
    void addEdgeUnlocked(const value_type& from, const value_type& to, TD weight) {
        auto fromNode = findVertexUnlocked(from);
        auto toNode   = findVertexUnlocked(to);
        if (!fromNode || !toNode)
            throw std::runtime_error("Graph::addEdge(): vertice no encontrado");
        fromNode->setArc(toNode, weight, false);
        toNode->setArc(fromNode, weight, false);
    }

    /**
     * @brief Agrega una arista dirigida sin tomar el mutex.
     * @param from Valor del vértice origen.
     * @param to Valor del vértice destino.
     * @param weight Peso de la arista.
     * @throws std::runtime_error Si alguno de los vértices no existe.
     * @note Debe llamarse con el mutex del grafo bloqueado.
     */
    void addDirectedEdgeUnlocked(const value_type& from, const value_type& to, TD weight) {
        auto fromNode = findVertexUnlocked(from);
        auto toNode   = findVertexUnlocked(to);
        if (!fromNode || !toNode)
            throw std::runtime_error("Graph::addDirectedEdge(): vertice no encontrado");
        fromNode->setArc(toNode, weight, true);
    }

    /**
     * @brief Construye la lista pública de aristas sin tomar el mutex.
     *
     * Las aristas no dirigidas se almacenan en ambos sentidos, pero se
     * reportan una sola vez.
     *
     * @return Lista de aristas del grafo.
     * @note Debe llamarse con el mutex del grafo bloqueado.
     */
    EdgeList edgesUnlocked() const {
        EdgeList result;
        for (auto node : m_order) {
            const value_type from = node->getValue();
            for (const auto& arc : node->adjacency()) {
                const value_type to = arc.target->getValue();
                if (arc.directed) {
                    result.push_back({from, to, arc.weight, true});
                } else {
                    // Las aristas no dirigidas se guardan en ambos sentidos:
                    // se reportan una sola vez.
                    if (sameValue(from, to) || m_comp(from, to))
                        result.push_back({from, to, arc.weight, false});
                }
            }
        }
        return result;
    }

    /**
     * @brief Libera todos los vértices sin tomar el mutex.
     * @note Debe llamarse con el mutex del grafo bloqueado.
     */
    void clearUnlocked() {
        for (auto node : m_order) delete node;
        m_order.clear();
        m_vertices.clear();
    }

    /**
     * @brief Copia en profundidad otro grafo sin tomar el mutex.
     * @param other Grafo de origen.
     * @note Debe llamarse con los mutex de ambos grafos bloqueados.
     */
    void cloneFromUnlocked(const MySelf& other) {
        std::map<NodePtr, NodePtr> cloned;
        for (auto source : other.m_order) {
            auto copy = new Node(source->getValue(), source->getRef(),
                                 source->x(), source->y(), source->z());
            m_vertices.emplace(copy->getValue(), copy);
            m_order.push_back(copy);
            cloned[source] = copy;
        }
        for (auto source : other.m_order) {
            auto copy = cloned[source];
            for (const auto& arc : source->adjacency()) {
                auto target = cloned.find(arc.target);
                if (target != cloned.end())
                    copy->setArc(target->second, arc.weight, arc.directed);
            }
        }
    }

    /**
     * @brief Reconstruye el índice valor -> vértice tras cambiar valores.
     * @note Debe llamarse con el mutex del grafo bloqueado.
     */
    void rebuildIndexUnlocked() {
        m_vertices.clear();
        for (auto node : m_order)
            m_vertices.emplace(node->getValue(), node);
    }

public:
    /**
     * @brief Construye un grafo vacío.
     */
    BaseGraph() : m_comp(), m_vertices(m_comp), m_order() {}

    /**
     * @brief Construye una copia profunda de otro grafo.
     * @param another Grafo que se desea copiar.
     */
    BaseGraph(const BaseGraph& another)
        : ContainerCore<Traits>(), Parent(), m_comp(another.m_comp),
          m_vertices(another.m_comp), m_order() {
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        cloneFromUnlocked(another);
    }

    /**
     * @brief Transfiere los vértices y aristas de otro grafo.
     *
     * El grafo de origen queda vacío pero conserva sus recursos básicos.
     *
     * @param another Grafo del que se mueve el contenido.
     */
    BaseGraph(BaseGraph&& another) noexcept
        : ContainerCore<Traits>(), Parent(), m_comp(another.m_comp),
          m_vertices(another.m_comp), m_order() {
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        m_vertices = std::move(another.m_vertices);
        m_order    = std::move(another.m_order);
        another.m_vertices.clear();
        another.m_order.clear();
    }

    /**
     * @brief Asigna una copia profunda de otro grafo.
     * @param another Grafo de origen.
     * @return Referencia a este grafo.
     */
    BaseGraph& operator=(const BaseGraph& another) {
        if (this == &another) return *this;
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        clearUnlocked();
        m_comp     = another.m_comp;
        m_vertices = VertexMap(m_comp);
        cloneFromUnlocked(another);
        return *this;
    }

    /**
     * @brief Transfiere el contenido de otro grafo a este.
     * @param another Grafo de origen; queda vacío tras la operación.
     * @return Referencia a este grafo.
     */
    BaseGraph& operator=(BaseGraph&& another) noexcept {
        if (this == &another) return *this;
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        clearUnlocked();
        m_comp     = another.m_comp;
        m_vertices = std::move(another.m_vertices);
        m_order    = std::move(another.m_order);
        another.m_vertices.clear();
        another.m_order.clear();
        return *this;
    }

    /**
     * @brief Libera todos los vértices del grafo.
     */
    virtual ~BaseGraph() { clear(); }

    /**
     * @brief Elimina todos los vértices y todas las aristas.
     */
    void clear() override {
        std::lock_guard lock(this->m_mutex);
        clearUnlocked();
    }

    /**
     * @brief Agrega un vértice sin posición explícita.
     *
     * Implementa el requisito de inserción de ContainerCore.
     *
     * @param value Valor del vértice.
     * @param ref Referencia asociada.
     */
    void push_back(const value_type& value, Ref ref) override {
        addVertex(value, ref);
    }

    /**
     * @brief Agrega o actualiza un vértice con una posición tridimensional.
     *
     * Si el valor ya existe, se actualizan su referencia y su posición.
     *
     * @param value Valor del vértice.
     * @param ref Referencia asociada.
     * @param x Coordenada X.
     * @param y Coordenada Y.
     * @param z Coordenada Z.
     */
    void addVertex(const value_type& value, Ref ref,
                   TD x = 0.0, TD y = 0.0, TD z = 0.0) {
        std::lock_guard lock(this->m_mutex);
        addVertexUnlocked(value, ref, x, y, z);
    }

    /**
     * @brief Agrega una arista no dirigida entre dos vértices existentes.
     * @param from Valor del vértice origen.
     * @param to Valor del vértice destino.
     * @param weight Peso de la arista (por defecto 1.0).
     * @throws std::runtime_error Si alguno de los vértices no existe.
     */
    void addEdge(const value_type& from, const value_type& to, TD weight = 1.0) {
        std::lock_guard lock(this->m_mutex);
        addEdgeUnlocked(from, to, weight);
    }

    /**
     * @brief Agrega una arista dirigida desde @p from hacia @p to.
     * @param from Valor del vértice origen.
     * @param to Valor del vértice destino.
     * @param weight Peso de la arista (por defecto 1.0).
     * @throws std::runtime_error Si alguno de los vértices no existe.
     */
    void addDirectedEdge(const value_type& from, const value_type& to, TD weight = 1.0) {
        std::lock_guard lock(this->m_mutex);
        addDirectedEdgeUnlocked(from, to, weight);
    }

    /**
     * @brief Elimina la arista entre dos vértices, si existe.
     *
     * Si la arista es no dirigida se elimina en ambos sentidos.
     *
     * @param from Valor del vértice origen.
     * @param to Valor del vértice destino.
     * @return `true` si se eliminó al menos una arista.
     */
    TB removeEdge(const value_type& from, const value_type& to) {
        std::lock_guard lock(this->m_mutex);
        auto fromNode = findVertexUnlocked(from);
        auto toNode   = findVertexUnlocked(to);
        if (!fromNode || !toNode) return false;
        TB removed = fromNode->removeArc(toNode);
        if (fromNode != toNode)
            removed = toNode->removeArc(fromNode) || removed;
        return removed;
    }

    /**
     * @brief Elimina un vértice y todas las aristas que lo tocan.
     * @param value Valor del vértice que se desea eliminar.
     * @return `true` si el vértice existía y fue eliminado.
     */
    TB removeVertex(const value_type& value) {
        std::lock_guard lock(this->m_mutex);
        auto node = findVertexUnlocked(value);
        if (!node) return false;
        for (auto other : m_order) {
            if (other != node) other->removeArc(node);
        }
        m_order.erase(std::remove(m_order.begin(), m_order.end(), node), m_order.end());
        m_vertices.erase(value);
        delete node;
        return true;
    }

    /**
     * @brief Comprueba si existe una arista de @p from a @p to.
     * @param from Valor del vértice origen.
     * @param to Valor del vértice destino.
     * @return `true` si ambos vértices existen y están conectados.
     */
    TB hasEdge(const value_type& from, const value_type& to) const {
        std::lock_guard lock(this->m_mutex);
        auto fromNode = findVertexUnlocked(from);
        auto toNode   = findVertexUnlocked(to);
        return fromNode && toNode && fromNode->hasArc(toNode);
    }

    /**
     * @brief Busca el nodo asociado a un valor.
     * @param value Valor del vértice buscado.
     * @return Puntero al nodo, o `nullptr` si no existe.
     * @warning El puntero queda inválido si se elimina el vértice o se
     *          destruye el grafo.
     */
    NodePtr findNodePtr(const value_type& value) {
        std::lock_guard lock(this->m_mutex);
        return findVertexUnlocked(value);
    }

    /**
     * @brief Busca el nodo asociado a un valor en un grafo constante.
     * @param value Valor del vértice buscado.
     * @return Puntero constante al nodo, o `nullptr` si no existe.
     * @warning El puntero queda inválido si se elimina el vértice o se
     *          destruye el grafo.
     */
    const Node* findNodePtr(const value_type& value) const {
        std::lock_guard lock(this->m_mutex);
        return findVertexUnlocked(value);
    }

    /**
     * @brief Devuelve la cantidad de vértices del grafo.
     * @return Número de vértices.
     */
    TS size() const {
        std::lock_guard lock(this->m_mutex);
        return m_order.size();
    }

    /**
     * @brief Devuelve una copia de todas las aristas del grafo.
     *
     * Las aristas no dirigidas aparecen una sola vez.
     *
     * @return Lista de aristas.
     */
    EdgeList edges() const {
        std::lock_guard lock(this->m_mutex);
        return edgesUnlocked();
    }

    /**
     * @brief Devuelve un iterador al primer vértice en orden de inserción.
     * @return Iterador al inicio del recorrido.
     */
    ForwardIterator begin() const override { return ForwardIterator(m_order.cbegin()); }

    /**
     * @brief Devuelve un iterador al final del recorrido.
     * @return Iterador pasado el último vértice.
     */
    ForwardIterator end()   const override { return ForwardIterator(m_order.cend()); }

    /**
     * @brief Aplica una función a todos los nodos y reconstruye el índice.
     *
     * Si la función modifica los valores, el índice valor -> vértice debe
     * reconstruirse. Las aristas guardan punteros, así que siguen siendo
     * válidas aunque cambien los valores.
     *
     * @tparam Func Tipo de la función o callable.
     * @tparam Args Tipos de los argumentos adicionales.
     * @param func Función que se aplica a cada nodo.
     * @param args Argumentos adicionales para @p func.
     */
    template <typename Func, typename... Args>
    void ApplyFunction(Func func, Args&&... args) {
        std::lock_guard lock(this->m_mutex);
        Parent::ApplyFunction(std::forward<Func>(func), std::forward<Args>(args)...);
        rebuildIndexUnlocked();
    }

    /**
     * @brief Heurística de distancia euclidiana entre dos vértices.
     * @param a Vértice de origen.
     * @param b Vértice de destino.
     * @return Distancia euclidiana entre las posiciones de @p a y @p b.
     */
    static TD euclideanHeuristic(const Node& a, const Node& b) {
        const TD dx = a.x() - b.x();
        const TD dy = a.y() - b.y();
        const TD dz = a.z() - b.z();
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    }

    /**
     * @brief Heurística de distancia Manhattan entre dos vértices.
     * @param a Vértice de origen.
     * @param b Vértice de destino.
     * @return Suma de las diferencias absolutas por coordenada.
     */
    static TD manhattanHeuristic(const Node& a, const Node& b) {
        return std::abs(a.x() - b.x()) + std::abs(a.y() - b.y()) + std::abs(a.z() - b.z());
    }

    /**
     * @brief Heurística de distancia Chebyshev entre dos vértices.
     * @param a Vértice de origen.
     * @param b Vértice de destino.
     * @return Máxima diferencia absoluta por coordenada.
     */
    static TD chebyshevHeuristic(const Node& a, const Node& b) {
        return std::max({std::abs(a.x() - b.x()),
                         std::abs(a.y() - b.y()),
                         std::abs(a.z() - b.z())});
    }

    /**
     * @brief Busca el camino de menor costo con A* y heurística euclidiana.
     * @param start Valor del vértice origen.
     * @param goal Valor del vértice destino.
     * @return Camino encontrado, o un resultado vacío si no existe.
     */
    Path astar(const value_type& start, const value_type& goal) const {
        return astar(start, goal, [](const Node& a, const Node& b) {
            return euclideanHeuristic(a, b);
        });
    }

    /**
     * @brief Busca el camino de menor costo con A* y una heurística dada.
     *
     * La heurística debe ser admisible para garantizar el camino óptimo.
     * Si no hay camino, el resultado devuelto tiene `found == false`.
     *
     * @tparam Heuristic Tipo del callable de heurística.
     * @param start Valor del vértice origen.
     * @param goal Valor del vértice destino.
     * @param heuristic Función `TD(const Node&, const Node&)` que estima el
     *        costo restante desde el primer nodo hasta el segundo.
     * @return Camino encontrado, o un resultado vacío si no existe.
     */
    template <typename Heuristic>
    Path astar(const value_type& start, const value_type& goal,
               Heuristic heuristic) const {
        std::lock_guard lock(this->m_mutex);

        Path result;
        auto startIt = m_vertices.find(start);
        auto goalIt  = m_vertices.find(goal);
        if (startIt == m_vertices.end() || goalIt == m_vertices.end())
            return result;

        auto goalNode = goalIt->second;

        using ScoreMap = std::map<value_type, TD, Compare>;
        using PrevMap  = std::map<value_type, value_type, Compare>;
        ScoreMap gScore(m_comp);
        PrevMap  cameFrom(m_comp);

        struct Item {
            TD         f;
            value_type value;
        };
        struct ItemCompare {
            Compare comp;
            TB operator()(const Item& a, const Item& b) const {
                if (a.f > b.f) return true;
                if (a.f < b.f) return false;
                return comp(b.value, a.value);
            }
        };

        std::priority_queue<Item, std::vector<Item>, ItemCompare> open(ItemCompare{m_comp});
        gScore.emplace(start, 0.0);
        open.push({heuristic(*startIt->second, *goalNode), start});

        TB found = false;
        while (!open.empty()) {
            auto [f, current] = open.top();
            open.pop();

            auto gIt = gScore.find(current);
            if (gIt == gScore.end()) continue;

            auto currentIt = m_vertices.find(current);
            if (currentIt == m_vertices.end()) continue;

            const TD g = gIt->second;
            const TD h = heuristic(*currentIt->second, *goalNode);
            if (f > g + h + 1e-12) continue; // entrada obsoleta en la cola

            if (sameValue(current, goal)) {
                found = true;
                break;
            }

            for (const auto& arc : currentIt->second->adjacency()) {
                const TD tentative = g + arc.weight;
                auto nextIt = gScore.find(arc.target->getValue());
                if (nextIt == gScore.end() || tentative < nextIt->second) {
                    gScore[arc.target->getValue()] = tentative;
                    cameFrom[arc.target->getValue()] = current;
                    open.push({tentative + heuristic(*arc.target, *goalNode),
                               arc.target->getValue()});
                }
            }
        }

        if (!found) return result;

        result.found = true;
        result.cost  = gScore.at(goal);
        for (auto current = goal;; current = cameFrom.at(current)) {
            result.vertices.push_back(current);
            if (sameValue(current, start)) break;
        }
        std::reverse(result.vertices.begin(), result.vertices.end());
        return result;
    }

    /**
     * @brief Busca el camino de menor costo con Dijkstra.
     *
     * Se implementa como A* con heurística cero, por lo que comparte el mismo
     * criterio de optimalidad y de representación del resultado.
     *
     * @param start Valor del vértice origen.
     * @param goal Valor del vértice destino.
     * @return Camino encontrado, o un resultado vacío si no existe.
     */
    Path dijkstra(const value_type& start, const value_type& goal) const {
        return astar(start, goal, [](const Node&, const Node&) { return 0.0; });
    }

private:
    /**
     * @brief Punto de la exportación VTK/VTP.
     */
    struct VtkPointInfo {
        TD x;                   ///< Coordenada X.
        TD y;                   ///< Coordenada Y.
        TD z;                   ///< Coordenada Z.
        TL vertexId;            ///< Índice del vértice, o -1 para un punto auxiliar.
        TL degree;              ///< Grado total del vértice.
        TL inDegree;            ///< Grado de entrada.
        TL outDegree;           ///< Grado de salida.
        TX onPath;              ///< 1 si el punto pertenece al camino resaltado.
        std::string label;      ///< Etiqueta del nodo; vacía para puntos auxiliares.
    };

    /**
     * @brief Celda de la exportación VTK/VTP.
     */
    struct VtkCellInfo {
        TX kind;                ///< 0 vértice, 1 arista, 2 rombo, 3 ciudad, 4 distancia.
        TD weight;              ///< Peso de la arista, o 0 para otras celdas.
        TX directed;            ///< 1 si la arista es dirigida.
        TL edgeId;              ///< Índice de la arista, o -1 para otras celdas.
        TL edgeFrom;            ///< Vértice origen, o -1 para otras celdas.
        TL edgeTo;              ///< Vértice destino, o -1 para otras celdas.
        TX onPath;              ///< 1 si la celda pertenece al camino resaltado.
        std::string label;      ///< Etiqueta de la celda; vacía para celdas auxiliares.
    };

    /**
     * @brief Cuadro de cuatro puntos usado para marcar un nodo o dibujar texto.
     */
    struct VtkQuadInfo {
        TS a;                   ///< Primer punto del cuadro.
        TS b;                   ///< Segundo punto del cuadro.
        TS c;                   ///< Tercer punto del cuadro.
        TS d;                   ///< Cuarto punto del cuadro.
    };

    /**
     * @brief Datos comunes a las exportaciones VTK legacy y VTP.
     */
    struct VtkExportData {
        TS vertexCount = 0;                     ///< Número de vértices originales.
        std::vector<VtkPointInfo> points;       ///< Puntos originales, rombos y glifos.
        std::vector<std::pair<TS, TS>> lines;   ///< Aristas como pares de índices.
        std::vector<VtkQuadInfo> markers;       ///< Rombos de los nodos.
        std::vector<VtkQuadInfo> labelQuads;    ///< Cuadros que forman las etiquetas.
        std::vector<VtkCellInfo> cells;         ///< Celdas en orden vértices, aristas, rombos y texto.
        std::vector<TL> refs;                   ///< Referencias por punto si `Ref` es aritmética.
    };

    /**
     * @brief Obtiene las filas de bits de un glifo de la fuente 5x7.
     *
     * La fuente es deliberadamente pequeña y solo cubre mayúsculas, dígitos y
     * los signos usados por las etiquetas del grafo. Cada fila emplea los cinco
     * bits menos significativos, de izquierda a derecha.
     *
     * @param ch Carácter que se desea dibujar.
     * @param rows Filas del glifo, de arriba a abajo.
     */
    static void vtkGlyphRows(char ch, unsigned char (&rows)[7]) {
        static constexpr struct Glyph {
            char code;
            unsigned char rows[7];
        } glyphs[] = {
            {'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
            {'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
            {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}},
            {'D', {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E}},
            {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
            {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
            {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}},
            {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
            {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}},
            {'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}},
            {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}},
            {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
            {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
            {'N', {0x11, 0x19, 0x19, 0x15, 0x13, 0x13, 0x11}},
            {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
            {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
            {'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}},
            {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
            {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
            {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
            {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
            {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
            {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11}},
            {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
            {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}},
            {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
            {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
            {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
            {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}},
            {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}},
            {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
            {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
            {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
            {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
            {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}},
            {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
            {'_', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F}},
            {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}},
            {'+', {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}},
            {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C}},
            {':', {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}},
            {'/', {0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10}},
            {' ', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
        };

        for (auto& row : rows) row = 0;
        for (const auto& glyph : glyphs) {
            if (glyph.code != ch) continue;
            for (TS i = 0; i < 7; ++i) rows[i] = glyph.rows[i];
            return;
        }
    }

    /**
     * @brief Calcula el ancho de una cadena con la fuente 5x7.
     * @param text Texto que se desea medir.
     * @param pixel Lado de un píxel de texto.
     * @return Ancho total en unidades del grafo.
     */
    static TD vtkTextWidth(const std::string& text, TD pixel) {
        if (text.empty()) return 0.0;
        return (static_cast<TD>(text.size()) * 6.0 - 1.0) * pixel;
    }

    /**
     * @brief Añade a la exportación el texto dibujado como pequeños cuadros.
     *
     * Cada píxel encendido del glifo se convierte en un polígono de cuatro
     * puntos. Así las etiquetas se ven en cualquier visor VTK, sin necesidad
     * de activar el filtro Label de ParaView. El texto se centra en
     * (@p centerX, @p centerY) y se sitúa ligeramente por delante del plano
     * del grafo para evitar el z-fighting.
     *
     * @param text Texto que se desea dibujar.
     * @param centerX Coordenada X del centro del texto.
     * @param centerY Coordenada Y del centro del texto.
     * @param z Coordenada Z del texto.
     * @param pixel Lado de un píxel de texto.
     * @param kind Tipo de celda: 3 para ciudades, 4 para distancias.
     * @param edgeId Arista asociada, o -1 para una etiqueta de nodo.
     * @param edgeFrom Vértice origen asociado, o -1.
     * @param edgeTo Vértice destino asociado, o -1.
     * @param weight Peso asociado, o 0 para una etiqueta de nodo.
     * @param points Puntos de la exportación.
     * @param quads Cuadros de texto de la exportación.
     * @param refs Referencias por punto; se añaden ceros si @p trackRefs.
     * @param cells Celdas de la exportación.
     * @param trackRefs Indica si se deben mantener las referencias por punto.
     */
    static void appendVtkTextGeometry(
        const std::string& text, TD centerX, TD centerY, TD z, TD pixel,
        TX kind, TL edgeId, TL edgeFrom, TL edgeTo, TD weight,
        std::vector<VtkPointInfo>& points, std::vector<VtkQuadInfo>& quads,
        std::vector<TL>& refs, std::vector<VtkCellInfo>& cells,
        bool trackRefs) {
        if (text.empty() || pixel <= 0.0) return;

        const TD width = vtkTextWidth(text, pixel);
        const TD height = 7.0 * pixel;
        const TD left = centerX - width * 0.5;
        const TD top = centerY + height * 0.5;

        for (TS i = 0; i < text.size(); ++i) {
            char ch = text[i];
            if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');

            unsigned char rows[7];
            vtkGlyphRows(ch, rows);
            const TD charLeft = left + static_cast<TD>(i) * 6.0 * pixel;

            for (TX row = 0; row < 7; ++row) {
                for (TX col = 0; col < 5; ++col) {
                    if ((rows[row] & (1u << (4 - col))) == 0) continue;

                    const TD x = charLeft + static_cast<TD>(col) * pixel;
                    const TD y = top - static_cast<TD>(row + 1) * pixel;
                    const TS base = points.size();

                    points.push_back({x, y, z, -1, 0, 0, 0, 0, ""});
                    points.push_back({x + pixel, y, z, -1, 0, 0, 0, 0, ""});
                    points.push_back({x + pixel, y + pixel, z, -1, 0, 0, 0, 0, ""});
                    points.push_back({x, y + pixel, z, -1, 0, 0, 0, 0, ""});
                    quads.push_back({base, base + 1, base + 2, base + 3});
                    cells.push_back({kind, weight, 0, edgeId, edgeFrom, edgeTo, 0, ""});

                    if (trackRefs) {
                        refs.push_back(0);
                        refs.push_back(0);
                        refs.push_back(0);
                        refs.push_back(0);
                    }
                }
            }
        }
    }

    /**
     * @brief Reúne la geometría y los metadatos que se exportan a VTK.
     *
     * Los puntos originales aparecen primero y después cuatro puntos por nodo
     * que forman los rombos visuales. Las celdas se ordenan como vértices,
     * aristas y rombos. Las etiquetas de los puntos auxiliares quedan vacías
     * para no duplicar los nombres en el filtro Label de ParaView.
     *
     * @param path Camino que se desea resaltar; por defecto, ninguno.
     * @return Datos preparados para escribir en formato legacy o XML.
     * @note Debe llamarse con el mutex del grafo bloqueado.
     */
    VtkExportData buildVtkExportData(const Path& path) const {
        VtkExportData data;
        const TS vertexCount = m_order.size();
        data.vertexCount = vertexCount;
        const auto edgeList = edgesUnlocked();

        std::map<value_type, TS, Compare> index(m_comp);
        for (TS i = 0; i < vertexCount; ++i)
            index.emplace(m_order[i]->getValue(), i);

        std::vector<TX> pointOnPath(vertexCount, 0);
        if (path.found) {
            for (const auto& value : path.vertices) {
                auto it = index.find(value);
                if (it != index.end()) pointOnPath[it->second] = 1;
            }
        }

        auto isPathEdge = [&](const Edge& edge) {
            if (!path.found) return false;
            for (TS i = 0; i + 1 < path.vertices.size(); ++i) {
                const auto& a = path.vertices[i];
                const auto& b = path.vertices[i + 1];
                if (edge.directed) {
                    if (sameValue(edge.from, a) && sameValue(edge.to, b)) return true;
                } else {
                    if ((sameValue(edge.from, a) && sameValue(edge.to, b)) ||
                        (sameValue(edge.from, b) && sameValue(edge.to, a)))
                        return true;
                }
            }
            return false;
        };

        std::vector<TL> degree(vertexCount, 0);
        std::vector<TL> inDegree(vertexCount, 0);
        std::vector<TL> outDegree(vertexCount, 0);

        std::vector<std::pair<TS, TS>> lines;
        std::vector<TX> lineOnPath;
        std::vector<TD> lineWeight;
        std::vector<TX> lineDirected;
        std::vector<TL> lineFrom;
        std::vector<TL> lineTo;
        std::vector<std::string> lineLabel;
        lines.reserve(edgeList.size());
        lineOnPath.reserve(edgeList.size());
        lineWeight.reserve(edgeList.size());
        lineDirected.reserve(edgeList.size());
        lineFrom.reserve(edgeList.size());
        lineTo.reserve(edgeList.size());
        lineLabel.reserve(edgeList.size());

        for (const auto& edge : edgeList) {
            auto from = index.find(edge.from);
            auto to   = index.find(edge.to);
            if (from == index.end() || to == index.end()) continue;

            const TS fromIndex = from->second;
            const TS toIndex   = to->second;

            lines.emplace_back(fromIndex, toIndex);
            lineOnPath.push_back(isPathEdge(edge) ? 1 : 0);
            lineWeight.push_back(edge.weight);
            lineDirected.push_back(edge.directed ? 1 : 0);
            lineFrom.push_back(static_cast<TL>(fromIndex));
            lineTo.push_back(static_cast<TL>(toIndex));

            std::ostringstream label;
            label << edge.from << (edge.directed ? " -> " : " -- ")
                  << edge.to << " [" << edge.weight << "]";
            lineLabel.push_back(label.str());

            if (edge.directed) {
                ++outDegree[fromIndex];
                ++inDegree[toIndex];
            } else {
                // En un grafo no dirigido no hay una orientación real: se
                // refleja el grado en ambos contadores para que sean útiles.
                ++outDegree[fromIndex];
                ++outDegree[toIndex];
                ++inDegree[fromIndex];
                ++inDegree[toIndex];
            }
            ++degree[fromIndex];
            ++degree[toIndex];
        }

        TD minX = 0.0, maxX = 0.0;
        TD minY = 0.0, maxY = 0.0;
        TD minZ = 0.0, maxZ = 0.0;
        if (vertexCount > 0) {
            minX = maxX = m_order[0]->x();
            minY = maxY = m_order[0]->y();
            minZ = maxZ = m_order[0]->z();
            for (auto node : m_order) {
                minX = std::min(minX, node->x());
                maxX = std::max(maxX, node->x());
                minY = std::min(minY, node->y());
                maxY = std::max(maxY, node->y());
                minZ = std::min(minZ, node->z());
                maxZ = std::max(maxZ, node->z());
            }
        }
        const TD span = std::max({maxX - minX, maxY - minY, maxZ - minZ});
        const TD markerRadius = span > 0.0 ? span * 0.012 : 1.0;

        auto nodeLabel = [](const value_type& value) {
            std::ostringstream label;
            label << std::setprecision(17) << value;
            return label.str();
        };

        data.points.reserve(vertexCount * 5);
        data.markers.reserve(vertexCount);
        data.cells.reserve(vertexCount * 2 + lines.size());
        if constexpr (std::is_arithmetic_v<Ref>)
            data.refs.reserve(vertexCount * 5);

        for (TS i = 0; i < vertexCount; ++i) {
            auto node = m_order[i];
            data.points.push_back({node->x(), node->y(), node->z(),
                                   static_cast<TL>(i), degree[i], inDegree[i],
                                   outDegree[i], pointOnPath[i],
                                   nodeLabel(node->getValue())});
            if constexpr (std::is_arithmetic_v<Ref>)
                data.refs.push_back(static_cast<TL>(node->getRef()));
        }

        // Cuatro puntos por nodo: derecha, arriba, izquierda y abajo.
        for (TS i = 0; i < vertexCount; ++i) {
            auto node = m_order[i];
            const TS base = vertexCount + i * 4;
            const TX onPath = pointOnPath[i];
            data.points.push_back({node->x() + markerRadius, node->y(),
                                   node->z(), -1, 0, 0, 0, onPath, ""});
            data.points.push_back({node->x(), node->y() + markerRadius,
                                   node->z(), -1, 0, 0, 0, onPath, ""});
            data.points.push_back({node->x() - markerRadius, node->y(),
                                   node->z(), -1, 0, 0, 0, onPath, ""});
            data.points.push_back({node->x(), node->y() - markerRadius,
                                   node->z(), -1, 0, 0, 0, onPath, ""});
            if constexpr (std::is_arithmetic_v<Ref>) {
                data.refs.push_back(0);
                data.refs.push_back(0);
                data.refs.push_back(0);
                data.refs.push_back(0);
            }
            data.markers.push_back({base, base + 1, base + 2, base + 3});
        }

        for (TS i = 0; i < vertexCount; ++i) {
            data.cells.push_back({0, 0.0, 0, -1, -1, -1, pointOnPath[i],
                                  nodeLabel(m_order[i]->getValue())});
        }
        for (TS i = 0; i < lines.size(); ++i) {
            data.cells.push_back({1, lineWeight[i], lineDirected[i],
                                  static_cast<TL>(i), lineFrom[i], lineTo[i],
                                  lineOnPath[i], lineLabel[i]});
        }
        for (TS i = 0; i < vertexCount; ++i) {
            data.cells.push_back({2, 0.0, 0, -1, -1, -1, pointOnPath[i], ""});
        }

        // Las etiquetas se dibujan como glifos 5x7 para que las ciudades y las
        // distancias se vean directamente en el archivo, sin depender del
        // filtro Label de ParaView. El texto se coloca ligeramente por delante
        // del plano del grafo para evitar el z-fighting.
        constexpr bool trackRefs = std::is_arithmetic_v<Ref>;
        const TD labelPixel = markerRadius / 7.0;
        const TD labelZOffset = markerRadius * 0.15;

        for (TS i = 0; i < vertexCount; ++i) {
            const std::string label = nodeLabel(m_order[i]->getValue());
            const TD width = vtkTextWidth(label, labelPixel);
            const TD centerX = m_order[i]->x() + markerRadius * 1.35 +
                               width * 0.5;
            appendVtkTextGeometry(
                label, centerX, m_order[i]->y(),
                m_order[i]->z() + labelZOffset, labelPixel, 3, -1, -1, -1,
                0.0, data.points, data.labelQuads, data.refs, data.cells,
                trackRefs);
        }

        for (TS i = 0; i < lines.size(); ++i) {
            const TS from = lines[i].first;
            const TS to   = lines[i].second;
            const auto& a = data.points[from];
            const auto& b = data.points[to];
            const TD dx = b.x - a.x;
            const TD dy = b.y - a.y;
            const TD length = std::hypot(dx, dy);
            if (length <= 0.0) continue;

            std::ostringstream label;
            label << std::setprecision(6) << lineWeight[i];

            // Desplaza el peso hacia un lado de la arista para no taparla.
            const TD normalX = -dy / length;
            const TD normalY = dx / length;
            const TD centerX = (a.x + b.x) * 0.5 +
                               normalX * markerRadius * 1.25;
            const TD centerY = (a.y + b.y) * 0.5 +
                               normalY * markerRadius * 1.25;
            appendVtkTextGeometry(
                label.str(), centerX, centerY,
                (a.z + b.z) * 0.5 + labelZOffset, labelPixel, 4,
                static_cast<TL>(i), lineFrom[i], lineTo[i], lineWeight[i],
                data.points, data.labelQuads, data.refs, data.cells,
                trackRefs);
        }

        data.lines = std::move(lines);
        return data;
    }

public:
    /**
     * @brief Escribe el grafo en un archivo VTK legacy (POLYDATA).
     *
     * El archivo puede abrirse con ParaView. Además de la geometría, se
     * exportan arrays para colorear y etiquetar el grafo:
     *
     * - En los puntos: `ref` (si es aritmética), `vertex_id`, `degree`,
     *   `in_degree`, `out_degree`, `on_path` y la etiqueta `node_label`.
     *   En grafos no dirigidos, `in_degree` y `out_degree` coinciden con el
     *   número de aristas incidentes.
     * - En las celdas: `cell_kind`, `weight`, `directed`, `edge_id`,
     *   `edge_from`, `edge_to`, `on_path` y la etiqueta `edge_label`.
     *   `cell_kind` vale 0 para los vértices, 1 para las aristas, 2 para
     *   los pequeños rombos que hacen visibles los nodos, 3 para los glifos
     *   de las ciudades y 4 para los glifos de las distancias.
     *
     * Los nodos se escriben como celdas `VERTICES` y además como pequeños
     * rombos poligonales. Así se ven tanto en la representación Surface como
     * en Points de ParaView. Las ciudades se dibujan junto a cada nodo y los
     * pesos en el centro de cada arista mediante glifos 5x7, de modo que las
     * etiquetas se ven sin activar ningún filtro. En el filtro Label también
     * se pueden usar `node_label` o `edge_label`; los escalares permiten
     * colorear nodos y aristas. El escalar `on_path` resalta el camino
     * indicado.
     *
     * @param filename Ruta del archivo VTK que se desea crear.
     * @param path Camino que se desea resaltar; por defecto, ninguno.
     * @throws std::runtime_error Si no se puede abrir @p filename.
     */
    void writeVTK(const std::string& filename, const Path& path = Path{}) const {
        std::lock_guard lock(this->m_mutex);
        const VtkExportData data = buildVtkExportData(path);

        std::ofstream out(filename);
        if (!out)
            throw std::runtime_error("Graph::writeVTK(): no se pudo abrir " + filename);

        out << std::setprecision(17);
        out << "# vtk DataFile Version 3.0\n";
        out << "Graph visualization\n";
        out << "ASCII\n";
        out << "DATASET POLYDATA\n";
        out << "POINTS " << data.points.size() << " double\n";
        for (const auto& point : data.points)
            out << point.x << " " << point.y << " " << point.z << "\n";

        out << "VERTICES " << data.vertexCount << " " << data.vertexCount * 2 << "\n";
        for (TS i = 0; i < data.vertexCount; ++i)
            out << "1 " << i << "\n";

        out << "LINES " << data.lines.size() << " " << data.lines.size() * 3 << "\n";
        for (const auto& line : data.lines)
            out << "2 " << line.first << " " << line.second << "\n";

        const TS quadCount = data.markers.size() + data.labelQuads.size();
        out << "POLYGONS " << quadCount << " " << quadCount * 5 << "\n";
        for (const auto& marker : data.markers)
            out << "4 " << marker.a << " " << marker.b << " "
                << marker.c << " " << marker.d << "\n";
        for (const auto& quad : data.labelQuads)
            out << "4 " << quad.a << " " << quad.b << " "
                << quad.c << " " << quad.d << "\n";

        if (!data.points.empty()) {
            out << "POINT_DATA " << data.points.size() << "\n";
            if constexpr (std::is_arithmetic_v<Ref>) {
                out << "SCALARS ref long 1\n";
                out << "LOOKUP_TABLE default\n";
                for (auto ref : data.refs) out << ref << "\n";
            }

            out << "SCALARS vertex_id long 1\n";
            out << "LOOKUP_TABLE default\n";
            for (const auto& point : data.points) out << point.vertexId << "\n";

            out << "SCALARS degree long 1\n";
            out << "LOOKUP_TABLE default\n";
            for (const auto& point : data.points) out << point.degree << "\n";

            out << "SCALARS in_degree long 1\n";
            out << "LOOKUP_TABLE default\n";
            for (const auto& point : data.points) out << point.inDegree << "\n";

            out << "SCALARS out_degree long 1\n";
            out << "LOOKUP_TABLE default\n";
            for (const auto& point : data.points) out << point.outDegree << "\n";

            out << "SCALARS on_path int 1\n";
            out << "LOOKUP_TABLE default\n";
            for (const auto& point : data.points) out << point.onPath << "\n";

            out << "FIELD FieldData 1\n";
            out << "node_label 1 " << data.points.size() << " string\n";
            for (const auto& point : data.points) out << point.label << "\n";
        }

        if (!data.cells.empty()) {
            out << "CELL_DATA " << data.cells.size() << "\n";
            out << "SCALARS cell_kind int 1\n";
            out << "LOOKUP_TABLE default\n";
            for (const auto& cell : data.cells) out << cell.kind << "\n";

            out << "SCALARS weight double 1\n";
            out << "LOOKUP_TABLE default\n";
            for (const auto& cell : data.cells) out << cell.weight << "\n";

            out << "SCALARS directed int 1\n";
            out << "LOOKUP_TABLE default\n";
            for (const auto& cell : data.cells) out << cell.directed << "\n";

            out << "SCALARS edge_id long 1\n";
            out << "LOOKUP_TABLE default\n";
            for (const auto& cell : data.cells) out << cell.edgeId << "\n";

            out << "SCALARS edge_from long 1\n";
            out << "LOOKUP_TABLE default\n";
            for (const auto& cell : data.cells) out << cell.edgeFrom << "\n";

            out << "SCALARS edge_to long 1\n";
            out << "LOOKUP_TABLE default\n";
            for (const auto& cell : data.cells) out << cell.edgeTo << "\n";

            out << "SCALARS on_path int 1\n";
            out << "LOOKUP_TABLE default\n";
            for (const auto& cell : data.cells) out << cell.onPath << "\n";

            out << "FIELD FieldData 1\n";
            out << "edge_label 1 " << data.cells.size() << " string\n";
            for (const auto& cell : data.cells) out << cell.label << "\n";
        }
    }

    /**
     * @brief Escribe el grafo en un archivo VTP (XML PolyData).
     *
     * El contenido es equivalente al de writeVTK(): incluye los mismos
     * puntos, aristas, rombos de nodo, glifos de ciudades y distancias,
     * escalares y etiquetas. El formato XML evita las limitaciones del VTK
     * legacy y es el recomendado por ParaView.
     *
     * @param filename Ruta del archivo VTP que se desea crear.
     * @param path Camino que se desea resaltar; por defecto, ninguno.
     * @throws std::runtime_error Si no se puede abrir @p filename.
     */
    void writeVTP(const std::string& filename, const Path& path = Path{}) const {
        std::lock_guard lock(this->m_mutex);
        const VtkExportData data = buildVtkExportData(path);

        std::ofstream out(filename);
        if (!out)
            throw std::runtime_error("Graph::writeVTP(): no se pudo abrir " + filename);

        out << std::setprecision(17);
        out << "<?xml version=\"1.0\"?>\n";
        out << "<VTKFile type=\"PolyData\" version=\"1.0\" "
               "byte_order=\"LittleEndian\" header_type=\"UInt64\">\n";
        out << "  <PolyData>\n";
        const TS quadCount = data.markers.size() + data.labelQuads.size();
        out << "    <Piece NumberOfPoints=\"" << data.points.size()
            << "\" NumberOfVerts=\"" << data.vertexCount
            << "\" NumberOfLines=\"" << data.lines.size()
            << "\" NumberOfStrips=\"0\" NumberOfPolys=\""
            << quadCount << "\">\n";

        out << "      <PointData Scalars=\"on_path\">\n";
        if constexpr (std::is_arithmetic_v<Ref>) {
            out << "        <DataArray type=\"Int64\" Name=\"ref\" "
                   "format=\"ascii\">\n";
            for (auto ref : data.refs) out << ref << " ";
            out << "\n        </DataArray>\n";
        }

        auto writeInt64PointArray = [&](const char* name, auto member) {
            out << "        <DataArray type=\"Int64\" Name=\"" << name
                << "\" format=\"ascii\">\n";
            for (const auto& point : data.points)
                out << point.*member << " ";
            out << "\n        </DataArray>\n";
        };
        auto writeInt32PointArray = [&](const char* name, auto member) {
            out << "        <DataArray type=\"Int32\" Name=\"" << name
                << "\" format=\"ascii\">\n";
            for (const auto& point : data.points)
                out << point.*member << " ";
            out << "\n        </DataArray>\n";
        };

        writeInt64PointArray("vertex_id", &VtkPointInfo::vertexId);
        writeInt64PointArray("degree", &VtkPointInfo::degree);
        writeInt64PointArray("in_degree", &VtkPointInfo::inDegree);
        writeInt64PointArray("out_degree", &VtkPointInfo::outDegree);
        writeInt32PointArray("on_path", &VtkPointInfo::onPath);

        out << "        <DataArray type=\"String\" Name=\"node_label\" "
               "format=\"ascii\">\n";
        for (const auto& point : data.points) {
            for (unsigned char ch : point.label)
                out << static_cast<unsigned int>(ch) << " ";
            out << "0\n";
        }
        out << "        </DataArray>\n";
        out << "      </PointData>\n";

        out << "      <CellData Scalars=\"cell_kind\">\n";
        auto writeInt32CellArray = [&](const char* name, auto member) {
            out << "        <DataArray type=\"Int32\" Name=\"" << name
                << "\" format=\"ascii\">\n";
            for (const auto& cell : data.cells)
                out << cell.*member << " ";
            out << "\n        </DataArray>\n";
        };
        auto writeInt64CellArray = [&](const char* name, auto member) {
            out << "        <DataArray type=\"Int64\" Name=\"" << name
                << "\" format=\"ascii\">\n";
            for (const auto& cell : data.cells)
                out << cell.*member << " ";
            out << "\n        </DataArray>\n";
        };

        writeInt32CellArray("cell_kind", &VtkCellInfo::kind);
        out << "        <DataArray type=\"Float64\" Name=\"weight\" "
               "format=\"ascii\">\n";
        for (const auto& cell : data.cells) out << cell.weight << " ";
        out << "\n        </DataArray>\n";
        writeInt32CellArray("directed", &VtkCellInfo::directed);
        writeInt64CellArray("edge_id", &VtkCellInfo::edgeId);
        writeInt64CellArray("edge_from", &VtkCellInfo::edgeFrom);
        writeInt64CellArray("edge_to", &VtkCellInfo::edgeTo);
        writeInt32CellArray("on_path", &VtkCellInfo::onPath);

        out << "        <DataArray type=\"String\" Name=\"edge_label\" "
               "format=\"ascii\">\n";
        for (const auto& cell : data.cells) {
            for (unsigned char ch : cell.label)
                out << static_cast<unsigned int>(ch) << " ";
            out << "0\n";
        }
        out << "        </DataArray>\n";
        out << "      </CellData>\n";

        out << "      <Points>\n";
        out << "        <DataArray type=\"Float64\" NumberOfComponents=\"3\" "
               "Name=\"Points\" format=\"ascii\">\n";
        for (const auto& point : data.points)
            out << "          " << point.x << " " << point.y << " "
                << point.z << "\n";
        out << "        </DataArray>\n";
        out << "      </Points>\n";

        if (data.vertexCount > 0) {
            out << "      <Verts>\n";
            out << "        <DataArray type=\"Int64\" Name=\"connectivity\" "
                   "format=\"ascii\">\n";
            for (TS i = 0; i < data.vertexCount; ++i) out << i << " ";
            out << "\n        </DataArray>\n";
            out << "        <DataArray type=\"Int64\" Name=\"offsets\" "
                   "format=\"ascii\">\n";
            for (TS i = 1; i <= data.vertexCount; ++i) out << i << " ";
            out << "\n        </DataArray>\n";
            out << "      </Verts>\n";
        }

        if (!data.lines.empty()) {
            out << "      <Lines>\n";
            out << "        <DataArray type=\"Int64\" Name=\"connectivity\" "
                   "format=\"ascii\">\n";
            for (const auto& line : data.lines)
                out << line.first << " " << line.second << " ";
            out << "\n        </DataArray>\n";
            out << "        <DataArray type=\"Int64\" Name=\"offsets\" "
                   "format=\"ascii\">\n";
            for (TS i = 1; i <= data.lines.size(); ++i) out << i * 2 << " ";
            out << "\n        </DataArray>\n";
            out << "      </Lines>\n";
        }

        if (quadCount > 0) {
            out << "      <Polys>\n";
            out << "        <DataArray type=\"Int64\" Name=\"connectivity\" "
                   "format=\"ascii\">\n";
            for (const auto& marker : data.markers)
                out << marker.a << " " << marker.b << " " << marker.c << " "
                    << marker.d << " ";
            for (const auto& quad : data.labelQuads)
                out << quad.a << " " << quad.b << " " << quad.c << " "
                    << quad.d << " ";
            out << "\n        </DataArray>\n";
            out << "        <DataArray type=\"Int64\" Name=\"offsets\" "
                   "format=\"ascii\">\n";
            for (TS i = 1; i <= quadCount; ++i) out << i * 4 << " ";
            out << "\n        </DataArray>\n";
            out << "      </Polys>\n";
        }

        out << "    </Piece>\n";
        out << "  </PolyData>\n";
        out << "</VTKFile>\n";
    }

    /**
     * @brief Serializa el grafo en texto.
     *
     * El formato guarda primero los vértices con su posición y después las
     * aristas, indicando con `U` las no dirigidas y con `D` las dirigidas.
     *
     * @param os Flujo de salida.
     * @param graph Grafo que se desea serializar.
     * @return El flujo de salida actualizado.
     */
    friend std::ostream& operator<<(std::ostream& os, const MySelf& graph) {
        std::lock_guard lock(graph.m_mutex);
        const auto edgeList = graph.edgesUnlocked();

        const auto oldPrecision = os.precision();
        os << std::setprecision(17);
        os << "Graph " << graph.m_order.size() << " " << edgeList.size() << "\n";
        for (auto node : graph.m_order) {
            os << "V " << node->getValue() << " " << node->getRef() << " "
               << node->x() << " " << node->y() << " " << node->z() << "\n";
        }
        for (const auto& edge : edgeList) {
            os << (edge.directed ? "D " : "U ") << edge.from << " " << edge.to
               << " " << edge.weight << "\n";
        }
        os.precision(oldPrecision);
        return os;
    }

    /**
     * @brief Carga un grafo serializado en texto.
     *
     * El grafo destino se vacía antes de leer. Si el formato no es válido, se
     * activa `failbit` y el contenido puede quedar parcialmente cargado.
     *
     * @param is Flujo de entrada.
     * @param graph Grafo que se desea cargar.
     * @return El flujo de entrada actualizado.
     */
    friend std::istream& operator>>(std::istream& is, MySelf& graph) {
        std::lock_guard lock(graph.m_mutex);
        graph.clearUnlocked();

        std::string tag;
        TS vertexCount = 0;
        TS edgeCount   = 0;
        if (!(is >> tag >> vertexCount >> edgeCount) || tag != "Graph") {
            is.setstate(std::ios::failbit);
            return is;
        }

        for (TS i = 0; i < vertexCount; ++i) {
            std::string kind;
            value_type value;
            Ref ref;
            TD x, y, z;
            if (!(is >> kind >> value >> ref >> x >> y >> z) ||
                (kind != "V" && kind != "v")) {
                is.setstate(std::ios::failbit);
                return is;
            }
            graph.addVertexUnlocked(value, ref, x, y, z);
        }

        for (TS i = 0; i < edgeCount; ++i) {
            TC kind;
            value_type from, to;
            TD weight;
            if (!(is >> kind >> from >> to >> weight)) {
                is.setstate(std::ios::failbit);
                return is;
            }
            if (kind == 'U' || kind == 'u')
                graph.addEdgeUnlocked(from, to, weight);
            else if (kind == 'D' || kind == 'd')
                graph.addDirectedEdgeUnlocked(from, to, weight);
            else {
                is.setstate(std::ios::failbit);
                return is;
            }
        }

        return is;
    }
};

#endif // __GRAPH_H__
