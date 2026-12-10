/**
 * @file bplus_tree.h
 * @brief B+ Tree genérico con hojas enlazadas.
 *
 * Los datos (clave y referencia) se almacenan únicamente en las hojas y los
 * nodos internos guardan claves separadoras. Las hojas están enlazadas mediante
 * punteros `next`/`prev`, lo que permite iterar el árbol en ambos sentidos sin
 * estructuras auxiliares.
 *
 * La convención de separadores es `separador[i] = minimumKey(hijo[i+1])`.
 * El contenedor soporta claves duplicadas cuando `unique == false`, además de
 * persistencia en texto, copia/movimiento seguro y operaciones concurrentes.
 */

#ifndef __BPLUS_TREE_H__
#define __BPLUS_TREE_H__

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iostream>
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
 * @def DEFAULT_BPLUS_TREE_ORDER
 * @brief Orden predeterminado de un B+ Tree.
 */
#ifndef DEFAULT_BPLUS_TREE_ORDER
#define DEFAULT_BPLUS_TREE_ORDER 3
#endif

/**
 * @brief Elemento almacenado en las hojas del B+ Tree.
 *
 * Hereda la clave y la referencia de GeneralNode. Los nodos internos solo
 * guardan claves separadoras; los datos completos viven en las hojas.
 * El contador de usos se incrementa en las búsquedas exitosas.
 *
 * @tparam T Tipo de la clave.
 * @tparam _Ref Tipo de la referencia asociada.
 */
template <typename T, typename _Ref>
class BPlusTreeNode : public GeneralNode<T, _Ref> {
public:
    using MySelf        = BPlusTreeNode<T, _Ref>; ///< Tipo de esta clase.
    using Parent        = GeneralNode<T, _Ref>;   ///< Clase base.
    using Node          = MySelf;                 ///< Alias del tipo de nodo.
    using NodePtr       = Node*;                  ///< Puntero a un nodo.
    using value_type    = T;                      ///< Tipo de la clave.
    using Ref           = _Ref;                   ///< Tipo de la referencia.
    using key_type      = T;                      ///< Alias del tipo de clave.

    /**
     * @brief Construye un nodo con clave y referencia vacías.
     */
    BPlusTreeNode() : Parent(value_type{}, Ref{}) {}

    /**
     * @brief Construye un nodo con una clave y referencia vacía.
     * @param key Clave del nodo.
     */
    explicit BPlusTreeNode(const value_type& key) : Parent(key, Ref{}) {}

    /**
     * @brief Construye un nodo con clave y referencia.
     * @param key Clave del nodo.
     * @param ref Referencia asociada a la clave.
     */
    BPlusTreeNode(const value_type& key, Ref ref) : Parent(key, ref) {}

    /// Devuelve el contador de usos del nodo.
    TL  useCounter() const { return m_useCounter; }

    /// Devuelve una referencia mutable al contador de usos.
    TL& useCounter()       { return m_useCounter; }

    /// Devuelve el contador de usos; alias de useCounter().
    TL  getUseCounter() const { return m_useCounter; }

    /**
     * @brief Convierte el nodo a su clave.
     * @return La clave almacenada.
     */
    operator value_type() const { return this->getValue(); }

private:
    TL m_useCounter = 0; ///< Número de búsquedas exitosas de esta clave.
};

template <typename Page, TX Dir>
class BPlusTreeIterator;

template <typename T, typename _Ref, typename _Compare = std::less<T>>
class BPlusTreePage;

template <typename Traits, template <typename> typename... Mixins>
class BaseBPlusTree;

/**
 * @brief Tipos base de página e iteradores de un B+ Tree.
 * @tparam T Tipo de la clave.
 * @tparam _Ref Tipo de la referencia asociada.
 * @tparam _Compare Comparador de claves; por defecto `std::less<T>`.
 */
template <typename T, typename _Ref, typename _Compare = std::less<T>>
struct BPlusTreeBaseTraits {
    using Node              = BPlusTreeNode<T, _Ref>;      ///< Tipo de nodo hoja.
    using Page              = BPlusTreePage<T, _Ref, _Compare>; ///< Tipo de página.
    using ForwardIterator   = BPlusTreeIterator<Page, 0>;  ///< Iterador ascendente.
    using BackwardIterator  = BPlusTreeIterator<Page, 1>;  ///< Iterador descendente.
};

/**
 * @brief Traits completos de un B+ Tree con orden por defecto.
 * @tparam T Tipo de la clave.
 * @tparam _Ref Tipo de la referencia asociada.
 * @tparam _Compare Comparador de claves.
 */
template <typename T, typename _Ref, typename _Compare = std::less<T>>
struct BPlusTreeTraits : public DefaultTraits<T, _Ref, _Compare>,
                         public BPlusTreeBaseTraits<T, _Ref, _Compare> {};

/**
 * @brief Traits de un B+ Tree con orden ascendente.
 * @tparam T Tipo de la clave.
 * @tparam _Ref Tipo de la referencia asociada.
 * @tparam _Compare Comparador de claves; por defecto `std::less<T>`.
 */
template <typename T, typename _Ref, typename _Compare = std::less<T>>
struct BPlusTreeAscTraits : public AscendingTraits<T, _Ref, _Compare>,
                            public BPlusTreeBaseTraits<T, _Ref, _Compare> {};

/**
 * @brief Traits de un B+ Tree con orden descendente.
 * @tparam T Tipo de la clave.
 * @tparam _Ref Tipo de la referencia asociada.
 * @tparam _Compare Comparador de claves; por defecto `std::greater<T>`.
 */
template <typename T, typename _Ref, typename _Compare = std::greater<T>>
struct BPlusTreeDescTraits : public DescendingTraits<T, _Ref, _Compare>,
                             public BPlusTreeBaseTraits<T, _Ref, _Compare> {};

/**
 * @brief Página (nodo) del B+ Tree.
 *
 * Las hojas guardan `m_Keys[i]` y `m_Records[i]` y están enlazadas entre sí
 * para que los iteradores recorran el árbol sin estructuras auxiliares. Los
 * nodos internos guardan separadores en `m_Keys` y punteros a sus hijos en
 * `m_Children`.
 *
 * @tparam T Tipo de la clave.
 * @tparam _Ref Tipo de la referencia asociada.
 * @tparam _Compare Comparador de claves.
 */
template <typename T, typename _Ref, typename _Compare>
class BPlusTreePage {
    template <typename Traits2, template <typename> typename... Mixins2>
    friend class BaseBPlusTree;

public:
    using MySelf     = BPlusTreePage<T, _Ref, _Compare>; ///< Tipo de esta clase.
    using Page       = MySelf;                           ///< Alias del tipo de página.
    using PagePtr    = Page*;                            ///< Puntero a página.
    using Node       = BPlusTreeNode<T, _Ref>;           ///< Tipo de nodo hoja.
    using ObjectInfo = Node;                             ///< Alias de compatibilidad.
    using value_type = T;                                ///< Tipo de la clave.
    using Ref        = _Ref;                             ///< Tipo de la referencia.
    using Compare    = _Compare;                         ///< Comparador de claves.
    using key_type   = T;                                ///< Alias del tipo de clave.

private:
    int     m_MaxKeys;           ///< Máximo de claves de la página.
    int     m_MinKeys;           ///< Mínimo de claves de la página.
    bool    m_Unique;            ///< `true` si el árbol no admite duplicados.
    bool    m_Leaf;              ///< `true` si la página es una hoja.
    int     m_Count = 0;         ///< Número actual de claves.
    PagePtr m_Parent = nullptr;  ///< Página padre.
    PagePtr m_Next   = nullptr;  ///< Hoja siguiente.
    PagePtr m_Prev   = nullptr;  ///< Hoja anterior.

