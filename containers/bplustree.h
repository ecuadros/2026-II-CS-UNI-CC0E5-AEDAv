/**
 * @file bplustree.h
 * @ingroup containers
 * @brief Implementacion de Arbol B+ (`BaseBPlusTree` / `BPlusTree`) con hijos `unique_ptr`, recursion y hojas doblemente enlazadas.
 */

#ifndef __BPLUSTREE_H__
#define __BPLUSTREE_H__

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "GeneralContainer.h"
#include "GeneralIterator.h"
#include "GeneralNode.h"
#include "mixins.h"
#include "../utilities/tree_printer.h"

template <typename T, size_t PageCap>
struct BPlusPageBase;

template <typename T, size_t PageCap>
struct BPlusInternalPage;

template <typename T, size_t PageCap>
struct BPlusLeafPage;

/**
 * @struct BPlusPageDeleter
 * @brief Liberador polimorfico sin vtable que despacha `delete` segun `m_isLeaf`.
 *
 * @tparam T Tipo de clave almacenada.
 * @tparam PageCap Capacidad fisica de claves por pagina.
 */
template <typename T, size_t PageCap>
struct BPlusPageDeleter {
    /** @brief Destruye una pagina haciendo downcast al tipo derivado real. */
    void operator()(BPlusPageBase<T, PageCap>* page) const noexcept;
};

/**
 * @struct BPlusPageBase
 * @brief Cabecera comun compacta para paginas internas y hojas de un Arbol B+.
 *
 * @tparam T Tipo de clave almacenada.
 * @tparam PageCap Capacidad fisica de claves por pagina (incluyendo ranura de desbordamiento).
 */
template <typename T, size_t PageCap>
struct BPlusPageBase {
    using BasePtr   = BPlusPageBase*;
    using PageOwner = std::unique_ptr<BPlusPageBase, BPlusPageDeleter<T, PageCap>>;

    bool   m_isLeaf = false;
    size_t m_count  = 0;

    /** @brief Inicializa la cabecera indicando si es hoja (`true`) o interna (`false`). */
    explicit BPlusPageBase(bool isLeaf = false) noexcept : m_isLeaf(isLeaf) {}
};

/**
 * @struct BPlusInternalPage
 * @brief Pagina interna de Arbol B+ que almacena unicamente claves guia e hijos propietarios (`unique_ptr`).
 *
 * @tparam T Tipo de clave separadora.
 * @tparam PageCap Capacidad fisica de claves por pagina.
 */
template <typename T, size_t PageCap>
struct BPlusInternalPage : public BPlusPageBase<T, PageCap> {
    using Base      = BPlusPageBase<T, PageCap>;
    using PageOwner = typename Base::PageOwner;

    std::array<T, PageCap>             m_keys{};
    std::array<PageOwner, PageCap + 1> m_children{};

    /** @brief Inicializa una pagina interna vacia sin registros `GeneralNode<T>`. */
    BPlusInternalPage() noexcept : Base(false) {}

    /**
     * @brief Inserta una clave guia y la propiedad de su hijo derecho en `idx`.
     * @param idx Posicion destino en `m_keys`.
     * @param key Clave separadora a insertar.
     * @param rightChild Subarbol derecho propietario.
     */
    void insertAt(size_t idx, T key, PageOwner rightChild) {
        for (size_t i = this->m_count; i > idx; --i) {
            m_keys[i] = std::move(m_keys[i - 1]);
        }
        m_keys[idx] = std::move(key);
        for (size_t i = this->m_count + 1; i > idx + 1; --i) {
            m_children[i] = std::move(m_children[i - 1]);
        }
        m_children[idx + 1] = std::move(rightChild);
        ++this->m_count;
    }

    /**
     * @brief Inserta una clave guia y la propiedad de su hijo izquierdo al inicio de la pagina.
     * @param key Clave separadora en posicion `0`.
     * @param leftChild Nuevo puntero propietario `m_children[0]`.
     */
    void insertFront(T key, PageOwner leftChild) {
        for (size_t i = this->m_count; i > 0; --i) {
            m_keys[i] = std::move(m_keys[i - 1]);
        }
        m_keys[0] = std::move(key);
        for (size_t i = this->m_count + 1; i > 0; --i) {
            m_children[i] = std::move(m_children[i - 1]);
        }
        m_children[0] = std::move(leftChild);
        ++this->m_count;
    }

    /**
     * @brief Elimina una clave separadora y su hijo asociado liberando este ultimo automaticamente.
     * @param keyIdx Indice de clave a eliminar.
     * @param childIdx Indice de hijo a retirar.
     */
    void removeAt(size_t keyIdx, size_t childIdx) {
        for (size_t i = keyIdx; i + 1 < this->m_count; ++i) {
            m_keys[i] = std::move(m_keys[i + 1]);
        }
        m_keys[this->m_count - 1] = T{};
        for (size_t i = childIdx; i < this->m_count; ++i) {
            m_children[i] = std::move(m_children[i + 1]);
        }
        m_children[this->m_count].reset();
        --this->m_count;
    }
};

/**
 * @struct BPlusLeafPage
 * @brief Pagina hoja de Arbol B+ que almacena entradas `GeneralNode<T>` y enlaces dobles secuenciales.
 *
 * @tparam T Tipo de clave almacenada.
 * @tparam PageCap Capacidad fisica de entradas por hoja.
 */
