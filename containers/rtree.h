/**
 * @file rtree.h
 * @ingroup containers
 * @brief Implementacion de R-Tree espacial 3D (`BaseRTree` / `RTree`) con splits Linear/Quadratic y exportacion VTK.
 */

#ifndef __RTREE_H__
#define __RTREE_H__

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <initializer_list>
#include <iomanip>
#include <limits>
#include <locale>
#include <memory>
#include <mutex>
#include <optional>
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

/**
 * @enum RTreeSplitPolicy
 * @brief Politica de particion de nodos desbordados en `BaseRTree`.
 */
enum class RTreeSplitPolicy {
    Linear,
    Quadratic
};

/**
 * @struct AABB3D
 * @brief Caja delimitadora alineada a ejes 3D (`MBR`) con formato `<minX minY minZ maxX maxY maxZ>` libre de comas/parentesis.
 */
struct AABB3D {
    Real minX = 0.0;
    Real minY = 0.0;
    Real minZ = 0.0;
    Real maxX = 0.0;
    Real maxY = 0.0;
    Real maxZ = 0.0;

    /** @brief Normaliza las cotas para asegurar `min <= max` en los tres ejes. */
    void normalize() noexcept {
        if (minX > maxX) std::swap(minX, maxX);
        if (minY > maxY) std::swap(minY, maxY);
        if (minZ > maxZ) std::swap(minZ, maxZ);
    }

    AABB3D() = default;

    /** @brief Construye y normaliza una caja delimitadora 3D. */
    AABB3D(Real x0, Real y0, Real z0, Real x1, Real y1, Real z1) noexcept
        : minX(x0), minY(y0), minZ(z0), maxX(x1), maxY(y1), maxZ(z1) {
        normalize();
    }

    Real dx() const noexcept { return maxX - minX; }
    Real dy() const noexcept { return maxY - minY; }
    Real dz() const noexcept { return maxZ - minZ; }

    Real volume() const noexcept { return dx() * dy() * dz(); }

    Real surfaceArea() const noexcept {
        const Real x = dx();
        const Real y = dy();
        const Real z = dz();
        return 2.0 * (x * y + y * z + x * z);
    }

    Real perimeter() const noexcept { return dx() + dy() + dz(); }

    static AABB3D combine(const AABB3D& a, const AABB3D& b) noexcept {
        return AABB3D(
            std::min(a.minX, b.minX), std::min(a.minY, b.minY), std::min(a.minZ, b.minZ),
            std::max(a.maxX, b.maxX), std::max(a.maxY, b.maxY), std::max(a.maxZ, b.maxZ)
        );
    }

    Real volumeEnlargement(const AABB3D& added) const noexcept {
        return combine(*this, added).volume() - volume();
    }

    Real areaEnlargement(const AABB3D& added) const noexcept {
        return combine(*this, added).surfaceArea() - surfaceArea();
    }

    Real perimeterEnlargement(const AABB3D& added) const noexcept {
        return combine(*this, added).perimeter() - perimeter();
    }

    bool intersects(const AABB3D& other) const noexcept {
        return minX <= other.maxX && maxX >= other.minX
            && minY <= other.maxY && maxY >= other.minY
            && minZ <= other.maxZ && maxZ >= other.minZ;
    }

    bool contains(const AABB3D& other) const noexcept {
        return minX <= other.minX && maxX >= other.maxX
            && minY <= other.minY && maxY >= other.maxY
            && minZ <= other.minZ && maxZ >= other.maxZ;
    }

    bool operator==(const AABB3D& other) const noexcept = default;

    /** @brief Serializa como `<minX minY minZ maxX maxY maxZ>` sin colisionar con delimitadores de `Readable`. */
    friend std::ostream& operator<<(std::ostream& os, const AABB3D& box) {
        const std::locale oldLoc = os.getloc();
        os.imbue(std::locale::classic());
        const auto oldFlags = os.flags();
        const auto oldPrec  = os.precision();
        os << std::setprecision(17)
           << "<" << box.minX << " " << box.minY << " " << box.minZ
           << " " << box.maxX << " " << box.maxY << " " << box.maxZ << ">";
        os.precision(oldPrec);
        os.flags(oldFlags);
        os.imbue(oldLoc);
        return os;
    }

    /** @brief Deserializa una caja `<minX minY minZ maxX maxY maxZ>` validando signos y finitud. */
    friend std::istream& operator>>(std::istream& is, AABB3D& box) {
        const std::locale oldLoc = is.getloc();
        is.imbue(std::locale::classic());
        char openCh  = '\0';
        char closeCh = '\0';
        AABB3D parsed;
        if (!(is >> openCh) || openCh != '<'
            || !(is >> parsed.minX >> parsed.minY >> parsed.minZ
                    >> parsed.maxX >> parsed.maxY >> parsed.maxZ >> closeCh)
            || closeCh != '>'
            || !std::isfinite(parsed.minX) || !std::isfinite(parsed.minY) || !std::isfinite(parsed.minZ)
            || !std::isfinite(parsed.maxX) || !std::isfinite(parsed.maxY) || !std::isfinite(parsed.maxZ)) {
            is.imbue(oldLoc);
            is.setstate(std::ios::failbit);
            return is;
        }
        parsed.normalize();
        box = parsed;
        is.imbue(oldLoc);
        return is;
    }
};

/**
 * @struct RTreeNode
 * @brief Nodo interno o hoja de `BaseRTree` con ranura temporal adicional para divisiones.
 * @tparam MaxEntries Capacidad maxima estable de entradas o hijos por nodo.
 */
