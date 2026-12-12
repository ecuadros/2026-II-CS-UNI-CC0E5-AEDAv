/**
 * @file cb_tree_page.h
 * @brief Página, nodo e iterador internos de un B Tree clásico.
 *
 * Este archivo contiene las piezas de bajo nivel usadas por BaseBTree. Una
 * página mantiene hasta un máximo de claves ordenadas y, si no es hoja, un
 * hijo por cada intervalo. La implementación separa estas operaciones de la
 * interfaz pública para que b_tree.h se encargue de la concurrencia, la
 * persistencia y la copia/movimiento.
 *
 * @see BaseBTree, BTreeNode, CBTreePage, BTreeIterator
 */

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

/**
 * @brief Códigos de error internos conservados por la interfaz clásica.
 *
 * La implementación actual utiliza principalmente bt_ok, bt_overflow y
 * bt_duplicate. Los demás valores se conservan por compatibilidad con la
 * interfaz original.
 */
enum bt_ErrorCode {
    bt_ok,        ///< Operación completada correctamente.
    bt_overflow,  ///< La página superó su máximo de claves.
    bt_underflow, ///< La página quedó por debajo de su mínimo.
    bt_duplicate, ///< La clave ya existe y el árbol es único.
    bt_nofound,   ///< La clave no fue encontrada.
    bt_rootmerged ///< Código heredado para la fusión o el colapso de la raíz.
};

/**
 * @brief Elemento almacenado en una página del B Tree.
 *
 * La clave y su referencia viven en GeneralNode; esta clase agrega el contador
 * de usos que se incrementa en las búsquedas exitosas.
 *
 * @tparam T Tipo de la clave.
 * @tparam _Ref Tipo de la referencia asociada.
 */
template <typename T, typename _Ref>
class BTreeNode : public GeneralNode<T, _Ref> {
public:
    using MySelf        = BTreeNode<T, _Ref>; ///< Tipo de esta clase.
    using Parent        = GeneralNode<T, _Ref>; ///< Clase base.
    using Node          = MySelf;             ///< Alias del tipo de nodo.
    using NodePtr       = Node*;              ///< Puntero a un nodo.
    using value_type    = T;                  ///< Tipo de la clave.
    using Ref           = _Ref;               ///< Tipo de la referencia.
    using key_type      = T;                  ///< Alias del tipo de clave.

    /**
     * @brief Construye un nodo con clave y referencia vacías.
     */
    BTreeNode() : Parent(value_type{}, Ref{}) {}

    /**
     * @brief Construye un nodo con una clave y referencia vacía.
     * @param key Clave del nodo.
     */
    explicit BTreeNode(const value_type& key) : Parent(key, Ref{}) {}

    /**
     * @brief Construye un nodo con clave y referencia.
     * @param key Clave del nodo.
     * @param ref Referencia asociada a la clave.
     */
    BTreeNode(const value_type& key, Ref ref) : Parent(key, ref) {}

    /// Devuelve el contador de usos del nodo.
    TL  useCounter() const { return m_useCounter; }

    /// Devuelve una referencia mutable al contador de usos.
    TL& useCounter()       { return m_useCounter; }

    /// Devuelve el contador de usos; alias de useCounter().
    TL  getUseCounter() const { return m_useCounter; }

    /**
     * @brief Convierte el nodo implícitamente a su clave.
     * @return La clave almacenada.
     */
    operator value_type() const { return this->getValue(); }

private:
    TL m_useCounter = 0; ///< Número de búsquedas exitosas de esta clave.
};

template <typename Page, TX Dir>
class BTreeIterator;

template <typename T, typename _Ref, typename _Compare = std::less<T>>
class CBTreePage;

template <typename Traits, template <typename> typename... Mixins>
class BaseBTree;

/**
 * @brief Tipos base de página e iteradores de un B Tree.
 *
 * La página no depende de la clase BTree, solo de estos tipos y del
 * comparador.
 *
 * @tparam T Tipo de la clave.
 * @tparam _Ref Tipo de la referencia asociada.
 * @tparam _Compare Comparador de claves; por defecto `std::less<T>`.
 */
template <typename T, typename _Ref, typename _Compare = std::less<T>>
struct BTreeBaseTraits {
    using Node              = BTreeNode<T, _Ref>; ///< Tipo de nodo.
    using Page              = CBTreePage<T, _Ref, _Compare>; ///< Tipo de página.
    using ForwardIterator   = BTreeIterator<Page, 0>; ///< Iterador ascendente.
    using BackwardIterator  = BTreeIterator<Page, 1>; ///< Iterador descendente.
};

/**
 * @brief Traits completos de un B Tree con orden por defecto.
 * @tparam T Tipo de la clave.
 * @tparam _Ref Tipo de la referencia asociada.
 * @tparam _Compare Comparador de claves.
 */