template <typename T, size_t PageCap>
struct BPlusLeafPage : public BPlusPageBase<T, PageCap> {
    using Base    = BPlusPageBase<T, PageCap>;
    using Entry   = GeneralNode<T>;
    using LeafPtr = BPlusLeafPage*;

    std::array<Entry, PageCap> m_entries{};
    LeafPtr                    m_prev = nullptr;
    LeafPtr                    m_next = nullptr;

    /** @brief Inicializa una hoja vacia sin enlaces adyacentes. */
    BPlusLeafPage() noexcept : Base(true) {}

    /**
     * @brief Inserta una entrada en la posicion `idx` desplazando las posteriores.
     * @param idx Posicion destino dentro de `m_entries`.
     * @param entry Entrada `GeneralNode<T>` a almacenar.
     */
    void insertAt(size_t idx, const Entry& entry) {
        for (size_t i = this->m_count; i > idx; --i) {
            m_entries[i] = std::move(m_entries[i - 1]);
        }
        m_entries[idx] = entry;
        ++this->m_count;
    }

    /**
     * @brief Elimina la entrada ubicada en `idx` compactando el arreglo contiguo.
     * @param idx Indice de entrada a remover.
     */
    void removeAt(size_t idx) {
        for (size_t i = idx; i + 1 < this->m_count; ++i) {
            m_entries[i] = std::move(m_entries[i + 1]);
        }
        m_entries[this->m_count - 1] = Entry{};
        --this->m_count;
    }
};

template <typename T, size_t PageCap>
inline void BPlusPageDeleter<T, PageCap>::operator()(BPlusPageBase<T, PageCap>* page) const noexcept {
    if (!page) return;
    if (page->m_isLeaf) delete static_cast<BPlusLeafPage<T, PageCap>*>(page);
    else                delete static_cast<BPlusInternalPage<T, PageCap>*>(page);
}

/**
 * @class BPlusIterator
 * @brief Iterador bidireccional en memoria O(1) que recorre exclusivamente la cadena de hojas.
 *
 * @tparam LeafPageT Tipo concreto de hoja `BPlusLeafPage<T, PageCap>`.
 * @tparam Reverse `false` para recorrido ascendente (`m_next`), `true` para inverso (`m_prev`).
 */
template <typename LeafPageT, bool Reverse = false>
class BPlusIterator : public GeneralIterator<BPlusIterator<LeafPageT, Reverse>, typename LeafPageT::Entry> {
public:
    using LeafPtr = LeafPageT*;
    using Node    = typename LeafPageT::Entry;
    using MySelf  = BPlusIterator<LeafPageT, Reverse>;
    using Parent  = GeneralIterator<MySelf, Node>;

private:
    LeafPtr m_leaf = nullptr;
    size_t  m_idx  = 0;

    void syncPtr() noexcept {
        this->m_ptr = m_leaf ? &m_leaf->m_entries[m_idx] : nullptr;
    }

public:
    /**
     * @brief Construye un iterador apuntando a `(leaf, idx)` o al sentinela nulo.
     * @param leaf Puntero a la hoja actual.
     * @param idx Indice de entrada dentro de la hoja.
     */
    explicit BPlusIterator(LeafPtr leaf = nullptr, size_t idx = 0) noexcept
        : Parent(nullptr), m_leaf(leaf), m_idx(idx) {
        syncPtr();
    }

    /**
     * @brief Crea el iterador inicial a partir de la hoja extrema del sentido indicado.
     * @param extremeLeaf Primera hoja (`m_headLeaf`) o ultima hoja (`m_tailLeaf`).
     * @return Iterador posicionado en la primera entrada valida o sentinela nulo.
     */
    static MySelf createBegin(LeafPtr extremeLeaf) noexcept {
        if (!extremeLeaf || extremeLeaf->m_count == 0) return MySelf(nullptr, 0);
        return MySelf(extremeLeaf, Reverse ? (extremeLeaf->m_count - 1) : 0);
    }

    /** @brief Avanza en tiempo O(1) sobre las entradas de hoja saltando por `m_next` o `m_prev`. */
    MySelf& operator++() noexcept {
        if (!m_leaf) return *this;
        if constexpr (!Reverse) {
            if (m_idx + 1 < m_leaf->m_count) {
                ++m_idx;
            } else {
                m_leaf = m_leaf->m_next;
                m_idx  = 0;
            }
        } else {
            if (m_idx > 0) {
                --m_idx;
            } else {
                m_leaf = m_leaf->m_prev;
                m_idx  = m_leaf ? (m_leaf->m_count - 1) : 0;
            }
        }
        syncPtr();
        return *this;
    }
};

/**
 * @struct BPlusTreeTraits
 * @brief Rasgos estructurales parametrizados en orden `Order` para `BaseBPlusTree`.
 *
 * @tparam T Tipo de clave del contenedor.
 * @tparam M Orden maximo de hijos por pagina interna (`M >= 3`; `MaxKeys = M - 1`).
 */
template <typename T, size_t M = 3>
struct BPlusTreeTraits {
    static_assert(M >= 3, "BPlusTree requiere Order >= 3");
    static constexpr size_t Order           = M;
    static constexpr size_t PageCap         = M;
    static constexpr size_t MaxKeys         = M - 1;
    static constexpr size_t MinLeafKeys     = M / 2;
    static constexpr size_t MinInternalKeys = (M - 1) / 2;