    std::vector<value_type> m_Keys;      ///< Claves; capacidad max + 1.
    std::vector<Node>       m_Records;   ///< Registros de hoja; max + 1.
    std::vector<PagePtr>    m_Children;  ///< Hijos; capacidad max + 2.

    static int normalizeMaxKeys(int maxKeys) {
        return std::max(2, maxKeys);
    }

    bool equivalent(const value_type& a, const value_type& b) const {
        Compare compare;
        return !compare(a, b) && !compare(b, a);
    }

    // Primera posicion donde !(key[i] < key): lower_bound del contenedor.
    int lowerBound(const value_type& key) const {
        int first = 0;
        int last  = m_Count;
        Compare compare;
        while (first < last) {
            int mid = (first + last) / 2;
            if (compare(m_Keys[mid], key))
                first = mid + 1;
            else
                last = mid;
        }
        return first;
    }

    // Primera posicion donde key < key[i]: hijo correcto bajo la convencion
    // separador[i] = minima clave del hijo i+1. Si key es igual al separador
    // se elige el hijo derecho, que por definicion contiene esa clave.
    int childIndex(const value_type& key) const {
        int first = 0;
        int last  = m_Count;
        Compare compare;
        while (first < last) {
            int mid = (first + last) / 2;
            if (compare(key, m_Keys[mid]))
                last = mid;
            else
                first = mid + 1;
        }
        return first;
    }

    void insertLeafAt(int pos, const value_type& key, Ref ref) {
        for (int i = m_Count; i > pos; --i) {
            m_Keys[i]    = m_Keys[i - 1];
            m_Records[i] = m_Records[i - 1];
        }
        m_Keys[pos]    = key;
        m_Records[pos] = Node(key, ref);
        ++m_Count;
    }

    void eraseLeafAt(int pos) {
        for (int i = pos; i < m_Count - 1; ++i) {
            m_Keys[i]    = m_Keys[i + 1];
            m_Records[i] = m_Records[i + 1];
        }
        --m_Count;
    }

    void prependLeaf(const value_type& key, const Node& record) {
        for (int i = m_Count; i > 0; --i) {
            m_Keys[i]    = m_Keys[i - 1];
            m_Records[i] = m_Records[i - 1];
        }
        m_Keys[0]    = key;
        m_Records[0] = record;
        ++m_Count;
    }

    void appendLeaf(const value_type& key, const Node& record) {
        m_Keys[m_Count]    = key;
        m_Records[m_Count] = record;
        ++m_Count;
    }

    void insertKeyAt(int pos, const value_type& key) {
        for (int i = m_Count; i > pos; --i)
            m_Keys[i] = m_Keys[i - 1];
        m_Keys[pos] = key;
        ++m_Count;
    }

    void eraseKeyAt(int pos) {
        for (int i = pos; i < m_Count - 1; ++i)
            m_Keys[i] = m_Keys[i + 1];
        --m_Count;
    }

    void insertChildAt(int pos, PagePtr child) {
        for (int i = m_Count + 1; i > pos; --i)
            m_Children[i] = m_Children[i - 1];
        m_Children[pos] = child;
        if (child) child->m_Parent = this;
    }

    // Debe llamarse despues de eraseKeyAt, cuando ya disminuyo m_Count.
    void eraseChildAt(int pos) {
        for (int i = pos; i <= m_Count; ++i)
            m_Children[i] = m_Children[i + 1];
        m_Children[m_Count + 1] = nullptr;
    }

    void detachChildren(PagePtr page) {
        for (int i = 0; i <= page->m_Count; ++i)
            page->m_Children[i] = nullptr;
        page->m_Count = 0;
    }

public:
    /**
     * @brief Construye una página hoja o interna.
     * @param maxKeys Máximo de claves; se normaliza a >= 2.
     * @param unique `true` si el árbol no admite claves duplicadas.
     * @param leaf `true` para construir una hoja.
     */
    BPlusTreePage(int maxKeys, bool unique, bool leaf)
        : m_MaxKeys(normalizeMaxKeys(maxKeys)),
          m_MinKeys(m_MaxKeys / 2),
          m_Unique(unique),
          m_Leaf(leaf) {
        m_Keys.resize(m_MaxKeys + 1);
        if (m_Leaf) {
            m_Records.resize(m_MaxKeys + 1);
        } else {
            m_Children.assign(m_MaxKeys + 2, nullptr);
        }
    }

    /// Una página no se copia: su contenido se clona mediante el árbol.
    BPlusTreePage(const BPlusTreePage&) = delete;

    /// Una página no se asigna: su contenido se clona mediante el árbol.
    BPlusTreePage& operator=(const BPlusTreePage&) = delete;

    /**
     * @brief Libera recursivamente esta página y sus descendientes.
     */
    virtual ~BPlusTreePage() { reset(); }

    /// Devuelve el máximo de claves de la página.
    int  maxKeys()  const { return m_MaxKeys; }

    /// Devuelve el mínimo de claves de la página.
    int  minKeys()  const { return m_MinKeys; }

    /// Devuelve el número actual de claves.
    int  keyCount() const { return m_Count; }

    /// Indica si la página es una hoja.
    bool isLeaf()   const { return m_Leaf; }

    /// Indica si la página es la raíz.
    bool isRoot()   const { return m_Parent == nullptr; }

    /// Indica si el árbol no admite claves duplicadas.
    bool unique()   const { return m_Unique; }

    /// Indica si la página superó su capacidad máxima.
    bool overflow() const { return m_Count > m_MaxKeys; }

    /// Indica si la página está por debajo de su mínimo de claves.
    bool underflow() const { return m_Count < m_MinKeys; }

    /// Devuelve la página padre, o `nullptr` si es la raíz.
    PagePtr parent() const { return m_Parent; }

    /// Devuelve la hoja siguiente, o `nullptr` si es la última.
    PagePtr next()   const { return m_Next; }

    /// Devuelve la hoja anterior, o `nullptr` si es la primera.
    PagePtr prev()   const { return m_Prev; }

    /// Devuelve el hijo en la posición @p pos.
    PagePtr childAt(int pos) const { return m_Children[pos]; }

    /// Devuelve la clave en la posición @p pos.
    const value_type& keyAt(int pos) const { return m_Keys[pos]; }

    /// Devuelve el registro de hoja en la posición @p pos.
    const Node& recordAt(int pos) const { return m_Records[pos]; }

