#ifndef __B_TREE_H__
#define __B_TREE_H__

#include <cstddef>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "../types.h"
#include "cb_tree_page.h"
#include "GeneralContainer.h"
#include "mixins.h"

#ifndef DEFAULT_BTREE_ORDER
#define DEFAULT_BTREE_ORDER 3
#endif

template <typename Traits, template <typename> typename... Mixins>
class BaseBTree;

// B Tree con la misma organizacion por traits y mixins que los demas
// contenedores del proyecto. La persistencia guarda el orden, la politica de
// unicidad y los elementos en orden in-order; al leer se reconstruye el
// arbol con la misma configuracion.
template <typename Traits>
using BTree = BaseBTree<Traits, Callable, Applicable, Searchable,
                        ReverseCallable, Printable, Readable>;

template <typename Traits, template <typename> typename... Mixins>
class BaseBTree : public GeneralContainer<Traits, Mixins...> {
public:
    using MySelf            = BaseBTree;
    using Parent            = GeneralContainer<Traits, Mixins...>;
    using typename Parent::value_type;
    using typename Parent::Ref;
    using typename Parent::Node;
    using NodePtr           = Node*;
    using Page              = typename Traits::Page;
    using PagePtr           = Page*;
    using ForwardIterator   = typename Traits::ForwardIterator;
    using BackwardIterator  = typename Traits::BackwardIterator;
    using Compare           = typename Traits::Compare;

protected:
    using Parent::m_mutex;

    PagePtr m_root    = nullptr;
    TX      m_order;
    bool    m_unique;
    TS      m_numKeys = 0;
    size_t  m_height  = 0;

    bool insertUnlocked(const value_type& key, Ref ref) {
        if (!m_root) {
            m_root   = new Page(m_order, m_unique);
            m_height = 1;
        }

        bt_ErrorCode error = m_root->Insert(key, ref);
        if (error == bt_duplicate)
            return false;

        if (error == bt_overflow || m_root->overflow()) {
            PagePtr newRoot = new Page(m_order, m_unique);
            newRoot->m_Leaf = false;
            newRoot->m_SubPages[0] = m_root;
            m_root->setParent(newRoot);
            newRoot->splitChild(0);
            m_root = newRoot;
            ++m_height;
        }

        ++m_numKeys;
        return true;
    }

    bool removeUnlocked(const value_type& key, Node* removed = nullptr) {
        if (!m_root) return false;

        Node* found = m_root->findNode(key);
        if (!found) return false;

        Node copy = *found;
        if (!m_root->Remove(key)) return false;

        if (removed) *removed = copy;
        --m_numKeys;
        collapseRootUnlocked();
        return true;
    }

    void collapseRootUnlocked() {
        while (m_root && !m_root->isLeaf() && m_root->keyCount() == 0) {
            PagePtr oldRoot = m_root;
            PagePtr child   = oldRoot->detachChildAt(0);
            delete oldRoot;

            m_root = child;
            if (m_root) m_root->setParent(nullptr);
            if (m_height > 0) --m_height;
        }

        if (m_root && m_root->isLeaf() && m_root->keyCount() == 0) {
            delete m_root;
            m_root   = nullptr;
            m_height = 0;
        }
        if (!m_root) m_height = 0;
    }

    void clearUnlocked() {
        delete m_root;
        m_root    = nullptr;
        m_numKeys = 0;
        m_height  = 0;
    }

    // ApplyFunction puede cambiar las claves y romper el orden del arbol;
    // por eso se recolectan los elementos y se reconstruye el B Tree.
    void rebuildUnlocked() {
        std::vector<std::pair<value_type, Ref>> elements;
        elements.reserve(m_numKeys);

        for (auto iter = begin(); iter != end(); ++iter)
            elements.emplace_back(iter->getValue(), iter->getRef());

        clearUnlocked();
        for (auto& element : elements)
            insertUnlocked(element.first, element.second);
    }

public:
    explicit BaseBTree(int order = DEFAULT_BTREE_ORDER, bool unique = true)
        : m_order(std::max(2, order)), m_unique(unique) {}

