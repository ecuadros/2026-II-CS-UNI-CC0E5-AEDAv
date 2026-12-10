#ifndef __CB_TREE_PAGE_H__
#define __CB_TREE_PAGE_H__

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iostream>
#include <utility>
#include <vector>

#include "../types.h"
#include "GeneralContainer.h"
#include "GeneralNode.h"
#include "GeneralIterator.h"

// Codigos de error que conserva la interfaz clasica del B Tree.
enum bt_ErrorCode {
    bt_ok,
    bt_overflow,
    bt_underflow,
    bt_duplicate,
    bt_nofound,
    bt_rootmerged
};

// Elemento almacenado en una pagina del B Tree: la clave y su referencia
// (ObjID) viven en GeneralNode y aqui solo se agrega el contador de usos.
template <typename T, typename _Ref>
class BTreeNode : public GeneralNode<T, _Ref> {
public:
    using MySelf        = BTreeNode<T, _Ref>;
    using Parent        = GeneralNode<T, _Ref>;
    using Node          = MySelf;
    using NodePtr       = Node*;
    using value_type    = T;
    using Ref           = _Ref;
    using key_type      = T;

    BTreeNode() : Parent(value_type{}, Ref{}) {}
    explicit BTreeNode(const value_type& key) : Parent(key, Ref{}) {}
    BTreeNode(const value_type& key, Ref ref) : Parent(key, ref) {}

    TL  useCounter() const { return m_useCounter; }
    TL& useCounter()       { return m_useCounter; }
    TL  getUseCounter() const { return m_useCounter; }

    // Compatibilidad con el codigo original, que comparaba contra la clave
    // convirtiendo implicitamente el ObjectInfo.
    operator value_type() const { return this->getValue(); }

private:
    TL m_useCounter = 0;
};

template <typename Page, TX Dir>
class BTreeIterator;

template <typename T, typename _Ref, typename _Compare = std::less<T>>
class CBTreePage;

template <typename Traits, template <typename> typename... Mixins>
class BaseBTree;

// Traits de una pagina: describen el nodo, la clave, la referencia y el
// comparador. La pagina no depende de la clase BTree, solo de estos tipos.
template <typename T, typename _Ref, typename _Compare = std::less<T>>
struct BTreeBaseTraits {
    using Node              = BTreeNode<T, _Ref>;
    using Page              = CBTreePage<T, _Ref, _Compare>;
    using ForwardIterator   = BTreeIterator<Page, 0>;
    using BackwardIterator  = BTreeIterator<Page, 1>;
};

template <typename T, typename _Ref, typename _Compare = std::less<T>>
struct BTreeTraits : public DefaultTraits<T, _Ref, _Compare>,
                     public BTreeBaseTraits<T, _Ref, _Compare> {};

template <typename T, typename _Ref, typename _Compare = std::less<T>>
struct BTreeAscTraits : public AscendingTraits<T, _Ref, _Compare>,
                        public BTreeBaseTraits<T, _Ref, _Compare> {};

template <typename T, typename _Ref, typename _Compare = std::greater<T>>
struct BTreeDescTraits : public DescendingTraits<T, _Ref, _Compare>,
                         public BTreeBaseTraits<T, _Ref, _Compare> {};

// Pagina de un B Tree clasico:
//   - todas las claves de un nodo estan ordenadas segun Compare;
//   - un nodo interno con k claves tiene k+1 hijos;
//   - las claves de child[i] son anteriores a key[i] y las de child[i+1]
//     son posteriores;
//   - las hojas no tienen hijos.
// m_MaxKeys es la cantidad maxima de claves de un nodo. Durante una
// insercion se permite temporalmente m_MaxKeys+1 claves y el padre divide
// la pagina; por eso los vectores reservan una celda extra.
template <typename T, typename _Ref, typename _Compare>
class CBTreePage {
    template <typename Traits2, template <typename> typename... Mixins2>
    friend class BaseBTree;

public:
    using MySelf    = CBTreePage<T, _Ref, _Compare>;
    using Page      = MySelf;
    using PagePtr   = Page*;
    using Node      = BTreeNode<T, _Ref>;
    using ObjectInfo = Node;
    using value_type = T;
    using Ref       = _Ref;
    using Compare   = _Compare;
    using key_type  = T;

private:
    int     m_MaxKeys;
    int     m_MinKeys;
    bool    m_Unique;
    bool    m_Leaf = true;
    int     m_KeyCount = 0;
    PagePtr m_pParent = nullptr;
    std::vector<Node>    m_Keys;      // capacidad m_MaxKeys + 1
    std::vector<PagePtr> m_SubPages;  // capacidad m_MaxKeys + 2

