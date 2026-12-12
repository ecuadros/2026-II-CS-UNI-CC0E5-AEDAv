/**
 * @file b_tree.h
 * @brief B Tree genérico con claves y referencias en todos los nodos.
 *
 * Implementa un árbol B clásico: cada página mantiene claves ordenadas y, si
 * no es hoja, un hijo adicional por cada intervalo. A diferencia de un B+ Tree,
 * los registros se almacenan tanto en páginas internas como en hojas.
 *
 * La inserción divide páginas llenas y promueve la clave mediana; la
 * eliminación presta claves de un hermano o fusiona páginas. El recorrido es
 * in-order y usa los punteros al padre, sin estructuras auxiliares. El
 * contenedor incluye persistencia en texto, copia/movimiento seguro y
 * protección mediante un mutex recursivo.
 *
 * @see BaseBTree, CBTreePage, BTreeIterator
 */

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

/**
 * @def DEFAULT_BTREE_ORDER
 * @brief Cantidad máxima de claves por página usada por defecto.
 */
#ifndef DEFAULT_BTREE_ORDER
#define DEFAULT_BTREE_ORDER 3
#endif

template <typename Traits, template <typename> typename... Mixins>
class BaseBTree;

/**
 * @brief B Tree con los mixins estándar del proyecto.
 *
 * La persistencia guarda el orden, la política de unicidad y los elementos en
 * orden in-order; al leer se reconstruye el árbol con la misma configuración.
 *
 * @tparam Traits Política de comparación y tipos asociados.
 */
template <typename Traits>
using BTree = BaseBTree<Traits, Callable, Applicable, Searchable,
                        ReverseCallable, Printable, Readable>;

