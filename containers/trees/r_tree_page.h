/**
 * @file r_tree_page.h
 * @ingroup trees
 * @brief Caja (2D o 3D), entrada y página del R-Tree, su iterador y sus Traits.
 */

#ifndef __R_TREE_PAGE_H__
#define __R_TREE_PAGE_H__
#include <istream>
#include <ostream>
#include "../core/general_node.h"
#include "../core/general_iterator.h"
#include "../core/general_container.h"

/**
 * @brief Caja alineada a los ejes en `D` dimensiones: un rectángulo en 2D, un cubo en 3D.
 *
 * `lo[d]` y `hi[d]` son el mínimo y el máximo en el eje `d` (0 = x, 1 = y, 2 = z).
 * Un punto es una caja de tamaño 0.
 * @tparam T Tipo de las coordenadas.
 * @tparam D Número de dimensiones.
 */
template <typename T, size_t D = 2>
struct Rect {
    static constexpr size_t dimension = D;   ///< Número de ejes.
    T lo[D]{};                               ///< Mínimo en cada eje.
    T hi[D]{};                               ///< Máximo en cada eje.

    Rect() = default;
    /** @brief Punto (x, y). */
    Rect(T x, T y) requires (D == 2) : lo{x, y}, hi{x, y} {}
    /** @brief Rectángulo de (x1, y1) a (x2, y2). */
    Rect(T x1, T y1, T x2, T y2) requires (D == 2) : lo{x1, y1}, hi{x2, y2} {}
    /** @brief Punto (x, y, z). */
    Rect(T x, T y, T z) requires (D == 3) : lo{x, y, z}, hi{x, y, z} {}
    /** @brief Cubo de (x1, y1, z1) a (x2, y2, z2). */
    Rect(T x1, T y1, T z1, T x2, T y2, T z2) requires (D == 3) : lo{x1, y1, z1}, hi{x2, y2, z2} {}

    /** @brief Área en 2D, volumen en 3D: el producto de los lados. */
    T area() const {
        T out = 1;
        for (size_t d = 0; d < D; ++d) out *= hi[d] - lo[d];
        return out;
    }

    /** @brief Caja mínima que contiene a las dos (MBR). */
    Rect join(const Rect& o) const {
        Rect out;
        for (size_t d = 0; d < D; ++d) {
            out.lo[d] = lo[d] < o.lo[d] ? lo[d] : o.lo[d];
            out.hi[d] = hi[d] > o.hi[d] ? hi[d] : o.hi[d];
        }
        return out;
    }
    /** @brief Cuánto crece el área (o volumen) si se incluye `o`. */
    T enlargement(const Rect& o) const { return join(o).area() - area(); }

    /** @brief Se cruzan si se cruzan en todos los ejes. */
    bool intersects(const Rect& o) const {
        for (size_t d = 0; d < D; ++d)
            if (lo[d] > o.hi[d] || o.lo[d] > hi[d]) return false;
        return true;
    }
    /** @brief `true` si `o` queda completamente dentro. */
    bool contains(const Rect& o) const {
        for (size_t d = 0; d < D; ++d)
            if (o.lo[d] < lo[d] || hi[d] < o.hi[d]) return false;
        return true;
    }
    /** @brief Mismas coordenadas en todos los ejes. */
    bool operator==(const Rect& o) const {
        for (size_t d = 0; d < D; ++d)
            if (lo[d] != o.lo[d] || hi[d] != o.hi[d]) return false;
        return true;
    }

    /** @brief Formato `{lo..., hi...}`: en 2D `{minX,minY,maxX,maxY}`, en 3D `{x1,y1,z1,x2,y2,z2}`. */
    friend std::ostream& operator<<(std::ostream& os, const Rect& r) {
        os << "{";
        for (size_t k = 0; k < 2 * D; ++k) os << (k ? "," : "") << (k < D ? r.lo[k] : r.hi[k - D]);
        return os << "}";
    }
    /** @brief Lee `{lo..., hi...}`; falla si un delimitador no coincide o si un mínimo supera a su máximo. */
    friend std::istream& operator>>(std::istream& is, Rect& r) {
        if (!readDelim(is, '{')) return is;
        for (size_t k = 0; k < 2 * D; ++k)
            if ((k && !readDelim(is, ',')) || !(is >> (k < D ? r.lo[k] : r.hi[k - D]))) return is;
        if (!readDelim(is, '}')) return is;
        for (size_t d = 0; d < D; ++d)
            if (r.lo[d] > r.hi[d]) is.setstate(std::ios::failbit);
        return is;
    }
};

/** @brief Dato guardado en el R-Tree: su rectángulo y su valor. */
template <typename V, typename T, size_t D = 2>
struct RTreeEntry {
    Rect<T, D> box;     ///< Caja del dato (un punto si tiene tamaño 0).
    V       value{};    ///< Valor asociado (por ejemplo, el nombre del lugar).

    RTreeEntry() = default;
    /** @brief Entrada con caja `b` y valor `v`. */
    RTreeEntry(const Rect<T, D>& b, const V& v) : box(b), value(v) {}

