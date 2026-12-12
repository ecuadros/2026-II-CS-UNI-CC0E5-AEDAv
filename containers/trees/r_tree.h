/**
 * @file r_tree.h
 * @ingroup trees
 * @brief R-Tree genérico y thread-safe (Guttman, split cuadrático).
 *
 * `M` = máximo de entradas por página; mínimo `M / 2` (salvo la raíz).
 * Todas las hojas están en el mismo nivel; el árbol crece desde la raíz, como el árbol B.
 */

#ifndef __R_TREE_H__
#define __R_TREE_H__
#include <ostream>
#include <string>
#include <utility>
#include "../core/general_container.h"
#include "../core/mixins.h"
#include "../vector.h"
#include "r_tree_page.h"

template <typename Traits, template <typename> typename... Mixins>
class BaseRTree;

/** @brief R-Tree con sus mixins. */
template <typename Traits>
using RTree = BaseRTree<Traits, Callable, Searchable, Applicable, Printable, Readable>;

/**
 * @brief R-Tree: índice espacial de rectángulos (o puntos) con un valor asociado.
 * @tparam Traits `RTreeTraits<V, T, D>` (D = 2 rectángulos, D = 3 cubos).
 * @tparam Mixins Mixins del contenedor.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseRTree : public GeneralContainer<Traits, Mixins...> {
public:
    using Parent = GeneralContainer<Traits, Mixins...>;          ///< Contenedor base.
    /** @brief `RTreeEntry<V, T, D>`. */
    using typename Parent::value_type;
    /** @brief Nodo que guarda una entrada. */
    using typename Parent::Node;
    /** @brief Recorre los datos de las hojas. */
    using typename Parent::ForwardIterator;
    using Value  = typename Traits::Value;                       ///< Tipo del valor guardado.
    using Coord  = typename Traits::Coord;                       ///< Tipo de las coordenadas.
    using Box    = Rect<Coord, Traits::dimension>;               ///< Caja: rectángulo en 2D, cubo en 3D.
    using Page   = RTreePage<Value, Coord, Traits::dimension>;   ///< Página (nodo) del árbol.
protected:
    using Parent::m_mutex;
    size_t m_max   = 4;          ///< M: máximo de entradas por página.
    size_t m_count = 0;          ///< Datos guardados.
    Page*  m_pRoot = nullptr;    ///< Raíz; nula si está vacío.

    /** @brief m: mínimo de entradas por página (salvo la raíz), `M / 2`. */
    size_t minFill() const { return m_max / 2; }

    /** @brief Baja desde la raíz hasta una página de nivel `level`, por el hijo que menos crece. */
    Page* chooseSubtree(const Box& b, size_t level) const;
    /** @brief Sube desde `page`: hace split si se desbordó y actualiza los MBR hasta la raíz. */
    void adjustTree(Page* page);

    /** @brief Búsqueda recursiva: solo baja por las cajas que cruzan `area`. */
    template <typename Func, typename... Args>
    void search(const Page* page, const Box& area, Func& func, Args&... args) const;
    /** @brief Escribe `page` y sus hijos como árbol de texto (`├──`, `└──`). */
    void printPage(std::ostream& os, const Page* page, const std::string& prefix, bool last, bool root) const;

public:
    /** @brief Árbol vacío con M = `maxEntries` (mínimo 2). */
    BaseRTree(size_t maxEntries = 4) : m_max(maxEntries < 2 ? 2 : maxEntries) {}
    /** @brief Copia: reinserta los datos de `other`. */
    BaseRTree(const BaseRTree& other) : m_max(other.m_max) { this->copy_from(other); }
    /** @brief Mueve las páginas de `other`; `other` queda vacío. */
    BaseRTree(BaseRTree&& other) noexcept : m_max(other.m_max) { *this = std::move(other); }
    virtual ~BaseRTree() { clear(); }

    /** @brief Copia: reinserta los datos de `other`. */
    BaseRTree& operator=(const BaseRTree& other) {
        if (this != &other) {
            m_max = other.m_max;
            this->copy_from(other);
        }
        return *this;
    }
    /** @brief Mueve las páginas de `other`; `other` queda vacío. */
    BaseRTree& operator=(BaseRTree&& other) noexcept {
        this->move_from(other, [&] {
            m_max   = other.m_max;
            m_count = std::exchange(other.m_count, 0);
            m_pRoot = std::exchange(other.m_pRoot, nullptr);
        });
        return *this;
    }

    /**
     * @brief Inserta `value` con su rectángulo `b` (se permiten repetidos).
     *
     * Baja por el hijo cuyo MBR crece menos, lo agrega a la hoja y sube ajustando los MBR;
     * si una página pasa de `M` entradas, se divide (split cuadrático).
     * @param b Rectángulo del dato; un punto es `Box(x, y)`.
     * @param value Dato asociado.
     */
    void insert(const Box& b, const Value& value) { push_back(value_type(b, value)); }
    /** @brief Inserta una entrada (lo usan `insert`, la copia y la lectura). */
    void push_back(const value_type& entry, Ref ref = 0) override;

    /**
     * @brief Llama `func(entrada, args...)` por cada entrada que se cruza con `area`.
     *
     * Solo baja por las páginas cuyo MBR toca `area`; los bordes cuentan como cruce.
     * @tparam Func Función que recibe `(const RTreeEntry&, args...)`.
     * @tparam Args Tipos de los argumentos extra.
     * @param area Zona de búsqueda.
     * @param func Se llama una vez por entrada encontrada (sin orden fijo).
     * @param args Argumentos extra para `func` (por ejemplo, `cout`).
     */
    template <typename Func, typename... Args>
    void search(const Box& area, Func func, Args&&... args) const {
        std::lock_guard lock(m_mutex);
        if (m_pRoot && !m_pRoot->empty()) search(m_pRoot, area, func, args...);
    }

    void clear() override {
        std::lock_guard lock(m_mutex);
        delete m_pRoot;
        m_pRoot = nullptr;
        m_count = 0;
    }
    /** @brief Reinserta todo tras `ApplyFunction` (los rectángulos pudieron cambiar). */
    void rebuild() override;

    size_t size()       const { std::lock_guard lock(m_mutex); return m_count; }   ///< Datos guardados.
    size_t maxEntries() const { return m_max; }                                   ///< M.
    /** @brief Mínimo de entradas por página (salvo la raíz). */
    size_t minEntries() const { return minFill(); }
    /** @brief Número de niveles. */
    size_t height() const {
        std::lock_guard lock(m_mutex);
        return (m_pRoot && !m_pRoot->empty()) ? m_pRoot->level() + 1 : 0;
    }
    /** @brief Raíz (para recorrer las páginas, por ejemplo al dibujar). */
    const Page* root() const { return m_pRoot; }

    /** @brief Dibuja las páginas: MBR en las internas, datos en las hojas. */
    std::ostream& print_tree(std::ostream& os) const;

    ForwardIterator begin() const override { return ForwardIterator(m_pRoot); }
    ForwardIterator end()   const override { return ForwardIterator(nullptr); }
};