/**
 * @brief Implementación base de un B Tree clásico.
 *
 * Mantiene una página raíz, la cantidad total de claves y la altura. El orden
 * se interpreta como el máximo de claves por página; el mínimo de una página
 * no raíz es la mitad entera de ese máximo. Los registros se almacenan tanto
 * en páginas internas como en hojas, y los nodos internos con `k` claves
 * tienen `k+1` hijos.
 *
 * Las operaciones de búsqueda, inserción, eliminación y persistencia toman el
 * mutex heredado, por lo que son seguras entre hilos. Las funciones
 * `...Unlocked` requieren que el llamador ya tenga bloqueado el mutex del
 * árbol. Los iteradores no toman el mutex y quedan invalidados por
 * modificaciones.
 *
 * @tparam Traits Política que define el nodo, la página, los iteradores y el
 *         comparador de claves.
 * @tparam Mixins Mixins adicionales heredados de GeneralContainer.
 * @see CBTreePage, BTreeIterator
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseBTree : public GeneralContainer<Traits, Mixins...> {
public:
    using MySelf            = BaseBTree; ///< Tipo de esta clase.
    using Parent            = GeneralContainer<Traits, Mixins...>; ///< Clase base.
    using typename Parent::value_type;   ///< Tipo de la clave.
    using typename Parent::Ref;          ///< Tipo de la referencia asociada.
    using typename Parent::Node;         ///< Tipo del nodo almacenado.
    using NodePtr           = Node*;     ///< Puntero a un nodo.
    using Page              = typename Traits::Page; ///< Tipo de página.
    using PagePtr           = Page*;     ///< Puntero a una página.
    using ForwardIterator   = typename Traits::ForwardIterator; ///< Iterador ascendente.
    using BackwardIterator  = typename Traits::BackwardIterator; ///< Iterador descendente.
    using Compare           = typename Traits::Compare; ///< Comparador de claves.

protected:
    using Parent::m_mutex; ///< Mutex recursivo que protege la estructura.

    PagePtr m_root    = nullptr; ///< Página raíz; `nullptr` si está vacío.
    TX      m_order;             ///< Máximo de claves por página.
    bool    m_unique;            ///< `true` si se rechazan claves duplicadas.
    TS      m_numKeys = 0;       ///< Cantidad total de claves almacenadas.
    size_t  m_height  = 0;       ///< Número de niveles; 0 si está vacío.

    /**
     * @brief Inserta una clave sin tomar el mutex.
     *
     * Si la raíz se desborda, crea una nueva raíz y divide la antigua. La
     * clave mediana de la división se promueve a la nueva raíz.
     *
     * @param key Clave que se inserta.
     * @param ref Referencia asociada a la clave.
     * @return `false` si la clave ya existía y el árbol es único.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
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

    /**
     * @brief Elimina una clave sin tomar el mutex.
     *
     * Copia el nodo encontrado antes de eliminarlo, repara la posible falta de
     * claves y colapsa la raíz si queda sin claves.
     *
     * @param key Clave que se elimina.
     * @param removed Si no es nulo, recibe una copia del nodo eliminado.
     * @return `true` si la clave existía y fue eliminada.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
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

    /**
     * @brief Reduce la altura cuando la raíz queda sin claves.
     *
     * Si la raíz es interna y no tiene claves, desciende a su único hijo. Si
     * la raíz es una hoja vacía, la libera y deja el árbol vacío.
     *
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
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

    /**
     * @brief Libera todas las páginas sin tomar el mutex.
     * @note Debe llamarse con el mutex del árbol bloqueado.
     */
    void clearUnlocked() {
        delete m_root;
        m_root    = nullptr;
        m_numKeys = 0;
        m_height  = 0;
    }

    /**
     * @brief Reconstruye el árbol a partir de sus elementos actuales.
     *
     * `ApplyFunction` puede cambiar las claves y romper el orden del árbol;
     * por eso se recolectan los elementos en orden in-order, se vacía la
     * estructura y se reinsertan con la misma referencia.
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

public:
    /**
     * @brief Construye un B Tree vacío.
     * @param order Máximo de claves por página; se normaliza a >= 2.
     * @param unique `true` para rechazar claves duplicadas.
     */
    explicit BaseBTree(int order = DEFAULT_BTREE_ORDER, bool unique = true)
        : m_order(std::max(2, order)), m_unique(unique) {}

    /**
     * @brief Construye una copia profunda de otro B Tree.
     * @param another Árbol que se desea copiar.
     */
    BaseBTree(const BaseBTree& another)
        : ContainerCore<Traits>(), Parent(),
          m_order(another.m_order), m_unique(another.m_unique) {
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        m_root    = another.m_root ? another.m_root->clone(nullptr) : nullptr;
        m_numKeys = another.m_numKeys;
        m_height  = another.m_height;
    }

    /**
     * @brief Transfiere el contenido de otro B Tree.
     * @param another Árbol de origen; queda vacío tras la operación.
     */
    BaseBTree(BaseBTree&& another) noexcept
        : ContainerCore<Traits>(), Parent(),
          m_order(another.m_order), m_unique(another.m_unique) {
        std::scoped_lock lock(this->m_mutex, another.m_mutex);
        m_root    = std::exchange(another.m_root, nullptr);
        m_numKeys = std::exchange(another.m_numKeys, 0);
        m_height  = std::exchange(another.m_height, 0);
    }

    /**
     * @brief Asigna una copia profunda de otro B Tree.
     * @param another Árbol de origen.
     * @return Referencia a este árbol.
     */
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

    /**
     * @brief Transfiere el contenido de otro B Tree a este.
     * @param another Árbol de origen; queda vacío tras la operación.
     * @return Referencia a este árbol.
     */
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

    /**
     * @brief Libera todas las páginas del árbol.
     */
    virtual ~BaseBTree() { clear(); }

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
        return m_root ? m_root->findNode(value) : nullptr;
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
            throw std::out_of_range("BTree::search: clave no encontrada");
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

    /**
     * @brief Busca una clave y escribe su referencia en un parámetro.
     * @param value Clave que se busca.
     * @param ref Recibe la referencia asociada si la clave existe.
     * @return `true` si la clave fue encontrada.
     */
    bool Search(const value_type& value, Ref& ref) {
        std::lock_guard lock(this->m_mutex);
        return m_root ? m_root->Search(value, ref) : false;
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
     * @return Iterador al elemento mínimo del árbol.
     */
    ForwardIterator begin() const override { return ForwardIterator(m_root); }

    /**
     * @brief Devuelve el iterador final del recorrido ascendente.
     * @return Iterador pasado el último elemento.
     */
    ForwardIterator end()   const override { return ForwardIterator(); }

    /**
     * @brief Devuelve un iterador a la última clave en orden descendente.
     * @return Iterador al elemento máximo del árbol.
     */
    BackwardIterator rbegin() const { return BackwardIterator(m_root); }

    /**
     * @brief Devuelve el iterador final del recorrido descendente.
     * @return Iterador pasado el último elemento en sentido inverso.
     */
    BackwardIterator rend()   const { return BackwardIterator(); }

    /**
     * @brief Imprime la estructura del árbol por niveles.
     *
     * Muestra el orden, la política de unicidad, el tamaño y la altura, y
     * luego las páginas con sus claves y referencias.
     *
     * @param os Flujo de salida.
     */
    void Print(std::ostream& os) const {
        std::lock_guard lock(this->m_mutex);
        os << "BTree (order = " << m_order
           << ", unique = " << (m_unique ? "true" : "false")
           << ", size = " << m_numKeys
           << ", height = " << m_height << ")\n";
        if (m_root) m_root->printStructure(os);
    }

    /**
     * @brief Aplica una función a todos los nodos y reconstruye el árbol.
     *
     * La reconstrucción es necesaria porque la función puede modificar las
     * claves en sitio y romper el invariante de orden.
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
     * @brief Declara el acceso amistoso de print_btree().
     * @tparam Traits2 Traits del árbol que se imprime.
     * @tparam Mixins2 Mixins del árbol que se imprime.
     */
    template <typename Traits2, template <typename> typename... Mixins2>
    friend void print_btree(const BaseBTree<Traits2, Mixins2...>& tree);

    /**
     * @brief Serializa el árbol en texto.
     *
     * Guarda el orden, la política de unicidad y las claves con sus
     * referencias en orden in-order.
     *
     * @param os Flujo de salida.
     * @param tree Árbol que se serializa.
     * @return El flujo de salida actualizado.
     */
    friend std::ostream& operator<<(std::ostream& os, const MySelf& tree) {
        std::lock_guard lock(tree.m_mutex);
        os << "BTree " << tree.m_order << " " << (tree.m_unique ? 1 : 0)
           << " " << tree.m_numKeys << "\n";
        for (auto iter = tree.begin(); iter != tree.end(); ++iter)
            os << "E " << iter->getValue() << " " << iter->getRef() << "\n";
        return os;
    }

    /**
     * @brief Carga un B Tree serializado en texto.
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

/**
 * @brief Imprime un B Tree en la salida estándar.
 * @tparam Traits Traits del árbol.
 * @tparam Mixins Mixins del árbol.
 * @param tree Árbol que se imprime.
 * @see BaseBTree::Print
 */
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
