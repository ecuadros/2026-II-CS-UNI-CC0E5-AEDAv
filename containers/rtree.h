/**
 * @file rtree.h
 * @brief R Tree 2D para consultas espaciales por intersección de rectángulos.
 *
 * Cada entrada asocia un valor y una referencia a un rectángulo alineado con
 * los ejes (MBR). El árbol agrupa entradas e hijos por proximidad espacial y
 * usa inserción por mínima expansión con división cuadrática. También incluye
 * consultas por ventana, persistencia en texto y exportación a VTK.
 */

#ifndef __RTREE_H__
#define __RTREE_H__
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
 * @brief Rectángulo alineado a los ejes (MBR) usado por el R Tree.
 *
 * Un rectángulo vacío se representa con sus límites invertidos:
 * `xmin > xmax` o `ymin > ymax`.
 */
struct RTreeRect {
    TD xmin =  std::numeric_limits<TD>::infinity();  ///< Límite izquierdo.
    TD ymin =  std::numeric_limits<TD>::infinity();  ///< Límite inferior.
    TD xmax = -std::numeric_limits<TD>::infinity();  ///< Límite derecho.
    TD ymax = -std::numeric_limits<TD>::infinity();  ///< Límite superior.

    /**
     * @brief Construye un rectángulo vacío.
     */
    RTreeRect() = default;

    /**
     * @brief Construye un rectángulo a partir de dos esquinas.
     *
     * Las coordenadas se normalizan, de modo que no importa el orden en que se
     * reciban las esquinas.
     *
     * @param x1 Coordenada X de una esquina.
     * @param y1 Coordenada Y de una esquina.
     * @param x2 Coordenada X de la esquina opuesta.
     * @param y2 Coordenada Y de la esquina opuesta.
     */
    RTreeRect(TD x1, TD y1, TD x2, TD y2) { set(x1, y1, x2, y2); }

    /**
     * @brief Construye un rectángulo degenerado que representa un punto.
     * @param x Coordenada X del punto.
     * @param y Coordenada Y del punto.
     * @return Rectángulo de área cero centrado en @p x, @p y.
     */
    static RTreeRect point(TD x, TD y) { return RTreeRect(x, y, x, y); }

    /**
     * @brief Asigna las esquinas del rectángulo, normalizando sus límites.
     * @param x1 Coordenada X de una esquina.
     * @param y1 Coordenada Y de una esquina.
     * @param x2 Coordenada X de la esquina opuesta.
     * @param y2 Coordenada Y de la esquina opuesta.
     */
    void set(TD x1, TD y1, TD x2, TD y2) {
        xmin = std::min(x1, x2);
        ymin = std::min(y1, y2);
        xmax = std::max(x1, x2);
        ymax = std::max(y1, y2);
    }

    /**
     * @brief Indica si el rectángulo está vacío.
     * @return `true` si sus límites están invertidos.
     */
    TB empty() const { return xmin > xmax || ymin > ymax; }

    /// Devuelve el ancho; cero si el rectángulo está vacío.
    TD width()  const { return empty() ? 0.0 : xmax - xmin; }

    /// Devuelve la altura; cero si el rectángulo está vacío.
    TD height() const { return empty() ? 0.0 : ymax - ymin; }

    /// Devuelve el área del rectángulo.
    TD area()   const { return width() * height(); }

    /// Devuelve la coordenada X del centro.
    TD centerX() const { return empty() ? 0.0 : (xmin + xmax) * 0.5; }

    /// Devuelve la coordenada Y del centro.
    TD centerY() const { return empty() ? 0.0 : (ymin + ymax) * 0.5; }

    /**
     * @brief Expande este rectángulo para contener también a @p other.
     * @param other Rectángulo que se incorpora a la expansión.
     */
    void expand(const RTreeRect& other) {
        if (other.empty()) return;
        if (empty()) {
            *this = other;
            return;
        }
        xmin = std::min(xmin, other.xmin);
        ymin = std::min(ymin, other.ymin);
        xmax = std::max(xmax, other.xmax);
        ymax = std::max(ymax, other.ymax);
    }

    /**
     * @brief Calcula la unión de dos rectángulos.
     * @param other Rectángulo que se une a este.
     * @return Menor rectángulo que contiene ambos.
     */
    RTreeRect united(const RTreeRect& other) const {
        RTreeRect result = *this;
        result.expand(other);
        return result;
    }

    /**
     * @brief Comprueba si dos rectángulos se intersectan.
     * @param other Rectángulo que se compara.
     * @return `true` si sus áreas se solapan, aunque sea en un borde.
     */
    TB intersects(const RTreeRect& other) const {
        return !empty() && !other.empty() &&
               xmin <= other.xmax && other.xmin <= xmax &&
               ymin <= other.ymax && other.ymin <= ymax;
    }

    /**
     * @brief Comprueba si este rectángulo contiene a @p other.
     * @param other Rectángulo que se desea contener.
     * @return `true` si @p other está completamente dentro de este.
     */
    TB contains(const RTreeRect& other) const {
        return !empty() && !other.empty() &&
               xmin <= other.xmin && other.xmax <= xmax &&
               ymin <= other.ymin && other.ymax <= ymax;
    }

