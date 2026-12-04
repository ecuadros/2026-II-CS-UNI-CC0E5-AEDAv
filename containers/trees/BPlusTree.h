#ifndef CONTAINERS_BPLUSTREE_H
#define CONTAINERS_BPLUSTREE_H

#include "../core/GeneralIterator.h"
#include "../core/traits.h"
#include "../core/traversalops.h"
#include <algorithm>
#include <concepts>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

/** Resultado de una operación sobre un nodo, que el nodo padre usa para reorganizarse. */
enum class BPlusStatus { ok, overflow, underflow, duplicate, notfound };

/** Nodo válido para BPlusTree: insertar, eliminar, buscar, posicionarse, dividir la raíz, copiar e intercambiar. */
template <typename P>
concept BPlusPageConcept = requires(P& page, const P& cpage, const typename P::value_type& key,
                                    const typename P::ref_type& ref, typename P::Index n) {
    typename P::Node;
    { page.insert(key, ref) } -> std::same_as<BPlusStatus>;
    { page.remove(key) } -> std::same_as<BPlusStatus>;
    { cpage.search(key) } -> std::convertible_to<const typename P::Node*>;
    { cpage.seek(key, true) };
    { cpage.size() } -> std::convertible_to<typename P::Index>;
    { cpage.height() } -> std::convertible_to<typename P::Index>;
    { cpage.capacity() } -> std::convertible_to<typename P::Index>;
    page.split_root();
    page.shrink_root();
    page.reset();
    page.swap(page);
    P(n, true);
    P(cpage);
};

/** Tipo de la entrada a la que apunta un iterador sobre @p Page: constante si la página lo es. */
template <typename Page>
using BPlusEntryOf = std::conditional_t<std::is_const_v<Page>, const typename Page::Node, typename Page::Node>;

/**
 * Nodo de un árbol B+, hoja o interno.
 * En una hoja guarda las entradas `(clave, ref)`; en un interno, solo claves separadoras y los hijos.
 * Las hojas se enlazan entre sí en ambos sentidos.
 * @tparam Traits Tipos de clave, referencia, nodo, comparador e índice.
 */
template <typename Traits>
class BPlusNode {
public:
    using value_type = typename Traits::value_type;
    using ref_type = typename Traits::ref_type;
    using Compare = typename Traits::Compare;
    using Node = typename Traits::Node;
    using Index = typename Traits::Index;
    using OwnedNode = std::unique_ptr<BPlusNode>;
    template <typename E> using Storage = typename Traits::template Storage<E>;
    /** Puntero a nodo con la misma constancia que @p Self. */
    template <typename Self>
    using PtrFor = std::conditional_t<std::is_const_v<Self>, const BPlusNode*, BPlusNode*>;

    /** Hoja y posición dentro de ella; una hoja nula es el final del recorrido. */
    struct Position {
        const BPlusNode* leaf;
        Index index;
    };

    /** Menor orden aceptado: con menos, una división dejaría un nodo vacío. */
    static constexpr Index min_order = 3;

private:
    Storage<Node> m_entries;
    Storage<OwnedNode> m_child;
    Index m_capacity;
    Bool m_leaf;
    BPlusNode* m_next = nullptr;
    BPlusNode* m_prev = nullptr;
    [[no_unique_address]] Compare m_comp;

    Bool equivalent(const value_type& a, const value_type& b) const { return !m_comp(a, b) && !m_comp(b, a); }

    /** Posición de la primera clave que no va antes que @p key. */
    Index lower_bound(const value_type& key) const {
        return std::lower_bound(m_entries.begin(), m_entries.end(), key,
                                [&](const Node& node, const value_type& k) { return m_comp(node.getValue(), k); }) -
               m_entries.begin();
    }

    /** Cantidad de claves que no van después de @p key; en un interno es el índice del hijo por el que se baja. */
    Index upper_bound(const value_type& key) const {
        return std::upper_bound(m_entries.begin(), m_entries.end(), key,
                                [&](const value_type& k, const Node& node) { return m_comp(k, node.getValue()); }) -
               m_entries.begin();
    }

    Bool matches(Index pos, const value_type& key) const {
        return pos < size() && equivalent(key, m_entries[pos].getValue());
    }