    static int normalizeMaxKeys(int maxKeys) {
        return std::max(2, maxKeys);
    }

    bool equivalent(const value_type& a, const value_type& b) const {
        Compare compare;
        return !compare(a, b) && !compare(b, a);
    }

    // Primera posicion i tal que !(key[i] < key), es decir, el lower_bound
    // bajo el comparador del contenedor (ascendente o descendente).
    int lowerBound(const value_type& key) const {
        int first = 0;
        int last  = m_KeyCount;
        Compare compare;
        while (first < last) {
            int mid = (first + last) / 2;
            if (compare(m_Keys[mid].getValue(), key))
                first = mid + 1;
            else
                last = mid;
        }
        return first;
    }

    void insertKeyAt(int pos, const Node& node) {
        for (int i = m_KeyCount; i > pos; --i)
            m_Keys[i] = m_Keys[i - 1];
        m_Keys[pos] = node;
        ++m_KeyCount;
    }

    void eraseKeyAt(int pos) {
        for (int i = pos; i < m_KeyCount - 1; ++i)
            m_Keys[i] = m_Keys[i + 1];
        --m_KeyCount;
    }

    void insertChildAt(int pos, PagePtr child) {
        for (int i = m_KeyCount + 1; i > pos; --i)
            m_SubPages[i] = m_SubPages[i - 1];
        m_SubPages[pos] = child;
        if (child) child->m_pParent = this;
    }

    // Se usa despues de borrar una clave del padre: el numero de hijos
    // validos ya disminuyo en uno.
    void eraseChildAt(int pos) {
        for (int i = pos; i <= m_KeyCount; ++i)
            m_SubPages[i] = m_SubPages[i + 1];
        m_SubPages[m_KeyCount + 1] = nullptr;
    }

    void detachChildren(PagePtr page) {
        for (int i = 0; i <= page->m_KeyCount; ++i)
            page->m_SubPages[i] = nullptr;
        page->m_KeyCount = 0;
    }

    // Repone una pagina hija que quedo con menos de m_MinKeys claves.
    // Primero intenta prestar de un hermano y, si no es posible, fusiona.
    void fixChild(int pos) {
        if (pos < 0 || pos > m_KeyCount) return;
        PagePtr child = m_SubPages[pos];
        if (!child || child->m_KeyCount >= m_MinKeys) return;

        PagePtr left  = (pos > 0) ? m_SubPages[pos - 1] : nullptr;
        PagePtr right = (pos < m_KeyCount) ? m_SubPages[pos + 1] : nullptr;

        // Prestar desde el hermano izquierdo.
        if (left && left->m_KeyCount > m_MinKeys) {
            Node up = left->m_Keys[left->m_KeyCount - 1];
            PagePtr movedChild = left->m_SubPages[left->m_KeyCount];

            child->insertKeyAt(0, m_Keys[pos - 1]);
            if (!child->m_Leaf)
                child->insertChildAt(0, movedChild);

            m_Keys[pos - 1] = up;
            left->eraseKeyAt(left->m_KeyCount - 1);
            if (!left->m_Leaf)
                left->m_SubPages[left->m_KeyCount + 1] = nullptr;
            return;
        }

        // Prestar desde el hermano derecho.
        if (right && right->m_KeyCount > m_MinKeys) {
            child->insertKeyAt(child->m_KeyCount, m_Keys[pos]);
            if (!child->m_Leaf) {
                PagePtr movedChild = right->m_SubPages[0];
                child->m_SubPages[child->m_KeyCount] = movedChild;
                if (movedChild) movedChild->m_pParent = child;
            }

            m_Keys[pos] = right->m_Keys[0];
            right->eraseKeyAt(0);
            if (!right->m_Leaf)
                right->eraseChildAt(0);
            return;
        }

        // Fusionar con el hermano izquierdo.
        if (left) {
            int childKeys = child->m_KeyCount;
            left->insertKeyAt(left->m_KeyCount, m_Keys[pos - 1]);

            if (!left->m_Leaf) {
                for (int i = 0; i <= childKeys; ++i) {
                    PagePtr moved = child->m_SubPages[i];
                    left->m_SubPages[left->m_KeyCount + i] = moved;
                    if (moved) moved->m_pParent = left;
                }
            }
            for (int i = 0; i < childKeys; ++i)
                left->m_Keys[left->m_KeyCount++] = child->m_Keys[i];

            detachChildren(child);
            delete child;

            eraseKeyAt(pos - 1);
            eraseChildAt(pos);
            return;
        }

        // Fusionar con el hermano derecho.
        if (right) {
            int rightKeys = right->m_KeyCount;
            child->insertKeyAt(child->m_KeyCount, m_Keys[pos]);

            if (!child->m_Leaf) {
                for (int i = 0; i <= rightKeys; ++i) {
                    PagePtr moved = right->m_SubPages[i];
                    child->m_SubPages[child->m_KeyCount + i] = moved;
                    if (moved) moved->m_pParent = child;
                }
            }
            for (int i = 0; i < rightKeys; ++i)
                child->m_Keys[child->m_KeyCount++] = right->m_Keys[i];

            detachChildren(right);
            delete right;

            eraseKeyAt(pos);
            eraseChildAt(pos + 1);
        }
    }

public:
    explicit CBTreePage(int maxKeys, bool unique = true)
        : m_MaxKeys(normalizeMaxKeys(maxKeys)),
          m_MinKeys(m_MaxKeys / 2),
          m_Unique(unique) {
        m_Keys.resize(m_MaxKeys + 1);
        m_SubPages.assign(m_MaxKeys + 2, nullptr);
    }