    /**
     * @brief Imprime el rectángulo como `[xmin,ymin,xmax,ymax]`.
     * @param os Flujo de salida.
     * @param rect Rectángulo que se imprime.
     * @return El flujo de salida actualizado.
     */
    friend std::ostream& operator<<(std::ostream& os, const RTreeRect& rect) {
        return os << "[" << rect.xmin << "," << rect.ymin << ","
                  << rect.xmax << "," << rect.ymax << "]";
    }
};

/**
 * @brief Entrada del R Tree.
 *
 * Hereda el valor y la referencia de GeneralNode y agrega el rectángulo MBR
 * que describe la posición o la extensión espacial de la entrada.
 *
 * @tparam T Tipo del valor almacenado.
 * @tparam _Ref Tipo de la referencia asociada.
 */
template <typename T, typename _Ref>
class RTreeEntryNode : public GeneralNode<T, _Ref> {
public:
    using MySelf        = RTreeEntryNode<T, _Ref>; ///< Tipo de esta clase.
    using Parent        = GeneralNode<T, _Ref>;    ///< Clase base.
    using Node          = MySelf;                  ///< Alias del tipo de nodo.
    using NodePtr       = Node*;                   ///< Puntero a una entrada.
    using value_type    = T;                       ///< Tipo del valor.
    using Ref           = _Ref;                    ///< Tipo de la referencia.

private:
    RTreeRect m_rect; ///< Rectángulo MBR de la entrada.

public:
    /**
     * @brief Construye una entrada vacía con MBR vacío.
     */
    RTreeEntryNode() : Parent(T{}, Ref{}) {}

    /**
     * @brief Construye una entrada con valor, referencia y MBR.
     * @param value Valor almacenado.
     * @param ref Referencia asociada.
     * @param rect Rectángulo MBR de la entrada.
     */
    RTreeEntryNode(const T& value, Ref ref, const RTreeRect& rect)
        : Parent(value, ref), m_rect(rect) {}

    /// Devuelve una referencia constante al MBR de la entrada.
    const RTreeRect& getRect() const { return m_rect; }

    /// Devuelve una referencia mutable al MBR de la entrada.
    RTreeRect&       rect()            { return m_rect; }

    /**
     * @brief Actualiza el MBR de la entrada.
     * @param rect Nuevo rectángulo.
     */
    void setRect(const RTreeRect& rect) { m_rect = rect; }

    /**
     * @brief Imprime la entrada como `(valor,referencia,MBR)`.
     * @param os Flujo de salida.
     * @param node Entrada que se imprime.
     * @return El flujo de salida actualizado.
     */
    friend std::ostream& operator<<(std::ostream& os, const RTreeEntryNode& node) {
        return os << "(" << node.getValue() << "," << node.getRef()
                  << "," << node.getRect() << ")";
    }
};

/**
 * @brief Nodo del R Tree.
 *
 * Las hojas guardan entradas y los nodos internos guardan hijos. En ambos
 * casos se mantiene el MBR que cubre todo el contenido del nodo.
 *
 * @tparam T Tipo del valor almacenado.
 * @tparam _Ref Tipo de la referencia asociada.
 */
template <typename T, typename _Ref>
class RTreeBranch {
public:
    using Entry     = RTreeEntryNode<T, _Ref>; ///< Tipo de entrada.
    using EntryPtr  = Entry*;                  ///< Puntero a entrada.
    using Branch    = RTreeBranch<T, _Ref>;    ///< Tipo de este nodo.
    using BranchPtr = Branch*;                 ///< Puntero a nodo.

    TB m_leaf;                       ///< `true` si el nodo es hoja.
    TX m_level;                      ///< Nivel; 0 en las hojas.
    RTreeRect              m_box;    ///< MBR de todo el contenido del nodo.
    std::vector<EntryPtr>  m_entries;  ///< Entradas de una hoja.
    std::vector<BranchPtr> m_children; ///< Hijos de un nodo interno.

    /**
     * @brief Construye un nodo hoja o interno.
     * @param leaf `true` para una hoja.
     * @param level Nivel del nodo; 0 para hojas.
     */
    RTreeBranch(TB leaf, TX level) : m_leaf(leaf), m_level(level) {}

    /**
     * @brief Indica si el nodo es una hoja.
     * @return `true` si almacena entradas en lugar de hijos.
     */
    TB isLeaf() const { return m_leaf; }

    /**
     * @brief Recalcula el MBR que cubre todas las entradas o hijos del nodo.
     */
    void recomputeBox() {
        m_box = RTreeRect{};
        if (m_leaf) {
            for (auto entry : m_entries) m_box.expand(entry->getRect());
        } else {
            for (auto child : m_children) m_box.expand(child->m_box);
        }
    }
};

/**
 * @brief Iterador de solo avance sobre las entradas del R Tree.
 *
 * Recorre el vector de entradas en orden de inserción, no el orden espacial
 * del árbol.
 *
 * @tparam T Tipo del valor almacenado.
 * @tparam _Ref Tipo de la referencia asociada.
 */
