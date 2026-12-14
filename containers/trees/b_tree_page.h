/**
 * @file b_tree_page.h
 * @ingroup trees
 * @brief Página de los árboles B y B+, el iterador del árbol B y sus Traits.
 */

#ifndef __B_TREE_PAGE_H__
#define __B_TREE_PAGE_H__
#include "../core/general_node.h"
#include "../core/general_iterator.h"
#include "../core/general_container.h"

/** @brief Página (nodo) de un árbol B o B+: claves, hijos, padre y siguiente hoja (B+). */
template <typename T>
class BTreePage {
public:
    using value_type = T;                ///< Tipo de la clave.
    using Node       = GeneralNode<T>;   ///< Clave con su `ref`.
    using MySelf     = BTreePage<T>;     ///< Esta página.
private:
    size_t   m_capacity = 3;          ///< Orden m: cabe una clave extra para desbordarse antes del split.
    size_t   m_size     = 0;          ///< Claves usadas.
    Node*    m_keys     = nullptr;    ///< Claves ordenadas (arreglo de `m_capacity`).
    MySelf** m_children = nullptr;    ///< `m_size + 1` hijos; todos nulos en una hoja. La página es su dueña.
    MySelf*  m_parent   = nullptr;    ///< Página padre; nula en la raíz.
    MySelf*  m_next     = nullptr;    ///< B+: hoja siguiente a la derecha (no es dueña).

    /** @brief Pone `page` como hijo `i` y actualiza su padre. */
    void link(size_t i, MySelf* page) {
        m_children[i] = page;
        if (page) page->m_parent = this;
    }

public:
    /** @brief Página vacía con espacio para `capacity` claves y `capacity + 1` hijos. */
    BTreePage(size_t capacity) : m_capacity(capacity) {
        m_keys     = new Node[m_capacity];
        m_children = new MySelf*[m_capacity + 1]();
    }

    /** @brief Libera la página y, en cascada, sus subárboles (no sigue `m_next`). */
    ~BTreePage() {
        for (size_t i = 0; i <= m_size; ++i)
            delete m_children[i];
        delete[] m_children;
        delete[] m_keys;
    }

    size_t size()     const { return m_size; }                ///< Claves usadas.
    size_t capacity() const { return m_capacity; }            ///< Claves que caben.
    bool   empty()  const { return m_size == 0; }             ///< `true` si no tiene claves.
    bool   isLeaf() const { return m_children[0] == nullptr; } ///< `true` si no tiene hijos.

    Node&       key(size_t i)         { return m_keys[i]; }       ///< Clave `i`.
    const Node& key(size_t i)   const { return m_keys[i]; }       ///< Clave `i`.
    MySelf*     child(size_t i) const { return m_children[i]; }   ///< Hijo `i` (de 0 a `size()`).
    MySelf*     parent()        const { return m_parent; }        ///< Página padre; nula en la raíz.
    void        setChild(size_t i, MySelf* page) { link(i, page); }   ///< Pone `page` como hijo `i`.
    void        setParent(MySelf* page)          { m_parent = page; } ///< Cambia el padre.
    MySelf*     next()          const { return m_next; }          ///< B+: hoja siguiente; nula en la última.

    /** @brief Posición de `page` entre los hijos. */
    size_t childIndex(const MySelf* page) const {
        for (size_t i = 0; i <= m_size; ++i)
            if (m_children[i] == page) return i;
        return m_size + 1;
    }

    /** @brief Primera posición cuya clave no es menor que `value` (búsqueda binaria). */
    template <typename Compare>
    size_t findPlace(const T& value, Compare comp) const {
        size_t lo = 0, hi = m_size;
        while (lo < hi) {
            size_t mid = lo + (hi - lo) / 2;
            if (comp(m_keys[mid].getValue(), value)) lo = mid + 1;
            else                                     hi = mid;
        }
        return lo;
    }