    CBTreePage(const CBTreePage&) = delete;
    CBTreePage& operator=(const CBTreePage&) = delete;

    virtual ~CBTreePage() { reset(); }

    int  maxKeys()   const { return m_MaxKeys; }
    int  minKeys()   const { return m_MinKeys; }
    int  keyCount()  const { return m_KeyCount; }
    int  numberOfKeys() const { return m_KeyCount; }
    bool isLeaf()    const { return m_Leaf; }
    bool isRoot()    const { return m_pParent == nullptr; }
    bool unique()    const { return m_Unique; }
    bool overflow()  const { return m_KeyCount > m_MaxKeys; }
    bool underflow() const { return m_KeyCount < m_MinKeys; }

    PagePtr parent() const { return m_pParent; }
    PagePtr childAt(int pos) const { return m_SubPages[pos]; }
    Node&   keyAt(int pos) { return m_Keys[pos]; }
    const Node& keyAt(int pos) const { return m_Keys[pos]; }

    // Desengancha una hija sin destruirla (usado al colapsar la raiz).
    PagePtr detachChildAt(int pos) {
        PagePtr child = m_SubPages[pos];
        m_SubPages[pos] = nullptr;
        if (child) child->m_pParent = nullptr;
        return child;
    }

    int indexOfChild(PagePtr child) const {
        for (int i = 0; i <= m_KeyCount; ++i)
            if (m_SubPages[i] == child) return i;
        return -1;
    }

    void setParent(PagePtr parent) { m_pParent = parent; }

    // Elimina recursivamente todo el subarbol de esta pagina.
    void reset() {
        for (int i = 0; i <= m_KeyCount; ++i) {
            delete m_SubPages[i];
            m_SubPages[i] = nullptr;
        }
        m_KeyCount = 0;
        m_Leaf     = true;
    }

    void clear() { reset(); }

    // Copia profunda de la pagina y de todas sus hijas.
    PagePtr clone(PagePtr parent = nullptr) const {
        PagePtr copy = new Page(m_MaxKeys, m_Unique);
        copy->m_Leaf     = m_Leaf;
        copy->m_KeyCount = m_KeyCount;
        copy->m_pParent  = parent;

        for (int i = 0; i < m_KeyCount; ++i)
            copy->m_Keys[i] = m_Keys[i];

        if (!m_Leaf) {
            for (int i = 0; i <= m_KeyCount; ++i)
                if (m_SubPages[i])
                    copy->m_SubPages[i] = m_SubPages[i]->clone(copy);
        }
        return copy;
    }