template <typename T, typename _Ref>
class RTreeForwardIterator {
public:
    using Node              = RTreeEntryNode<T, _Ref>; ///< Tipo de nodo recorrido.
    using iterator_category = std::forward_iterator_tag; ///< Categoría del iterador.
    using difference_type   = TP;                       ///< Tipo de diferencia.
    using value_type        = Node;                     ///< Tipo del valor.
    using pointer           = Node*;                    ///< Tipo del puntero.
    using reference         = Node&;                    ///< Tipo de referencia.
    using InnerIterator     = typename std::vector<Node*>::const_iterator; ///< Iterador interno.

private:
    InnerIterator m_it; ///< Posición actual dentro del vector de entradas.

public:
    /**
     * @brief Construye un iterador no asociado a ningún árbol.
     */
    RTreeForwardIterator() = default;

    /**
     * @brief Construye un iterador a partir de un iterador interno.
     * @param it Iterador del vector de punteros a entradas.
     */
    explicit RTreeForwardIterator(InnerIterator it) : m_it(it) {}

    reference operator*()  const { return **m_it; } ///< Desreferencia la entrada actual.
    pointer   operator->() const { return *m_it; }  ///< Accede a los miembros de la entrada actual.

    /**
     * @brief Avanza a la siguiente entrada.
     * @return Referencia a este iterador.
     */
    RTreeForwardIterator& operator++() {
        ++m_it;
        return *this;
    }

    /**
     * @brief Avanza a la siguiente entrada conservando el valor anterior.
     * @return Copia del iterador antes del avance.
     */
    RTreeForwardIterator operator++(int) {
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
    friend TB operator==(const RTreeForwardIterator& a, const RTreeForwardIterator& b) {
        return a.m_it == b.m_it;
    }

    /**
     * @brief Compara dos iteradores por desigualdad.
     * @param a Primer iterador.
     * @param b Segundo iterador.
     * @return `true` si apuntan a posiciones distintas.
     */
    friend TB operator!=(const RTreeForwardIterator& a, const RTreeForwardIterator& b) {
        return !(a == b);
    }
};

/**
 * @brief Tipos asociados a un R Tree.
 * @tparam T Tipo del valor almacenado.
 * @tparam _Ref Tipo de la referencia asociada.
 */
template <typename T, typename _Ref>
struct RTreeTraits {
    using Node              = RTreeEntryNode<T, _Ref>;      ///< Tipo de entrada.
    using ForwardIterator   = RTreeForwardIterator<T, _Ref>; ///< Iterador de entradas.
};

/**
 * @brief Traits para un R Tree con orden ascendente.
 * @tparam T Tipo del valor almacenado.
 * @tparam _Ref Tipo de la referencia asociada.
 */
template <typename T, typename _Ref>
struct RTreeAscTraits : public AscendingTraits<T, _Ref>, public RTreeTraits<T, _Ref> {};

/**
 * @brief Traits para un R Tree con orden descendente.
 * @tparam T Tipo del valor almacenado.
 * @tparam _Ref Tipo de la referencia asociada.
 */
template <typename T, typename _Ref>
struct RTreeDescTraits : public DescendingTraits<T, _Ref>, public RTreeTraits<T, _Ref> {};

// Declaración adelantada de la implementación base del R Tree.
template <typename Traits, template <typename> typename... Mixins>
class BaseRTree;

/**
 * @brief R Tree con los mixins estándar del proyecto.
 * @tparam Traits Política de comparación y tipos asociados.
 */
template <typename Traits>
using RTree = BaseRTree<Traits, Callable, Applicable, Searchable, Printable, Readable>;

/**
 * @brief R Tree 2D con inserción por mínima expansión y división cuadrática.
 *
 * Mantiene un árbol balanceado de MBR: las hojas guardan entradas y los nodos
 * internos agrupan hijos por proximidad. Las consultas por ventana recorren
 * solo las ramas cuyos MBR intersectan el área buscada.
 *
 * Los métodos públicos toman el mutex recursivo heredado de ContainerCore, por
 * lo que una misma instancia puede compartirse entre varios hilos. Los
 * iteradores de begin()/end() recorren las entradas en orden de inserción.
 *
 * @tparam Traits Política de comparación y tipos asociados.
 * @tparam Mixins Mixins adicionales heredados de GeneralContainer.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseRTree : public GeneralContainer<Traits, Mixins...> {
public:
    using MySelf            = BaseRTree;                        ///< Tipo de esta clase.
    using Parent            = GeneralContainer<Traits, Mixins...>; ///< Clase base.
    using typename Parent::value_type;                          ///< Tipo del valor.
    using typename Parent::Ref;                                 ///< Tipo de la referencia.
    using typename Parent::Node;                                ///< Tipo de entrada.
    using NodePtr           = Node*;                            ///< Puntero a entrada.
    using ForwardIterator   = typename Traits::ForwardIterator; ///< Iterador de entradas.
    using Rect              = RTreeRect;                        ///< Tipo de rectángulo MBR.
    using Branch            = RTreeBranch<value_type, Ref>;     ///< Tipo de nodo interno.
    using BranchPtr         = Branch*;                          ///< Puntero a nodo.

protected:
    using Parent::m_mutex;

    TS m_maxEntries;                 ///< Máximo de entradas por nodo.
    TS m_minEntries;                 ///< Mínimo de entradas por nodo.
    BranchPtr m_root = nullptr;      ///< Raíz del árbol; `nullptr` si está vacío.
    std::vector<NodePtr> m_entries;  ///< Dueño de las entradas, en orden de inserción.

    /**
     * @brief Rectángulo y metadatos usados al exportar el árbol a VTK.
     */
    struct BoxDraw {
        RTreeRect rect; ///< Rectángulo que se dibuja.
        TX level;       ///< Nivel del nodo que origina el rectángulo.
        TX kind;        ///< 0: nodo interno; 1: entrada.
    };