    /** @brief Primera posición cuya clave es mayor que `value` (búsqueda binaria). */
    template <typename Compare>
    size_t upperPlace(const T& value, Compare comp) const {
        size_t lo = 0, hi = m_size;
        while (lo < hi) {
            size_t mid = lo + (hi - lo) / 2;
            if (comp(value, m_keys[mid].getValue())) hi = mid;
            else                                     lo = mid + 1;
        }
        return lo;
    }

    /** @brief Inserta `node` en `i` y `rightChild` en `i+1`. */
    void insert(size_t i, const Node& node, MySelf* rightChild = nullptr) {
        for (size_t j = m_size; j > i; --j)
            m_keys[j] = m_keys[j - 1];
        for (size_t j = m_size + 1; j > i + 1; --j)
            m_children[j] = m_children[j - 1];
        m_keys[i] = node;
        link(i + 1, rightChild);
        ++m_size;
    }

    /** @brief Quita la clave `i` y el hijo `i+1`; devuelve la clave. */
    Node remove(size_t i) {
        Node out = m_keys[i];
        for (size_t j = i; j + 1 < m_size; ++j)
            m_keys[j] = m_keys[j + 1];
        for (size_t j = i + 1; j < m_size; ++j)
            m_children[j] = m_children[j + 1];
        m_children[m_size] = nullptr;
        --m_size;
        return out;
    }

    /** @brief Divide el hijo `i`: la clave del medio sube. */
    void split(size_t i) {
        MySelf* left  = m_children[i];
        size_t  mid   = left->m_size / 2;
        MySelf* right = new MySelf(left->m_capacity);

        right->m_size = left->m_size - mid - 1;
        for (size_t j = 0; j < right->m_size; ++j)
            right->m_keys[j] = left->m_keys[mid + 1 + j];
        for (size_t j = 0; j <= right->m_size; ++j) {
            right->link(j, left->m_children[mid + 1 + j]);
            left->m_children[mid + 1 + j] = nullptr;
        }
        Node up = left->m_keys[mid];
        left->m_size = mid;
        insert(i, up, right);
    }

    /** @brief El hijo `i` toma una clave del hermano izquierdo. */
    void borrowLeft(size_t i) {
        MySelf* c = m_children[i];
        MySelf* l = m_children[i - 1];
        for (size_t j = c->m_size; j > 0; --j)
            c->m_keys[j] = c->m_keys[j - 1];
        for (size_t j = c->m_size + 1; j > 0; --j)
            c->m_children[j] = c->m_children[j - 1];
        c->m_keys[0]     = m_keys[i - 1];
        c->link(0, l->m_children[l->m_size]);
        ++c->m_size;

        m_keys[i - 1] = l->m_keys[l->m_size - 1];
        l->m_children[l->m_size] = nullptr;
        --l->m_size;
    }

    /** @brief El hijo `i` toma una clave del hermano derecho. */
    void borrowRight(size_t i) {
        MySelf* c = m_children[i];
        MySelf* r = m_children[i + 1];
        c->m_keys[c->m_size]         = m_keys[i];
        c->link(c->m_size + 1, r->m_children[0]);
        ++c->m_size;

        m_keys[i] = r->m_keys[0];
        for (size_t j = 0; j + 1 < r->m_size; ++j)
            r->m_keys[j] = r->m_keys[j + 1];
        for (size_t j = 0; j < r->m_size; ++j)
            r->m_children[j] = r->m_children[j + 1];
        r->m_children[r->m_size] = nullptr;
        --r->m_size;
    }

    /** @brief Une el hijo `i`, la clave `i` y el hijo `i+1`. */
    void merge(size_t i) {
        MySelf* l = m_children[i];
        MySelf* r = m_children[i + 1];

        l->m_keys[l->m_size] = m_keys[i];
        for (size_t j = 0; j < r->m_size; ++j)
            l->m_keys[l->m_size + 1 + j] = r->m_keys[j];
        for (size_t j = 0; j <= r->m_size; ++j) {
            l->link(l->m_size + 1 + j, r->m_children[j]);
            r->m_children[j] = nullptr;
        }
        l->m_size += 1 + r->m_size;
        r->m_size = 0;
        remove(i);
        delete r;
    }

