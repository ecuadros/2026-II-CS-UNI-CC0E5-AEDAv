/**
 * @file b_tree.h
 * @ingroup trees
 * @brief Árbol B genérico y thread-safe.
 *
 * Orden `m`: máximo `m - 1` claves por página y mínimo `(m + 1) / 2 - 1` (salvo la raíz).
 * Claves únicas.
 */

#ifndef __B_TREE_H__
#define __B_TREE_H__
#include <ostream>
#include <string>
#include <utility>
#include "../core/general_container.h"
#include "../core/mixins.h"
#include "../vector.h"
#include "b_tree_page.h"

template <typename Traits, template <typename> typename... Mixins>
class BaseBTree;

/** @brief Árbol B con sus mixins. */
template <typename Traits>
using BTree = BaseBTree<Traits, Callable, Applicable, Searchable, Printable, Readable>;

/**
 * @brief Árbol B ordenado según `Traits::Compare`.
 * @tparam Traits `BTreeAscTraits` o `BTreeDescTraits`.
 * @tparam Mixins Mixins del contenedor.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseBTree : public GeneralContainer<Traits, Mixins...> {
public:
    using MySelf  = BaseBTree;
    using Parent  = GeneralContainer<Traits, Mixins...>;
    using typename Parent::value_type;
    using typename Parent::Node;
    using typename Parent::ForwardIterator;
    using Compare = typename Traits::Compare;
    using Page    = BTreePage<value_type>;
protected:
    using Parent::m_mutex;
    size_t m_order = 3;
    size_t m_count = 0;
    Page*  m_pRoot = nullptr;

    static bool equal(const value_type& a, const value_type& b) {
        return !Compare()(a, b) && !Compare()(b, a);
    }

    bool insert(Page* page, const value_type& value, Ref ref);
    bool remove(Page* page, const value_type& value);
    Node removeMax(Page* page);

    /** @brief Máximo de claves: `m - 1`. */
    virtual size_t maxKeys(const Page* page) const { (void)page; return m_order - 1; }
    /** @brief Mínimo de claves: `(m + 1) / 2 - 1`. */
    virtual size_t minKeys(const Page* page) const { (void)page; return (m_order + 1) / 2 - 1; }
    /** @brief Crea una página con espacio para `m` claves. */
    virtual Page*  newPage() const { return new Page(m_order); }

    bool isOverflow (const Page* page) const { return page->size() > maxKeys(page); }
    bool isUnderflow(const Page* page) const { return page->size() < minKeys(page); }

    /** @brief Arregla un hijo desbordado (split). */
    virtual void fixOverflow(Page* parent, size_t i) { parent->split(i); }
    /** @brief Arregla la raíz desbordada (raíz nueva). */
    virtual void fixRootOverflow();
    /** @brief Arregla un hijo con pocas claves (borrow o merge). */
    virtual void fixUnderflow(Page* parent, size_t i);

    void printPage(std::ostream& os, const Page* page, const std::string& prefix, bool last, bool root) const;

public:
    BaseBTree(size_t order = 3) : m_order(order < 3 ? 3 : order) {}
    BaseBTree(const BaseBTree& other) : m_order(other.m_order) { this->copy_from(other); }
    BaseBTree(BaseBTree&& other) noexcept : m_order(other.m_order) { *this = std::move(other); }
    virtual ~BaseBTree() { clear(); }

    BaseBTree& operator=(const BaseBTree& other) {
        if (this != &other) {
            m_order = other.m_order;
            this->copy_from(other);
        }
        return *this;
    }
    BaseBTree& operator=(BaseBTree&& other) noexcept {
        this->move_from(other, [&] {
            m_order = other.m_order;
            m_count = std::exchange(other.m_count, 0);
            m_pRoot = std::exchange(other.m_pRoot, nullptr);
        });
        return *this;
    }

    /** @brief Inserta `(value, ref)`; ignora claves repetidas. */
    void push_back(const value_type& value, Ref ref = 0) override;
    /** @brief Elimina `value`; devuelve `true` si existía. */
    bool remove(const value_type& value);
    /** @brief Busca `value` y copia su referencia en `ref`. */
    bool find(const value_type& value, Ref& ref) const;
    bool contains(const value_type& value) const { Ref ref; return find(value, ref); }

    /** @brief Vacía el árbol. */
    void clear() override {
        std::lock_guard lock(m_mutex);
        delete m_pRoot;
        m_pRoot = nullptr;
        m_count = 0;
    }
    /** @brief Reordena el árbol tras `ApplyFunction`. */
    void rebuild() override;

    size_t size()  const { std::lock_guard lock(m_mutex); return m_count; }
    size_t order() const { return m_order; }
    /** @brief Número de niveles. */
    size_t height() const;

    /** @brief Dibuja las páginas del árbol. */
    std::ostream& print_tree(std::ostream& os) const;

    ForwardIterator begin() const override { return ForwardIterator(m_pRoot); }
    ForwardIterator end()   const override { return ForwardIterator(nullptr); }
};

template <typename Traits, template <typename> typename... Mixins>
void BaseBTree<Traits, Mixins...>::push_back(const value_type& value, Ref ref) {
    std::lock_guard lock(m_mutex);
    if (!m_pRoot) m_pRoot = newPage();
    if (!insert(m_pRoot, value, ref)) return;
    ++m_count;
    if (isOverflow(m_pRoot)) fixRootOverflow();
}