    /**
     * @brief Normaliza el máximo de entradas por nodo.
     * @param maxEntries Valor solicitado.
     * @return Al menos 2.
     */
    static TS normalizeMax(TS maxEntries) {
        return std::max<TS>(2, maxEntries);
    }

    /**
     * @brief Normaliza el mínimo de entradas por nodo.
     * @param maxEntries Máximo ya normalizado.
     * @param minEntries Valor solicitado; 0 pide la mitad del máximo.
     * @return Mínimo válido entre 1 y la mitad del máximo.
     */
    static TS normalizeMin(TS maxEntries, TS minEntries) {
        const TS half = std::max<TS>(1, maxEntries / 2);
        if (minEntries == 0) return half;
        return std::max<TS>(1, std::min(minEntries, half));
    }

    /**
     * @brief Inserta una entrada sin tomar el mutex.
     *
     * Si la raíz se divide, crea una nueva raíz y aumenta la altura del árbol.
     *
     * @param value Valor que se inserta.
     * @param ref Referencia asociada.
     * @param rect MBR de la nueva entrada.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void insertUnlocked(const value_type& value, Ref ref, const RTreeRect& rect) {
        auto entry = new Node(value, ref, rect);
        m_entries.push_back(entry);

        if (!m_root) m_root = new Branch(true, 0);

        BranchPtr sibling = nullptr;
        if (insertRecursiveUnlocked(m_root, entry, sibling)) {
            auto newRoot = new Branch(false, m_root->m_level + 1);
            newRoot->m_children.push_back(m_root);
            newRoot->m_children.push_back(sibling);
            newRoot->recomputeBox();
            m_root = newRoot;
        }
    }

    /**
     * @brief Inserta una entrada en un subárbol de forma recursiva.
     * @param node Nodo raíz del subárbol.
     * @param entry Entrada que se inserta.
     * @param sibling Recibe el nuevo nodo si @p node se divide.
     * @return `true` si el nodo se dividió y hay un hermano nuevo.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    TB insertRecursiveUnlocked(BranchPtr node, NodePtr entry, BranchPtr& sibling) {
        if (node->isLeaf()) {
            node->m_entries.push_back(entry);
            node->recomputeBox();
            if (node->m_entries.size() > m_maxEntries) {
                splitNodeUnlocked(node, sibling);
                return true;
            }
            return false;
        }

        auto child = chooseSubtreeUnlocked(node, entry->getRect());
        BranchPtr childSibling = nullptr;
        const TB childSplit = insertRecursiveUnlocked(child, entry, childSibling);

        if (childSplit) node->m_children.push_back(childSibling);
        node->recomputeBox();

        if (node->m_children.size() > m_maxEntries) {
            splitNodeUnlocked(node, sibling);
            return true;
        }
        return false;
    }

    /**
     * @brief Elige el hijo que requiere la menor expansión de su MBR.
     *
     * Ante empate en crecimiento se prefiere el hijo de menor área.
     *
     * @param node Nodo interno cuyos hijos se evalúan.
     * @param rect MBR de la entrada que se insertará.
     * @return Hijo elegido.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    BranchPtr chooseSubtreeUnlocked(BranchPtr node, const RTreeRect& rect) const {
        BranchPtr best = nullptr;
        TD bestGrowth = std::numeric_limits<TD>::infinity();
        TD bestArea   = std::numeric_limits<TD>::infinity();

        for (auto child : node->m_children) {
            const TD area = child->m_box.area();
            const TD growth = child->m_box.united(rect).area() - area;
            if (!best ||
                growth < bestGrowth - 1e-12 ||
                (std::abs(growth - bestGrowth) <= 1e-12 && area < bestArea)) {
                best = child;
                bestGrowth = growth;
                bestArea = area;
            }
        }
        return best;
    }

    /**
     * @brief Divide un nodo con exceso de entradas o hijos.
     *
     * Usa la división cuadrática: elige como semillas la pareja que desperdicia
     * más área y reparte el resto minimizando el crecimiento de las MBR,
     * respetando el mínimo de entradas por nodo.
     *
     * @param node Nodo que se divide.
     * @param sibling Recibe el nuevo nodo hermano.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void splitNodeUnlocked(BranchPtr node, BranchPtr& sibling) {
        const TB leaf = node->isLeaf();
        const TS count = leaf ? node->m_entries.size() : node->m_children.size();

        std::vector<RTreeRect> boxes(count);
        if (leaf) {
            for (TS i = 0; i < count; ++i)
                boxes[i] = node->m_entries[i]->getRect();
        } else {
            for (TS i = 0; i < count; ++i)
                boxes[i] = node->m_children[i]->m_box;
        }

        TS seed1 = 0;
        TS seed2 = 1;
        TD worstWaste = -std::numeric_limits<TD>::infinity();
        for (TS i = 0; i < count; ++i) {
            for (TS j = i + 1; j < count; ++j) {
                const TD waste = boxes[i].united(boxes[j]).area() -
                                     boxes[i].area() - boxes[j].area();
                if (waste > worstWaste) {
                    worstWaste = waste;
                    seed1 = i;
                    seed2 = j;
                }
            }
        }

        std::vector<TS> group1{seed1};
        std::vector<TS> group2{seed2};
        std::vector<TS> remaining;
        for (TS i = 0; i < count; ++i) {
            if (i != seed1 && i != seed2) remaining.push_back(i);
        }

        RTreeRect box1 = boxes[seed1];
        RTreeRect box2 = boxes[seed2];

        while (!remaining.empty()) {
            // Garantiza el minimo de entradas por nodo.
            if (group1.size() + remaining.size() == m_minEntries) {
                for (auto index : remaining) {
                    group1.push_back(index);
                    box1.expand(boxes[index]);
                }
                remaining.clear();
                break;
            }
            if (group2.size() + remaining.size() == m_minEntries) {
                for (auto index : remaining) {
                    group2.push_back(index);
                    box2.expand(boxes[index]);
                }
                remaining.clear();
                break;
            }

            TS pick = 0;
            TD bestDifference = -1.0;
            for (TS pos = 0; pos < remaining.size(); ++pos) {
                const auto& box = boxes[remaining[pos]];
                const TD growth1 = box1.united(box).area() - box1.area();
                const TD growth2 = box2.united(box).area() - box2.area();
                const TD difference = std::abs(growth1 - growth2);
                if (difference > bestDifference) {
                    bestDifference = difference;
                    pick = pos;
                }
            }

            const TS index = remaining[pick];
            const auto& box = boxes[index];
            const TD growth1 = box1.united(box).area() - box1.area();
            const TD growth2 = box2.united(box).area() - box2.area();

            TB toGroup1;
            if (growth1 < growth2) {
                toGroup1 = true;
            } else if (growth2 < growth1) {
                toGroup1 = false;
            } else if (box1.area() < box2.area()) {
                toGroup1 = true;
            } else if (box2.area() < box1.area()) {
                toGroup1 = false;
            } else {
                toGroup1 = group1.size() <= group2.size();
            }

            if (toGroup1) {
                group1.push_back(index);
                box1.expand(box);
            } else {
                group2.push_back(index);
                box2.expand(box);
            }
            remaining.erase(remaining.begin() + static_cast<TP>(pick));
        }

        sibling = new Branch(leaf, node->m_level);
        if (leaf) {
            auto items = std::move(node->m_entries);
            node->m_entries.clear();
            for (auto index : group1) node->m_entries.push_back(items[index]);
            for (auto index : group2) sibling->m_entries.push_back(items[index]);
        } else {
            auto items = std::move(node->m_children);
            node->m_children.clear();
            for (auto index : group1) node->m_children.push_back(items[index]);
            for (auto index : group2) sibling->m_children.push_back(items[index]);
        }

        node->recomputeBox();
        sibling->recomputeBox();
    }

    /**
     * @brief Recorre un subárbol y acumula las entradas que intersectan un área.
     * @param node Raíz del subárbol que se recorre.
     * @param area Ventana de consulta.
     * @param result Vector donde se agregan copias de las entradas encontradas.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void queryUnlocked(BranchPtr node, const RTreeRect& area,
                       std::vector<Node>& result) const {
        if (!node || node->m_box.empty() || !node->m_box.intersects(area)) return;

        if (node->isLeaf()) {
            for (auto entry : node->m_entries) {
                if (entry->getRect().intersects(area))
                    result.push_back(*entry);
            }
        } else {
            for (auto child : node->m_children)
                queryUnlocked(child, area, result);
        }
    }

    /**
     * @brief Libera recursivamente un subárbol de nodos internos.
     * @param node Raíz del subárbol que se libera.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void clearBranchUnlocked(BranchPtr node) {
        if (!node) return;
        if (!node->isLeaf()) {
            for (auto child : node->m_children) clearBranchUnlocked(child);
        }
        delete node;
    }

    /**
     * @brief Libera todos los nodos y entradas sin tomar el mutex.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void clearUnlocked() {
        clearBranchUnlocked(m_root);
        m_root = nullptr;
        for (auto entry : m_entries) delete entry;
        m_entries.clear();
    }

    /**
     * @brief Clona un subárbol reutilizando las entradas ya clonadas.
     * @param source Nodo de origen.
     * @param clonedEntries Mapa entrada original -> entrada clonada.
     * @return Raíz del subárbol clonado, o `nullptr` si @p source es nulo.
     * @note Debe llamarse con los mutex de ambos árboles bloqueados.
     */
    BranchPtr cloneBranchUnlocked(
            BranchPtr source,
            const std::map<NodePtr, NodePtr>& clonedEntries) const {
        if (!source) return nullptr;

        auto copy = new Branch(source->m_leaf, source->m_level);
        copy->m_box = source->m_box;
        if (source->m_leaf) {
            for (auto entry : source->m_entries)
                copy->m_entries.push_back(clonedEntries.at(entry));
        } else {
            for (auto child : source->m_children)
                copy->m_children.push_back(cloneBranchUnlocked(child, clonedEntries));
        }
        return copy;
    }