    BaseBTree(const BaseBTree& another)
        : ContainerCore<Traits>(), Parent(),
          m_order(another.m_order), m_unique(another.m_unique) {
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        m_root    = another.m_root ? another.m_root->clone(nullptr) : nullptr;
        m_numKeys = another.m_numKeys;
        m_height  = another.m_height;
    }

    BaseBTree(BaseBTree&& another) noexcept
        : ContainerCore<Traits>(), Parent(),
          m_order(another.m_order), m_unique(another.m_unique) {
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        m_root    = std::exchange(another.m_root, nullptr);
        m_numKeys = std::exchange(another.m_numKeys, 0);
        m_height  = std::exchange(another.m_height, 0);
    }

    BaseBTree& operator=(const BaseBTree& another) {
        if (this == &another) return *this;
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        clearUnlocked();
        m_order   = another.m_order;
        m_unique  = another.m_unique;
        m_root    = another.m_root ? another.m_root->clone(nullptr) : nullptr;
        m_numKeys = another.m_numKeys;
        m_height  = another.m_height;
        return *this;
    }

    BaseBTree& operator=(BaseBTree&& another) noexcept {
        if (this == &another) return *this;
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        clearUnlocked();
        m_order   = another.m_order;
        m_unique  = another.m_unique;
        m_root    = std::exchange(another.m_root, nullptr);
        m_numKeys = std::exchange(another.m_numKeys, 0);
        m_height  = std::exchange(another.m_height, 0);
        return *this;
    }

    virtual ~BaseBTree() { clear(); }

    // Interfaz comun de los contenedores.
    void clear() override {
        std::lock_guard lock(this->m_mutex);
        clearUnlocked();
    }

    void push_back(const value_type& value, Ref ref) override {
        insert(value, ref);
    }

    bool empty() const override {
        std::lock_guard lock(this->m_mutex);
        return m_numKeys == 0;
    }

    bool insert(const value_type& value, Ref ref = Ref{}) {
        std::lock_guard lock(this->m_mutex);
        return insertUnlocked(value, ref);
    }

    bool Insert(const value_type& key, Ref ref) {
        return insert(key, ref);
    }

    // Version moderna: devuelve el nodo eliminado (o un nodo nulo).
    Node remove(const value_type& value) {
        std::lock_guard lock(this->m_mutex);
        Node removed;
        removeUnlocked(value, &removed);
        return removed;
    }

    // Version booleana, compatible con Remove(key, ObjID) del codigo clasico.
    bool remove(const value_type& value, Ref ref) {
        (void)ref;
        std::lock_guard lock(this->m_mutex);
        return removeUnlocked(value);
    }

    bool Remove(const value_type& key, Ref ref = Ref{}) {
        return remove(key, ref);
    }

    bool erase(const value_type& value) {
        std::lock_guard lock(this->m_mutex);
        return removeUnlocked(value);
    }

    Node* findNodePtr(const value_type& value) {
        std::lock_guard lock(this->m_mutex);
        return m_root ? m_root->findNode(value) : nullptr;
    }

    bool contains(const value_type& value) {
        return findNodePtr(value) != nullptr;
    }

    Node& search(const value_type& value) {
        Node* found = findNodePtr(value);
        if (!found)
            throw std::out_of_range("BTree::search: clave no encontrada");
        return *found;
    }

    // Compatibilidad con el Search(key) clasico, que devolvia el ObjID o -1.
    Ref Search(const value_type& value) {
        std::lock_guard lock(this->m_mutex);
        Node* found = m_root ? m_root->findNode(value) : nullptr;
        if (found) {
            ++found->useCounter();
            return found->getRef();
        }
        if constexpr (std::is_integral_v<Ref>)
            return static_cast<Ref>(-1);
        else
            return Ref{};
    }