template <typename Traits, template <typename> typename... Mixins>
void BaseBTree<Traits, Mixins...>::fixRootOverflow() {
    Page* newRoot = newPage();
    newRoot->setChild(0, m_pRoot);
    newRoot->split(0);
    m_pRoot = newRoot;
}

template <typename Traits, template <typename> typename... Mixins>
bool BaseBTree<Traits, Mixins...>::insert(Page* page, const value_type& value, Ref ref) {
    size_t i = page->findPlace(value, Compare());
    if (i < page->size() && equal(page->key(i).getValue(), value))
        return false;
    if (page->isLeaf()) {
        page->insert(i, Node(value, ref));
        return true;
    }
    Page* child = page->child(i);
    if (!insert(child, value, ref)) return false;
    if (isOverflow(child)) fixOverflow(page, i);
    return true;
}

template <typename Traits, template <typename> typename... Mixins>
bool BaseBTree<Traits, Mixins...>::remove(const value_type& value) {
    std::lock_guard lock(m_mutex);
    if (!m_pRoot || !remove(m_pRoot, value)) return false;
    --m_count;
    if (m_pRoot->empty()) {
        Page* old = m_pRoot;
        m_pRoot = old->child(0);
        if (m_pRoot) m_pRoot->setParent(nullptr);
        old->setChild(0, nullptr);
        delete old;
    }
    return true;
}

template <typename Traits, template <typename> typename... Mixins>
bool BaseBTree<Traits, Mixins...>::remove(Page* page, const value_type& value) {
    size_t i = page->findPlace(value, Compare());
    bool found = i < page->size() && equal(page->key(i).getValue(), value);

    if (page->isLeaf()) {
        if (!found) return false;
        page->remove(i);
        return true;
    }
    if (found) {
        page->key(i) = removeMax(page->child(i));
    } else if (!remove(page->child(i), value)) {
        return false;
    }
    fixUnderflow(page, i);
    return true;
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseBTree<Traits, Mixins...>::removeMax(Page* page) -> Node {
    if (page->isLeaf())
        return page->remove(page->size() - 1);
    size_t last = page->size();
    Node max = removeMax(page->child(last));
    fixUnderflow(page, last);
    return max;
}

template <typename Traits, template <typename> typename... Mixins>
void BaseBTree<Traits, Mixins...>::fixUnderflow(Page* parent, size_t i) {
    Page* c = parent->child(i);
    if (!isUnderflow(c)) return;
    if (i > 0 && parent->child(i - 1)->size() > minKeys(parent->child(i - 1)))
        parent->borrowLeft(i);
    else if (i < parent->size() && parent->child(i + 1)->size() > minKeys(parent->child(i + 1)))
        parent->borrowRight(i);
    else
        parent->merge(i > 0 ? i - 1 : i);
}

template <typename Traits, template <typename> typename... Mixins>
bool BaseBTree<Traits, Mixins...>::find(const value_type& value, Ref& ref) const {
    std::lock_guard lock(m_mutex);
    const Page* page = m_pRoot;
    while (page) {
        size_t i = page->findPlace(value, Compare());
        if (i < page->size() && equal(page->key(i).getValue(), value)) {
            ref = page->key(i).getRef();
            return true;
        }
        page = page->child(i);
    }
    return false;
}

template <typename Traits, template <typename> typename... Mixins>
size_t BaseBTree<Traits, Mixins...>::height() const {
    std::lock_guard lock(m_mutex);
    size_t h = 0;
    for (const Page* page = m_pRoot; page && !page->empty(); page = page->child(0))
        ++h;
    return h;
}

template <typename Traits, template <typename> typename... Mixins>
void BaseBTree<Traits, Mixins...>::rebuild() {
    std::lock_guard lock(m_mutex);
    Vector<VectorAscTraits<value_type>> tmp;
    for (const auto& node : *this)
        tmp.push_back(node.getValue(), node.getRef());
    clear();
    for (size_t i = 0; i < tmp.size(); ++i)
        push_back(tmp[i].getValue(), tmp[i].getRef());
}

template <typename Traits, template <typename> typename... Mixins>
std::ostream& BaseBTree<Traits, Mixins...>::print_tree(std::ostream& os) const {
    std::lock_guard lock(m_mutex);
    if (!m_pRoot || m_pRoot->empty()) return os << "(vacío)\n";
    printPage(os, m_pRoot, "", true, true);
    return os;
}

template <typename Traits, template <typename> typename... Mixins>
void BaseBTree<Traits, Mixins...>::printPage(std::ostream& os, const Page* page,
                                             const std::string& prefix, bool last, bool root) const {
    os << prefix << (root ? "" : (last ? "└── " : "├── ")) << "[";
    for (size_t i = 0; i < page->size(); ++i)
        os << (i ? " " : "") << page->key(i).getValue();
    os << "]\n";
    if (page->isLeaf()) return;
    std::string next = root ? "" : prefix + (last ? "    " : "│   ");
    for (size_t i = 0; i <= page->size(); ++i)
        printPage(os, page->child(i), next, i == page->size(), false);
}

#endif // __B_TREE_H__