template <typename T, typename _Ref, typename _Compare = std::less<T>>
struct BTreeTraits : public DefaultTraits<T, _Ref, _Compare>,
                     public BTreeBaseTraits<T, _Ref, _Compare> {};

/**
 * @brief Traits de un B Tree con orden ascendente.
 * @tparam T Tipo de la clave.
 * @tparam _Ref Tipo de la referencia asociada.
 * @tparam _Compare Comparador de claves; por defecto `std::less<T>`.
 */
template <typename T, typename _Ref, typename _Compare = std::less<T>>
struct BTreeAscTraits : public AscendingTraits<T, _Ref, _Compare>,
                        public BTreeBaseTraits<T, _Ref, _Compare> {};

/**
 * @brief Traits de un B Tree con orden descendente.
 * @tparam T Tipo de la clave.
 * @tparam _Ref Tipo de la referencia asociada.
 * @tparam _Compare Comparador de claves; por defecto `std::greater<T>`.
 */
template <typename T, typename _Ref, typename _Compare = std::greater<T>>
struct BTreeDescTraits : public DescendingTraits<T, _Ref, _Compare>,
                         public BTreeBaseTraits<T, _Ref, _Compare> {};

/**
 * @brief Página de un B Tree clásico.
 *
 * Todas las claves de la página están ordenadas según @p _Compare. Si la
 * página no es hoja, tiene `keyCount() + 1` hijos: las claves de `child[i]`
 * son anteriores a `key[i]` y las de `child[i+1]` son posteriores. Las hojas
 * no tienen hijos. Una página no raíz almacena entre `minKeys()` y
 * `maxKeys()` claves; la raíz puede tener menos.
 *
 * Durante una inserción se permite temporalmente una clave adicional; el
 * padre detecta el desbordamiento y divide la página. Los vectores reservan
 * capacidad para esa celda extra y para el hijo adicional.
 *
 * @tparam T Tipo de la clave.
 * @tparam _Ref Tipo de la referencia asociada.
 * @tparam _Compare Comparador de claves.
 * @warning La copia de páginas está deshabilitada porque el padre y los hijos
 *          forman una estructura enlazada; use clone() para copias profundas.
 */
template <typename T, typename _Ref, typename _Compare>
class CBTreePage {
    template <typename Traits2, template <typename> typename... Mixins2>
    friend class BaseBTree;

public:
    using MySelf    = CBTreePage<T, _Ref, _Compare>; ///< Tipo de esta clase.
    using Page      = MySelf;        ///< Alias del tipo de página.
    using PagePtr   = Page*;         ///< Puntero a una página.
    using Node      = BTreeNode<T, _Ref>; ///< Tipo de nodo almacenado.
    using ObjectInfo = Node;         ///< Alias de compatibilidad del nodo.
    using value_type = T;            ///< Tipo de la clave.
    using Ref       = _Ref;          ///< Tipo de la referencia.
    using Compare   = _Compare;      ///< Comparador de claves.
    using key_type  = T;             ///< Alias del tipo de clave.

private:
    int     m_MaxKeys;   ///< Máximo de claves de la página.
    int     m_MinKeys;   ///< Mínimo de claves tras una eliminación.
    bool    m_Unique;    ///< `true` si se rechazan claves duplicadas.
    bool    m_Leaf = true; ///< `true` si la página no tiene hijos.
    int     m_KeyCount = 0; ///< Cantidad actual de claves.
    PagePtr m_pParent = nullptr; ///< Padre de la página; `nullptr` en la raíz.
    std::vector<Node>    m_Keys;      ///< Claves; capacidad m_MaxKeys + 1.
    std::vector<PagePtr> m_SubPages;  ///< Hijos; capacidad m_MaxKeys + 2.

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
    /**
     * @brief Construye una página hoja vacía.
     * @param maxKeys Máximo de claves; se normaliza a >= 2.
     * @param unique `true` si el árbol no admite claves duplicadas.
     */
    explicit CBTreePage(int maxKeys, bool unique = true)
        : m_MaxKeys(normalizeMaxKeys(maxKeys)),
          m_MinKeys(m_MaxKeys / 2),
          m_Unique(unique) {
        m_Keys.resize(m_MaxKeys + 1);
        m_SubPages.assign(m_MaxKeys + 2, nullptr);
    }

    /**
     * @brief La copia de páginas está deshabilitada.
     */
    CBTreePage(const CBTreePage&) = delete;

    /**
     * @brief La asignación de páginas está deshabilitada.
     */
    CBTreePage& operator=(const CBTreePage&) = delete;

    /**
     * @brief Libera recursivamente esta página y sus descendientes.
     */
    virtual ~CBTreePage() { reset(); }

    /// Devuelve el máximo de claves permitido en la página.
    int  maxKeys()   const { return m_MaxKeys; }

