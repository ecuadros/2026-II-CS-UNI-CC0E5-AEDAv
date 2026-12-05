/**
 * @file r_tree_page.h
 * @ingroup trees
 * @brief Rectángulo, entrada y página del R-Tree, su iterador y sus Traits.
 */

#ifndef __R_TREE_PAGE_H__
#define __R_TREE_PAGE_H__
#include <istream>
#include <ostream>
#include "../core/general_node.h"
#include "../core/general_iterator.h"
#include "../core/general_container.h"

/** @brief Rectángulo 2D alineado a los ejes; un punto es un rectángulo de área 0. */
template <typename T>
struct Rect {
    T minX{}, minY{}, maxX{}, maxY{};

    Rect() = default;
    Rect(T x, T y) : minX(x), minY(y), maxX(x), maxY(y) {}
    Rect(T x1, T y1, T x2, T y2) : minX(x1), minY(y1), maxX(x2), maxY(y2) {}

    T area() const { return (maxX - minX) * (maxY - minY); }

    /** @brief Rectángulo mínimo que contiene a los dos (MBR). */
    Rect join(const Rect& o) const {
        return Rect(minX < o.minX ? minX : o.minX, minY < o.minY ? minY : o.minY,
                    maxX > o.maxX ? maxX : o.maxX, maxY > o.maxY ? maxY : o.maxY);
    }
    /** @brief Cuánto crece el área si se incluye `o`. */
    T enlargement(const Rect& o) const { return join(o).area() - area(); }

    bool intersects(const Rect& o) const {
        return minX <= o.maxX && o.minX <= maxX && minY <= o.maxY && o.minY <= maxY;
    }
    bool contains(const Rect& o) const {
        return minX <= o.minX && o.maxX <= maxX && minY <= o.minY && o.maxY <= maxY;
    }
    bool operator==(const Rect& o) const {
        return minX == o.minX && minY == o.minY && maxX == o.maxX && maxY == o.maxY;
    }

    /** @brief Formato `{minX,minY,maxX,maxY}`. */
    friend std::ostream& operator<<(std::ostream& os, const Rect& r) {
        return os << "{" << r.minX << "," << r.minY << "," << r.maxX << "," << r.maxY << "}";
    }
    /** @brief Lee `{minX,minY,maxX,maxY}`; falla si un delimitador no coincide o si min > max. */
    friend std::istream& operator>>(std::istream& is, Rect& r) {
        if (readDelim(is, '{') && is >> r.minX && readDelim(is, ',') && is >> r.minY && readDelim(is, ',') &&
            is >> r.maxX && readDelim(is, ',') && is >> r.maxY && readDelim(is, '}') &&
            (r.minX > r.maxX || r.minY > r.maxY))
            is.setstate(std::ios::failbit);
        return is;
    }
};

/** @brief Dato guardado en el R-Tree: su rectángulo y su valor. */
template <typename V, typename T>
struct RTreeEntry {
    Rect<T> box;
    V       value{};

    RTreeEntry() = default;
    RTreeEntry(const Rect<T>& b, const V& v) : box(b), value(v) {}

    /** @brief Formato `{minX,minY,maxX,maxY} valor`. */
    friend std::ostream& operator<<(std::ostream& os, const RTreeEntry& e) {
        return os << e.box << " " << streamValue(e.value);
    }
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
template <typename V, typename T>
class RTreePage {
public:
    using Entry  = RTreeEntry<V, T>;
    using Node   = GeneralNode<Entry>;
    using Box    = Rect<T>;
    using MySelf = RTreePage<V, T>;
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

    size_t size()   const { return m_size; }
    size_t level()  const { return m_level; }
    bool   empty()  const { return m_size == 0; }
    bool   isLeaf() const { return m_level == 0; }

    const Box&  box(size_t i)   const { return m_boxes[i]; }
    void        setBox(size_t i, const Box& b) { m_boxes[i] = b; }
    Node&       entry(size_t i)       { return m_entries[i]; }
    const Node& entry(size_t i) const { return m_entries[i]; }
    MySelf*     child(size_t i) const { return m_children[i]; }
    MySelf*     parent()        const { return m_parent; }
    void        setParent(MySelf* page) { m_parent = page; }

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
template <typename V, typename T>
class RTreeIterator : public GeneralIterator<RTreeIterator<V, T>, GeneralNode<RTreeEntry<V, T>>> {
public:
    using Parent = GeneralIterator<RTreeIterator<V, T>, GeneralNode<RTreeEntry<V, T>>>;
    using Page   = RTreePage<V, T>;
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
 */
template <typename V, typename T = double>
struct RTreeTraits : public AscendingTraits<RTreeEntry<V, T>> {
    using Value           = V;
    using Coord           = T;
    using Node            = GeneralNode<RTreeEntry<V, T>>;
    using ForwardIterator = RTreeIterator<V, T>;
};

#endif // __R_TREE_PAGE_H__