    /**
     * @brief Devuelve la posición de un hijo dentro de la página.
     * @param child Hijo que se busca.
     * @return Índice del hijo, o -1 si no pertenece a esta página.
     */
    int indexOfChild(PagePtr child) const {
        for (int i = 0; i <= m_Count; ++i)
            if (m_Children[i] == child) return i;
        return -1;
    }

    /**
     * @brief Devuelve la clave mínima del subárbol de esta página.
     * @return Referencia a la clave mínima.
     */
    const value_type& minimumKey() const {
        if (m_Leaf) return m_Keys[0];
        return m_Children[0]->minimumKey();
    }

    /**
     * @brief Devuelve el registro con la clave mínima del subárbol.
     * @return Referencia al registro mínimo.
     */
    const Node& minimumRecord() const {
        if (m_Leaf) return m_Records[0];
        return m_Children[0]->minimumRecord();
    }

    /**
     * @brief Devuelve la hoja más a la izquierda del subárbol.
     * @return Puntero a la primera hoja.
     */
    PagePtr minimumLeaf() {
        PagePtr page = this;
        while (!page->m_Leaf) page = page->m_Children[0];
        return page;
    }

    /**
     * @brief Devuelve la hoja más a la derecha del subárbol.
     * @return Puntero a la última hoja.
     */
    PagePtr maximumLeaf() {
        PagePtr page = this;
        while (!page->m_Leaf) page = page->m_Children[page->m_Count];
        return page;
    }

    /**
     * @brief Desciende hasta la hoja donde corresponde buscar @p key.
     * @param key Clave que se busca.
     * @return Hoja de destino del enrutamiento.
     */
    PagePtr findLeaf(const value_type& key) {
        PagePtr page = this;
        while (!page->m_Leaf)
            page = page->m_Children[page->childIndex(key)];
        return page;
    }

    /**
     * @brief Devuelve la hoja que contiene @p key, si existe.
     *
     * Con los separadores correctos, el enrutamiento llega directamente a una
     * hoja que contiene la clave, incluso si hay duplicados.
     *
     * @param key Clave que se busca.
     * @return Hoja que contiene la clave, o `nullptr` si no existe.
     */
    PagePtr findLeafForKey(const value_type& key) {
        PagePtr leaf = findLeaf(key);
        int pos = leaf->lowerBound(key);
        if (pos < leaf->m_Count &&
            leaf->equivalent(leaf->m_Keys[pos], key))
            return leaf;
        return nullptr;
    }

    /**
     * @brief Devuelve la hoja donde debe insertarse @p key.
     * @param key Clave que se insertará.
     * @return Hoja de inserción.
     */
    PagePtr findLeafForInsert(const value_type& key) {
        return findLeaf(key);
    }

    /**
     * @brief Busca el registro asociado a @p key.
     * @param key Clave que se busca.
     * @param ref Si no es nulo, recibe la referencia del registro encontrado.
     * @return Puntero al registro, o `nullptr` si la clave no existe.
     */
    Node* findRecord(const value_type& key, Ref* ref = nullptr) {
        PagePtr leaf = findLeafForKey(key);
        if (!leaf) return nullptr;

        int pos = leaf->lowerBound(key);
        if (ref) *ref = leaf->m_Records[pos].getRef();
        return &leaf->m_Records[pos];
    }

    /**
     * @brief Busca el registro asociado a @p key en un árbol constante.
     * @param key Clave que se busca.
     * @param ref Si no es nulo, recibe la referencia del registro encontrado.
     * @return Puntero constante al registro, o `nullptr` si no existe.
     */
    const Node* findRecord(const value_type& key, Ref* ref = nullptr) const {
        const Page* leaf = this;
        while (!leaf->m_Leaf)
            leaf = leaf->m_Children[leaf->childIndex(key)];

        int pos = leaf->lowerBound(key);
        if (pos >= leaf->m_Count ||
            !leaf->equivalent(leaf->m_Keys[pos], key))
            return nullptr;
        if (ref) *ref = leaf->m_Records[pos].getRef();
        return &leaf->m_Records[pos];
    }

    /**
     * @brief Imprime la estructura del subárbol por niveles.
     * @param os Flujo de salida.
     * @param level Nivel de indentación inicial.
     */
    void printStructure(std::ostream& os, int level = 0) const {
        for (int i = 0; i < level; ++i) os << "  ";
        if (m_Leaf) {
            os << "leaf [";
            for (int i = 0; i < m_Count; ++i) {
                if (i) os << ", ";
                os << m_Records[i].getValue() << ":"
                   << m_Records[i].getRef();
            }
            os << "]\n";
        } else {
            os << "keys [";
            for (int i = 0; i < m_Count; ++i) {
                if (i) os << ", ";
                os << m_Keys[i];
            }
            os << "]\n";
            for (int i = 0; i <= m_Count; ++i)
                if (m_Children[i])
                    m_Children[i]->printStructure(os, level + 1);
        }
    }

    /**
     * @brief Elimina recursivamente el subárbol de esta página.
     */
    void reset() {
        if (!m_Leaf) {
            for (int i = 0; i <= m_Count; ++i) {
                delete m_Children[i];
                m_Children[i] = nullptr;
            }
        }
        m_Count = 0;
        m_Next  = nullptr;
        m_Prev  = nullptr;
        m_Parent = nullptr;
    }

    /**
     * @brief Libera el contenido de esta página.
     */
    void clear() { reset(); }
};

/**
 * @brief Iterador de hojas del B+ Tree.
 *
 * Aprovecha los enlaces `next`/`prev` de las hojas y no necesita pilas,
 * vectores auxiliares ni recorrer los nodos internos.
 *
 * @tparam Page Tipo de página del árbol.
 * @tparam Dir `0` para recorrido ascendente; `1` para descendente.
 */