    Index min_keys() const { return m_capacity / 2; }
    Bool has_spare() const { return size() > min_keys(); }

    template <typename Vec> static void append(Vec& to, Vec& from) {
        to.insert(to.end(), std::make_move_iterator(from.begin()), std::make_move_iterator(from.end()));
        from.clear();
    }

    /** Parte este nodo desbordado en dos; devuelve el nuevo nodo de la derecha y deja en @p separator la clave que sube. */
    OwnedNode split(Node& separator) {
        auto sibling = std::make_unique<BPlusNode>(m_capacity, m_leaf);
        if (m_leaf) {
            auto from = m_entries.begin() + (size() + 1) / 2;
            sibling->m_entries.assign(std::make_move_iterator(from), std::make_move_iterator(m_entries.end()));
            m_entries.erase(from, m_entries.end());
            separator = Node(sibling->m_entries.front().getValue(), ref_type{});
            sibling->m_next = m_next;
            if (m_next) m_next->m_prev = sibling.get();
            sibling->m_prev = this;
            m_next = sibling.get();
        } else {
            Index mid = size() / 2;
            separator = std::move(m_entries[mid]);
            sibling->m_entries.assign(std::make_move_iterator(m_entries.begin() + mid + 1),
                                      std::make_move_iterator(m_entries.end()));
            sibling->m_child.assign(std::make_move_iterator(m_child.begin() + mid + 1),
                                    std::make_move_iterator(m_child.end()));
            m_entries.erase(m_entries.begin() + mid, m_entries.end());
            m_child.erase(m_child.begin() + mid + 1, m_child.end());
        }
        return sibling;
    }

    void split_child(Index i) {
        Node separator;
        OwnedNode sibling = m_child[i]->split(separator);
        m_entries.insert(m_entries.begin() + i, std::move(separator));
        m_child.insert(m_child.begin() + i + 1, std::move(sibling));
    }

    void borrow_from_left(Index i) {
        BPlusNode &c = *m_child[i], &l = *m_child[i - 1];
        if (c.m_leaf) {
            c.m_entries.insert(c.m_entries.begin(), std::move(l.m_entries.back()));
            l.m_entries.pop_back();
            m_entries[i - 1] = Node(c.m_entries.front().getValue(), ref_type{});
        } else {
            c.m_entries.insert(c.m_entries.begin(), std::move(m_entries[i - 1]));
            c.m_child.insert(c.m_child.begin(), std::move(l.m_child.back()));
            l.m_child.pop_back();
            m_entries[i - 1] = std::move(l.m_entries.back());
            l.m_entries.pop_back();
        }
    }

    void borrow_from_right(Index i) {
        BPlusNode &c = *m_child[i], &r = *m_child[i + 1];
        if (c.m_leaf) {
            c.m_entries.push_back(std::move(r.m_entries.front()));
            r.m_entries.erase(r.m_entries.begin());
            m_entries[i] = Node(r.m_entries.front().getValue(), ref_type{});
        } else {
            c.m_entries.push_back(std::move(m_entries[i]));
            c.m_child.push_back(std::move(r.m_child.front()));
            r.m_child.erase(r.m_child.begin());
            m_entries[i] = std::move(r.m_entries.front());
            r.m_entries.erase(r.m_entries.begin());
        }
    }

    /** Junta el hijo @p j + 1 dentro del hijo @p j y quita la separadora que había entre ellos. */
    void merge(Index j) {
        BPlusNode& l = *m_child[j];
        OwnedNode r = std::move(m_child[j + 1]);
        if (l.m_leaf) {
            append(l.m_entries, r->m_entries);
            l.m_next = r->m_next;
            if (r->m_next) r->m_next->m_prev = &l;
        } else {
            l.m_entries.push_back(std::move(m_entries[j]));
            append(l.m_entries, r->m_entries);
            append(l.m_child, r->m_child);
        }
        m_entries.erase(m_entries.begin() + j);
        m_child.erase(m_child.begin() + j + 1);
    }

    /** Arregla el hijo @p i, que quedó con menos claves que el mínimo: pide prestado a una hermana o se junta con ella. */
    void repair(Index i) {
        if (i > 0 && m_child[i - 1]->has_spare()) borrow_from_left(i);
        else if (i < size() && m_child[i + 1]->has_spare()) borrow_from_right(i);
        else merge(i > 0 ? i - 1 : i);
    }