template <size_t MaxEntries>
struct RTreeNode {
    static constexpr size_t Cap = MaxEntries + 1;

    using Entry   = GeneralNode<AABB3D>;
    using NodePtr = RTreeNode*;

    bool                           m_isLeaf = true;
    NodePtr                        m_parent = nullptr;
    size_t                         m_count  = 0;
    AABB3D                         m_mbr{};
    std::array<Entry, Cap>         m_entries{};
    std::array<NodePtr, Cap>       m_children{};

    explicit RTreeNode(bool isLeaf = true) noexcept : m_isLeaf(isLeaf) {}

    void recomputeMBR() noexcept {
        if (m_count == 0) {
            m_mbr = AABB3D{};
            return;
        }
        m_mbr = m_isLeaf ? m_entries[0].getValue() : m_children[0]->m_mbr;
        for (size_t i = 1; i < m_count; ++i) {
            const AABB3D& box = m_isLeaf ? m_entries[i].getValue() : m_children[i]->m_mbr;
            m_mbr = AABB3D::combine(m_mbr, box);
        }
    }

    size_t childIndexOf(const RTreeNode* child) const noexcept {
        for (size_t i = 0; i < m_count; ++i) {
            if (m_children[i] == child) return i;
        }
        return m_count;
    }
};

/**
 * @class RTreeIterator
 * @brief Iterador secuencial en memoria O(1) que recorre unicamente las entradas almacenadas en hojas.
 * @tparam RTreeNodeT Tipo de nodo `RTreeNode<MaxEntries>`.
 */
template <typename RTreeNodeT>
class RTreeIterator : public GeneralIterator<RTreeIterator<RTreeNodeT>, typename RTreeNodeT::Entry> {
public:
    using RNodePtr = RTreeNodeT*;
    using Node     = typename RTreeNodeT::Entry;
    using MySelf   = RTreeIterator<RTreeNodeT>;
    using Parent   = GeneralIterator<MySelf, Node>;

private:
    RNodePtr m_node = nullptr;
    size_t   m_idx  = 0;

    void syncPtr() noexcept {
        this->m_ptr = m_node ? &m_node->m_entries[m_idx] : nullptr;
    }

    static RNodePtr leftmostLeaf(RNodePtr start) noexcept {
        RNodePtr curr = start;
        while (curr && !curr->m_isLeaf) {
            curr = curr->m_count > 0 ? curr->m_children[0] : nullptr;
        }
        return (curr && curr->m_count > 0) ? curr : nullptr;
    }

public:
    explicit RTreeIterator(RNodePtr leaf = nullptr, size_t idx = 0) noexcept
        : Parent(nullptr), m_node(leaf), m_idx(idx) {
        syncPtr();
    }

    /** @brief Posiciona el iterador en la primera entrada hoja del arbol. */
    static MySelf createBegin(RNodePtr root) noexcept {
        RNodePtr leaf = leftmostLeaf(root);
        return MySelf(leaf, 0);
    }

    /** @brief Avanza a la siguiente entrada hoja usando enlaces `m_parent` en memoria O(1). */
    MySelf& operator++() noexcept {
        if (!m_node) return *this;
        if (m_idx + 1 < m_node->m_count) {
            ++m_idx;
            syncPtr();
            return *this;
        }

        RNodePtr curr   = m_node;
        RNodePtr parent = curr->m_parent;
        while (parent) {
            const size_t pos = parent->childIndexOf(curr);
            for (size_t nextPos = pos + 1; nextPos < parent->m_count; ++nextPos) {
                RNodePtr nextLeaf = leftmostLeaf(parent->m_children[nextPos]);
                if (nextLeaf) {
                    m_node = nextLeaf;
                    m_idx  = 0;
                    syncPtr();
                    return *this;
                }
            }
            curr   = parent;
            parent = curr->m_parent;
        }

        m_node = nullptr;
        m_idx  = 0;
        syncPtr();
        return *this;
    }
};

/**
 * @struct RTreeTraits
 * @brief Rasgos espaciales para `BaseRTree` (sin comparador 1D ni `DefaultTraits`).
 * @tparam MaxE Maximo estable de hijos/entradas por nodo (`>= 2`).
 * @tparam MinE Minimo estable de ocupacion en nodos no raiz (`1 <= MinE <= MaxE / 2`).
 * @tparam Policy Estrategia de division (`RTreeSplitPolicy::Linear` o `Quadratic`).
 */
template <size_t MaxE = 4, size_t MinE = 2, RTreeSplitPolicy Policy = RTreeSplitPolicy::Quadratic>
struct RTreeTraits {
    static_assert(MaxE >= 2, "RTree requiere MaxEntries >= 2");
    static_assert(MinE >= 1 && MinE <= MaxE / 2, "RTree requiere 1 <= MinEntries <= MaxEntries / 2");

    static constexpr size_t           MaxEntries  = MaxE;
    static constexpr size_t           MinEntries  = MinE;
    static constexpr RTreeSplitPolicy SplitPolicy = Policy;

    using value_type      = AABB3D;
    using Node            = GeneralNode<AABB3D>;
    using RNode           = RTreeNode<MaxEntries>;
    using ForwardIterator = RTreeIterator<RNode>;
};