    /// Devuelve el mínimo de claves que debe conservar la página.
    int  minKeys()   const { return m_MinKeys; }

    /// Devuelve la cantidad actual de claves.
    int  keyCount()  const { return m_KeyCount; }

    /// Devuelve la cantidad actual de claves; alias de keyCount().
    int  numberOfKeys() const { return m_KeyCount; }

    /// Indica si la página es una hoja.
    bool isLeaf()    const { return m_Leaf; }

    /// Indica si la página es la raíz del árbol.
    bool isRoot()    const { return m_pParent == nullptr; }

    /// Indica si la página rechaza claves duplicadas.
    bool unique()    const { return m_Unique; }

    /// Indica si la página superó su máximo de claves.
    bool overflow()  const { return m_KeyCount > m_MaxKeys; }

    /// Indica si la página quedó por debajo de su mínimo de claves.
    bool underflow() const { return m_KeyCount < m_MinKeys; }

    /// Devuelve el padre de la página, o `nullptr` si es la raíz.
    PagePtr parent() const { return m_pParent; }

    /**
     * @brief Devuelve el hijo en una posición.
     * @param pos Índice del hijo.
     * @return Puntero al hijo; no se comprueban los límites.
     */
    PagePtr childAt(int pos) const { return m_SubPages[pos]; }

    /**
     * @brief Devuelve una clave mutable de la página.
     * @param pos Índice de la clave.
     * @return Referencia a la clave; no se comprueban los límites.
     */
    Node&   keyAt(int pos) { return m_Keys[pos]; }

    /**
     * @brief Devuelve una clave constante de la página.
     * @param pos Índice de la clave.
     * @return Referencia constante a la clave; no se comprueban los límites.
     */
    const Node& keyAt(int pos) const { return m_Keys[pos]; }

    /**
     * @brief Desengancha un hijo sin destruirlo.
     * @param pos Índice del hijo que se desengancha.
     * @return Puntero al hijo desenganchado.
     * @note Se usa al colapsar la raíz; el padre del hijo queda en `nullptr`.
     */
    PagePtr detachChildAt(int pos) {
        PagePtr child = m_SubPages[pos];
        m_SubPages[pos] = nullptr;
        if (child) child->m_pParent = nullptr;
        return child;
    }

    /**
     * @brief Devuelve la posición de un hijo dentro de la página.
     * @param child Hijo que se busca.
     * @return Índice del hijo, o -1 si no pertenece a esta página.
     */
    int indexOfChild(PagePtr child) const {
        for (int i = 0; i <= m_KeyCount; ++i)
            if (m_SubPages[i] == child) return i;
        return -1;
    }

    /**
     * @brief Establece el padre de la página.
     * @param parent Nuevo padre; puede ser `nullptr` para la raíz.
     */
    void setParent(PagePtr parent) { m_pParent = parent; }

    /**
     * @brief Elimina recursivamente todo el subárbol de esta página.
     *
     * Libera los hijos, borra las claves y deja la página como hoja vacía.
     */
    void reset() {
        for (int i = 0; i <= m_KeyCount; ++i) {
            delete m_SubPages[i];
            m_SubPages[i] = nullptr;
        }
        m_KeyCount = 0;
        m_Leaf     = true;
    }

    /// Libera el contenido de esta página; alias de reset().
    void clear() { reset(); }

    /**
     * @brief Copia profundamente esta página y todas sus hijas.
     * @param parent Padre que se asigna a la copia.
     * @return Puntero a la raíz del subárbol clonado.
     */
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

    /**
     * @brief Devuelve la clave mínima del subárbol de esta página.
     * @return Referencia a la clave mínima.
     * @warning No debe llamarse sobre una página vacía.
     */
    Node& minNode() {
        if (m_Leaf) return m_Keys[0];
        return m_SubPages[0]->minNode();
    }

    /**
     * @brief Devuelve la clave máxima del subárbol de esta página.
     * @return Referencia a la clave máxima.
     * @warning No debe llamarse sobre una página vacía.
     */
    Node& maxNode() {
        if (m_Leaf) return m_Keys[m_KeyCount - 1];
        return m_SubPages[m_KeyCount]->maxNode();
    }

    /**
     * @brief Busca el nodo asociado a una clave.
     * @param key Clave que se busca.
     * @param ref Si no es nulo, recibe la referencia del nodo encontrado.
     * @return Puntero al nodo, o `nullptr` si la clave no existe.
     */
    Node* findNode(const value_type& key, Ref* ref = nullptr) {
        int pos = lowerBound(key);
        if (pos < m_KeyCount && equivalent(m_Keys[pos].getValue(), key)) {
            if (ref) *ref = m_Keys[pos].getRef();
            return &m_Keys[pos];
        }
        if (m_Leaf) return nullptr;
        return m_SubPages[pos]->findNode(key, ref);
    }