    void swap_contents(BPlusNode& other) noexcept {
        m_entries.swap(other.m_entries);
        m_child.swap(other.m_child);
        std::swap(m_leaf, other.m_leaf);
        std::swap(m_next, other.m_next);
        std::swap(m_prev, other.m_prev);
    }

public:
    /** Crea un nodo vacío con hasta @p capacity claves, hoja o interno. */
    BPlusNode(Index capacity, Bool leaf) : m_capacity(capacity), m_leaf(leaf) {}

    /** Copia en profundidad @p other; los enlaces entre hojas quedan sin fijar hasta llamar a `relink`. */
    BPlusNode(const BPlusNode& other)
        : m_entries(other.m_entries), m_capacity(other.m_capacity), m_leaf(other.m_leaf), m_comp(other.m_comp) {
        m_child.reserve(other.m_child.size());
        for (const auto& child : other.m_child)
            m_child.push_back(std::make_unique<BPlusNode>(*child));
    }

    BPlusNode& operator=(const BPlusNode&) = delete;

    /** Cantidad de claves del nodo. */
    Index size() const { return static_cast<Index>(m_entries.size()); }
    /** Máximo de claves del nodo. */
    Index capacity() const { return m_capacity; }
    /** Indica si es una hoja. */
    Bool is_leaf() const { return m_leaf; }
    /** Hoja siguiente, o `nullptr`. */
    BPlusNode* next() const { return m_next; }
    /** Hoja anterior, o `nullptr`. */
    BPlusNode* prev() const { return m_prev; }
    /** Entrada @p i del nodo. */
    template <typename Self> auto& entry(this Self& self, Index i) { return self.m_entries[static_cast<Count>(i)]; }
    /** Hijo @p i de un nodo interno. */
    const BPlusNode* child(Index i) const { return m_child[static_cast<Count>(i)].get(); }

    /** Primera hoja del subárbol. */
    template <typename Self> PtrFor<Self> first_leaf(this Self& self) {
        PtrFor<Self> node = &self;
        while (!node->m_leaf)
            node = node->m_child.front().get();
        return node;
    }

    /** Última hoja del subárbol. */
    template <typename Self> PtrFor<Self> last_leaf(this Self& self) {
        PtrFor<Self> node = &self;
        while (!node->m_leaf)
            node = node->m_child.back().get();
        return node;
    }

    /** Hoja en la que debería estar @p key. */
    const BPlusNode* leaf_for(const value_type& key) const {
        const BPlusNode* node = this;
        while (!node->m_leaf)
            node = node->m_child[node->upper_bound(key)].get();
        return node;
    }

    /** Niveles desde este nodo hasta las hojas. */
    Index height() const {
        Index levels = 1;
        for (const BPlusNode* node = this; !node->m_leaf; node = node->m_child.front().get())
            ++levels;
        return levels;
    }

    /** Inserta; `duplicate` si la clave ya existe, `overflow` si este nodo se desbordó y su padre debe dividirlo. */
    BPlusStatus insert(const value_type& key, const ref_type& ref) {
        if (m_leaf) {
            Index pos = lower_bound(key);
            if (matches(pos, key)) return BPlusStatus::duplicate;
            m_entries.insert(m_entries.begin() + pos, Node(key, ref));
        } else {
            Index i = upper_bound(key);
            BPlusStatus status = m_child[i]->insert(key, ref);
            if (status != BPlusStatus::overflow) return status;
            split_child(i);
        }
        return size() > m_capacity ? BPlusStatus::overflow : BPlusStatus::ok;
    }

    /** Elimina; `notfound` si no existe, `underflow` si este nodo quedó con menos claves que el mínimo. */
    BPlusStatus remove(const value_type& key) {
        if (m_leaf) {
            Index pos = lower_bound(key);
            if (!matches(pos, key)) return BPlusStatus::notfound;
            m_entries.erase(m_entries.begin() + pos);
        } else {
            Index i = upper_bound(key);
            BPlusStatus status = m_child[i]->remove(key);
            if (status == BPlusStatus::notfound) return status;
            if (status == BPlusStatus::underflow) repair(i);
        }
        return size() < min_keys() ? BPlusStatus::underflow : BPlusStatus::ok;
    }