/**
 * @class BaseRTree
 * @brief R-Tree espacial 3D integrado con `GeneralContainer`, politicas Linear/Quadratic y exportacion VTK.
 *
 * @tparam Traits Rasgos del R-Tree (`RTreeTraits`).
 * @tparam Mixins Lista de mixins compatibles (`Callable`, `Applicable`, `Searchable`, `Printable`, `Readable`).
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseRTree : public GeneralContainer<Traits, Mixins...> {
public:
    using MySelf          = BaseRTree;
    using Parent          = GeneralContainer<Traits, Mixins...>;
    using typename Parent::value_type;
    using typename Parent::Node;
    using typename Parent::ForwardIterator;
    using RNode           = typename Traits::RNode;
    using RNodePtr        = RNode*;

    static constexpr size_t           MaxEntries  = Traits::MaxEntries;
    static constexpr size_t           MinEntries  = Traits::MinEntries;
    static constexpr RTreeSplitPolicy SplitPolicy = Traits::SplitPolicy;

protected:
    using Parent::m_mutex;

    RTreeNode<Traits::MaxEntries>* m_root = nullptr;
    size_t                         m_size = 0;

    static void destroyNodes(RNodePtr node) noexcept {
        if (!node) return;
        if (!node->m_isLeaf) {
            for (size_t i = 0; i < node->m_count; ++i) {
                destroyNodes(node->m_children[i]);
            }
        }
        delete node;
    }

    static RNodePtr cloneSubtree(const RNode* src, RNodePtr parent) {
        if (!src) return nullptr;
        auto copy      = std::make_unique<RNode>(src->m_isLeaf);
        copy->m_parent = parent;
        copy->m_count  = src->m_count;
        copy->m_mbr    = src->m_mbr;
        if (src->m_isLeaf) {
            for (size_t i = 0; i < src->m_count; ++i) {
                copy->m_entries[i] = src->m_entries[i];
            }
        } else {
            try {
                for (size_t i = 0; i < src->m_count; ++i) {
                    copy->m_children[i] = cloneSubtree(src->m_children[i], copy.get());
                }
            } catch (...) {
                for (size_t i = 0; i < copy->m_count; ++i) {
                    destroyNodes(copy->m_children[i]);
                }
                throw;
            }
        }
        return copy.release();
    }

    static size_t chooseBestChildIndex(const RNode* curr, const AABB3D& box) noexcept {
        size_t bestIdx    = 0;
        Real   bestVolEn  = std::numeric_limits<Real>::infinity();
        Real   bestAreaEn = std::numeric_limits<Real>::infinity();
        Real   bestPerEn  = std::numeric_limits<Real>::infinity();
        Real   bestVol    = std::numeric_limits<Real>::infinity();
        Real   bestPer    = std::numeric_limits<Real>::infinity();

        for (size_t i = 0; i < curr->m_count; ++i) {
            const AABB3D& childBox = curr->m_children[i]->m_mbr;
            const Real volEn  = childBox.volumeEnlargement(box);
            const Real areaEn = childBox.areaEnlargement(box);
            const Real perEn  = childBox.perimeterEnlargement(box);
            const Real vol    = childBox.volume();
            const Real per    = childBox.perimeter();

            const bool better = (volEn < bestVolEn)
                || (volEn == bestVolEn && areaEn < bestAreaEn)
                || (volEn == bestVolEn && areaEn == bestAreaEn && perEn < bestPerEn)
                || (volEn == bestVolEn && areaEn == bestAreaEn && perEn == bestPerEn && vol < bestVol)
                || (volEn == bestVolEn && areaEn == bestAreaEn && perEn == bestPerEn && vol == bestVol && per < bestPer);

            if (better) {
                bestIdx    = i;
                bestVolEn  = volEn;
                bestAreaEn = areaEn;
                bestPerEn  = perEn;
                bestVol    = vol;
                bestPer    = per;
            }
        }
        return bestIdx;
    }

    static size_t subtreeHeight(const RNode* node) noexcept {
        size_t h = 0;
        while (node) {
            ++h;
            if (node->m_isLeaf) break;
            node = node->m_children[0];
        }
        return h;
    }

    static RNodePtr chooseLeaf(RNodePtr root, const AABB3D& box) noexcept {
        RNodePtr curr = root;
        while (!curr->m_isLeaf) {
            curr = curr->m_children[chooseBestChildIndex(curr, box)];
        }
        return curr;
    }

    template <typename BoxAccessor>
    static std::pair<size_t, size_t> pickSeedsLinear(size_t total, BoxAccessor getBox) noexcept {
        Real bestNormSep = -1.0;
        size_t seedA = 0;
        size_t seedB = 1;

        for (int axis = 0; axis < 3; ++axis) {
            auto minCoord = [&](const AABB3D& b) { return axis == 0 ? b.minX : (axis == 1 ? b.minY : b.minZ); };
            auto maxCoord = [&](const AABB3D& b) { return axis == 0 ? b.maxX : (axis == 1 ? b.maxY : b.maxZ); };

            Real overallMin = minCoord(getBox(0));
            Real overallMax = maxCoord(getBox(0));
            size_t highestLowIdx = 0;
            size_t lowestHighIdx = 0;
            Real highestLow    = minCoord(getBox(0));
            Real lowestHigh    = maxCoord(getBox(0));

            for (size_t i = 1; i < total; ++i) {
                const AABB3D& b = getBox(i);
                const Real lo = minCoord(b);
                const Real hi = maxCoord(b);
                if (lo < overallMin) overallMin = lo;
                if (hi > overallMax) overallMax = hi;
                if (lo > highestLow) {
                    highestLow    = lo;
                    highestLowIdx = i;
                }
                if (hi < lowestHigh) {
                    lowestHigh    = hi;
                    lowestHighIdx = i;
                }
            }

            if (highestLowIdx == lowestHighIdx) {
                lowestHighIdx = (highestLowIdx == 0) ? 1 : 0;
            }
            const Real width = overallMax - overallMin;
            const Real norm  = (width > 0.0) ? std::abs(highestLow - lowestHigh) / width : 0.0;
            if (norm > bestNormSep) {
                bestNormSep = norm;
                seedA       = highestLowIdx;
                seedB       = lowestHighIdx;
            }
        }
        if (seedA > seedB) std::swap(seedA, seedB);
        return {seedA, seedB};
    }

    template <typename BoxAccessor>
    static std::pair<size_t, size_t> pickSeedsQuadratic(size_t total, BoxAccessor getBox) noexcept {
        Real worstWaste     = -1.0;
        Real worstAreaWaste = -1.0;
        size_t seedA = 0;
        size_t seedB = 1;

        for (size_t i = 0; i < total; ++i) {
            for (size_t j = i + 1; j < total; ++j) {
                const AABB3D& a = getBox(i);
                const AABB3D& b = getBox(j);
                const AABB3D combined = AABB3D::combine(a, b);
                const Real d     = combined.volume() - a.volume() - b.volume();
                const Real areaD = combined.surfaceArea() - a.surfaceArea() - b.surfaceArea();
                if (d > worstWaste || (d == worstWaste && areaD > worstAreaWaste)) {
                    worstWaste     = d;
                    worstAreaWaste = areaD;
                    seedA          = i;
                    seedB          = j;
                }
            }
        }
        return {seedA, seedB};
    }

    template <typename ItemArray, typename AssignItemFn, typename BoxAccessor>
    static void distributeSplitItems(ItemArray& items, size_t total,
                                     RNodePtr groupA, RNodePtr groupB,
                                     AssignItemFn assignItem, BoxAccessor itemBox) {
        auto [seedA, seedB] = (SplitPolicy == RTreeSplitPolicy::Linear)
            ? pickSeedsLinear(total, [&](size_t idx) -> const AABB3D& { return itemBox(items[idx]); })
            : pickSeedsQuadratic(total, [&](size_t idx) -> const AABB3D& { return itemBox(items[idx]); });

        std::array<bool, RNode::Cap> assigned{};
        assigned[seedA] = true;
        assigned[seedB] = true;
        assignItem(groupA, std::move(items[seedA]));
        assignItem(groupB, std::move(items[seedB]));
        size_t remaining = total - 2;

        while (remaining > 0) {
            if (groupA->m_count + remaining == MinEntries) {
                for (size_t i = 0; i < total; ++i) {
                    if (!assigned[i]) assignItem(groupA, std::move(items[i]));
                }
                break;
            }
            if (groupB->m_count + remaining == MinEntries) {
                for (size_t i = 0; i < total; ++i) {
                    if (!assigned[i]) assignItem(groupB, std::move(items[i]));
                }
                break;
            }

            size_t chosenIdx = 0;
            Real maxDiff   = -1.0;
            bool   chooseA   = true;

            for (size_t i = 0; i < total; ++i) {
                if (assigned[i]) continue;
                const AABB3D& box = itemBox(items[i]);
                const Real dA   = groupA->m_mbr.volumeEnlargement(box);
                const Real dB   = groupB->m_mbr.volumeEnlargement(box);
                const Real diff = std::abs(dA - dB) + 1e-12 * std::abs(
                    groupA->m_mbr.areaEnlargement(box) - groupB->m_mbr.areaEnlargement(box)
                );
                if (diff > maxDiff) {
                    maxDiff   = diff;
                    chosenIdx = i;
                    if (dA != dB) {
                        chooseA = (dA < dB);
                    } else {
                        const Real aEnA = groupA->m_mbr.areaEnlargement(box);
                        const Real aEnB = groupB->m_mbr.areaEnlargement(box);
                        if (aEnA != aEnB) {
                            chooseA = (aEnA < aEnB);
                        } else {
                            const Real pEnA = groupA->m_mbr.perimeterEnlargement(box);
                            const Real pEnB = groupB->m_mbr.perimeterEnlargement(box);
                            if (pEnA != pEnB) chooseA = (pEnA < pEnB);
                            else if (groupA->m_mbr.volume() != groupB->m_mbr.volume()) {
                                chooseA = (groupA->m_mbr.volume() < groupB->m_mbr.volume());
                            } else {
                                chooseA = (groupA->m_count <= groupB->m_count);
                            }
                        }
                    }
                }
            }

            assigned[chosenIdx] = true;
            assignItem(chooseA ? groupA : groupB, std::move(items[chosenIdx]));
            --remaining;
        }
    }

    /**
     * @brief Divide un nodo desbordado creando un hermano segun `SplitPolicy`.
     * @param node Nodo hoja o interno a dividir.
     * @return Puntero al nuevo nodo hermano.
     * @copydetails rtree_split_doc
     */
    RNodePtr splitNode(RNodePtr node) {
        const size_t total = node->m_count;
        RNodePtr sibling   = new RNode(node->m_isLeaf);
        sibling->m_parent  = node->m_parent;

        if (node->m_isLeaf) {
            std::array<Node, RNode::Cap> allEntries{};
            for (size_t i = 0; i < total; ++i) {
                allEntries[i]    = std::move(node->m_entries[i]);
                node->m_entries[i] = Node{};
            }
            node->m_count = 0;

        distributeSplitItems(
            allEntries, total, node, sibling,
            [](RNodePtr target, Node&& entry) {
                const size_t idx = target->m_count++;
                target->m_entries[idx] = std::move(entry);
                target->m_mbr = (idx == 0)
                    ? target->m_entries[idx].getValue()
                    : AABB3D::combine(target->m_mbr, target->m_entries[idx].getValue());
            },
            [](Node& entry) -> const AABB3D& { return entry.value(); }
        );
        } else {
            std::array<RNodePtr, RNode::Cap> allChildren{};
            for (size_t i = 0; i < total; ++i) {
                allChildren[i]    = node->m_children[i];
                node->m_children[i] = nullptr;
            }
            node->m_count = 0;

            distributeSplitItems(
                allChildren, total, node, sibling,
                [](RNodePtr target, RNodePtr child) {
                    const size_t idx = target->m_count++;
                    target->m_children[idx] = child;
                    child->m_parent         = target;
                    target->m_mbr = (idx == 0)
                        ? child->m_mbr
                        : AABB3D::combine(target->m_mbr, child->m_mbr);
                },
                [](const RNodePtr child) -> const AABB3D& { return child->m_mbr; }
            );
        }
        return sibling;
    }

    void propagateInsertUpward(RNodePtr curr, RNodePtr splitSibling) {
        while (curr != m_root || splitSibling != nullptr) {
            if (curr == m_root && splitSibling != nullptr) {
                RNodePtr newRoot       = new RNode(false);
                newRoot->m_children[0] = curr;
                newRoot->m_children[1] = splitSibling;
                newRoot->m_count       = 2;
                curr->m_parent         = newRoot;
                splitSibling->m_parent = newRoot;
                newRoot->recomputeMBR();
                m_root                 = newRoot;
                return;
            }

            RNodePtr parent = curr->m_parent;
            if (splitSibling) {
                parent->m_children[parent->m_count++] = splitSibling;
                splitSibling->m_parent                = parent;
                if (parent->m_count > MaxEntries) {
                    splitSibling = splitNode(parent);
                } else {
                    splitSibling = nullptr;
                    parent->recomputeMBR();
                }
            } else {
                parent->recomputeMBR();
            }
            curr = parent;
        }
    }

    /**
     * @brief Inserta y rebalancea una caja delimitadora 3D en el R-Tree.
     * @param rawBox Caja `AABB3D` de entrada.
     * @param ref Identificador numerico en `GeneralNode<AABB3D>`.
     * @copydetails rtree_insert_internal_doc
     */
    void insertInternal(const AABB3D& rawBox, Ref ref) {
        AABB3D box = rawBox;
        box.normalize();

        if (!m_root) {
            RNodePtr root        = new RNode(true);
            root->m_entries[0]   = Node(box, ref);
            root->m_count        = 1;
            root->m_mbr          = box;
            m_root               = root;
            m_size               = 1;
            return;
        }

        RNodePtr leaf = chooseLeaf(m_root, box);
        leaf->m_entries[leaf->m_count++] = Node(box, ref);
        ++m_size;

        RNodePtr splitSibling = nullptr;
        if (leaf->m_count > MaxEntries) {
            splitSibling = splitNode(leaf);
        } else {
            leaf->recomputeMBR();
        }

        propagateInsertUpward(leaf, splitSibling);
    }

    void insertSubtreeAtLevel(RNodePtr sub) {
        if (!sub) return;
        const size_t subH  = subtreeHeight(sub);
        const size_t rootH = subtreeHeight(m_root);

        if (subH == rootH) {
            RNodePtr newRoot       = new RNode(false);
            newRoot->m_children[0] = m_root;
            newRoot->m_children[1] = sub;
            newRoot->m_count       = 2;
            m_root->m_parent       = newRoot;
            sub->m_parent          = newRoot;
            newRoot->recomputeMBR();
            m_root                 = newRoot;
            return;
        }

        RNodePtr curr = m_root;
        const size_t steps = rootH - subH - 1;
        for (size_t s = 0; s < steps; ++s) {
            curr = curr->m_children[chooseBestChildIndex(curr, sub->m_mbr)];
        }

        curr->m_children[curr->m_count++] = sub;
        sub->m_parent                     = curr;

        RNodePtr splitSibling = nullptr;
        if (curr->m_count > MaxEntries) {
            splitSibling = splitNode(curr);
        } else {
            curr->recomputeMBR();
        }
        propagateInsertUpward(curr, splitSibling);
    }

    static RNodePtr findLeafEntry(RNodePtr node, const AABB3D& box,
                                  std::optional<Ref> targetRef, size_t& outIdx) noexcept {
        if (!node || !node->m_mbr.contains(box)) return nullptr;
        if (node->m_isLeaf) {
            for (size_t i = 0; i < node->m_count; ++i) {
                const bool sameBox = (node->m_entries[i].getValue() == box);
                const bool sameRef = !targetRef.has_value() || (node->m_entries[i].getRef() == *targetRef);
                if (sameBox && sameRef) {
                    outIdx = i;
                    return node;
                }
            }
            return nullptr;
        }
        for (size_t i = 0; i < node->m_count; ++i) {
            if (RNodePtr hit = findLeafEntry(node->m_children[i], box, targetRef, outIdx)) {
                return hit;
            }
        }
        return nullptr;
    }

    /**
     * @brief Elimina la primera entrada que coincide con `rawBox` (y `targetRef` si se especifica) mediante `CondenseTree` de Guttman.
     * @param rawBox Caja `AABB3D` a eliminar.
     * @param targetRef Referencia numerica opcional para desambiguar cajas identicas.
     * @return `true` si la entrada existia y fue eliminada.
     */
    bool eraseInternal(const AABB3D& rawBox, std::optional<Ref> targetRef) {
        if (!m_root) return false;
        AABB3D box = rawBox;
        box.normalize();

        size_t entryIdx = 0;
        RNodePtr leaf   = findLeafEntry(m_root, box, targetRef, entryIdx);
        if (!leaf) return false;

        for (size_t i = entryIdx; i + 1 < leaf->m_count; ++i) {
            leaf->m_entries[i] = std::move(leaf->m_entries[i + 1]);
        }
        leaf->m_entries[leaf->m_count - 1] = Node{};
        --leaf->m_count;
        --m_size;

        if (leaf == m_root && leaf->m_count == 0) {
            delete m_root;
            m_root = nullptr;
            return true;
        }

        std::vector<RNodePtr> eliminated;
        RNodePtr curr = leaf;
        while (curr != m_root) {
            RNodePtr parent = curr->m_parent;
            if (curr->m_count < MinEntries) {
                const size_t childIdx = parent->childIndexOf(curr);
                for (size_t i = childIdx; i + 1 < parent->m_count; ++i) {
                    parent->m_children[i] = parent->m_children[i + 1];
                }
                parent->m_children[parent->m_count - 1] = nullptr;
                --parent->m_count;
                curr->m_parent = nullptr;
                eliminated.push_back(curr);
            } else {
                curr->recomputeMBR();
            }
            curr = parent;
        }
        m_root->recomputeMBR();

        while (m_root && !m_root->m_isLeaf && m_root->m_count == 1) {
            RNodePtr oldRoot = m_root;
            m_root           = oldRoot->m_children[0];
            m_root->m_parent = nullptr;
            oldRoot->m_children[0] = nullptr;
            oldRoot->m_count = 0;
            delete oldRoot;
        }

        for (RNodePtr elim : eliminated) {
            if (elim->m_isLeaf) {
                const size_t count = elim->m_count;
                std::array<Node, RNode::Cap> orphanEntries{};
                for (size_t i = 0; i < count; ++i) {
                    orphanEntries[i] = std::move(elim->m_entries[i]);
                }
                m_size -= count;
                delete elim;
                for (size_t i = 0; i < count; ++i) {
                    insertInternal(orphanEntries[i].getValue(), orphanEntries[i].getRef());
                }
            } else {
                const size_t count = elim->m_count;
                std::array<RNodePtr, RNode::Cap> orphanChildren{};
                for (size_t i = 0; i < count; ++i) {
                    orphanChildren[i] = elim->m_children[i];
                    elim->m_children[i] = nullptr;
                }
                elim->m_count = 0;
                delete elim;
                for (size_t i = 0; i < count; ++i) {
                    orphanChildren[i]->m_parent = nullptr;
                    insertSubtreeAtLevel(orphanChildren[i]);
                }
            }
        }
        return true;
    }

    /**
     * @brief Recolecta recursivamente entradas hoja que intersectan `queryBox` podando por MBR.
     * @param node Nodo actual de exploracion.
     * @param queryBox Region 3D normalizada de consulta.
     * @param out Vector acumulador de entradas coincidentes.
     * @copydetails rtree_overlap_doc
     */
    static void overlapRecursive(const RNode* node, const AABB3D& queryBox,
                                 std::vector<Node>& out) {
        if (!node || !node->m_mbr.intersects(queryBox)) return;
        if (node->m_isLeaf) {
            for (size_t i = 0; i < node->m_count; ++i) {
                if (node->m_entries[i].getValue().intersects(queryBox)) {
                    out.push_back(node->m_entries[i]);
                }
            }
            return;
        }
        for (size_t i = 0; i < node->m_count; ++i) {
            overlapRecursive(node->m_children[i], queryBox, out);
        }
    }

    static void recomputeSubtreeMBRs(RNodePtr node) noexcept {
        if (!node) return;
        if (node->m_isLeaf) {
            for (size_t i = 0; i < node->m_count; ++i) {
                node->m_entries[i].value().normalize();
            }
        } else {
            for (size_t i = 0; i < node->m_count; ++i) {
                recomputeSubtreeMBRs(node->m_children[i]);
            }
        }
        node->recomputeMBR();
    }

    bool validateSubtree(const RNode* node, const RNode* parent,
                         size_t depth, size_t& leafDepth, size_t& leafEntries) const noexcept {
        if (!node || node->m_parent != parent) return false;
        if (node->m_count > MaxEntries) return false;
        if (node != m_root && node->m_count < MinEntries) return false;
        if (node == m_root && node->m_count == 0) return false;

        if (node->m_isLeaf) {
            AABB3D expected = node->m_entries[0].getValue();
            for (size_t i = 1; i < node->m_count; ++i) {
                expected = AABB3D::combine(expected, node->m_entries[i].getValue());
            }
            if (!(expected == node->m_mbr)) return false;
            leafEntries += node->m_count;
            if (leafDepth == static_cast<size_t>(-1)) leafDepth = depth;
            return depth == leafDepth;
        }

        AABB3D expected = node->m_children[0]->m_mbr;
        if (!validateSubtree(node->m_children[0], node, depth + 1, leafDepth, leafEntries)) return false;
        for (size_t i = 1; i < node->m_count; ++i) {
            if (!validateSubtree(node->m_children[i], node, depth + 1, leafDepth, leafEntries)) return false;
            expected = AABB3D::combine(expected, node->m_children[i]->m_mbr);
        }
        return expected == node->m_mbr;
    }