    /**
     * @brief Busca el nodo asociado a una clave en una página constante.
     * @param key Clave que se busca.
     * @param ref Si no es nulo, recibe la referencia del nodo encontrado.
     * @return Puntero constante al nodo, o `nullptr` si no existe.
     */
    const Node* findNode(const value_type& key, Ref* ref = nullptr) const {
        int pos = lowerBound(key);
        if (pos < m_KeyCount && equivalent(m_Keys[pos].getValue(), key)) {
            if (ref) *ref = m_Keys[pos].getRef();
            return &m_Keys[pos];
        }
        if (m_Leaf) return nullptr;
        return m_SubPages[pos]->findNode(key, ref);
    }

    /**
     * @brief Inserta una clave en el subárbol de esta página.
     *
     * Si una página se desborda devuelve bt_overflow para que el padre, o la
     * raíz del árbol, la divida.
     *
     * @param key Clave que se inserta.
     * @param ref Referencia asociada.
     * @return bt_ok, bt_duplicate o bt_overflow según el resultado.
     */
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

    /**
     * @brief Divide una hija y promueve su clave mediana.
     *
     * La hija debe tener `maxKeys() + 1` claves. La clave mediana se mueve a
     * esta página y las claves restantes se reparten entre las dos mitades.
     *
     * @param pos Índice de la hija que se divide.
     */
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

    /**
     * @brief Elimina una clave del subárbol de esta página.
     *
     * La reparación por falta de claves se hace de abajo hacia arriba; la
     * raíz se colapsa en la clase BaseBTree.
     *
     * @param key Clave que se elimina.
     * @param ref Referencia no utilizada; se conserva por compatibilidad.
     * @return `true` si la clave existía y fue eliminada.
     */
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

    /**
     * @brief Busca una clave y devuelve su referencia.
     *
     * Cada búsqueda exitosa incrementa el contador de usos del nodo.
     *
     * @param key Clave que se busca.
     * @param ref Recibe la referencia asociada si la clave existe.
     * @return `true` si la clave fue encontrada.
     */
    bool Search(const value_type& key, Ref& ref) {
        Node* found = findNode(key);
        if (!found) return false;
        ref = found->getRef();
        ++found->useCounter();
        return true;
    }

    /**
     * @brief Imprime la estructura del subárbol por niveles.
     * @param os Flujo de salida.
     * @param level Nivel de indentación inicial.
     */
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

/**
 * @brief Iterador in-order sobre las claves de un B Tree.
 *
 * No construye ninguna estructura auxiliar: usa los punteros al padre y la
 * posición dentro de cada página. Para una clave en una página interna, el
 * sucesor es la clave mínima del hijo derecho y el predecesor la clave máxima
 * del hijo izquierdo. A diferencia de un iterador de B+ Tree, también visita
 * las claves almacenadas en páginas internas.
 *
 * @tparam Page Tipo de página del árbol.
 * @tparam Dir `0` para recorrido ascendente; `1` para descendente.
 * @warning El iterador queda invalidado por inserciones o eliminaciones.
 * @see GeneralIterator
 */
template <typename Page, TX Dir>
class BTreeIterator
    : public GeneralIterator<BTreeIterator<Page, Dir>, typename Page::Node> {
public:
    using Node      = typename Page::Node; ///< Tipo de nodo recorrido.
    using MySelf    = BTreeIterator<Page, Dir>; ///< Tipo de esta clase.
    using Parent    = GeneralIterator<MySelf, Node>; ///< Clase base.
    using PagePtr   = Page*; ///< Puntero a una página.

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
    /**
     * @brief Construye un iterador al final del recorrido.
     */
    BTreeIterator() : Parent(nullptr) {}

    /**
     * @brief Construye un iterador sobre la primera clave del árbol.
     * @param root Página raíz del árbol; puede ser `nullptr` si está vacío.
     */
    explicit BTreeIterator(PagePtr root) : Parent(nullptr), m_root(root) {
        seekFirst();
    }

    /**
     * @brief Devuelve el nodo actual.
     * @return Puntero al nodo actual, o `nullptr` al final del recorrido.
     */
    Node* operator->() const { return Parent::m_ptr; }

    /**
     * @brief Avanza al siguiente nodo según la dirección del iterador.
     * @return Referencia a este iterador.
     */
    MySelf& operator++() {
        if (!m_page) return *this;

        if constexpr (Dir == 0)
            advanceForward();
        else
            advanceBackward();

        sync();
        return *this;
    }

    /**
     * @brief Avanza conservando una copia del iterador anterior.
     * @return Copia del iterador antes del avance.
     */
    MySelf operator++(int) {
        MySelf copy = *this;
        ++(*this);
        return copy;
    }
};

#endif // __CB_TREE_PAGE_H__