    /** Entrada con clave equivalente a @p key, o `nullptr`. */
    const Node* search(const value_type& key) const {
        const BPlusNode* leaf = leaf_for(key);
        Index pos = leaf->lower_bound(key);
        return leaf->matches(pos, key) ? &leaf->m_entries[pos] : nullptr;
    }

    /** Posición de la primera clave que no va antes que @p key (o, si @p after, que va después de ella). */
    Position seek(const value_type& key, Bool after) const {
        const BPlusNode* leaf = leaf_for(key);
        Index pos = after ? leaf->upper_bound(key) : leaf->lower_bound(key);
        if (pos >= leaf->size()) return {leaf->m_next, 0};
        return {leaf, pos};
    }

    /** Divide la raíz desbordada: el árbol gana un nivel. */
    void split_root() {
        Node separator;
        OwnedNode right = split(separator);
        auto left = std::make_unique<BPlusNode>(m_capacity, m_leaf);
        left->swap_contents(*this);
        if (left->m_leaf) right->m_prev = left.get();
        m_leaf = false;
        m_entries.push_back(std::move(separator));
        m_child.push_back(std::move(left));
        m_child.push_back(std::move(right));
    }

    /** Si la raíz interna se quedó sin claves, la reemplaza por su único hijo: el árbol pierde un nivel. */
    void shrink_root() {
        if (m_leaf || !m_entries.empty()) return;
        OwnedNode only = std::move(m_child.front());
        m_child.clear();
        swap_contents(*only);
    }

    /** Vacía el nodo y lo deja como una hoja. */
    void reset() {
        m_entries.clear();
        m_child.clear();
        m_leaf = true;
        m_next = m_prev = nullptr;
    }

    /** Intercambia todo el contenido, incluida la capacidad, con @p other. */
    void swap(BPlusNode& other) noexcept {
        swap_contents(other);
        std::swap(m_capacity, other.m_capacity);
    }

    /** Vuelve a enlazar las hojas del subárbol de izquierda a derecha; @p previous es la última hoja ya enlazada. */
    void relink(BPlusNode*& previous) {
        if (m_leaf) {
            m_prev = previous;
            m_next = nullptr;
            if (previous) previous->m_next = this;
            previous = this;
            return;
        }
        for (auto& child : m_child)
            child->relink(previous);
    }

    /** Reescribe cada separadora como la menor clave de su subárbol derecho; devuelve la menor clave de este subárbol. */
    value_type refresh() {
        if (m_leaf) return m_entries.front().getValue();
        value_type first = m_child.front()->refresh();
        for (Index i = 1; i <= size(); ++i)
            m_entries[i - 1] = Node(m_child[i]->refresh(), ref_type{});
        return first;
    }

    /**
     * Comprueba las invariantes del subárbol: claves en orden estricto y dentro de `[low, high)`, mínimo y máximo de
     * claves, `size() + 1` hijos y todas las hojas a la misma profundidad.
     */
    Bool check(const value_type* low, const value_type* high, Index depth, Index& leaf_depth, Count& total,
               Count& leaves, Bool is_root) const {
        Index n = size();
        if (n > m_capacity || (!is_root && n < min_keys())) return false;
        for (Index i = 0; i < n; ++i) {
            const value_type& key = m_entries[i].getValue();
            if (i && !m_comp(m_entries[i - 1].getValue(), key)) return false;
            if ((low && m_comp(key, *low)) || (high && !m_comp(key, *high))) return false;
        }
        if (m_leaf) {
            if (!m_child.empty()) return false;
            if (leaf_depth < 0) leaf_depth = depth;
            if (leaf_depth != depth) return false;
            total += static_cast<Count>(n);
            ++leaves;
            return true;
        }
        if (n < 1 || static_cast<Index>(m_child.size()) != n + 1) return false;
        for (Index i = 0; i <= n; ++i) {
            const value_type* lo = i ? &m_entries[i - 1].getValue() : low;
            const value_type* hi = i < n ? &m_entries[i].getValue() : high;
            if (!m_child[i]->check(lo, hi, depth + 1, leaf_depth, total, leaves, false)) return false;
        }
        return true;
    }
};