template <typename Traits, template <typename> typename... Mixins>
void BaseRTree<Traits, Mixins...>::push_back(const value_type& entry, Ref ref) {
    std::lock_guard lock(m_mutex);
    if (!m_pRoot) m_pRoot = new Page(m_max, 0);
    Page* leaf = chooseSubtree(entry.box, 0);
    leaf->add(Node(entry, ref));
    ++m_count;
    adjustTree(leaf);
}

template <typename Traits, template <typename> typename... Mixins>
auto BaseRTree<Traits, Mixins...>::chooseSubtree(const Box& b, size_t level) const -> Page* {
    Page* page = m_pRoot;
    while (page->level() > level) {
        size_t best = 0;
        for (size_t i = 1; i < page->size(); ++i) {
            Coord grow  = page->box(i).enlargement(b);
            Coord bestG = page->box(best).enlargement(b);
            if (grow < bestG || (grow == bestG && page->box(i).area() < page->box(best).area()))
                best = i;
        }
        page = page->child(best);
    }
    return page;
}

template <typename Traits, template <typename> typename... Mixins>
void BaseRTree<Traits, Mixins...>::adjustTree(Page* page) {
    while (page) {
        Page* sibling = (page->size() > m_max) ? page->split(minFill()) : nullptr;
        Page* up = page->parent();
        if (!up) {
            if (sibling) {   // la raíz se dividió: el árbol crece un nivel
                m_pRoot = new Page(m_max, page->level() + 1);
                m_pRoot->add(page->mbr(), page);
                m_pRoot->add(sibling->mbr(), sibling);
            }
            return;
        }
        up->setBox(up->childIndex(page), page->mbr());
        if (sibling) up->add(sibling->mbr(), sibling);
        page = up;
    }
}

template <typename Traits, template <typename> typename... Mixins>
template <typename Func, typename... Args>
void BaseRTree<Traits, Mixins...>::search(const Page* page, const Box& area, Func& func, Args&... args) const {
    for (size_t i = 0; i < page->size(); ++i) {
        if (!page->box(i).intersects(area)) continue;
        if (page->isLeaf()) func(page->entry(i).value(), args...);
        else                search(page->child(i), area, func, args...);
    }
}

template <typename Traits, template <typename> typename... Mixins>
void BaseRTree<Traits, Mixins...>::rebuild() {
    std::lock_guard lock(m_mutex);
    Vector<VectorAscTraits<value_type>> tmp;
    for (const auto& node : *this)
        tmp.push_back(node.getValue(), node.getRef());
    clear();
    for (size_t i = 0; i < tmp.size(); ++i)
        push_back(tmp[i].getValue(), tmp[i].getRef());
}

template <typename Traits, template <typename> typename... Mixins>
std::ostream& BaseRTree<Traits, Mixins...>::print_tree(std::ostream& os) const {
    std::lock_guard lock(m_mutex);
    if (!m_pRoot || m_pRoot->empty()) return os << "(vacío)\n";
    printPage(os, m_pRoot, "", true, true);
    return os;
}

template <typename Traits, template <typename> typename... Mixins>
void BaseRTree<Traits, Mixins...>::printPage(std::ostream& os, const Page* page,
                                             const std::string& prefix, bool last, bool root) const {
    os << prefix << (root ? "" : (last ? "└── " : "├── "));
    if (page->isLeaf()) {
        for (size_t i = 0; i < page->size(); ++i)
            os << (i ? " " : "") << page->entry(i).value().value;
        os << "  " << page->mbr() << "\n";
        return;
    }
    os << "N" << page->level() << " " << page->mbr() << "\n";
    std::string next = root ? "" : prefix + (last ? "    " : "│   ");
    for (size_t i = 0; i < page->size(); ++i)
        printPage(os, page->child(i), next, i + 1 == page->size(), false);
}

#endif // __R_TREE_H__