public:
    /** @brief Construye un R-Tree 3D vacio. */
    BaseRTree() : ContainerCore<Traits>(), Parent() {}

    /** @brief Inicializa el R-Tree a partir de pares `(AABB3D, Ref)`. */
    BaseRTree(std::initializer_list<std::pair<value_type, Ref>> values)
        : ContainerCore<Traits>(), Parent() {
        for (const auto& entry : values) {
            insertInternal(entry.first, entry.second);
        }
    }

    /** @brief Constructor de copia profunda preservando jerarquia y enlaces padre. */
    BaseRTree(const BaseRTree& another) : ContainerCore<Traits>(), Parent() {
        std::lock_guard lock(another.m_mutex);
        m_root = cloneSubtree(another.m_root, nullptr);
        m_size = another.m_size;
    }

    /** @brief Constructor de movimiento seguro transfiriendo la raiz origen. */
    BaseRTree(BaseRTree&& another) noexcept : ContainerCore<Traits>(), Parent() {
        *this = std::move(another);
    }

    /** @brief Libera recursivamente todos los nodos del R-Tree. */
    ~BaseRTree() override {
        destroyNodes(m_root);
        m_root = nullptr;
        m_size = 0;
    }

    /** @brief Asignacion por copia segura mediante `std::scoped_lock`. */
    BaseRTree& operator=(const BaseRTree& another) {
        if (this == &another) return *this;
        std::scoped_lock lock(m_mutex, another.m_mutex);
        RNodePtr cloned = cloneSubtree(another.m_root, nullptr);
        destroyNodes(m_root);
        m_root = cloned;
        m_size = another.m_size;
        return *this;
    }

    /** @brief Asignacion por movimiento seguro usando `ContainerCore::move_from`. */
    BaseRTree& operator=(BaseRTree&& another) noexcept {
        this->move_from(another, [&] {
            m_root = std::exchange(another.m_root, nullptr);
            m_size = std::exchange(another.m_size, 0);
        });
        return *this;
    }

    /**
     * @brief Punto de entrada thread-safe para insertar una caja 3D en el R-Tree.
     * @param box Caja `AABB3D` a indexar.
     * @param ref Identificador numerico en `GeneralNode<AABB3D>`.
     * @copydetails rtree_insert_public_doc
     */
    void insert(const value_type& box, Ref ref = Ref{}) {
        std::lock_guard lock(m_mutex);
        insertInternal(box, ref);
    }

    /** @brief Inserta mediante `ContainerCore::push_back` (habilita carga via `Readable`). */
    void push_back(const value_type& box, Ref ref = Ref{}) override {
        insert(box, ref);
    }

    /**
     * @brief Elimina la primera entrada coincidente con `box` (y opcionalmente `ref`) reajustando MBRs.
     * @param box Caja `AABB3D` a eliminar.
     * @param ref Identificador opcional para desambiguar cajas duplicadas.
     * @return `true` si fue encontrada y eliminada, `false` en caso contrario.
     */
    bool erase(const value_type& box, std::optional<Ref> ref = std::nullopt) {
        std::lock_guard lock(m_mutex);
        return eraseInternal(box, ref);
    }

    /**
     * @brief Elimina la primera entrada coincidente con `box` o lanza `std::out_of_range` si no existe.
     * @param box Caja `AABB3D` a eliminar.
     * @param ref Identificador opcional para desambiguar cajas duplicadas.
     */
    void remove(const value_type& box, std::optional<Ref> ref = std::nullopt) {
        if (!erase(box, ref)) {
            throw std::out_of_range("BaseRTree::remove: caja no encontrada");
        }
    }

    /**
     * @brief Retorna todas las entradas hoja cuya caja intersecta `queryBox`.
     * @param queryBox Region de consulta 3D.
     * @return Vector de `GeneralNode<AABB3D>` coincidentes.
     */
    std::vector<Node> overlapQuery(const AABB3D& queryBox) const {
        std::lock_guard lock(m_mutex);
        AABB3D normalized = queryBox;
        normalized.normalize();
        std::vector<Node> results;
        overlapRecursive(m_root, normalized, results);
        return results;
    }

    /**
     * @brief Consulta todas las entradas hoja que contienen al punto `(x, y, z)` delegando a `overlapQuery`.
     * @param x Coordenada X.
     * @param y Coordenada Y.
     * @param z Coordenada Z.
     * @return Vector de `GeneralNode<AABB3D>` que contienen el punto.
     */
    std::vector<Node> pointQuery(Real x, Real y, Real z) const {
        return overlapQuery(AABB3D(x, y, z, x, y, z));
    }

    /** @brief Aplica `func` sobre cada entrada hoja y recalcula los MBR internos de abajo hacia arriba. */
    template <typename Func, typename... Args>
    void ApplyFunction(Func func, Args&&... args) {
        std::lock_guard lock(m_mutex);
        ::call(begin(), end(), func, std::forward<Args>(args)...);
        recomputeSubtreeMBRs(m_root);
    }

    /** @brief Vacia el R-Tree liberando todos sus nodos. */
    void clear() override {
        std::lock_guard lock(m_mutex);
        destroyNodes(m_root);
        m_root = nullptr;
        m_size = 0;
    }

    /** @brief Retorna la cantidad de entradas 3D almacenadas en hojas. */
    size_t size() const noexcept {
        std::lock_guard lock(m_mutex);
        return m_size;
    }

    /** @brief Indica si el R-Tree esta vacio. */
    bool empty() const override {
        std::lock_guard lock(m_mutex);
        return m_root == nullptr;
    }

    /** @brief Calcula la altura del R-Tree en niveles de nodo (`0` si esta vacio). */
    size_t height() const noexcept {
        std::lock_guard lock(m_mutex);
        size_t h = 0;
        const RNode* curr = m_root;
        while (curr) {
            ++h;
            if (curr->m_isLeaf) break;
            curr = curr->m_children[0];
        }
        return h;
    }

    /**
     * @brief Verifica profundidad uniforme de hojas, enlaces `m_parent`, cotas `[MinEntries, MaxEntries]` y union exacta de MBR.
     * @return `true` si la jerarquia espacial es valida.
     */
    bool isValid() const noexcept {
        std::lock_guard lock(m_mutex);
        if (!m_root) return m_size == 0;
        size_t leafDepth   = static_cast<size_t>(-1);
        size_t leafEntries = 0;
        return validateSubtree(m_root, nullptr, 0, leafDepth, leafEntries) && leafEntries == m_size;
    }

    /**
     * @brief Retorna un puntero constante al nodo raiz del R-Tree para utilidades externas.
     * @return Puntero constante a `RNode` o `nullptr` si esta vacio.
     */
    const RNode* GetRoot() const noexcept {
        std::lock_guard lock(m_mutex);
        return m_root;
    }

    /**
     * @brief Imprime el R-Tree en formato vertical por niveles reutilizando `utilities::PrintMultiwayTree`.
     * @param os Flujo de salida destino.
     */
    void PrintVertical(std::ostream& os = std::cout) const {
        using ConstNodePtr = const RNode*;
        utilities::PrintMultiwayTree(
            *this,
            [](ConstNodePtr node) {
                std::ostringstream ss;
                if (node->m_isLeaf) {
                    ss << "[#{";
                    for (size_t i = 0; i < node->m_count; ++i) {
                        if (i > 0) ss << ",";
                        ss << node->m_entries[i].getRef();
                    }
                    ss << "}]";
                } else {
                    const AABB3D& b = node->m_mbr;
                    ss << "[(" << b.minX << ".." << b.maxX << ","
                       << b.minY << ".." << b.maxY << ","
                       << b.minZ << ".." << b.maxZ << ")]";
                }
                return ss.str();
            },
            [](ConstNodePtr node) {
                std::vector<ConstNodePtr> kids;
                if (!node->m_isLeaf) {
                    kids.reserve(node->m_count);
                    for (size_t i = 0; i < node->m_count; ++i) {
                        if (node->m_children[i]) kids.push_back(node->m_children[i]);
                    }
                }
                return kids;
            },
            os
        );
    }

    /**
     * @brief Imprime la jerarquia indentada de encajonamiento MBR (`Raiz -> Internos -> Hojas -> Cajas`).
     * @param os Flujo de salida destino.
     */
    void PrintHierarchy(std::ostream& os = std::cout) const {
        std::lock_guard lock(m_mutex);
        if (!m_root) {
            os << "(arbol vacio)\n";
            return;
        }
        auto printNode = [&](auto& self, const RNode* node, const std::string& prefix, bool isLast, bool isRoot) -> void {
            if (!node) return;
            os << prefix;
            if (!isRoot) os << (isLast ? "└─ " : "├─ ");
            if (node->m_isLeaf) {
                os << "[Hoja MBR " << node->m_mbr << "] -> ";
                for (size_t i = 0; i < node->m_count; ++i) {
                    if (i > 0) os << ", ";
                    os << "#" << node->m_entries[i].getRef() << node->m_entries[i].getValue();
                }
                os << "\n";
                return;
            }
            os << (isRoot ? "[Raiz MBR " : "[Interno MBR ") << node->m_mbr << "] (" << node->m_count << " hijos)\n";
            const std::string childPrefix = isRoot ? "" : (prefix + (isLast ? "   " : "│  "));
            for (size_t i = 0; i < node->m_count; ++i) {
                self(self, node->m_children[i], childPrefix, i + 1 == node->m_count, false);
            }
        };
        printNode(printNode, m_root, "", true, true);
    }

    /** @brief Iterador inicial sobre las entradas hoja del R-Tree. */
    ForwardIterator begin() const override {
        std::lock_guard lock(m_mutex);
        return ForwardIterator::createBegin(m_root);
    }

    /** @brief Iterador sentinela de fin de entradas hoja. */
    ForwardIterator end() const override {
        return ForwardIterator(nullptr, 0);
    }
};

/** @brief Alias estandar de R-Tree 3D equipado con los 5 mixins compatibles. */
template <typename Traits>
using RTree = BaseRTree<Traits, Callable, Applicable, Searchable, Printable, Readable>;

/** @brief Alias de conveniencia para R-Tree 3D con politica `Linear`. */
template <size_t MaxEntries = 4, size_t MinEntries = 2>
using LinearRTree = RTree<RTreeTraits<MaxEntries, MinEntries, RTreeSplitPolicy::Linear>>;

/** @brief Alias de conveniencia para R-Tree 3D con politica `Quadratic`. */
template <size_t MaxEntries = 4, size_t MinEntries = 2>
using QuadraticRTree = RTree<RTreeTraits<MaxEntries, MinEntries, RTreeSplitPolicy::Quadratic>>;

#endif