    bool Search(const value_type& value, Ref& ref) {
        std::lock_guard lock(this->m_mutex);
        return m_root ? m_root->Search(value, ref) : false;
    }

    TS size() const {
        std::lock_guard lock(this->m_mutex);
        return m_numKeys;
    }

    int height() const {
        std::lock_guard lock(this->m_mutex);
        return m_height;
    }

    int order() const {
        std::lock_guard lock(this->m_mutex);
        return m_order;
    }

    long GetOrder() const { return order(); }

    bool unique() const {
        std::lock_guard lock(this->m_mutex);
        return m_unique;
    }

    ForwardIterator begin() const override { return ForwardIterator(m_root); }
    ForwardIterator end()   const override { return ForwardIterator(); }

    BackwardIterator rbegin() const { return BackwardIterator(m_root); }
    BackwardIterator rend()   const { return BackwardIterator(); }

    // Se conserva la impresion clasica, mostrando las paginas por niveles.
    void Print(std::ostream& os) const {
        std::lock_guard lock(this->m_mutex);
        os << "BTree (order = " << m_order
           << ", unique = " << (m_unique ? "true" : "false")
           << ", size = " << m_numKeys
           << ", height = " << m_height << ")\n";
        if (m_root) m_root->printStructure(os);
    }

    // Applicable se hereda, pero despues de modificar valores en sitio hay
    // que reconstruir el arbol para restaurar el invariante de orden.
    template <typename Func, typename... Args>
    void ApplyFunction(Func func, Args&&... args) {
        std::lock_guard lock(this->m_mutex);
        Parent::ApplyFunction(func, std::forward<Args>(args)...);
        rebuildUnlocked();
    }

    template <typename Traits2, template <typename> typename... Mixins2>
    friend void print_btree(const BaseBTree<Traits2, Mixins2...>& tree);

    friend std::ostream& operator<<(std::ostream& os, const MySelf& tree) {
        std::lock_guard lock(tree.m_mutex);
        os << "BTree " << tree.m_order << " " << (tree.m_unique ? 1 : 0)
           << " " << tree.m_numKeys << "\n";
        for (auto iter = tree.begin(); iter != tree.end(); ++iter)
            os << "E " << iter->getValue() << " " << iter->getRef() << "\n";
        return os;
    }

    friend std::istream& operator>>(std::istream& is, MySelf& tree) {
        std::lock_guard lock(tree.m_mutex);
        tree.clearUnlocked();

        std::string tag;
        int order = DEFAULT_BTREE_ORDER;
        TB uniqueFlag = true;
        TS count = 0;
        if (!(is >> tag >> order >> uniqueFlag >> count) || tag != "BTree") {
            is.setstate(std::ios::failbit);
            return is;
        }

        tree.m_order  = std::max(2, order);
        tree.m_unique = uniqueFlag;

        for (TS i = 0; i < count; ++i) {
            TC kind;
            value_type value;
            Ref ref;
            if (!(is >> kind >> value >> ref) || (kind != 'E' && kind != 'e')) {
                is.setstate(std::ios::failbit);
                return is;
            }
            tree.insertUnlocked(value, ref);
        }
        return is;
    }
};

template <typename Traits, template <typename> typename... Mixins>
void print_btree(const BaseBTree<Traits, Mixins...>& tree) {
    std::lock_guard lock(tree.m_mutex);
    std::cout << "BTree (order = " << tree.m_order
              << ", unique = " << (tree.m_unique ? "true" : "false")
              << ", size = " << tree.m_numKeys
              << ", height = " << tree.m_height << ")\n";
    if (!tree.m_root) {
        std::cout << "El arbol esta vacio.\n";
        return;
    }
    tree.m_root->printStructure(std::cout);
}

#endif // __B_TREE_H__