    /**
     * @brief Copia en profundidad otro R Tree sin tomar el mutex.
     * @param other Árbol de origen.
     * @note Debe llamarse con los mutex de ambos árboles bloqueados.
     */
    void cloneFromUnlocked(const MySelf& other) {
        std::map<NodePtr, NodePtr> clonedEntries;
        for (auto entry : other.m_entries) {
            auto copy = new Node(entry->getValue(), entry->getRef(), entry->getRect());
            m_entries.push_back(copy);
            clonedEntries[entry] = copy;
        }
        m_root = cloneBranchUnlocked(other.m_root, clonedEntries);
    }

    /**
     * @brief Acumula los MBR que se exportarán a VTK.
     * @param node Raíz del subárbol que se recorre.
     * @param boxes Vector donde se agregan los rectángulos y sus metadatos.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void collectBoxesUnlocked(BranchPtr node, std::vector<BoxDraw>& boxes) const {
        if (!node) return;
        if (node->isLeaf()) {
            for (auto entry : node->m_entries) {
                if (!entry->getRect().empty())
                    boxes.push_back({entry->getRect(), 0, 1});
            }
        } else {
            if (!node->m_box.empty())
                boxes.push_back({node->m_box, node->m_level, 0});
            for (auto child : node->m_children)
                collectBoxesUnlocked(child, boxes);
        }
    }

public:
    /**
     * @brief Construye un R Tree vacío.
     * @param maxEntries Máximo de entradas por nodo; se normaliza a >= 2.
     * @param minEntries Mínimo de entradas por nodo; 0 usa la mitad del máximo.
     */
    explicit BaseRTree(TS maxEntries = 4, TS minEntries = 0)
        : m_maxEntries(normalizeMax(maxEntries)),
          m_minEntries(normalizeMin(m_maxEntries, minEntries)) {}