    /** @brief B+: divide la hoja `i`; la primera clave de la derecha se copia al padre. */
    void splitLeaf(size_t i) {
        MySelf* left  = m_children[i];
        size_t  mid   = left->m_size / 2;
        MySelf* right = new MySelf(left->m_capacity);

        right->m_size = left->m_size - mid;
        for (size_t j = 0; j < right->m_size; ++j)
            right->m_keys[j] = left->m_keys[mid + j];
        left->m_size = mid;

        right->m_next = left->m_next;
        left->m_next  = right;
        insert(i, right->m_keys[0], right);
    }

    /** @brief B+: la hoja `i` toma la última clave de la hoja izquierda. */
    void borrowLeftLeaf(size_t i) {
        MySelf* c = m_children[i];
        MySelf* l = m_children[i - 1];
        for (size_t j = c->m_size; j > 0; --j)
            c->m_keys[j] = c->m_keys[j - 1];
        c->m_keys[0] = l->m_keys[l->m_size - 1];
        ++c->m_size;
        --l->m_size;
        m_keys[i - 1] = c->m_keys[0];
    }

    /** @brief B+: la hoja `i` toma la primera clave de la hoja derecha. */
    void borrowRightLeaf(size_t i) {
        MySelf* c = m_children[i];
        MySelf* r = m_children[i + 1];
        c->m_keys[c->m_size] = r->m_keys[0];
        ++c->m_size;
        for (size_t j = 0; j + 1 < r->m_size; ++j)
            r->m_keys[j] = r->m_keys[j + 1];
        --r->m_size;
        m_keys[i] = r->m_keys[0];
    }

    /** @brief B+: une las hojas `i` e `i+1`; el separador del padre se descarta. */
    void mergeLeaves(size_t i) {
        MySelf* l = m_children[i];
        MySelf* r = m_children[i + 1];
        for (size_t j = 0; j < r->m_size; ++j)
            l->m_keys[l->m_size + j] = r->m_keys[j];
        l->m_size += r->m_size;
        l->m_next  = r->m_next;
        r->m_size  = 0;
        remove(i);
        delete r;
    }
};

/** @brief Iterador en orden: guarda solo la página y el índice actuales. */
template <typename T>
class BTreeIterator : public GeneralIterator<BTreeIterator<T>, GeneralNode<T>> {
public:
    using Parent = GeneralIterator<BTreeIterator<T>, GeneralNode<T>>;   ///< Iterador base.
    using Page   = BTreePage<T>;                                       ///< Página que recorre.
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
    /** @brief Apunta `m_ptr` a la clave actual. */
    void update() {
        m_ptr = m_page ? &m_page->key(m_index) : nullptr;
    }
public:
    /** @brief Iterador al primer elemento de `root`. */
    BTreeIterator(Page* root = nullptr) : Parent(nullptr) {
        if (root && !root->empty()) goLeft(root);
        update();
    }

    /** @brief Avanza: baja por el hijo derecho, sigue en la hoja o sube por el padre. */
    BTreeIterator& operator++() {
        if (!m_page) return *this;

        if (!m_page->isLeaf()) {
            goLeft(m_page->child(m_index + 1));
        } else if (m_index + 1 < m_page->size()) {
            ++m_index;
        } else {
            Page* page = m_page;
            m_page = nullptr;
            while (page->parent()) {
                Page*  up = page->parent();
                size_t i  = up->childIndex(page);
                if (i < up->size()) { m_page = up; m_index = i; break; }
                page = up;
            }
        }
        update();
        return *this;
    }
};

/** @brief Rasgos comunes del Árbol B: tipo de nodo e iterador. */
template <typename T>
struct BTreeTraits {
    using Node            = GeneralNode<T>;     ///< Nodo `(clave, ref)`.
    using ForwardIterator = BTreeIterator<T>;   ///< Recorre las claves en orden.
};

template <typename T>
struct BTreeAscTraits : public AscendingTraits<T>, public BTreeTraits<T> {};

template <typename T>
struct BTreeDescTraits : public DescendingTraits<T>, public BTreeTraits<T> {};

#endif // __B_TREE_PAGE_H__