template <typename Page, TX Dir>
class BPlusTreeIterator
    : public GeneralIterator<BPlusTreeIterator<Page, Dir>,
                             typename Page::Node> {
public:
    using Node    = typename Page::Node;                 ///< Tipo de nodo hoja.
    using MySelf  = BPlusTreeIterator<Page, Dir>;        ///< Tipo de este iterador.
    using Parent  = GeneralIterator<MySelf, Node>;       ///< Clase base.
    using PagePtr = Page*;                               ///< Puntero a página.

private:
    PagePtr m_leaf  = nullptr; ///< Hoja actual.
    TX      m_index = -1;      ///< Índice dentro de la hoja actual.

    /**
     * @brief Sincroniza el puntero al nodo actual con la posición interna.
     */
    void sync() {
        Parent::m_ptr = (m_leaf && m_index >= 0 &&
                         m_index < m_leaf->keyCount())
                            ? const_cast<Node*>(&m_leaf->recordAt(m_index))
                            : nullptr;
    }

public:
    /**
     * @brief Construye un iterador al final del recorrido.
     */
    BPlusTreeIterator() : Parent(nullptr) {}

    /**
     * @brief Construye un iterador sobre una hoja.
     * @param leaf Hoja inicial; el iterador apunta a su primera o última
     *        entrada según @p Dir.
     */
    explicit BPlusTreeIterator(PagePtr leaf) : Parent(nullptr), m_leaf(leaf) {
        if (m_leaf && m_leaf->keyCount() > 0)
            m_index = (Dir == 0) ? 0 : m_leaf->keyCount() - 1;
        sync();
    }

    /// Devuelve un puntero al nodo actual.
    Node* operator->() const { return Parent::m_ptr; }

    /**
     * @brief Avanza al siguiente nodo según la dirección del iterador.
     * @return Referencia a este iterador.
     */
    MySelf& operator++() {
        if (!m_leaf) return *this;

        if constexpr (Dir == 0) {
            if (m_index + 1 < m_leaf->keyCount()) {
                ++m_index;
            } else {
                m_leaf = m_leaf->next();
                m_index = m_leaf ? 0 : -1;
            }
        } else {
            if (m_index > 0) {
                --m_index;
            } else {
                m_leaf = m_leaf->prev();
                m_index = m_leaf ? m_leaf->keyCount() - 1 : -1;
            }
        }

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

    /// Devuelve la hoja actual.
    PagePtr leaf() const { return m_leaf; }

    /// Devuelve el índice actual dentro de la hoja.
    TX index() const { return m_index; }
};

// Declaración adelantada de la implementación base del B+ Tree.
template <typename Traits, template <typename> typename... Mixins>
class BaseBPlusTree;

/**
 * @brief B+ Tree con los mixins estándar del proyecto.
 * @tparam Traits Política de comparación y tipos asociados.
 */
template <typename Traits>
using BPlusTree = BaseBPlusTree<Traits, Callable, Applicable, Searchable,
                                ReverseCallable, Printable, Readable>;

/**
 * @brief Implementación base de un B+ Tree.
 *
 * Almacena los datos solo en las hojas y mantiene los separadores de los
 * nodos internos sincronizados con la clave mínima del hijo derecho. Las
 * hojas están enlazadas para permitir iteración bidireccional en tiempo
 * constante por elemento.
 *
 * El orden @p order es la cantidad máxima de claves por página. Los métodos
 * públicos toman el mutex recursivo heredado de ContainerCore, de modo que una
 * misma instancia puede utilizarse desde varios hilos.
 *
 * @tparam Traits Política de comparación y tipos asociados.
 * @tparam Mixins Mixins adicionales heredados de GeneralContainer.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseBPlusTree : public GeneralContainer<Traits, Mixins...> {
public:
    using MySelf            = BaseBPlusTree;                        ///< Tipo de esta clase.
    using Parent            = GeneralContainer<Traits, Mixins...>;  ///< Clase base.
    using typename Parent::value_type;                              ///< Tipo de la clave.
    using typename Parent::Ref;                                     ///< Tipo de la referencia.
    using typename Parent::Node;                                    ///< Tipo de nodo hoja.
    using NodePtr           = Node*;                                ///< Puntero a nodo hoja.
    using Page              = typename Traits::Page;                ///< Tipo de página.
    using PagePtr           = Page*;                                ///< Puntero a página.
    using ForwardIterator   = typename Traits::ForwardIterator;     ///< Iterador ascendente.
    using BackwardIterator  = typename Traits::BackwardIterator;    ///< Iterador descendente.
    using Compare           = typename Traits::Compare;             ///< Comparador de claves.

protected:
    using Parent::m_mutex;

    PagePtr m_root     = nullptr; ///< Raíz del árbol; `nullptr` si está vacío.
    PagePtr m_leafHead = nullptr; ///< Primera hoja enlazada.
    PagePtr m_leafTail = nullptr; ///< Última hoja enlazada.
    int     m_order;              ///< Máximo de claves por página.
    bool    m_unique;             ///< `true` si no se admiten duplicados.
    TS      m_numKeys = 0;        ///< Número total de claves.
    int     m_height  = 0;        ///< Altura del árbol en niveles.

    /**
     * @brief Propaga una división desde un nodo hacia sus ancestros.
     * @param left Nodo que se dividió.
     * @param right Nuevo hermano derecho.
     * @param separator Clave separadora entre @p left y @p right.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void propagateUnlocked(PagePtr left, PagePtr right,
                           const value_type& separator) {
        PagePtr parent = left->m_Parent;

        if (!parent) {
            parent = new Page(m_order, m_unique, false);
            parent->m_Keys[0]     = separator;
            parent->m_Children[0] = left;
            parent->m_Children[1] = right;
            parent->m_Count       = 1;
            left->m_Parent        = parent;
            right->m_Parent       = parent;
            m_root = parent;
            ++m_height;
            return;
        }

        int idx = parent->indexOfChild(left);
        parent->insertChildAt(idx + 1, right);
        parent->insertKeyAt(idx, separator);

        if (parent->m_Count > parent->m_MaxKeys) {
            PagePtr rightParent = nullptr;
            value_type up;
            splitInternalUnlocked(parent, rightParent, up);
            propagateUnlocked(parent, rightParent, up);
        }
    }

    /**
     * @brief Divide una hoja y enlaza el nuevo nodo a la lista de hojas.
     * @param left Hoja que se divide.
     * @param right Recibe el nuevo hermano derecho.
     * @param separator Recibe la clave mínima de @p right.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void splitLeafUnlocked(PagePtr left, PagePtr& right,
                           value_type& separator) {
        right = new Page(m_order, m_unique, true);
        int mid = left->m_Count / 2;
        int rightCount = left->m_Count - mid;

        for (int i = 0; i < rightCount; ++i) {
            right->m_Keys[i]    = left->m_Keys[mid + i];
            right->m_Records[i] = left->m_Records[mid + i];
        }
        right->m_Count = rightCount;
        left->m_Count  = mid;

        right->m_Next = left->m_Next;
        right->m_Prev = left;
        if (left->m_Next)
            left->m_Next->m_Prev = right;
        else
            m_leafTail = right;
        left->m_Next = right;

        separator = right->m_Keys[0];
    }

    /**
     * @brief Divide un nodo interno y promueve la clave mediana.
     * @param left Nodo que se divide.
     * @param right Recibe el nuevo hermano derecho.
     * @param separator Recibe la clave mediana promovida al padre.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void splitInternalUnlocked(PagePtr left, PagePtr& right,
                               value_type& separator) {
        right = new Page(m_order, m_unique, false);
        int mid = left->m_Count / 2;
        separator = left->m_Keys[mid];

        int rightCount = left->m_Count - mid - 1;
        for (int i = 0; i < rightCount; ++i)
            right->m_Keys[i] = left->m_Keys[mid + 1 + i];

        for (int i = 0; i <= rightCount; ++i) {
            PagePtr moved = left->m_Children[mid + 1 + i];
            right->m_Children[i] = moved;
            if (moved) moved->m_Parent = right;
            left->m_Children[mid + 1 + i] = nullptr;
        }

        right->m_Count = rightCount;
        left->m_Count  = mid;
    }

    /**
     * @brief Recalcula los separadores de los ancestros de una página.
     *
     * El separador `i` de un nodo interno es la clave mínima de su hijo `i+1`.
     *
     * @param page Página desde la que comienza la actualización ascendente.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void refreshSeparatorsUnlocked(PagePtr page) {
        while (page) {
            PagePtr parent = page->m_Parent;
            if (!parent) break;

            int idx = parent->indexOfChild(page);
            if (idx > 0)
                parent->m_Keys[idx - 1] = page->minimumKey();

            page = parent;
        }
    }

    /**
     * @brief Toma la última entrada de la hoja izquierda.
     * @param page Hoja que recibe la entrada.
     * @param left Hoja donante.
     * @param parent Padre común.
     * @param idx Índice de @p page dentro del padre.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void borrowLeafLeftUnlocked(PagePtr page, PagePtr left,
                                PagePtr parent, int idx) {
        value_type key = left->m_Keys[left->m_Count - 1];
        Node record    = left->m_Records[left->m_Count - 1];
        left->eraseLeafAt(left->m_Count - 1);
        page->prependLeaf(key, record);
        if (idx > 0) parent->m_Keys[idx - 1] = page->minimumKey();
    }

    /**
     * @brief Toma la primera entrada de la hoja derecha.
     * @param page Hoja que recibe la entrada.
     * @param right Hoja donante.
     * @param parent Padre común.
     * @param idx Índice de @p page dentro del padre.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void borrowLeafRightUnlocked(PagePtr page, PagePtr right,
                                 PagePtr parent, int idx) {
        value_type key = right->m_Keys[0];
        Node record    = right->m_Records[0];
        right->eraseLeafAt(0);
        page->appendLeaf(key, record);
        if (idx < parent->m_Count)
            parent->m_Keys[idx] = right->minimumKey();
    }

    /**
     * @brief Toma una clave y un hijo del nodo interno izquierdo.
     * @param page Nodo que recibe la clave y el hijo.
     * @param left Nodo donante.
     * @param parent Padre común.
     * @param idx Índice de @p page dentro del padre.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void borrowInternalLeftUnlocked(PagePtr page, PagePtr left,
                                    PagePtr parent, int idx) {
        value_type up = left->m_Keys[left->m_Count - 1];
        PagePtr moved = left->m_Children[left->m_Count];

        left->eraseKeyAt(left->m_Count - 1);
        left->m_Children[left->m_Count + 1] = nullptr;

        value_type oldSeparator = parent->m_Keys[idx - 1];
        parent->m_Keys[idx - 1] = up;

        page->insertKeyAt(0, oldSeparator);
        page->insertChildAt(0, moved);
    }

    /**
     * @brief Toma una clave y un hijo del nodo interno derecho.
     * @param page Nodo que recibe la clave y el hijo.
     * @param right Nodo donante.
     * @param parent Padre común.
     * @param idx Índice de @p page dentro del padre.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void borrowInternalRightUnlocked(PagePtr page, PagePtr right,
                                     PagePtr parent, int idx) {
        value_type up = right->m_Keys[0];
        PagePtr moved = right->m_Children[0];

        right->eraseKeyAt(0);
        right->eraseChildAt(0);

        value_type oldSeparator = parent->m_Keys[idx];
        parent->m_Keys[idx] = up;

        page->insertKeyAt(page->m_Count, oldSeparator);
        page->m_Children[page->m_Count] = moved;
        if (moved) moved->m_Parent = page;
    }

    /**
     * @brief Fusiona una hoja con su hermana izquierda.
     * @param page Hoja que desaparece.
     * @param left Hoja que absorbe el contenido.
     * @param parent Padre común.
     * @param idx Índice de @p page dentro del padre.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void mergeLeafLeftUnlocked(PagePtr page, PagePtr left,
                               PagePtr parent, int idx) {
        for (int i = 0; i < page->m_Count; ++i)
            left->appendLeaf(page->m_Keys[i], page->m_Records[i]);

        left->m_Next = page->m_Next;
        if (page->m_Next)
            page->m_Next->m_Prev = left;
        else
            m_leafTail = left;

        parent->eraseKeyAt(idx - 1);
        parent->eraseChildAt(idx);

        page->m_Count = 0;
        delete page;
    }

    /**
     * @brief Fusiona una hoja con su hermana derecha.
     * @param page Hoja que absorbe el contenido.
     * @param right Hoja que desaparece.
     * @param parent Padre común.
     * @param idx Índice de @p page dentro del padre.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void mergeLeafRightUnlocked(PagePtr page, PagePtr right,
                                PagePtr parent, int idx) {
        for (int i = 0; i < right->m_Count; ++i)
            page->appendLeaf(right->m_Keys[i], right->m_Records[i]);

        page->m_Next = right->m_Next;
        if (right->m_Next)
            right->m_Next->m_Prev = page;
        else
            m_leafTail = page;

        parent->eraseKeyAt(idx);
        parent->eraseChildAt(idx + 1);

        right->m_Count = 0;
        delete right;
    }

    /**
     * @brief Fusiona un nodo interno con su hermano izquierdo.
     * @param page Nodo que desaparece.
     * @param left Nodo que absorbe el contenido.
     * @param parent Padre común.
     * @param idx Índice de @p page dentro del padre.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void mergeInternalLeftUnlocked(PagePtr page, PagePtr left,
                                   PagePtr parent, int idx) {
        int childKeys = page->m_Count;
        value_type separator = parent->m_Keys[idx - 1];

        left->insertKeyAt(left->m_Count, separator);

        for (int i = 0; i <= childKeys; ++i) {
            PagePtr moved = page->m_Children[i];
            left->m_Children[left->m_Count + i] = moved;
            if (moved) moved->m_Parent = left;
            page->m_Children[i] = nullptr;
        }
        for (int i = 0; i < childKeys; ++i)
            left->m_Keys[left->m_Count++] = page->m_Keys[i];

        page->m_Count = 0;
        delete page;

        parent->eraseKeyAt(idx - 1);
        parent->eraseChildAt(idx);
    }

    /**
     * @brief Fusiona un nodo interno con su hermano derecho.
     * @param page Nodo que absorbe el contenido.
     * @param right Nodo que desaparece.
     * @param parent Padre común.
     * @param idx Índice de @p page dentro del padre.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void mergeInternalRightUnlocked(PagePtr page, PagePtr right,
                                    PagePtr parent, int idx) {
        int rightKeys = right->m_Count;
        value_type separator = parent->m_Keys[idx];

        page->insertKeyAt(page->m_Count, separator);

        for (int i = 0; i <= rightKeys; ++i) {
            PagePtr moved = right->m_Children[i];
            page->m_Children[page->m_Count + i] = moved;
            if (moved) moved->m_Parent = page;
            right->m_Children[i] = nullptr;
        }
        for (int i = 0; i < rightKeys; ++i)
            page->m_Keys[page->m_Count++] = right->m_Keys[i];

        right->m_Count = 0;
        delete right;

        parent->eraseKeyAt(idx);
        parent->eraseChildAt(idx + 1);
    }

    /**
     * @brief Repara una página con underflow mediante préstamo o fusión.
     *
     * El rebalanceo puede ascender hasta la raíz. Devuelve una página que
     * sigue en el árbol y desde la cual se pueden refrescar los separadores.
     *
     * @param page Página que quedó por debajo de su mínimo.
     * @return Página superviviente para actualizar separadores.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    PagePtr fixUnderflowUnlocked(PagePtr page) {
        if (!page) return nullptr;

        PagePtr parent = page->m_Parent;
        if (!parent || page->m_Count >= page->m_MinKeys)
            return page;

        int idx = parent->indexOfChild(page);
        PagePtr left  = (idx > 0) ? parent->m_Children[idx - 1] : nullptr;
        PagePtr right = (idx < parent->m_Count)
                            ? parent->m_Children[idx + 1]
                            : nullptr;

        if (page->m_Leaf) {
            if (left && left->m_Count > left->m_MinKeys) {
                borrowLeafLeftUnlocked(page, left, parent, idx);
                return page;
            }
            if (right && right->m_Count > right->m_MinKeys) {
                borrowLeafRightUnlocked(page, right, parent, idx);
                return page;
            }
            if (left) {
                mergeLeafLeftUnlocked(page, left, parent, idx);
                // El padre puede quedar con underflow y sus separadores se
                // usan durante el prestamo/fusion; deben estar al dia antes
                // de continuar hacia arriba.
                refreshSeparatorsUnlocked(left);
                return fixUnderflowUnlocked(parent);
            }
            if (right) {
                mergeLeafRightUnlocked(page, right, parent, idx);
                refreshSeparatorsUnlocked(page);
                return fixUnderflowUnlocked(parent);
            }
        } else {
            if (left && left->m_Count > left->m_MinKeys) {
                borrowInternalLeftUnlocked(page, left, parent, idx);
                return page;
            }
            if (right && right->m_Count > right->m_MinKeys) {
                borrowInternalRightUnlocked(page, right, parent, idx);
                return page;
            }
            if (left) {
                mergeInternalLeftUnlocked(page, left, parent, idx);
                refreshSeparatorsUnlocked(left);
                return fixUnderflowUnlocked(parent);
            }
            if (right) {
                mergeInternalRightUnlocked(page, right, parent, idx);
                refreshSeparatorsUnlocked(page);
                return fixUnderflowUnlocked(parent);
            }
        }

        return page;
    }

    /**
     * @brief Reduce la altura cuando la raíz queda sin claves.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void collapseRootUnlocked() {
        while (m_root && !m_root->m_Leaf && m_root->m_Count == 0) {
            PagePtr oldRoot = m_root;
            PagePtr child   = oldRoot->m_Children[0];
            oldRoot->m_Children[0] = nullptr;
            delete oldRoot;

            m_root = child;
            if (m_root) m_root->m_Parent = nullptr;
            if (m_height > 0) --m_height;
        }

        if (m_root && m_root->m_Leaf && m_root->m_Count == 0) {
            delete m_root;
            m_root     = nullptr;
            m_leafHead = nullptr;
            m_leafTail = nullptr;
            m_height   = 0;
        }
        if (!m_root) {
            m_leafHead = nullptr;
            m_leafTail = nullptr;
            m_height   = 0;
        }
    }

    /**
     * @brief Elimina todo el árbol sin tomar el mutex.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void clearUnlocked() {
        delete m_root;
        m_root     = nullptr;
        m_leafHead = nullptr;
        m_leafTail = nullptr;
        m_numKeys  = 0;
        m_height   = 0;
    }

    /**
     * @brief Reconstruye el árbol a partir de sus elementos actuales.
     *
     * Se usa después de ApplyFunction para reparar separadores y estructura
     * cuando los valores se modificaron en sitio.
     *
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void rebuildUnlocked() {
        std::vector<std::pair<value_type, Ref>> elements;
        elements.reserve(m_numKeys);

        for (auto iter = begin(); iter != end(); ++iter)
            elements.emplace_back(iter->getValue(), iter->getRef());

        clearUnlocked();
        for (auto& element : elements)
            insertUnlocked(element.first, element.second);
    }

    /**
     * @brief Clona recursivamente una página y su subárbol.
     * @param source Página de origen.
     * @param parent Padre del clon.
     * @return Raíz del subárbol clonado.
     * @note Debe llamarse con los mutex de ambos árboles bloqueados.
     */
    PagePtr clonePageUnlocked(PagePtr source, PagePtr parent) {
        PagePtr copy = new Page(m_order, m_unique, source->m_Leaf);
        copy->m_Count  = source->m_Count;
        copy->m_Parent = parent;

        for (int i = 0; i < source->m_Count; ++i)
            copy->m_Keys[i] = source->m_Keys[i];

        if (source->m_Leaf) {
            for (int i = 0; i < source->m_Count; ++i)
                copy->m_Records[i] = source->m_Records[i];
        } else {
            for (int i = 0; i <= source->m_Count; ++i)
                copy->m_Children[i] =
                    clonePageUnlocked(source->m_Children[i], copy);
        }
        return copy;
    }

    /**
     * @brief Enlaza en orden las hojas de un subárbol clonado.
     * @param page Raíz del subárbol.
     * @param previous Última hoja enlazada antes de @p page.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void linkLeavesUnlocked(PagePtr page, PagePtr& previous) {
        if (!page) return;
        if (page->m_Leaf) {
            page->m_Prev = previous;
            if (previous)
                previous->m_Next = page;
            else
                m_leafHead = page;
            previous   = page;
            m_leafTail = page;
        } else {
            for (int i = 0; i <= page->m_Count; ++i)
                linkLeavesUnlocked(page->m_Children[i], previous);
        }
    }

    /**
     * @brief Inserta una clave sin tomar el mutex.
     * @param key Clave que se inserta.
     * @param ref Referencia asociada.
     * @return `false` si la clave ya existía y el árbol es único.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    bool insertUnlocked(const value_type& key, Ref ref) {
        if (!m_root) {
            m_root     = new Page(m_order, m_unique, true);
            m_leafHead = m_root;
            m_leafTail = m_root;
            m_height   = 1;
        }

        PagePtr leaf = m_root->findLeafForInsert(key);
        if (!leaf) leaf = m_leafTail;

        int pos = leaf->lowerBound(key);

        if (m_unique && pos < leaf->m_Count &&
            leaf->equivalent(leaf->m_Keys[pos], key))
            return false;

        leaf->insertLeafAt(pos, key, ref);
        ++m_numKeys;

        if (leaf->m_Count > leaf->m_MaxKeys) {
            PagePtr right = nullptr;
            value_type separator;
            splitLeafUnlocked(leaf, right, separator);
            propagateUnlocked(leaf, right, separator);
        }

        refreshSeparatorsUnlocked(leaf);
        return true;
    }

    /**
     * @brief Elimina una clave sin tomar el mutex.
     * @param key Clave que se elimina.
     * @param removed Si no es nulo, recibe una copia del nodo eliminado.
     * @return `true` si la clave existía y fue eliminada.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    bool removeUnlocked(const value_type& key, Node* removed = nullptr) {
        if (!m_root) return false;

        PagePtr leaf = m_root->findLeafForKey(key);
        if (!leaf) return false;

        int pos = leaf->lowerBound(key);
        if (pos >= leaf->m_Count ||
            !leaf->equivalent(leaf->m_Keys[pos], key))
            return false;

        Node copy = leaf->m_Records[pos];
        leaf->eraseLeafAt(pos);
        --m_numKeys;

        PagePtr survivor = leaf;
        if (leaf->m_Count < leaf->m_MinKeys)
            survivor = fixUnderflowUnlocked(leaf);

        refreshSeparatorsUnlocked(survivor);
        collapseRootUnlocked();

        if (removed) *removed = copy;
        return true;
    }

public:
    /**
     * @brief Construye un B+ Tree vacío.
     * @param order Máximo de claves por página; se normaliza a >= 2.
     * @param unique `true` para rechazar claves duplicadas.
     */
    explicit BaseBPlusTree(int order = DEFAULT_BPLUS_TREE_ORDER,
                           bool unique = true)
        : m_order(std::max(2, order)), m_unique(unique) {}

    /**
     * @brief Construye una copia profunda de otro B+ Tree.
     * @param another Árbol que se desea copiar.
     */
    BaseBPlusTree(const BaseBPlusTree& another)
        : ContainerCore<Traits>(), Parent(),
          m_order(another.m_order), m_unique(another.m_unique) {
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        m_root = another.m_root
                     ? clonePageUnlocked(another.m_root, nullptr)
                     : nullptr;
        PagePtr previous = nullptr;
        linkLeavesUnlocked(m_root, previous);
        m_numKeys = another.m_numKeys;
        m_height  = another.m_height;
    }

    /**
     * @brief Transfiere el contenido de otro B+ Tree.
     * @param another Árbol de origen; queda vacío tras la operación.
     */
    BaseBPlusTree(BaseBPlusTree&& another) noexcept
        : ContainerCore<Traits>(), Parent(),
          m_order(another.m_order), m_unique(another.m_unique) {
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        m_root     = std::exchange(another.m_root, nullptr);
        m_leafHead = std::exchange(another.m_leafHead, nullptr);
        m_leafTail = std::exchange(another.m_leafTail, nullptr);
        m_numKeys  = std::exchange(another.m_numKeys, 0);
        m_height   = std::exchange(another.m_height, 0);
    }

    /**
     * @brief Asigna una copia profunda de otro B+ Tree.
     * @param another Árbol de origen.
     * @return Referencia a este árbol.
     */
    BaseBPlusTree& operator=(const BaseBPlusTree& another) {
        if (this == &another) return *this;
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        clearUnlocked();
        m_order  = another.m_order;
        m_unique = another.m_unique;
        m_root   = another.m_root
                       ? clonePageUnlocked(another.m_root, nullptr)
                       : nullptr;
        PagePtr previous = nullptr;
        linkLeavesUnlocked(m_root, previous);
        m_numKeys = another.m_numKeys;
        m_height  = another.m_height;
        return *this;
    }

    /**
     * @brief Transfiere el contenido de otro B+ Tree a este.
     * @param another Árbol de origen; queda vacío tras la operación.
     * @return Referencia a este árbol.
     */
    BaseBPlusTree& operator=(BaseBPlusTree&& another) noexcept {
        if (this == &another) return *this;
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        clearUnlocked();
        m_order    = another.m_order;
        m_unique   = another.m_unique;
        m_root     = std::exchange(another.m_root, nullptr);
        m_leafHead = std::exchange(another.m_leafHead, nullptr);
        m_leafTail = std::exchange(another.m_leafTail, nullptr);
        m_numKeys  = std::exchange(another.m_numKeys, 0);
        m_height   = std::exchange(another.m_height, 0);
        return *this;
    }

    /**
     * @brief Libera todas las páginas del árbol.
     */
    virtual ~BaseBPlusTree() { clear(); }

    /**
     * @brief Elimina todas las claves y deja el árbol vacío.
     */
    void clear() override {
        std::lock_guard lock(this->m_mutex);
        clearUnlocked();
    }

    /**
     * @brief Inserta una clave mediante la interfaz de ContainerCore.
     * @param value Clave que se inserta.
     * @param ref Referencia asociada.
     */
    void push_back(const value_type& value, Ref ref) override {
        insert(value, ref);
    }

    /**
     * @brief Comprueba si el árbol está vacío.
     * @return `true` si no contiene claves.
     */
    bool empty() const override {
        std::lock_guard lock(this->m_mutex);
        return m_numKeys == 0;
    }

    /**
     * @brief Inserta una clave con su referencia.
     * @param value Clave que se inserta.
     * @param ref Referencia asociada.
     * @return `false` si la clave ya existía y el árbol es único.
     */
    bool insert(const value_type& value, Ref ref = Ref{}) {
        std::lock_guard lock(this->m_mutex);
        return insertUnlocked(value, ref);
    }

    /**
     * @brief Alias de compatibilidad de insert().
     * @param key Clave que se inserta.
     * @param ref Referencia asociada.
     * @return `false` si la clave ya existía y el árbol es único.
     */
    bool Insert(const value_type& key, Ref ref) {
        return insert(key, ref);
    }

    /**
     * @brief Elimina una clave y devuelve una copia del nodo eliminado.
     * @param value Clave que se elimina.
     * @return Copia del nodo eliminado; si no existía, un nodo por defecto.
     */
    Node remove(const value_type& value) {
        std::lock_guard lock(this->m_mutex);
        Node removed;
        removeUnlocked(value, &removed);
        return removed;
    }

    /**
     * @brief Elimina una clave usando la firma de compatibilidad.
     * @param value Clave que se elimina.
     * @param ref Referencia no utilizada; se conserva por compatibilidad.
     * @return `true` si la clave existía y fue eliminada.
     */
    bool remove(const value_type& value, Ref ref) {
        (void)ref;
        std::lock_guard lock(this->m_mutex);
        return removeUnlocked(value);
    }

    /**
     * @brief Alias de compatibilidad de remove().
     * @param key Clave que se elimina.
     * @param ref Referencia no utilizada.
     * @return `true` si la clave existía y fue eliminada.
     */
    bool Remove(const value_type& key, Ref ref = Ref{}) {
        return remove(key, ref);
    }

    /**
     * @brief Elimina una clave sin devolver el nodo.
     * @param value Clave que se elimina.
     * @return `true` si la clave existía y fue eliminada.
     */
    bool erase(const value_type& value) {
        std::lock_guard lock(this->m_mutex);
        return removeUnlocked(value);
    }

    /**
     * @brief Busca una clave y devuelve el puntero a su nodo.
     * @param value Clave que se busca.
     * @return Puntero al nodo, o `nullptr` si no existe.
     * @warning El puntero queda invalidado por inserciones o eliminaciones.
     */
    Node* findNodePtr(const value_type& value) {
        std::lock_guard lock(this->m_mutex);
        return m_root ? m_root->findRecord(value) : nullptr;
    }

    /**
     * @brief Comprueba si una clave está almacenada.
     * @param value Clave que se busca.
     * @return `true` si la clave existe.
     */
    bool contains(const value_type& value) {
        return findNodePtr(value) != nullptr;
    }

    /**
     * @brief Devuelve una referencia al nodo de una clave.
     * @param value Clave que se busca.
     * @return Referencia al nodo encontrado.
     * @throws std::out_of_range Si la clave no existe.
     */
    Node& search(const value_type& value) {
        Node* found = findNodePtr(value);
        if (!found)
            throw std::out_of_range("BPlusTree::search: clave no encontrada");
        return *found;
    }

    /**
     * @brief Busca una clave y devuelve su referencia.
     *
     * Cada búsqueda exitosa incrementa el contador de usos del nodo.
     *
     * @param value Clave que se busca.
     * @return Referencia asociada; si la clave no existe, `-1` para tipos
     *         integrales o un valor construido por defecto en otro caso.
     */
    Ref Search(const value_type& value) {
        std::lock_guard lock(this->m_mutex);
        Node* found = m_root ? m_root->findRecord(value) : nullptr;
        if (found) {
            ++found->useCounter();
            return found->getRef();
        }
        if constexpr (std::is_integral_v<Ref>)
            return static_cast<Ref>(-1);
        else
            return Ref{};
    }

    /**
     * @brief Busca una clave y escribe su referencia en un parámetro.
     * @param value Clave que se busca.
     * @param ref Recibe la referencia asociada si la clave existe.
     * @return `true` si la clave fue encontrada.
     */
    bool Search(const value_type& value, Ref& ref) {
        std::lock_guard lock(this->m_mutex);
        if (!m_root) return false;
        Node* found = m_root->findRecord(value, &ref);
        if (!found) return false;
        ++found->useCounter();
        return true;
    }

    /**
     * @brief Devuelve la cantidad de claves almacenadas.
     * @return Número total de claves.
     */
    TS size() const {
        std::lock_guard lock(this->m_mutex);
        return m_numKeys;
    }

    /**
     * @brief Devuelve la altura del árbol.
     * @return Número de niveles; 0 si está vacío.
     */
    int height() const {
        std::lock_guard lock(this->m_mutex);
        return m_height;
    }

    /**
     * @brief Devuelve el orden máximo del árbol.
     * @return Máximo de claves por página.
     */
    int order() const {
        std::lock_guard lock(this->m_mutex);
        return m_order;
    }

    /// Alias de compatibilidad de order().
    long GetOrder() const { return order(); }

    /**
     * @brief Indica si el árbol rechaza claves duplicadas.
     * @return `true` si las claves son únicas.
     */
    bool unique() const {
        std::lock_guard lock(this->m_mutex);
        return m_unique;
    }

    /**
     * @brief Devuelve un iterador a la primera clave en orden ascendente.
     * @return Iterador sobre la primera hoja y su primer elemento.
     */
    ForwardIterator begin() const { return ForwardIterator(m_leafHead); }

    /**
     * @brief Devuelve el iterador final del recorrido ascendente.
     * @return Iterador pasado el último elemento.
     */
    ForwardIterator end()   const { return ForwardIterator(); }

    /**
     * @brief Devuelve un iterador a la última clave en orden descendente.
     * @return Iterador sobre la última hoja y su último elemento.
     */
    BackwardIterator rbegin() const { return BackwardIterator(m_leafTail); }

    /**
     * @brief Devuelve el iterador final del recorrido descendente.
     * @return Iterador pasado el último elemento en sentido inverso.
     */
    BackwardIterator rend()   const { return BackwardIterator(); }

    /**
     * @brief Imprime la estructura del árbol por niveles.
     *
     * Muestra las hojas enlazadas y las claves separadoras de los nodos
     * internos.
     *
     * @param os Flujo de salida.
     */
    void Print(std::ostream& os) const {
        std::lock_guard lock(this->m_mutex);
        os << "BPlusTree (order = " << m_order
           << ", unique = " << (m_unique ? "true" : "false")
           << ", size = " << m_numKeys
           << ", height = " << m_height << ")\n";
        if (m_root) m_root->printStructure(os);
    }

    /**
     * @brief Aplica una función a todos los nodos y reconstruye el árbol.
     *
     * La reconstrucción es necesaria porque la función puede modificar las
     * claves en sitio y dejar obsoletos los separadores.
     *
     * @tparam Func Tipo de la función aplicada.
     * @tparam Args Tipos de los argumentos adicionales.
     * @param func Función que recibe cada nodo.
     * @param args Argumentos adicionales reenviados a @p func.
     */
    template <typename Func, typename... Args>
    void ApplyFunction(Func func, Args&&... args) {
        std::lock_guard lock(this->m_mutex);
        Parent::ApplyFunction(func, std::forward<Args>(args)...);
        rebuildUnlocked();
    }

    /**
     * @brief Declara el acceso amistoso de print_bplus_tree().
     * @tparam Traits2 Traits del árbol que se imprime.
     * @tparam Mixins2 Mixins del árbol que se imprime.
     */
    template <typename Traits2, template <typename> typename... Mixins2>
    friend void print_bplus_tree(
        const BaseBPlusTree<Traits2, Mixins2...>& tree);

    /**
     * @brief Serializa el árbol en texto.
     *
     * Guarda el orden, la política de unicidad y las claves con sus
     * referencias en orden ascendente.
     *
     * @param os Flujo de salida.
     * @param tree Árbol que se serializa.
     * @return El flujo de salida actualizado.
     */
    friend std::ostream& operator<<(std::ostream& os, const MySelf& tree) {
        std::lock_guard lock(tree.m_mutex);
        os << "BPlusTree " << tree.m_order << " "
           << (tree.m_unique ? 1 : 0) << " " << tree.m_numKeys << "\n";
        for (auto iter = tree.begin(); iter != tree.end(); ++iter)
            os << "E " << iter->getValue() << " " << iter->getRef() << "\n";
        return os;
    }

    /**
     * @brief Carga un B+ Tree serializado en texto.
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
        int order = DEFAULT_BPLUS_TREE_ORDER;
        TB uniqueFlag = true;
        TS count = 0;
        if (!(is >> tag >> order >> uniqueFlag >> count) ||
            tag != "BPlusTree") {
            is.setstate(std::ios::failbit);
            return is;
        }

        tree.m_order  = std::max(2, order);
        tree.m_unique = uniqueFlag;

        for (TS i = 0; i < count; ++i) {
            TC kind;
            value_type value;
            Ref ref;
            if (!(is >> kind >> value >> ref) ||
                (kind != 'E' && kind != 'e')) {
                is.setstate(std::ios::failbit);
                return is;
            }
            tree.insertUnlocked(value, ref);
        }
        return is;
    }
};

/**
 * @brief Imprime un B+ Tree en la salida estándar.
 * @tparam Traits Traits del árbol.
 * @tparam Mixins Mixins del árbol.
 * @param tree Árbol que se imprime.
 * @see BaseBPlusTree::Print
 */
template <typename Traits, template <typename> typename... Mixins>
void print_bplus_tree(const BaseBPlusTree<Traits, Mixins...>& tree) {
    std::lock_guard lock(tree.m_mutex);
    std::cout << "BPlusTree (order = " << tree.m_order
              << ", unique = " << (tree.m_unique ? "true" : "false")
              << ", size = " << tree.m_numKeys
              << ", height = " << tree.m_height << ")\n";
    if (!tree.m_root) {
        std::cout << "El arbol esta vacio.\n";
        return;
    }
    tree.m_root->printStructure(std::cout);
}

#endif // __BPLUS_TREE_H__