    /**
     * @brief Construye una copia profunda de otro R Tree.
     * @param another Árbol que se desea copiar.
     */
    BaseRTree(const BaseRTree& another)
        : ContainerCore<Traits>(), Parent(),
          m_maxEntries(another.m_maxEntries),
          m_minEntries(another.m_minEntries),
          m_root(nullptr), m_entries() {
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        cloneFromUnlocked(another);
    }

    /**
     * @brief Transfiere el contenido de otro R Tree.
     * @param another Árbol de origen; queda vacío tras la operación.
     */
    BaseRTree(BaseRTree&& another) noexcept
        : ContainerCore<Traits>(), Parent(),
          m_maxEntries(another.m_maxEntries),
          m_minEntries(another.m_minEntries),
          m_root(nullptr), m_entries() {
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        m_root    = std::exchange(another.m_root, nullptr);
        m_entries = std::move(another.m_entries);
        another.m_entries.clear();
    }

    /**
     * @brief Asigna una copia profunda de otro R Tree.
     * @param another Árbol de origen.
     * @return Referencia a este árbol.
     */
    BaseRTree& operator=(const BaseRTree& another) {
        if (this == &another) return *this;
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        clearUnlocked();
        m_maxEntries = another.m_maxEntries;
        m_minEntries = another.m_minEntries;
        cloneFromUnlocked(another);
        return *this;
    }

    /**
     * @brief Transfiere el contenido de otro R Tree a este.
     * @param another Árbol de origen; queda vacío tras la operación.
     * @return Referencia a este árbol.
     */
    BaseRTree& operator=(BaseRTree&& another) noexcept {
        if (this == &another) return *this;
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        clearUnlocked();
        m_maxEntries = another.m_maxEntries;
        m_minEntries = another.m_minEntries;
        m_root       = std::exchange(another.m_root, nullptr);
        m_entries    = std::move(another.m_entries);
        another.m_entries.clear();
        return *this;
    }

    /**
     * @brief Libera todos los nodos y entradas del árbol.
     */
    virtual ~BaseRTree() { clear(); }

    /**
     * @brief Elimina todas las entradas y deja el árbol vacío.
     */
    void clear() override {
        std::lock_guard lock(this->m_mutex);
        clearUnlocked();
    }

    /**
     * @brief Inserta una entrada como un punto en el origen.
     *
     * Implementa el requisito de inserción de ContainerCore. Para geometría
     * explícita se usan las sobrecargas de insert().
     *
     * @param value Valor que se inserta.
     * @param ref Referencia asociada.
     */
    void push_back(const value_type& value, Ref ref) override {
        insert(value, ref, RTreeRect::point(0.0, 0.0));
    }