    /** @brief Formato `{caja} valor`. */
    friend std::ostream& operator<<(std::ostream& os, const RTreeEntry& e) {
        return os << e.box << " " << streamValue(e.value);
    }
    /** @brief Lee el formato de `<<`. */
    friend std::istream& operator>>(std::istream& is, RTreeEntry& e) {
        return is >> e.box >> streamValue(e.value);
    }
};

/**
 * @brief Página (nodo) del R-Tree: `m_boxes[i]` encierra al hijo `i` o al dato `i`.
 *
 * Nivel 0 = hoja (guarda datos); nivel k = sus hijos tienen nivel k-1.
 * Tiene un espacio extra para poder desbordarse antes del split; las reglas de llenado las decide el árbol.
 */
template <typename V, typename T, size_t D = 2>
class RTreePage {
public:
    using Entry  = RTreeEntry<V, T, D>;   ///< Dato de una hoja.
    using Node   = GeneralNode<Entry>;    ///< Nodo que guarda un dato.
    using Box    = Rect<T, D>;            ///< Caja (MBR o caja del dato).
    using MySelf = RTreePage<V, T, D>;    ///< Esta página.
private:
    size_t   m_capacity = 4;
    size_t   m_size     = 0;
    size_t   m_level    = 0;
    Box*     m_boxes    = nullptr;
    Node*    m_entries  = nullptr;   // solo en hojas
    MySelf** m_children = nullptr;   // solo en páginas internas
    MySelf*  m_parent   = nullptr;

    /** @brief Copia la posición `from` de `src` al final de esta página. */
    void append(MySelf* src, size_t from) {
        m_boxes[m_size] = src->m_boxes[from];
        if (isLeaf()) m_entries[m_size] = src->m_entries[from];
        else {
            m_children[m_size] = src->m_children[from];
            m_children[m_size]->m_parent = this;
        }
        ++m_size;
    }

public:
    /** @brief Página con espacio para `maxEntries + 1` entradas. */
    RTreePage(size_t maxEntries, size_t level) : m_capacity(maxEntries + 1), m_level(level) {
        m_boxes    = new Box[m_capacity];
        m_entries  = new Node[m_capacity];
        m_children = new MySelf*[m_capacity]();
    }

    /** @brief Libera la página y sus subárboles. */
    ~RTreePage() {
        for (size_t i = 0; i < m_size; ++i)
            delete m_children[i];
        delete[] m_children;
        delete[] m_entries;
        delete[] m_boxes;
    }

    size_t size()   const { return m_size; }        ///< Entradas usadas.
    size_t level()  const { return m_level; }       ///< 0 = hoja.
    bool   empty()  const { return m_size == 0; }   ///< `true` si no tiene entradas.
    bool   isLeaf() const { return m_level == 0; }  ///< `true` si guarda datos.

    const Box&  box(size_t i)   const { return m_boxes[i]; }        ///< Caja de la entrada `i`.
    void        setBox(size_t i, const Box& b) { m_boxes[i] = b; }  ///< Cambia la caja `i`.
    Node&       entry(size_t i)       { return m_entries[i]; }      ///< Dato `i` (solo en hojas).
    const Node& entry(size_t i) const { return m_entries[i]; }      ///< Dato `i` (solo en hojas).
    MySelf*     child(size_t i) const { return m_children[i]; }     ///< Hijo `i` (solo en internas).
    MySelf*     parent()        const { return m_parent; }          ///< Página padre; nula en la raíz.
    void        setParent(MySelf* page) { m_parent = page; }        ///< Cambia el padre.

    /** @brief Posición de `page` entre los hijos. */
    size_t childIndex(const MySelf* page) const {
        for (size_t i = 0; i < m_size; ++i)
            if (m_children[i] == page) return i;
        return m_size;
    }

    /** @brief MBR de toda la página. */
    Box mbr() const {
        Box out = m_boxes[0];
        for (size_t i = 1; i < m_size; ++i)
            out = out.join(m_boxes[i]);
        return out;
    }

    /** @brief Hoja: agrega un dato al final. */
    void add(const Node& node) {
        m_boxes[m_size]   = node.value().box;
        m_entries[m_size] = node;
        ++m_size;
    }
    /** @brief Página interna: agrega un hijo con su MBR al final. */
    void add(const Box& b, MySelf* page) {
        m_boxes[m_size]    = b;
        m_children[m_size] = page;
        page->m_parent     = this;
        ++m_size;
    }