    Node& minNode() {
        if (m_Leaf) return m_Keys[0];
        return m_SubPages[0]->minNode();
    }

    Node& maxNode() {
        if (m_Leaf) return m_Keys[m_KeyCount - 1];
        return m_SubPages[m_KeyCount]->maxNode();
    }

    Node* findNode(const value_type& key, Ref* ref = nullptr) {
        int pos = lowerBound(key);
        if (pos < m_KeyCount && equivalent(m_Keys[pos].getValue(), key)) {
            if (ref) *ref = m_Keys[pos].getRef();
            return &m_Keys[pos];
        }
        if (m_Leaf) return nullptr;
        return m_SubPages[pos]->findNode(key, ref);
    }

    const Node* findNode(const value_type& key, Ref* ref = nullptr) const {
        int pos = lowerBound(key);
        if (pos < m_KeyCount && equivalent(m_Keys[pos].getValue(), key)) {
            if (ref) *ref = m_Keys[pos].getRef();
            return &m_Keys[pos];
        }
        if (m_Leaf) return nullptr;
        return m_SubPages[pos]->findNode(key, ref);
    }

    // Inserta una clave. Si la pagina se desborda devuelve bt_overflow para
    // que el padre (o la raiz del arbol) la divida.
    bt_ErrorCode Insert(const value_type& key, Ref ref) {
        int pos = lowerBound(key);

        if (m_Unique && pos < m_KeyCount &&
            equivalent(m_Keys[pos].getValue(), key))
            return bt_duplicate;

        if (m_Leaf) {
            insertKeyAt(pos, Node(key, ref));
            return overflow() ? bt_overflow : bt_ok;
        }

        bt_ErrorCode error = m_SubPages[pos]->Insert(key, ref);
        if (error == bt_duplicate)
            return error;

        if (m_SubPages[pos]->overflow())
            splitChild(pos);

        return overflow() ? bt_overflow : bt_ok;
    }

    // Divide en dos la hija pos, que tiene m_MaxKeys+1 claves, y promueve
    // la clave mediana a esta pagina. Es la division clasica de un B Tree.
    void splitChild(int pos) {
        PagePtr child = m_SubPages[pos];
        int mid = child->m_KeyCount / 2;
        Node promoted = child->m_Keys[mid];

        PagePtr right = new Page(m_MaxKeys, m_Unique);
        right->m_Leaf = child->m_Leaf;

        int rightKeys = child->m_KeyCount - mid - 1;
        for (int i = 0; i < rightKeys; ++i)
            right->m_Keys[i] = child->m_Keys[mid + 1 + i];
        right->m_KeyCount = rightKeys;

        if (!child->m_Leaf) {
            for (int i = 0; i <= rightKeys; ++i) {
                PagePtr moved = child->m_SubPages[mid + 1 + i];
                right->m_SubPages[i] = moved;
                if (moved) moved->m_pParent = right;
                child->m_SubPages[mid + 1 + i] = nullptr;
            }
        }

        child->m_KeyCount = mid;

        insertChildAt(pos + 1, right);
        insertKeyAt(pos, promoted);
    }

    // Borra una clave. La reparacion de underflow se hace de abajo hacia
    // arriba; la raiz se colapsa en la clase BTree.
    bool Remove(const value_type& key, Ref ref = Ref{}) {
        (void)ref;
        int pos = lowerBound(key);

        if (pos < m_KeyCount && equivalent(m_Keys[pos].getValue(), key)) {
            if (m_Leaf) {
                eraseKeyAt(pos);
                return true;
            }

            // Sustituir por el predecesor (maximo del subarbol izquierdo).
            Node predecessor = m_SubPages[pos]->maxNode();
            m_Keys[pos] = predecessor;
            bool removed = m_SubPages[pos]->Remove(
                predecessor.getValue(), predecessor.getRef());
            if (removed && m_SubPages[pos]->underflow())
                fixChild(pos);
            return removed;
        }

        if (m_Leaf) return false;

        bool removed = m_SubPages[pos]->Remove(key, ref);
        if (removed && m_SubPages[pos]->underflow())
            fixChild(pos);
        return removed;
    }