    /**
     * @brief Inserta una entrada con un MBR explícito.
     * @param value Valor que se inserta.
     * @param ref Referencia asociada.
     * @param rect Rectángulo MBR de la entrada.
     */
    void insert(const value_type& value, Ref ref, const RTreeRect& rect) {
        std::lock_guard lock(this->m_mutex);
        insertUnlocked(value, ref, rect);
    }

    /**
     * @brief Inserta una entrada con un MBR definido por dos esquinas.
     * @param value Valor que se inserta.
     * @param ref Referencia asociada.
     * @param xmin Coordenada X de una esquina.
     * @param ymin Coordenada Y de una esquina.
     * @param xmax Coordenada X de la esquina opuesta.
     * @param ymax Coordenada Y de la esquina opuesta.
     */
    void insert(const value_type& value, Ref ref,
                TD xmin, TD ymin, TD xmax, TD ymax) {
        insert(value, ref, RTreeRect(xmin, ymin, xmax, ymax));
    }

    /**
     * @brief Inserta una entrada como un punto.
     * @param value Valor que se inserta.
     * @param ref Referencia asociada.
     * @param x Coordenada X del punto.
     * @param y Coordenada Y del punto.
     */
    void insertPoint(const value_type& value, Ref ref, TD x, TD y) {
        insert(value, ref, RTreeRect::point(x, y));
    }

    /**
     * @brief Consulta las entradas cuyos MBR intersectan un área.
     * @param area Ventana de consulta.
     * @return Copias de las entradas encontradas.
     */
    std::vector<Node> query(const RTreeRect& area) const {
        std::lock_guard lock(this->m_mutex);
        std::vector<Node> result;
        queryUnlocked(m_root, area, result);
        return result;
    }

    /**
     * @brief Consulta las entradas que intersectan un área rectangular.
     * @param xmin Coordenada X mínima de la ventana.
     * @param ymin Coordenada Y mínima de la ventana.
     * @param xmax Coordenada X máxima de la ventana.
     * @param ymax Coordenada Y máxima de la ventana.
     * @return Copias de las entradas encontradas.
     */
    std::vector<Node> query(TD xmin, TD ymin, TD xmax, TD ymax) const {
        return query(RTreeRect(xmin, ymin, xmax, ymax));
    }

    /**
     * @brief Devuelve la cantidad de entradas del árbol.
     * @return Número de entradas.
     */
    TS size() const {
        std::lock_guard lock(this->m_mutex);
        return m_entries.size();
    }

    /**
     * @brief Comprueba si el árbol está vacío.
     * @return `true` si no contiene entradas.
     */
    TB empty() const {
        std::lock_guard lock(this->m_mutex);
        return m_entries.empty();
    }

    /**
     * @brief Devuelve la altura del árbol.
     * @return Número de niveles; 0 si está vacío.
     */
    TS height() const {
        std::lock_guard lock(this->m_mutex);
        return m_root ? static_cast<TS>(m_root->m_level + 1) : 0;
    }

    /// Devuelve el máximo de entradas por nodo.
    TS maxEntries() const { return m_maxEntries; }

    /// Devuelve el mínimo de entradas por nodo.
    TS minEntries() const { return m_minEntries; }

    /**
     * @brief Devuelve el MBR que cubre todo el árbol.
     * @return MBR de la raíz, o un rectángulo vacío si el árbol está vacío.
     */
    RTreeRect rootBox() const {
        std::lock_guard lock(this->m_mutex);
        return m_root ? m_root->m_box : RTreeRect{};
    }

    /**
     * @brief Devuelve un iterador a la primera entrada en orden de inserción.
     * @return Iterador al inicio del recorrido.
     */
    ForwardIterator begin() const override { return ForwardIterator(m_entries.cbegin()); }

    /**
     * @brief Devuelve un iterador al final del recorrido.
     * @return Iterador pasado el último elemento.
     */
    ForwardIterator end()   const override { return ForwardIterator(m_entries.cend()); }