/**
 * Iterador sobre las hojas de un árbol B+: guarda solo la hoja y la posición, y avanza por los enlaces `next`
 * (o `prev` si es inverso), sin pila.
 * @tparam Page Nodo del árbol, constante si el iterador no puede modificar las entradas.
 * @tparam Reverse Si es `true`, recorre de la mayor clave a la menor.
 */
template <typename Page, Bool Reverse>
class BPlusIterator : public GeneralIterator<BPlusIterator<Page, Reverse>, BPlusEntryOf<Page>> {
    using Parent = GeneralIterator<BPlusIterator, BPlusEntryOf<Page>>;
    using Index = typename Page::Index;
    Page* m_leaf = nullptr;
    Index m_index = 0;

    void go(Page* leaf, Index index) {
        m_leaf = leaf;
        m_index = index;
        this->m_ptr = leaf ? &leaf->entry(index) : nullptr;
    }

public:
    /** Crea el iterador de fin. */
    BPlusIterator() : Parent(nullptr) {}
    /** Crea el iterador en la entrada @p index de @p leaf; una hoja nula es el iterador de fin. */
    BPlusIterator(Page* leaf, Index index) : Parent(nullptr) { go(leaf, index); }

    /** Avanza a la siguiente entrada del recorrido. */
    BPlusIterator& operator++() {
        if constexpr (!Reverse) {
            if (m_index + 1 < m_leaf->size()) go(m_leaf, m_index + 1);
            else go(m_leaf->next(), 0);
        } else {
            if (m_index > 0) go(m_leaf, m_index - 1);
            else {
                Page* before = m_leaf->prev();
                go(before, before ? before->size() - 1 : 0);
            }
        }
        return *this;
    }
};

/**
 * Árbol B+ en memoria: los valores viven solo en las hojas, que están enlazadas, y las claves no se repiten.
 * @tparam Traits Tipos de valor, referencia, comparador, nodo e iteradores, y el orden por defecto.
 * @tparam Ops Mixins de recorrido, impresión y lectura (el árbol define su propio `ApplyFunction`).
 */
template <typename Traits, typename Ops = SearchTraversalOps>
    requires BPlusTreeTraitsConcept<Traits> && BPlusPageConcept<typename Traits::Page>
class BPlusTree : public Ops {
public:
    using value_type = typename Traits::value_type;
    using ref_type = typename Traits::ref_type;
    using Compare = typename Traits::Compare;
    using Page = typename Traits::Page;
    using Node = typename Traits::Node;
    using Index = typename Traits::Index;
    using ForwardIterator = typename Traits::ForwardIterator;
    using BackwardIterator = typename Traits::BackwardIterator;
    using ConstForwardIterator = typename Traits::ConstForwardIterator;
    using ConstBackwardIterator = typename Traits::ConstBackwardIterator;
    template <typename E> using Storage = typename Traits::template Storage<E>;

private:
    Page m_root;
    Count m_size = 0;
    [[no_unique_address]] Compare m_comp;

    template <typename Self, Bool Reverse>
    using IteratorFor = BPlusIterator<std::conditional_t<std::is_const_v<Self>, const Page, Page>, Reverse>;

    static Index checked_order(Index order) {
        if (order < Page::min_order)
            throw std::invalid_argument("BPlusTree: el orden debe ser al menos " + std::to_string(Page::min_order));
        return order;
    }

public:
    /** Crea un árbol vacío con hasta @p order claves por nodo. */
    explicit BPlusTree(Index order = Traits::order) : m_root(checked_order(order), true) {}

    /** Crea un árbol insertando los pares (valor, ref) dados. */
    BPlusTree(std::initializer_list<std::pair<value_type, ref_type>> values) : BPlusTree() { fill_from(*this, values); }

    /** Copia en profundidad @p other y reconstruye los enlaces entre hojas. */
    BPlusTree(const BPlusTree& other) : BPlusTree(other.order()) {
        std::lock_guard lock(other.m_mutex);
        Page copy(other.m_root);
        Page* previous = nullptr;
        copy.relink(previous);
        m_root.swap(copy);
        m_size = other.m_size;
    }