    /**
     * @brief Split cuadrático (Guttman): reparte las entradas en dos grupos.
     *
     * Esta página se queda con un grupo y devuelve una página nueva con el otro;
     * cada grupo tiene al menos `minFill` entradas.
     */
    MySelf* split(size_t minFill) {
        size_t n = m_size;
        MySelf* all   = new MySelf(m_capacity - 1, m_level);   // copia temporal de todas las entradas
        for (size_t i = 0; i < n; ++i) all->append(this, i);
        for (size_t i = 0; i < n; ++i) m_children[i] = nullptr;
        m_size = 0;

        // PickSeeds: el par que más área desperdicia si quedan juntos
        size_t s1 = 0, s2 = 1;
        T worst{};
        bool first = true;
        for (size_t i = 0; i < n; ++i)
            for (size_t j = i + 1; j < n; ++j) {
                T waste = all->m_boxes[i].join(all->m_boxes[j]).area()
                        - all->m_boxes[i].area() - all->m_boxes[j].area();
                if (first || waste > worst) { worst = waste; s1 = i; s2 = j; first = false; }
            }

        MySelf* other = new MySelf(m_capacity - 1, m_level);
        bool* used = new bool[n]();
        append(all, s1);        used[s1] = true;
        other->append(all, s2); used[s2] = true;
        Box boxA = all->m_boxes[s1], boxB = all->m_boxes[s2];

        for (size_t left = n - 2; left > 0; --left) {
            // si un grupo necesita todas las que quedan para llegar al mínimo, se las lleva
            MySelf* forced = nullptr;
            if (m_size + left == minFill)        forced = this;
            else if (other->m_size + left == minFill) forced = other;
            if (forced) {
                for (size_t i = 0; i < n; ++i)
                    if (!used[i]) { forced->append(all, i); used[i] = true; }
                break;
            }

            // PickNext: la entrada con más preferencia por un grupo
            size_t next = n;
            T best{};
            for (size_t i = 0; i < n; ++i) {
                if (used[i]) continue;
                T d1 = boxA.enlargement(all->m_boxes[i]);
                T d2 = boxB.enlargement(all->m_boxes[i]);
                T diff = d1 > d2 ? d1 - d2 : d2 - d1;
                if (next == n || diff > best) { best = diff; next = i; }
            }
            T d1 = boxA.enlargement(all->m_boxes[next]);
            T d2 = boxB.enlargement(all->m_boxes[next]);
            bool toA = d1 < d2 || (d1 == d2 && (boxA.area() < boxB.area() ||
                       (boxA.area() == boxB.area() && m_size <= other->m_size)));
            if (toA) { append(all, next);        boxA = boxA.join(all->m_boxes[next]); }
            else     { other->append(all, next); boxB = boxB.join(all->m_boxes[next]); }
            used[next] = true;
        }

        for (size_t i = 0; i < n; ++i) all->m_children[i] = nullptr;
        all->m_size = 0;
        delete all;
        delete[] used;
        return other;
    }
};

/** @brief Iterador por los datos de las hojas: guarda solo la página y el índice actuales. */
template <typename V, typename T, size_t D = 2>
class RTreeIterator : public GeneralIterator<RTreeIterator<V, T, D>, GeneralNode<RTreeEntry<V, T, D>>> {
public:
    using Parent = GeneralIterator<RTreeIterator<V, T, D>, GeneralNode<RTreeEntry<V, T, D>>>;   ///< Iterador base.
    using Page   = RTreePage<V, T, D>;                                                         ///< Página que recorre.
    using Parent::m_ptr;
private:
    Page*  m_page  = nullptr;
    size_t m_index = 0;

    /** @brief Baja por el hijo 0 hasta una hoja. */
    void goLeft(Page* page) {
        while (!page->isLeaf())
            page = page->child(0);
        m_page  = page;
        m_index = 0;
    }
    void update() {
        m_ptr = m_page ? &m_page->entry(m_index) : nullptr;
    }
public:
    /** @brief Iterador al primer dato de `root`. */
    RTreeIterator(Page* root = nullptr) : Parent(nullptr) {
        if (root && !root->empty()) goLeft(root);
        update();
    }

    /** @brief Avanza: sigue en la hoja o sube hasta un hermano derecho y baja a su primera hoja. */
    RTreeIterator& operator++() {
        if (!m_page) return *this;
        if (m_index + 1 < m_page->size()) {
            ++m_index;
        } else {
            Page* page = m_page;
            m_page = nullptr;
            while (page->parent()) {
                Page*  up = page->parent();
                size_t i  = up->childIndex(page);
                if (i + 1 < up->size()) { goLeft(up->child(i + 1)); break; }
                page = up;
            }
        }
        update();
        return *this;
    }
};

/**
 * @brief Rasgos del R-Tree.
 * @tparam V Tipo del valor guardado.
 * @tparam T Tipo de las coordenadas.
 * @tparam D Dimensiones: 2 = rectángulos, 3 = cubos.
 */
template <typename V, typename T = double, size_t D = 2>
struct RTreeTraits : public AscendingTraits<RTreeEntry<V, T, D>> {
    using Value           = V;                                  ///< Tipo del valor.
    using Coord           = T;                                  ///< Tipo de las coordenadas.
    static constexpr size_t dimension = D;                      ///< 2 = rectángulos, 3 = cubos.
    using Node            = GeneralNode<RTreeEntry<V, T, D>>;   ///< Nodo que guarda un dato.
    using ForwardIterator = RTreeIterator<V, T, D>;             ///< Recorre los datos de las hojas.
};

#endif // __R_TREE_PAGE_H__