    /**
     * @brief Exporta los MBR del árbol a un archivo VTK legacy.
     *
     * Los nodos internos se dibujan como rectángulos, las entradas como
     * rectángulos y puntos centrales. Los escalares `cell_kind` y `level`
     * permiten colorear la visualización en ParaView.
     *
     * @param filename Ruta del archivo VTK que se desea crear.
     * @throws std::runtime_error Si no se puede abrir @p filename.
     */
    void writeVTK(const std::string& filename) const {
        std::lock_guard lock(this->m_mutex);

        std::ofstream out(filename);
        if (!out)
            throw std::runtime_error("RTree::writeVTK(): no se pudo abrir " + filename);

        struct Point {
            TD x, y, z;
        };
        struct Line {
            TS a, b, c, d, e;
        };

        std::vector<BoxDraw> boxes;
        collectBoxesUnlocked(m_root, boxes);

        std::vector<Point> points;
        std::vector<Line> lines;
        std::vector<TL> pointRefs;

        for (const auto& box : boxes) {
            const TS base = points.size();
            points.push_back({box.rect.xmin, box.rect.ymin, 0.0});
            points.push_back({box.rect.xmax, box.rect.ymin, 0.0});
            points.push_back({box.rect.xmax, box.rect.ymax, 0.0});
            points.push_back({box.rect.xmin, box.rect.ymax, 0.0});
            pointRefs.insert(pointRefs.end(), 4, 0);
            lines.push_back({base, base + 1, base + 2, base + 3, base});
        }

        std::vector<TS> centers;
        centers.reserve(m_entries.size());
        for (auto entry : m_entries) {
            centers.push_back(points.size());
            points.push_back({entry->getRect().centerX(),
                              entry->getRect().centerY(), 0.0});
            if constexpr (std::is_arithmetic_v<Ref>)
                pointRefs.push_back(static_cast<TL>(entry->getRef()));
            else
                pointRefs.push_back(0);
        }

        out << "# vtk DataFile Version 3.0\n";
        out << "RTree visualization\n";
        out << "ASCII\n";
        out << "DATASET POLYDATA\n";
        out << std::setprecision(17);
        out << "POINTS " << points.size() << " double\n";
        for (const auto& point : points)
            out << point.x << " " << point.y << " " << point.z << "\n";

        out << "VERTICES " << centers.size() << " " << centers.size() * 2 << "\n";
        for (auto index : centers)
            out << "1 " << index << "\n";

        // Cada rectangulo se escribe como una celda de 5 puntos: el
        // indicador de cantidad (5) mas los cinco indices a, b, c, d y e.
        out << "LINES " << lines.size() << " " << lines.size() * 6 << "\n";
        for (const auto& line : lines)
            out << "5 " << line.a << " " << line.b << " " << line.c
                << " " << line.d << " " << line.e << "\n";

        if (!points.empty()) {
            out << "POINT_DATA " << points.size() << "\n";
            if constexpr (std::is_arithmetic_v<Ref>) {
                out << "SCALARS ref long 1\n";
                out << "LOOKUP_TABLE default\n";
                for (auto ref : pointRefs) out << ref << "\n";
            }
        }

        const TS cellCount = centers.size() + lines.size();
        out << "CELL_DATA " << cellCount << "\n";
        out << "SCALARS cell_kind int 1\n";
        out << "LOOKUP_TABLE default\n";
        for (TS i = 0; i < centers.size(); ++i) out << "2\n";
        for (const auto& box : boxes) out << box.kind << "\n";

        out << "SCALARS level int 1\n";
        out << "LOOKUP_TABLE default\n";
        for (TS i = 0; i < centers.size(); ++i) out << "0\n";
        for (const auto& box : boxes) out << box.level << "\n";
    }

    /**
     * @brief Serializa el árbol en texto.
     *
     * Guarda la capacidad y las entradas con sus MBR en orden de inserción.
     * Al leer el archivo se reconstruye el árbol con la misma capacidad.
     *
     * @param os Flujo de salida.
     * @param tree Árbol que se serializa.
     * @return El flujo de salida actualizado.
     */
    friend std::ostream& operator<<(std::ostream& os, const MySelf& tree) {
        std::lock_guard lock(tree.m_mutex);
        const auto oldPrecision = os.precision();
        os << std::setprecision(17);
        os << "RTree " << tree.m_entries.size() << " "
           << tree.m_maxEntries << " " << tree.m_minEntries << "\n";
        for (auto entry : tree.m_entries) {
            const auto& rect = entry->getRect();
            os << "E " << entry->getValue() << " " << entry->getRef() << " "
               << rect.xmin << " " << rect.ymin << " "
               << rect.xmax << " " << rect.ymax << "\n";
        }
        os.precision(oldPrecision);
        return os;
    }

    /**
     * @brief Carga un R Tree serializado en texto.
     *
     * El árbol destino se vacía antes de leer. Si el formato no es válido, se
     * activa `failbit` y el contenido puede quedar parcialmente cargado.
     *
     * @param is Flujo de entrada.
     * @param tree Árbol que se carga.
     * @return El flujo de entrada actualizado.
     */
    friend std::istream& operator>>(std::istream& is, MySelf& tree) {
        std::lock_guard lock(tree.m_mutex);
        tree.clearUnlocked();

        std::string tag;
        TS count = 0;
        TS maxEntries = 4;
        TS minEntries = 0;
        if (!(is >> tag >> count >> maxEntries >> minEntries) || tag != "RTree") {
            is.setstate(std::ios::failbit);
            return is;
        }

        tree.m_maxEntries = normalizeMax(maxEntries);
        tree.m_minEntries = normalizeMin(tree.m_maxEntries, minEntries);

        for (TS i = 0; i < count; ++i) {
            TC kind;
            value_type value;
            Ref ref;
            TD xmin, ymin, xmax, ymax;
            if (!(is >> kind >> value >> ref >> xmin >> ymin >> xmax >> ymax) ||
                (kind != 'E' && kind != 'e')) {
                is.setstate(std::ios::failbit);
                return is;
            }
            tree.insertUnlocked(value, ref, RTreeRect(xmin, ymin, xmax, ymax));
        }
        return is;
    }
};

#endif // __RTREE_H__