    /** Mueve el contenido de @p other, que queda vacío. */
    BPlusTree(BPlusTree&& other) noexcept : BPlusTree(other.order()) { swap(other); }

    /** Asigna por copia o por movimiento (copy-and-swap). */
    BPlusTree& operator=(BPlusTree other) noexcept {
        swap(other);
        return *this;
    }

    /** Intercambia el contenido con @p other. */
    void swap(BPlusTree& other) noexcept {
        if (this == &other) return;
        std::scoped_lock lock(this->m_mutex, other.m_mutex);
        m_root.swap(other.m_root);
        std::swap(m_size, other.m_size);
    }

    /**
     * Inserta el valor si no existe.
     * @return `false` si ya existía una clave equivalente.
     */
    Bool insert(const value_type& value, const ref_type& ref) {
        std::lock_guard lock(this->m_mutex);
        BPlusStatus status = m_root.insert(value, ref);
        if (status == BPlusStatus::duplicate) return false;
        ++m_size;
        if (status == BPlusStatus::overflow) m_root.split_root();
        return true;
    }

    /** Equivale a insert(); existe para poder leer el árbol desde un stream. */
    void push_back(const value_type& value, const ref_type& ref) { insert(value, ref); }

    /**
     * Elimina el valor equivalente a @p value.
     * @return `false` si no existía.
     */
    Bool remove(const value_type& value) {
        std::lock_guard lock(this->m_mutex);
        if (m_root.remove(value) == BPlusStatus::notfound) return false;
        --m_size;
        m_root.shrink_root();
        return true;
    }

    /** Busca un valor; devuelve una copia, válida aunque otro hilo modifique el árbol. */
    [[nodiscard]] std::optional<value_type> find(const value_type& value) const {
        std::lock_guard lock(this->m_mutex);
        const Node* node = m_root.search(value);
        return node ? std::optional<value_type>(node->getValue()) : std::nullopt;
    }

    /** Busca la referencia asociada a @p value; devuelve una copia, o nada si no existe. */
    [[nodiscard]] std::optional<ref_type> find_ref(const value_type& value) const {
        std::lock_guard lock(this->m_mutex);
        const Node* node = m_root.search(value);
        return node ? std::optional<ref_type>(node->getRef()) : std::nullopt;
    }

    /** Indica si existe un valor equivalente a @p value. */
    [[nodiscard]] Bool contains(const value_type& value) const {
        std::lock_guard lock(this->m_mutex);
        return m_root.search(value) != nullptr;
    }

    /** Elimina todos los elementos. */
    void clear() {
        std::lock_guard lock(this->m_mutex);
        m_root.reset();
        m_size = 0;
    }

    /** Cantidad de elementos. */
    [[nodiscard]] Count size() const {
        std::lock_guard lock(this->m_mutex);
        return m_size;
    }
    /** Indica si el árbol no tiene elementos. */
    [[nodiscard]] Bool empty() const { return size() == 0; }

    /** Cantidad de niveles; 0 si está vacío. */
    [[nodiscard]] Count height() const {
        std::lock_guard lock(this->m_mutex);
        return m_size ? static_cast<Count>(m_root.height()) : 0;
    }

    /** Máximo de claves por nodo. */
    Index order() const { return m_root.capacity(); }

    /** Cantidad de hojas, contadas siguiendo la cadena de enlaces. */
    [[nodiscard]] Count leaf_count() const {
        std::lock_guard lock(this->m_mutex);
        Count leaves = 0;
        for (const Page* leaf = m_root.first_leaf(); leaf; leaf = leaf->next())
            ++leaves;
        return leaves;
    }

    /** Iterador a la menor clave; constante si el árbol lo es. No toma el mutex. */
    template <typename Self> auto begin(this Self& self) {
        using It = IteratorFor<Self, false>;
        return self.m_size ? It(self.m_root.first_leaf(), 0) : It();
    }
    /** Iterador de fin. */
    template <typename Self> auto end(this Self&) { return IteratorFor<Self, false>(); }
    /** Iterador inverso a la mayor clave. */
    template <typename Self> auto rbegin(this Self& self) {
        using It = IteratorFor<Self, true>;
        if (!self.m_size) return It();
        auto* leaf = self.m_root.last_leaf();
        return It(leaf, leaf->size() - 1);
    }
    /** Iterador inverso de fin. */
    template <typename Self> auto rend(this Self&) { return IteratorFor<Self, true>(); }