    using Node             = GeneralNode<T>;
    using PageBase         = BPlusPageBase<T, PageCap>;
    using InternalPage     = BPlusInternalPage<T, PageCap>;
    using LeafPage         = BPlusLeafPage<T, PageCap>;
    using ForwardIterator  = BPlusIterator<LeafPage, false>;
    using BackwardIterator = BPlusIterator<LeafPage, true>;
};

/** @brief Rasgos ascendentes (`std::less<T>`) para `BaseBPlusTree`. */
template <typename T, size_t Order = 3>
struct BPlusTreeAscTraits : public AscendingTraits<T>, public BPlusTreeTraits<T, Order> {};
    
/** @brief Rasgos descendentes (`std::greater<T>`) para `BaseBPlusTree`. */
template <typename T, size_t Order = 3>
struct BPlusTreeDescTraits : public DescendingTraits<T>, public BPlusTreeTraits<T, Order> {};

/**
 * @class BaseBPlusTree
 * @brief Contenedor Arbol B+ completo con propiedad automatica (`unique_ptr`), recursion y mixins del framework.
 *
 * @tparam Traits Rasgos del Arbol B+ (`BPlusTreeAscTraits` o `BPlusTreeDescTraits`).
 * @tparam Mixins Lista de mixins heredados (`Callable`, `Applicable`, `Searchable`, `ReverseCallable`, `Printable`, `Readable`).
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseBPlusTree : public GeneralContainer<Traits, Mixins...> {
public:
    using MySelf           = BaseBPlusTree;
    using Parent           = GeneralContainer<Traits, Mixins...>;
    using typename Parent::value_type;
    using typename Parent::Node;
    using typename Parent::ForwardIterator;
    using BackwardIterator = typename Traits::BackwardIterator;
    using Compare          = typename Traits::Compare;
    using PageBase         = typename Traits::PageBase;
    using InternalPage     = typename Traits::InternalPage;
    using LeafPage         = typename Traits::LeafPage;
    using PageOwner        = typename PageBase::PageOwner;
    using PageBasePtr      = PageBase*;
    using InternalPtr      = InternalPage*;
    using LeafPtr          = LeafPage*;

    static constexpr size_t Order           = Traits::Order;
    static constexpr size_t PageCap         = Traits::PageCap;
    static constexpr size_t MaxKeys         = Traits::MaxKeys;
    static constexpr size_t MinLeafKeys     = Traits::MinLeafKeys;
    static constexpr size_t MinInternalKeys = Traits::MinInternalKeys;

protected:
    using Parent::m_mutex;

    BPlusPageBase<value_type, Traits::PageCap>::PageOwner m_root{};
    BPlusLeafPage<value_type, Traits::PageCap>*           m_headLeaf = nullptr;
    BPlusLeafPage<value_type, Traits::PageCap>*           m_tailLeaf = nullptr;
    size_t                                                m_size     = 0;

    struct SplitPromo {
        value_type upKey{};
        PageOwner  rightChild{};
    };

    static bool equalKeys(const value_type& a, const value_type& b) {
        return !Compare()(a, b) && !Compare()(b, a);
    }

    static value_type leftmostKey(const PageBase* page) {
        while (!page->m_isLeaf) {
            page = static_cast<const InternalPage*>(page)->m_children[0].get();
        }
        return static_cast<const LeafPage*>(page)->m_entries[0].getValue();
    }

    static PageOwner cloneSubtree(const PageBase* src, LeafPtr& headOut, LeafPtr& prevOut) {
        if (!src) return nullptr;
        if (src->m_isLeaf) {
            const LeafPage* srcLeaf = static_cast<const LeafPage*>(src);
            PageOwner copy(new LeafPage());
            LeafPtr leaf  = static_cast<LeafPtr>(copy.get());
            leaf->m_count = srcLeaf->m_count;
            for (size_t i = 0; i < srcLeaf->m_count; ++i) {
                leaf->m_entries[i] = srcLeaf->m_entries[i];
            }
            leaf->m_prev = prevOut;
            leaf->m_next = nullptr;
            if (prevOut) prevOut->m_next = leaf;
            else         headOut         = leaf;
            prevOut = leaf;
            return copy;
        }

        const InternalPage* srcInt = static_cast<const InternalPage*>(src);
        PageOwner copy(new InternalPage());
        InternalPtr internal = static_cast<InternalPtr>(copy.get());
        internal->m_count    = srcInt->m_count;
        for (size_t i = 0; i < srcInt->m_count; ++i) {
            internal->m_keys[i] = srcInt->m_keys[i];
        }
        for (size_t i = 0; i <= srcInt->m_count; ++i) {
            internal->m_children[i] = cloneSubtree(srcInt->m_children[i].get(), headOut, prevOut);
        }
        return copy;
    }

    LeafPtr findFirstLeaf(const value_type& value) const noexcept {
        const PageBase* curr = m_root.get();
        while (curr && !curr->m_isLeaf) {
            const InternalPage* internal = static_cast<const InternalPage*>(curr);
            size_t idx = 0;
            while (idx < internal->m_count && Compare()(internal->m_keys[idx], value)) ++idx;
            curr = internal->m_children[idx].get();
        }
        LeafPtr leaf = const_cast<LeafPtr>(static_cast<const LeafPage*>(curr));
        while (leaf && leaf->m_next) {
            if (leaf->m_count == 0 || Compare()(leaf->m_entries[leaf->m_count - 1].getValue(), value)) {
                leaf = leaf->m_next;
            } else {
                break;
            }
        }
        return leaf;
    }

    std::pair<LeafPtr, size_t> searchEntry(const value_type& value) const noexcept {
        LeafPtr leaf = findFirstLeaf(value);
        while (leaf) {
            for (size_t i = 0; i < leaf->m_count; ++i) {
                const value_type& entryVal = leaf->m_entries[i].getValue();
                if (equalKeys(entryVal, value)) return {leaf, i};
                if (Compare()(value, entryVal)) return {nullptr, 0};
            }
            leaf = leaf->m_next;
        }
        return {nullptr, 0};
    }

    value_type syncSeparatorsPostOrder(PageBasePtr node) {
        if (node->m_isLeaf) return static_cast<LeafPtr>(node)->m_entries[0].getValue();
        InternalPtr internal = static_cast<InternalPtr>(node);
        value_type leftmost  = syncSeparatorsPostOrder(internal->m_children[0].get());
        for (size_t i = 0; i < internal->m_count; ++i) {
            internal->m_keys[i] = syncSeparatorsPostOrder(internal->m_children[i + 1].get());
        }
        return leftmost;
    }

    /**
     * @brief Inserta recursivamente una entrada `(value, ref)` propagando `SplitPromo` ante desbordamiento.
     * @param page Pagina actual de descenso.
     * @param value Clave a insertar.
     * @param ref Referencia asociada.
     * @param promo Estructura de promocion si `page` se divide.
     * @return `true` si hubo division y debe insertarse `promo` en el padre.
     * @copydetails bplus_insert_recursive_doc
     */
    bool insertRecursive(PageBasePtr page, const value_type& value, Ref ref, SplitPromo& promo) {
        if (page->m_isLeaf) {
            LeafPtr leaf = static_cast<LeafPtr>(page);
            size_t pos   = 0;
            while (pos < leaf->m_count && !Compare()(value, leaf->m_entries[pos].getValue())) ++pos;
            leaf->insertAt(pos, Node(value, ref));
            ++m_size;
            if (leaf->m_count <= MaxKeys) return false;

            const size_t splitPos   = leaf->m_count / 2;
            const size_t rightCount = leaf->m_count - splitPos;
            PageOwner rightOwner(new LeafPage());
            LeafPtr rightLeaf = static_cast<LeafPtr>(rightOwner.get());

            for (size_t i = 0; i < rightCount; ++i) {
                rightLeaf->m_entries[i]       = std::move(leaf->m_entries[splitPos + i]);
                leaf->m_entries[splitPos + i] = Node{};
            }
            rightLeaf->m_count = rightCount;
            leaf->m_count      = splitPos;

            rightLeaf->m_prev = leaf;
            rightLeaf->m_next = leaf->m_next;
            if (leaf->m_next) leaf->m_next->m_prev = rightLeaf;
            else              m_tailLeaf           = rightLeaf;
            leaf->m_next = rightLeaf;

            promo.upKey      = rightLeaf->m_entries[0].getValue();
            promo.rightChild = std::move(rightOwner);
            return true;
        }

        InternalPtr internal = static_cast<InternalPtr>(page);
        size_t pos = 0;
        while (pos < internal->m_count && !Compare()(value, internal->m_keys[pos])) ++pos;

        SplitPromo childPromo;
        if (!insertRecursive(internal->m_children[pos].get(), value, ref, childPromo)) return false;

        internal->insertAt(pos, std::move(childPromo.upKey), std::move(childPromo.rightChild));
        if (internal->m_count <= MaxKeys) return false;

        const size_t mid        = internal->m_count / 2;
        value_type upKey        = std::move(internal->m_keys[mid]);
        const size_t rightCount = internal->m_count - mid - 1;
        PageOwner rightOwner(new InternalPage());
        InternalPtr rightInt = static_cast<InternalPtr>(rightOwner.get());

        for (size_t i = 0; i < rightCount; ++i) {
            rightInt->m_keys[i]         = std::move(internal->m_keys[mid + 1 + i]);
            internal->m_keys[mid + 1 + i] = value_type{};
        }
        internal->m_keys[mid] = value_type{};
        for (size_t i = 0; i <= rightCount; ++i) {
            rightInt->m_children[i] = std::move(internal->m_children[mid + 1 + i]);
        }
        rightInt->m_count = rightCount;
        internal->m_count = mid;

        promo.upKey      = std::move(upKey);
        promo.rightChild = std::move(rightOwner);
        return true;
    }

    /**
     * @brief Inserta una entrada en el Arbol B+ gestionando raiz inicial y crecimiento de altura.
     * @param value Clave a insertar.
     * @param ref Referencia asociada.
     * @copydetails bplus_insert_internal_doc
     */
    void insertInternal(const value_type& value, Ref ref) {
        if (!m_root) {
            PageOwner leafOwner(new LeafPage());
            LeafPtr leaf       = static_cast<LeafPtr>(leafOwner.get());
            leaf->m_entries[0] = Node(value, ref);
            leaf->m_count      = 1;
            m_headLeaf         = leaf;
            m_tailLeaf         = leaf;
            m_root             = std::move(leafOwner);
            m_size             = 1;
            return;
        }

        SplitPromo promo;
        if (!insertRecursive(m_root.get(), value, ref, promo)) return;

        PageOwner newRootOwner(new InternalPage());
        InternalPtr newRoot    = static_cast<InternalPtr>(newRootOwner.get());
        newRoot->m_keys[0]     = std::move(promo.upKey);
        newRoot->m_children[0] = std::move(m_root);
        newRoot->m_children[1] = std::move(promo.rightChild);
        newRoot->m_count       = 1;
        m_root                 = std::move(newRootOwner);
    }

    void repairLeafChild(InternalPtr parent, size_t c) {
        LeafPtr leaf = static_cast<LeafPtr>(parent->m_children[c].get());
        if (leaf->m_count >= MinLeafKeys) {
            if (c > 0) parent->m_keys[c - 1] = leaf->m_entries[0].getValue();
            return;
        }

        if (c > 0 && parent->m_children[c - 1]->m_count > MinLeafKeys) {
            LeafPtr leftSib = static_cast<LeafPtr>(parent->m_children[c - 1].get());
            leaf->insertAt(0, std::move(leftSib->m_entries[leftSib->m_count - 1]));
            leftSib->m_entries[leftSib->m_count - 1] = Node{};
            --leftSib->m_count;
            parent->m_keys[c - 1] = leaf->m_entries[0].getValue();
            return;
        }

        if (c < parent->m_count && parent->m_children[c + 1]->m_count > MinLeafKeys) {
            LeafPtr rightSib = static_cast<LeafPtr>(parent->m_children[c + 1].get());
            leaf->insertAt(leaf->m_count, std::move(rightSib->m_entries[0]));
            rightSib->removeAt(0);
            parent->m_keys[c] = rightSib->m_entries[0].getValue();
            if (c > 0) parent->m_keys[c - 1] = leaf->m_entries[0].getValue();
            return;
        }

        const size_t leftIdx = (c > 0) ? (c - 1) : 0;
        LeafPtr leftLeaf     = static_cast<LeafPtr>(parent->m_children[leftIdx].get());
        LeafPtr rightLeaf    = static_cast<LeafPtr>(parent->m_children[leftIdx + 1].get());

        for (size_t i = 0; i < rightLeaf->m_count; ++i) {
            leftLeaf->m_entries[leftLeaf->m_count + i] = std::move(rightLeaf->m_entries[i]);
        }
        leftLeaf->m_count += rightLeaf->m_count;
        leftLeaf->m_next   = rightLeaf->m_next;
        if (rightLeaf->m_next) rightLeaf->m_next->m_prev = leftLeaf;
        else                   m_tailLeaf                = leftLeaf;

        parent->removeAt(leftIdx, leftIdx + 1);
        if (leftIdx > 0) parent->m_keys[leftIdx - 1] = leftLeaf->m_entries[0].getValue();
    }

    void repairInternalChild(InternalPtr parent, size_t c) {
        InternalPtr child = static_cast<InternalPtr>(parent->m_children[c].get());
        if (child->m_count >= MinInternalKeys) return;

        if (c > 0 && parent->m_children[c - 1]->m_count > MinInternalKeys) {
            InternalPtr leftSib  = static_cast<InternalPtr>(parent->m_children[c - 1].get());
            PageOwner movedChild = std::move(leftSib->m_children[leftSib->m_count]);
            child->insertFront(std::move(parent->m_keys[c - 1]), std::move(movedChild));
            parent->m_keys[c - 1] = std::move(leftSib->m_keys[leftSib->m_count - 1]);
            leftSib->m_keys[leftSib->m_count - 1] = value_type{};
            --leftSib->m_count;
            return;
        }

        if (c < parent->m_count && parent->m_children[c + 1]->m_count > MinInternalKeys) {
            InternalPtr rightSib = static_cast<InternalPtr>(parent->m_children[c + 1].get());
            PageOwner movedChild = std::move(rightSib->m_children[0]);
            child->insertAt(child->m_count, std::move(parent->m_keys[c]), std::move(movedChild));
            parent->m_keys[c] = std::move(rightSib->m_keys[0]);
            rightSib->removeAt(0, 0);
            return;
        }

        const size_t leftIdx = (c > 0) ? (c - 1) : 0;
        InternalPtr leftSib  = static_cast<InternalPtr>(parent->m_children[leftIdx].get());
        InternalPtr rightSib = static_cast<InternalPtr>(parent->m_children[leftIdx + 1].get());

        leftSib->m_keys[leftSib->m_count++] = std::move(parent->m_keys[leftIdx]);
        for (size_t i = 0; i < rightSib->m_count; ++i) {
            leftSib->m_keys[leftSib->m_count + i] = std::move(rightSib->m_keys[i]);
        }
        for (size_t i = 0; i <= rightSib->m_count; ++i) {
            leftSib->m_children[leftSib->m_count + i] = std::move(rightSib->m_children[i]);
        }
        leftSib->m_count += rightSib->m_count;
        parent->removeAt(leftIdx, leftIdx + 1);
    }

    /**
     * @brief Elimina recursivamente la primera entrada igual a `value` reparando subdesbordamientos en el retorno.
     * @param page Pagina actual de descenso.
     * @param value Clave a eliminar.
     * @return `true` si la clave existia y fue eliminada.
     * @copydetails bplus_erase_recursive_doc
     */
    bool eraseRecursive(PageBasePtr page, const value_type& value) {
        if (page->m_isLeaf) {
            LeafPtr leaf = static_cast<LeafPtr>(page);
            for (size_t i = 0; i < leaf->m_count; ++i) {
                const value_type& entryVal = leaf->m_entries[i].getValue();
                if (equalKeys(entryVal, value)) {
                    leaf->removeAt(i);
                    --m_size;
                    return true;
                }
                if (Compare()(value, entryVal)) return false;
            }
            return false;
        }

        InternalPtr internal = static_cast<InternalPtr>(page);
        size_t idx = 0;
        while (idx < internal->m_count && Compare()(internal->m_keys[idx], value)) ++idx;

        if (!eraseRecursive(internal->m_children[idx].get(), value)) {
            if (idx < internal->m_count && !Compare()(value, internal->m_keys[idx])) {
                ++idx;
                if (!eraseRecursive(internal->m_children[idx].get(), value)) return false;
            } else {
                return false;
            }
        }

        PageBasePtr child = internal->m_children[idx].get();
        if (child->m_isLeaf) {
            repairLeafChild(internal, idx);
        } else {
            if (idx > 0) internal->m_keys[idx - 1] = leftmostKey(child);
            repairInternalChild(internal, idx);
        }
        return true;
    }

    /**
     * @brief Elimina la primera entrada igual a `value` gestionando vaciado y colapso de raiz.
     * @param value Clave a eliminar.
     * @return `true` si la clave existia y fue eliminada.
     * @copydetails bplus_erase_internal_doc
     */
    bool eraseInternal(const value_type& value) {
        if (!m_root) return false;
        if (!eraseRecursive(m_root.get(), value)) return false;

        if (m_root->m_isLeaf && m_root->m_count == 0) {
            m_root.reset();
            m_headLeaf = nullptr;
            m_tailLeaf = nullptr;
        } else if (!m_root->m_isLeaf && m_root->m_count == 0) {
            InternalPtr oldRoot = static_cast<InternalPtr>(m_root.get());
            PageOwner newRoot   = std::move(oldRoot->m_children[0]);
            m_root              = std::move(newRoot);
        }
        return true;
    }

    size_t subtreeHeight(const PageBase* page) const noexcept {
        size_t h = 0;
        const PageBase* curr = page;
        while (curr) {
            ++h;
            if (curr->m_isLeaf) break;
            curr = static_cast<const InternalPage*>(curr)->m_children[0].get();
        }
        return h;
    }

    bool validateSubtree(const PageBase* page,
                         const value_type* minBound, const value_type* maxBound,
                         size_t depth, size_t& leafDepth) const {
        if (!page || page->m_count > MaxKeys) return false;

        if (page->m_isLeaf) {
            const LeafPage* leaf = static_cast<const LeafPage*>(page);
            if (page != m_root.get() && leaf->m_count < MinLeafKeys) return false;
            if (page == m_root.get() && leaf->m_count == 0) return false;

            for (size_t i = 0; i < leaf->m_count; ++i) {
                const value_type& val = leaf->m_entries[i].getValue();
                if (i > 0 && Compare()(val, leaf->m_entries[i - 1].getValue())) return false;
                if (minBound && Compare()(val, *minBound)) return false;
                if (maxBound && Compare()(*maxBound, val)) return false;
            }
            if (leafDepth == static_cast<size_t>(-1)) leafDepth = depth;
            return depth == leafDepth;
        }

        const InternalPage* internal = static_cast<const InternalPage*>(page);
        if (page != m_root.get() && internal->m_count < MinInternalKeys) return false;
        if (page == m_root.get() && internal->m_count == 0) return false;

        for (size_t i = 0; i < internal->m_count; ++i) {
            if (i > 0 && Compare()(internal->m_keys[i], internal->m_keys[i - 1])) return false;
        }
        for (size_t i = 0; i <= internal->m_count; ++i) {
            const value_type* subMin = (i == 0) ? minBound : &internal->m_keys[i - 1];
            const value_type* subMax = (i == internal->m_count) ? maxBound : &internal->m_keys[i];
            if (!validateSubtree(internal->m_children[i].get(), subMin, subMax, depth + 1, leafDepth)) {
                return false;
            }
        }
        return true;
    }