    bool Search(const value_type& key, Ref& ref) {
        Node* found = findNode(key);
        if (!found) return false;
        ref = found->getRef();
        ++found->useCounter();
        return true;
    }

    void printStructure(std::ostream& os, int level = 0) const {
        for (int i = 0; i < level; ++i) os << "  ";
        os << "[";
        for (int i = 0; i < m_KeyCount; ++i) {
            if (i) os << ", ";
            os << m_Keys[i].getValue() << ":" << m_Keys[i].getRef();
        }
        os << "]\n";

        if (!m_Leaf)
            for (int i = 0; i <= m_KeyCount; ++i)
                if (m_SubPages[i])
                    m_SubPages[i]->printStructure(os, level + 1);
    }
};

// Iterador in-order sobre las claves del B Tree. No construye ninguna
// estructura auxiliar: usa los punteros padre y los indices de las paginas.
// Dir = 0 recorre de menor a mayor (segun Compare); Dir = 1 al reves.
template <typename Page, TX Dir>
class BTreeIterator
    : public GeneralIterator<BTreeIterator<Page, Dir>, typename Page::Node> {
public:
    using Node      = typename Page::Node;
    using MySelf    = BTreeIterator<Page, Dir>;
    using Parent    = GeneralIterator<MySelf, Node>;
    using PagePtr   = Page*;

private:
    PagePtr m_page  = nullptr;
    TX      m_index = -1;
    PagePtr m_root  = nullptr;

    void sync() {
        Parent::m_ptr = (m_page && m_index >= 0 && m_index < m_page->keyCount())
                            ? &m_page->keyAt(m_index)
                            : nullptr;
    }

    void seekFirst() {
        m_page  = m_root;
        m_index = -1;
        if (!m_page) {
            Parent::m_ptr = nullptr;
            return;
        }

        if constexpr (Dir == 0) {
            while (!m_page->isLeaf())
                m_page = m_page->childAt(0);
            m_index = 0;
        } else {
            while (!m_page->isLeaf())
                m_page = m_page->childAt(m_page->keyCount());
            m_index = m_page->keyCount() - 1;
        }
        sync();
    }

    void advanceForward() {
        // Si la clave esta en un nodo interno, su sucesor es la clave
        // mas pequena del hijo derecho.
        if (!m_page->isLeaf()) {
            PagePtr page = m_page->childAt(m_index + 1);
            while (page && !page->isLeaf())
                page = page->childAt(0);
            if (page) {
                m_page  = page;
                m_index = 0;
                return;
            }
        }

        if (m_index + 1 < m_page->keyCount()) {
            ++m_index;
            return;
        }

        PagePtr child = m_page;
        while (PagePtr parent = child->parent()) {
            int pos = parent->indexOfChild(child);
            if (pos < parent->keyCount()) {
                m_page  = parent;
                m_index = pos;
                return;
            }
            child = parent;
        }

        m_page  = nullptr;
        m_index = -1;
    }

    void advanceBackward() {
        // Si la clave esta en un nodo interno, su predecesor es la clave
        // mas grande del hijo izquierdo.
        if (!m_page->isLeaf()) {
            PagePtr page = m_page->childAt(m_index);
            while (page && !page->isLeaf())
                page = page->childAt(page->keyCount());
            if (page) {
                m_page  = page;
                m_index = page->keyCount() - 1;
                return;
            }
        }

        if (m_index > 0) {
            --m_index;
            return;
        }

        PagePtr child = m_page;
        while (PagePtr parent = child->parent()) {
            int pos = parent->indexOfChild(child);
            if (pos > 0) {
                m_page  = parent;
                m_index = pos - 1;
                return;
            }
            child = parent;
        }

        m_page  = nullptr;
        m_index = -1;
    }

public:
    BTreeIterator() : Parent(nullptr) {}

    explicit BTreeIterator(PagePtr root) : Parent(nullptr), m_root(root) {
        seekFirst();
    }

    Node* operator->() const { return Parent::m_ptr; }

    MySelf& operator++() {
        if (!m_page) return *this;

        if constexpr (Dir == 0)
            advanceForward();
        else
            advanceBackward();

        sync();
        return *this;
    }

    MySelf operator++(int) {
        MySelf copy = *this;
        ++(*this);
        return copy;
    }
};

#endif // __CB_TREE_PAGE_H__