    /** Iterador a la primera clave que no va antes que @p value; `end()` si no hay. No toma el mutex. */
    ConstForwardIterator lower_bound(const value_type& value) const {
        auto [leaf, index] = m_root.seek(value, false);
        return ConstForwardIterator(leaf, index);
    }
    /** Iterador a la primera clave que va después de @p value; `end()` si no hay. No toma el mutex. */
    ConstForwardIterator upper_bound(const value_type& value) const {
        auto [leaf, index] = m_root.seek(value, true);
        return ConstForwardIterator(leaf, index);
    }

    /**
     * Llama a @p func(nodo) con cada elemento de @p low a @p high (ambos incluidos), en orden, con el mutex tomado.
     * @return Cantidad de elementos visitados; 0 si @p low va después de @p high.
     */
    template <typename Func> Count range(const value_type& low, const value_type& high, Func&& func) const {
        std::lock_guard lock(this->m_mutex);
        if (m_comp(high, low)) return 0;
        Count visited = 0;
        const ConstForwardIterator last = upper_bound(high), stop = end();
        for (auto it = lower_bound(low); it != last && it != stop; ++it, ++visited)
            func(*it);
        return visited;
    }

    /**
     * Aplica @p func(nodo, args...) a cada elemento, que puede modificarlo, y vuelve a calcular las separadoras.
     * Se puede cambiar la clave siempre que no se altere su orden relativo.
     */
    template <typename Func, typename... Args> void ApplyFunction(Func&& func, Args&&... args) {
        std::lock_guard lock(this->m_mutex);
        for (auto it = begin(); it != end(); ++it)
            std::invoke(func, *it, args...);
        if (m_size) m_root.refresh();
    }

    /**
     * Comprueba las invariantes: orden estricto, cotas de cada subárbol, mínimo y máximo por nodo, altura uniforme
     * y enlaces `prev`/`next` consistentes con el total de elementos.
     */
    [[nodiscard]] Bool validate() const {
        std::lock_guard lock(this->m_mutex);
        Index leaf_depth = -1;
        Count total = 0, leaves = 0;
        if (!m_root.check(nullptr, nullptr, 0, leaf_depth, total, leaves, true) || total != m_size) return false;
        Count chain_leaves = 0, chain_entries = 0;
        const Page* before = nullptr;
        const value_type* last = nullptr;
        for (const Page* leaf = m_root.first_leaf(); leaf; before = leaf, leaf = leaf->next()) {
            if (leaf->prev() != before) return false;
            ++chain_leaves;
            for (Index i = 0; i < leaf->size(); ++i, ++chain_entries) {
                const value_type& key = leaf->entry(i).getValue();
                if (last && !m_comp(*last, key)) return false;
                last = &key;
            }
        }
        return chain_leaves == leaves && chain_entries == m_size;
    }

    /** Vista del árbol para visualization.h: cada nodo es una caja con sus claves. */
    struct View {
        using Handle = const Page*;
        /** Texto que separa las claves en la etiqueta de un nodo. */
        static constexpr std::string_view key_separator = "|";
        const BPlusTree* tree;

        /** Nodo raíz. */
        Handle root() const { return &tree->m_root; }
        /** Hijos de @p page de izquierda a derecha; vacío en las hojas. */
        Storage<Handle> children(Handle page) const {
            Storage<Handle> kids;
            if (!page->is_leaf())
                for (Index i = 0; i <= page->size(); ++i)
                    kids.push_back(page->child(i));
            return kids;
        }
        /** Indica si el nodo existe y tiene claves. */
        Bool valid(Handle page) const { return page && page->size() > 0; }
        /** Escribe las claves del nodo separadas por `key_separator`. */
        void label(std::ostream& os, Handle page) const {
            for (Index i = 0; i < page->size(); ++i)
                os << (i ? key_separator : "") << page->entry(i).getValue();
        }
    };

    /** Devuelve la vista de árbol que usa `print_tree`. */
    View tree_view() const { return View{this}; }
};

#endif // CONTAINERS_BPLUSTREE_H