public:
    /** @brief Construye un Arbol B+ vacio. */
    BaseBPlusTree() : ContainerCore<Traits>(), Parent() {}

    /** @brief Inicializa el Arbol B+ a partir de pares `(valor, ref)`. */
    BaseBPlusTree(std::initializer_list<std::pair<value_type, Ref>> values)
        : ContainerCore<Traits>(), Parent() {
        for (const auto& entry : values) insertInternal(entry.first, entry.second);
    }

    /** @brief Constructor de copia profunda preservando paginas y doble enlace entre hojas. */
    BaseBPlusTree(const BaseBPlusTree& another) : ContainerCore<Traits>(), Parent() {
        std::lock_guard lock(another.m_mutex);
        LeafPtr head = nullptr;
        LeafPtr prev = nullptr;
        PageOwner cloned = cloneSubtree(another.m_root.get(), head, prev);
        m_root     = std::move(cloned);
        m_headLeaf = head;
        m_tailLeaf = prev;
        m_size     = another.m_size;
    }

    /** @brief Constructor de movimiento seguro transfiriendo propiedad del arbol origen. */
    BaseBPlusTree(BaseBPlusTree&& another) noexcept : ContainerCore<Traits>(), Parent() {
        *this = std::move(another);
    }

    /** @brief Destructor virtual por defecto (`PageOwner` libera toda la jerarquia). */
    ~BaseBPlusTree() override = default;

    /** @brief Intercambia el estado completo con `another` bajo `scoped_lock`. */
    void swap(BaseBPlusTree& another) noexcept {
        if (this == &another) return;
        std::scoped_lock lock(m_mutex, another.m_mutex);
        std::swap(m_root, another.m_root);
        std::swap(m_headLeaf, another.m_headLeaf);
        std::swap(m_tailLeaf, another.m_tailLeaf);
        std::swap(m_size, another.m_size);
    }

    /** @brief Operador de asignacion por copia usando copy-and-swap. */
    BaseBPlusTree& operator=(const BaseBPlusTree& another) {
        if (this == &another) return *this;
        BaseBPlusTree copy(another);
        swap(copy);
        return *this;
    }

    /** @brief Operador de asignacion por movimiento seguro usando `ContainerCore::move_from`. */
    BaseBPlusTree& operator=(BaseBPlusTree&& another) noexcept {
        this->move_from(another, [&] {
            m_root     = std::exchange(another.m_root, nullptr);
            m_headLeaf = std::exchange(another.m_headLeaf, nullptr);
            m_tailLeaf = std::exchange(another.m_tailLeaf, nullptr);
            m_size     = std::exchange(another.m_size, 0);
        });
        return *this;
    }

    /**
     * @brief Inserta `(valor, ref)` en la hoja correspondiente con soporte para duplicados.
     * @param value Clave a insertar.
     * @param ref Referencia numerica asociada.
     */
    void insert(const value_type& value, Ref ref = Ref{}) {
        std::lock_guard lock(m_mutex);
        insertInternal(value, ref);
    }

    /** @brief Inserta mediante la interfaz polimorfica de `ContainerCore`. */
    void push_back(const value_type& value, Ref ref = Ref{}) override {
        insert(value, ref);
    }

    /**
     * @brief Elimina la primera ocurrencia de `value` reequilibrando hojas e internas.
     * @param value Clave objetivo.
     * @return `true` si se encontro y elimino, `false` si no existe.
     */
    bool erase(const value_type& value) {
        std::lock_guard lock(m_mutex);
        return eraseInternal(value);
    }

    /**
     * @brief Elimina la primera ocurrencia de `value` o lanza `std::out_of_range` si falta.
     * @param value Clave objetivo.
     */
    void remove(const value_type& value) {
        if (!erase(value)) {
            throw std::out_of_range("BPlusTree::remove: elemento no encontrado");
        }
    }

    /** @brief Consulta si `value` existe en alguna hoja del arbol. */
    bool contains(const value_type& value) const {
        std::lock_guard lock(m_mutex);
        return searchEntry(value).first != nullptr;
    }

    /** @brief Retorna puntero constante a la primera entrada coincidente en hoja, o `nullptr`. */
    const Node* find(const value_type& value) const {
        std::lock_guard lock(m_mutex);
        auto [leaf, idx] = searchEntry(value);
        return leaf ? &leaf->m_entries[idx] : nullptr;
    }

    /**
     * @brief Recolecta en orden todas las entradas comprendidas en `[lo, hi]` segun `Compare`.
     * @param lo Cota inferior inclusive segun el orden del comparador.
     * @param hi Cota superior inclusive segun el orden del comparador.
     * @return Vector ordenado de entradas `GeneralNode<T>` dentro del rango.
     * @copydetails bplus_range_search_doc
     */
    std::vector<Node> rangeSearch(const value_type& lo, const value_type& hi) const {
        std::lock_guard lock(m_mutex);
        std::vector<Node> results;
        if (!m_root || Compare()(hi, lo)) return results;

        LeafPtr leaf = findFirstLeaf(lo);
        while (leaf) {
            for (size_t i = 0; i < leaf->m_count; ++i) {
                const Node& entry     = leaf->m_entries[i];
                const value_type& val = entry.getValue();
                if (Compare()(val, lo)) continue;
                if (Compare()(hi, val)) return results;
                results.push_back(entry);
            }
            leaf = leaf->m_next;
        }
        return results;
    }

    /** @brief Vacia completamente el arbol liberando automaticamente todas sus paginas. */
    void clear() override {
        std::lock_guard lock(m_mutex);
        m_root.reset();
        m_headLeaf = nullptr;
        m_tailLeaf = nullptr;
        m_size     = 0;
    }

    /** @brief Retorna la cantidad de entradas almacenadas en todas las hojas. */
    size_t size() const noexcept {
        std::lock_guard lock(m_mutex);
        return m_size;
    }

    /** @brief Indica si el arbol no contiene entradas. */
    bool empty() const override {
        std::lock_guard lock(m_mutex);
        return m_root == nullptr;
    }

    /** @brief Calcula la altura actual del arbol en niveles de pagina (`0` si esta vacio). */
    size_t height() const noexcept {
        std::lock_guard lock(m_mutex);
        return subtreeHeight(m_root.get());
    }

    /**
     * @brief Verifica balanceo, cotas de ocupacion, separadores y cadena doblemente enlazada de hojas.
     * @return `true` si todas las invariantes del Arbol B+ se cumplen.
     */
    bool isBalanced() const {
        std::lock_guard lock(m_mutex);
        if (!m_root) {
            return m_size == 0 && m_headLeaf == nullptr && m_tailLeaf == nullptr;
        }
        size_t leafDepth = static_cast<size_t>(-1);
        if (!validateSubtree(m_root.get(), nullptr, nullptr, 0, leafDepth)) return false;

        size_t countForward = 0;
        const LeafPage* prev = nullptr;
        const LeafPage* curr = m_headLeaf;
        while (curr) {
            if (curr->m_prev != prev) return false;
            countForward += curr->m_count;
            prev = curr;
            curr = curr->m_next;
        }
        return prev == m_tailLeaf && countForward == m_size;
    }

    /**
     * @brief Aplica `func` sobre cada entrada en las hojas manteniendo sincronizados los indices internos.
     * @tparam Func Tipo de callable invocable sobre `Node&`.
     * @tparam Args Argumentos extra reenviados a `func`.
     */
    template <typename Func, typename... Args>
    void ApplyFunction(Func func, Args&&... args) {
        std::lock_guard lock(m_mutex);
        ::call(begin(), end(), func, std::forward<Args>(args)...);
        if (!m_root) return;

        bool sorted = true;
        bool hasPrev = false;
        value_type prev{};
        for (const auto& entry : *this) {
            if (hasPrev && Compare()(entry.getValue(), prev)) {
                sorted = false;
                break;
            }
            prev    = entry.getValue();
            hasPrev = true;
        }

        if (sorted) {
            syncSeparatorsPostOrder(m_root.get());
            return;
        }

        std::vector<Node> snapshot;
        snapshot.reserve(m_size);
        for (const auto& entry : *this) snapshot.push_back(entry);

        BaseBPlusTree rebuilt;
        for (const auto& entry : snapshot) {
            rebuilt.insertInternal(entry.getValue(), entry.getRef());
        }
        m_root     = std::move(rebuilt.m_root);
        m_headLeaf = std::exchange(rebuilt.m_headLeaf, nullptr);
        m_tailLeaf = std::exchange(rebuilt.m_tailLeaf, nullptr);
        m_size     = std::exchange(rebuilt.m_size, 0);
    }

    /** @brief Iterador inicial ascendente en memoria O(1) sobre la primera hoja. */
    ForwardIterator begin() const override {
        std::lock_guard lock(m_mutex);
        return ForwardIterator::createBegin(m_headLeaf);
    }

    /** @brief Iterador sentinela de fin ascendente. */
    ForwardIterator end() const override { return ForwardIterator(nullptr, 0); }

    /** @brief Iterador inicial descendente en memoria O(1) sobre la ultima hoja. */
    BackwardIterator rbegin() const override {
        std::lock_guard lock(m_mutex);
        return BackwardIterator::createBegin(m_tailLeaf);
    }

    /** @brief Iterador sentinela de fin descendente. */
    BackwardIterator rend() const override { return BackwardIterator(nullptr, 0); }

    /** @brief Retorna un puntero constante a la pagina raiz (`BPlusPageBase`) o `nullptr`. */
    const PageBase* GetRoot() const noexcept {
        std::lock_guard lock(m_mutex);
        return m_root.get();
    }

    /** @brief Dibuja el Arbol B+ por niveles usando la sobrecarga parametrizada de `PrintMultiwayTree`. */
    void PrintVertical(std::ostream& os = std::cout) const {
        utilities::PrintMultiwayTree(
            *this,
            [](const PageBase* p) {
                std::ostringstream ss;
                ss << "[";
                if (p->m_isLeaf) {
                    const LeafPage* leaf = static_cast<const LeafPage*>(p);
                    for (size_t i = 0; i < leaf->m_count; ++i) {
                        if (i > 0) ss << ", ";
                        ss << leaf->m_entries[i].getValue();
                    }
                } else {
                    const InternalPage* internal = static_cast<const InternalPage*>(p);
                    for (size_t i = 0; i < internal->m_count; ++i) {
                        if (i > 0) ss << ", ";
                        ss << internal->m_keys[i];
                    }
                }
                ss << "]";
                return ss.str();
            },
            [](const PageBase* p) {
                std::vector<const PageBase*> kids;
                if (!p->m_isLeaf) {
                    const InternalPage* internal = static_cast<const InternalPage*>(p);
                    kids.reserve(internal->m_count + 1);
                    for (size_t i = 0; i <= internal->m_count; ++i) {
                        if (internal->m_children[i]) kids.push_back(internal->m_children[i].get());
                    }
                }
                return kids;
            },
            os
        );
    }
};

/** @brief Alias estandar de Arbol B+ equipado con los 6 mixins del framework. */
template <typename Traits>
using BPlusTree = BaseBPlusTree<Traits, Callable, Applicable, Searchable, ReverseCallable, Printable, Readable>;

/** @brief Alias de conveniencia para Arbol B+ ascendente de orden `Order`. */
template <typename T, size_t Order = 3>
using AscendingBPlusTree = BPlusTree<BPlusTreeAscTraits<T, Order>>;

/** @brief Alias de conveniencia para Arbol B+ descendente de orden `Order`. */
template <typename T, size_t Order = 3>
using DescendingBPlusTree = BPlusTree<BPlusTreeDescTraits<T, Order>>;

#endif
