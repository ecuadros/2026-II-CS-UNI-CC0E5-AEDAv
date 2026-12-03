#ifndef CONTAINERS_RTREE_H
#define CONTAINERS_RTREE_H

#include "../core/GeneralNode.h"
#include "../core/traits.h"
#include "../core/traversalops.h"
#include <algorithm>
#include <concepts>
#include <cstddef>
#include <fstream>
#include <initializer_list>
#include <istream>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

/**
 * Rectángulo del plano con lados paralelos a los ejes; los bordes cuentan como parte del rectángulo.
 * @tparam Coord Tipo numérico de las coordenadas.
 */
template <typename Coord>
struct Rect {
    Coord minx{}, miny{}, maxx{}, maxy{};

    /** Indica si `min <= max` en los dos ejes. */
    Bool valid() const { return minx <= maxx && miny <= maxy; }
    /** Área del rectángulo. */
    Coord area() const { return (maxx - minx) * (maxy - miny); }
    /** Menor rectángulo que contiene a este y a @p o. */
    Rect united(const Rect& o) const {
        return {std::min(minx, o.minx), std::min(miny, o.miny), std::max(maxx, o.maxx), std::max(maxy, o.maxy)};
    }
    /** Cuánto crece el área al incluir @p o. */
    Coord enlargement(const Rect& o) const { return united(o).area() - area(); }
    /** Indica si comparte algún punto con @p o (tocar el borde cuenta). */
    Bool intersects(const Rect& o) const { return minx <= o.maxx && o.minx <= maxx && miny <= o.maxy && o.miny <= maxy; }
    /** Indica si @p o está completamente dentro de este rectángulo. */
    Bool contains(const Rect& o) const { return minx <= o.minx && o.maxx <= maxx && miny <= o.miny && o.maxy <= maxy; }
    /** Cuadrado de la distancia del punto (@p x, @p y) al rectángulo; 0 si está dentro. */
    Coord distance2(Coord x, Coord y) const {
        Coord dx = std::max({minx - x, Coord{}, x - maxx}), dy = std::max({miny - y, Coord{}, y - maxy});
        return dx * dx + dy * dy;
    }

    friend Bool operator==(const Rect&, const Rect&) = default;

    /** Escribe `minx miny maxx maxy` con la precisión necesaria para leerlo sin pérdida. */
    friend std::ostream& operator<<(std::ostream& os, const Rect& r) {
        std::streamsize old = os.precision();
        if constexpr (std::is_floating_point_v<Coord>) os.precision(std::numeric_limits<Coord>::max_digits10);
        os << r.minx << ' ' << r.miny << ' ' << r.maxx << ' ' << r.maxy;
        os.precision(old);
        return os;
    }
    /** Lee `minx miny maxx maxy`. */
    friend std::istream& operator>>(std::istream& is, Rect& r) { return is >> r.minx >> r.miny >> r.maxx >> r.maxy; }
};

/** Nodo válido para RTree: insertar devolviendo el hermano creado, rectángulo envolvente, copiar e intercambiar. */
template <typename P>
concept RTreeNodeConcept = requires(P& page, const P& cpage, const typename P::value_type& rect,
                                   const typename P::ref_type& ref, typename P::Index n) {
    typename P::Node;
    typename P::OwnedNode;
    { page.insert(rect, ref) } -> std::same_as<typename P::OwnedNode>;
    { cpage.mbr() } -> std::same_as<typename P::value_type>;
    { cpage.size() } -> std::convertible_to<typename P::Index>;
    { cpage.height() } -> std::convertible_to<typename P::Index>;
    page.grow(page.insert(rect, ref));
    page.reset();
    page.swap(page);
    P(n, true);
    P(cpage);
};

/**
 * Nodo de un árbol R: hoja con entradas `(rectángulo, ref)` o interno con `(rectángulo del hijo, hijo)`.
 * @tparam Traits Tipos de coordenada, rectángulo, referencia y orden.
 */
template <typename Traits>
class RTreeNode {
public:
    using Coord = typename Traits::coord_type;
    using value_type = typename Traits::value_type;
    using ref_type = typename Traits::ref_type;
    using Node = typename Traits::Node;
    using Index = typename Traits::Index;
    using OwnedNode = std::unique_ptr<RTreeNode>;

    /** Entrada de un nodo: en una hoja guarda `ref`; en un interno, `child`. */
    struct Entry {
        value_type rect{};
        ref_type ref{};
        OwnedNode child;
    };

    /** Menor orden aceptado: con menos, una división no deja dos nodos con el mínimo. */
    static constexpr Index min_order = 4;

private:
    std::vector<Entry> m_entries;
    Index m_capacity;
    Bool m_leaf;

    Index min_fill() const { return m_capacity / 2; }

    /** Hijo cuyo rectángulo menos crece al incluir @p rect; en empate, el de menor área. */
    std::size_t choose(const value_type& rect) const {
        std::size_t best = 0;
        Coord best_growth{}, best_area{};
        for (std::size_t i = 0; i < m_entries.size(); ++i) {
            Coord growth = m_entries[i].rect.enlargement(rect), area = m_entries[i].rect.area();
            if (i == 0 || growth < best_growth || (growth == best_growth && area < best_area)) {
                best = i;
                best_growth = growth;
                best_area = area;
            }
        }
        return best;
    }

    /** Divide este nodo desbordado con el método cuadrático de Guttman; devuelve el nodo nuevo. */
    OwnedNode split() {
        std::vector<Entry> all = std::move(m_entries);
        m_entries.clear();
        std::size_t seed_a = 0, seed_b = 1;
        Coord worst = std::numeric_limits<Coord>::lowest();
        for (std::size_t i = 0; i < all.size(); ++i)
            for (std::size_t j = i + 1; j < all.size(); ++j) {
                Coord waste = all[i].rect.united(all[j].rect).area() - all[i].rect.area() - all[j].rect.area();
                if (waste > worst) {
                    worst = waste;
                    seed_a = i;
                    seed_b = j;
                }
            }
        auto sibling = std::make_unique<RTreeNode>(m_capacity, m_leaf);
        std::vector<Entry>& group_a = m_entries;
        std::vector<Entry>& group_b = sibling->m_entries;
        value_type box_a = all[seed_a].rect, box_b = all[seed_b].rect;
        group_a.push_back(std::move(all[seed_a]));
        group_b.push_back(std::move(all[seed_b]));
        std::vector<std::size_t> rest;
        for (std::size_t i = 0; i < all.size(); ++i)
            if (i != seed_a && i != seed_b) rest.push_back(i);
        const auto need = static_cast<std::size_t>(min_fill());
        for (std::size_t p = 0; p < rest.size(); ++p) {
            std::size_t left = rest.size() - p, i = rest[p];
            Bool to_a;
            if (group_a.size() + left == need) to_a = true;
            else if (group_b.size() + left == need) to_a = false;
            else {
                Coord grow_a = box_a.enlargement(all[i].rect), grow_b = box_b.enlargement(all[i].rect);
                if (grow_a != grow_b) to_a = grow_a < grow_b;
                else if (box_a.area() != box_b.area()) to_a = box_a.area() < box_b.area();
                else to_a = group_a.size() <= group_b.size();
            }
            (to_a ? box_a : box_b) = (to_a ? box_a : box_b).united(all[i].rect);
            (to_a ? group_a : group_b).push_back(std::move(all[i]));
        }
        return sibling;
    }

    /** Mueve a @p out todas las entradas de hoja del subárbol. */
    void collect(std::vector<Entry>& out) {
        if (m_leaf) {
            for (auto& entry : m_entries)
                out.push_back(std::move(entry));
            return;
        }
        for (auto& entry : m_entries)
            entry.child->collect(out);
    }

public:
    /** Crea un nodo vacío con hasta @p capacity entradas, hoja o interno. */
    RTreeNode(Index capacity, Bool leaf) : m_capacity(capacity), m_leaf(leaf) {}

    /** Copia en profundidad @p other. */
    RTreeNode(const RTreeNode& other) : m_capacity(other.m_capacity), m_leaf(other.m_leaf) {
        m_entries.reserve(other.m_entries.size());
        for (const Entry& e : other.m_entries)
            m_entries.push_back({e.rect, e.ref, e.child ? std::make_unique<RTreeNode>(*e.child) : nullptr});
    }

    RTreeNode& operator=(const RTreeNode&) = delete;

    /** Cantidad de entradas. */
    Index size() const { return static_cast<Index>(m_entries.size()); }
    /** Indica si es una hoja. */
    Bool is_leaf() const { return m_leaf; }
    /** Máximo de entradas. */
    Index capacity() const { return m_capacity; }
    /** Entrada @p i. */
    const Entry& entry(Index i) const { return m_entries[static_cast<std::size_t>(i)]; }

    /** Niveles desde este nodo hasta las hojas. */
    Index height() const {
        Index levels = 1;
        for (const RTreeNode* node = this; !node->m_leaf; node = node->m_entries.front().child.get())
            ++levels;
        return levels;
    }

    /** Menor rectángulo que envuelve a todas las entradas; el nodo no debe estar vacío. */
    value_type mbr() const {
        value_type box = m_entries.front().rect;
        for (const Entry& e : m_entries)
            box = box.united(e.rect);
        return box;
    }

    /** Inserta; devuelve el nodo nuevo si este se dividió, que el padre debe agregar. */
    OwnedNode insert(const value_type& rect, const ref_type& ref) {
        if (m_leaf) {
            m_entries.push_back({rect, ref, nullptr});
        } else {
            std::size_t i = choose(rect);
            OwnedNode sibling = m_entries[i].child->insert(rect, ref);
            m_entries[i].rect = m_entries[i].child->mbr();
            if (sibling) {
                value_type box = sibling->mbr();
                m_entries.push_back({box, ref_type{}, std::move(sibling)});
            }
        }
        return size() > m_capacity ? split() : nullptr;
    }

    /** Hace crecer el árbol: este nodo, la raíz, pasa a ser interno con su contenido anterior y @p sibling como hijos. */
    void grow(OwnedNode sibling) {
        if (!sibling) return;
        auto left = std::make_unique<RTreeNode>(m_capacity, m_leaf);
        left->m_entries = std::move(m_entries);
        m_entries.clear();
        m_leaf = false;
        value_type left_box = left->mbr(), right_box = sibling->mbr();
        m_entries.push_back({left_box, ref_type{}, std::move(left)});
        m_entries.push_back({right_box, ref_type{}, std::move(sibling)});
    }

    /**
     * Elimina la entrada `(rect, ref)`. Los nodos que quedan con menos del mínimo se disuelven y sus entradas de hoja
     * se acumulan en @p orphans para reinsertarlas.
     * @return `false` si no existía.
     */
    Bool remove(const value_type& rect, const ref_type& ref, std::vector<Entry>& orphans) {
        if (m_leaf) {
            auto it = std::find_if(m_entries.begin(), m_entries.end(),
                                   [&](const Entry& e) { return e.rect == rect && e.ref == ref; });
            if (it == m_entries.end()) return false;
            m_entries.erase(it);
            return true;
        }
        for (std::size_t i = 0; i < m_entries.size(); ++i) {
            if (!m_entries[i].rect.contains(rect) || !m_entries[i].child->remove(rect, ref, orphans)) continue;
            RTreeNode& child = *m_entries[i].child;
            if (child.size() < min_fill()) {
                child.collect(orphans);
                m_entries.erase(m_entries.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                m_entries[i].rect = child.mbr();
            }
            return true;
        }
        return false;
    }

    /** Si la raíz interna tiene un solo hijo lo adopta (el árbol pierde un nivel); si no tiene ninguno, queda como hoja vacía. */
    void condense_root() {
        while (!m_leaf && m_entries.size() == 1) {
            OwnedNode only = std::move(m_entries.front().child);
            m_entries = std::move(only->m_entries);
            m_leaf = only->m_leaf;
        }
        if (!m_leaf && m_entries.empty()) m_leaf = true;
    }

    /** Llama a @p f(rect, ref) por cada entrada de hoja que toca @p window; devuelve cuántas son. */
    template <typename Func> std::size_t search(const value_type& window, Func& f) const {
        std::size_t found = 0;
        for (const Entry& e : m_entries) {
            if (!e.rect.intersects(window)) continue;
            if (m_leaf) {
                f(e.rect, e.ref);
                ++found;
            } else {
                found += e.child->search(window, f);
            }
        }
        return found;
    }

    /** Llama a @p f(rect, ref) por cada entrada de hoja, sin orden definido. */
    template <typename Func> void each(Func& f) const {
        for (const Entry& e : m_entries) {
            if (m_leaf) f(e.rect, e.ref);
            else e.child->each(f);
        }
    }

    /** Busca la entrada más cercana a (@p x, @p y) podando los rectángulos más lejos que la mejor hallada. */
    void nearest(Coord x, Coord y, Coord& best, const Entry*& found) const {
        if (m_leaf) {
            for (const Entry& e : m_entries) {
                Coord d = e.rect.distance2(x, y);
                if (!found || d < best) {
                    best = d;
                    found = &e;
                }
            }
            return;
        }
        std::vector<std::pair<Coord, std::size_t>> order;
        for (std::size_t i = 0; i < m_entries.size(); ++i)
            order.emplace_back(m_entries[i].rect.distance2(x, y), i);
        std::sort(order.begin(), order.end());
        for (auto [d, i] : order) {
            if (found && d >= best) break;
            m_entries[i].child->nearest(x, y, best, found);
        }
    }

    /** Agrega a @p out cada rectángulo del subárbol con su nivel: 0 para las entradas, 1 para una hoja, y así hacia la raíz. */
    void levels(std::vector<std::pair<value_type, Index>>& out) const {
        if (m_entries.empty()) return;
        out.emplace_back(mbr(), height());
        for (const Entry& e : m_entries) {
            if (m_leaf) out.emplace_back(e.rect, 0);
            else e.child->levels(out);
        }
    }

    /** Vacía el nodo y lo deja como una hoja. */
    void reset() {
        m_entries.clear();
        m_leaf = true;
    }

    /** Intercambia todo el contenido, incluida la capacidad, con @p other. */
    void swap(RTreeNode& other) noexcept {
        m_entries.swap(other.m_entries);
        std::swap(m_capacity, other.m_capacity);
        std::swap(m_leaf, other.m_leaf);
    }

    /**
     * Comprueba las invariantes del subárbol: rectángulos válidos, mínimo y máximo de entradas, raíz interna con al
     * menos dos hijos, cada rectángulo interno igual al que envuelve a su hijo y hojas a la misma profundidad.
     */
    Bool check(Index depth, Index& leaf_depth, std::size_t& total, Bool is_root) const {
        Index n = size();
        if (n > m_capacity || (!is_root && n < min_fill()) || (is_root && !m_leaf && n < 2)) return false;
        for (const Entry& e : m_entries)
            if (!e.rect.valid() || static_cast<Bool>(e.child) == m_leaf) return false;
        if (m_leaf) {
            if (leaf_depth < 0) leaf_depth = depth;
            if (leaf_depth != depth) return false;
            total += m_entries.size();
            return true;
        }
        for (const Entry& e : m_entries)
            if (!(e.rect == e.child->mbr()) || !e.child->check(depth + 1, leaf_depth, total, false)) return false;
        return true;
    }
};

/**
 * Árbol R en memoria: índice espacial de rectángulos del plano, cada uno con una referencia.
 * Responde qué rectángulos tocan una ventana y cuál es el más cercano a un punto.
 * @tparam Traits Tipos de coordenada, rectángulo, referencia, nodo y orden.
 * @tparam Ops Mixins de serialización, impresión y archivos.
 */
template <typename Traits, typename Ops = SerializableTraversalOps>
    requires RTreeTraitsConcept<Traits> && RTreeNodeConcept<typename Traits::Page>
class RTree : public Ops {
public:
    using coord_type = typename Traits::coord_type;
    using value_type = typename Traits::value_type;
    using ref_type = typename Traits::ref_type;
    using Page = typename Traits::Page;
    using Node = typename Traits::Node;
    using Index = typename Traits::Index;

private:
    Page m_root;
    std::size_t m_size = 0;

    static Index checked_order(Index order) {
        if (order < Page::min_order)
            throw std::invalid_argument("RTree: el orden debe ser al menos " + std::to_string(Page::min_order));
        return order;
    }

    static void check_rect(const value_type& rect) {
        if (!rect.valid()) throw std::invalid_argument("RTree: rectangulo invertido");
    }

    void place(const value_type& rect, const ref_type& ref) { m_root.grow(m_root.insert(rect, ref)); }

public:
    /** Crea un árbol vacío con hasta @p order entradas por nodo. */
    explicit RTree(Index order = Traits::order) : m_root(checked_order(order), true) {}

    /** Crea un árbol insertando los pares (rectángulo, ref) dados. */
    RTree(std::initializer_list<std::pair<value_type, ref_type>> values) : RTree() {
        for (const auto& [rect, ref] : values)
            insert(rect, ref);
    }

    /** Copia en profundidad @p other. */
    RTree(const RTree& other) : RTree(other.order()) {
        std::lock_guard lock(other.m_mutex);
        Page copy(other.m_root);
        m_root.swap(copy);
        m_size = other.m_size;
    }

    /** Mueve el contenido de @p other, que queda vacío. */
    RTree(RTree&& other) noexcept : RTree(other.order()) { swap(other); }

    /** Asigna por copia o por movimiento (copy-and-swap). */
    RTree& operator=(RTree other) noexcept {
        swap(other);
        return *this;
    }

    /** Intercambia el contenido con @p other. */
    void swap(RTree& other) noexcept {
        if (this == &other) return;
        std::scoped_lock lock(this->m_mutex, other.m_mutex);
        m_root.swap(other.m_root);
        std::swap(m_size, other.m_size);
    }

    /** Inserta el rectángulo con su referencia; se admiten repetidos. @throws std::invalid_argument si está invertido. */
    void insert(const value_type& rect, const ref_type& ref) {
        check_rect(rect);
        std::lock_guard lock(this->m_mutex);
        place(rect, ref);
        ++m_size;
    }

    /** Inserta el punto (@p x, @p y) como un rectángulo de área cero. */
    void insert_point(coord_type x, coord_type y, const ref_type& ref) { insert({x, y, x, y}, ref); }

    /**
     * Elimina una entrada con ese rectángulo y esa referencia.
     * @return `false` si no existía.
     */
    Bool remove(const value_type& rect, const ref_type& ref) {
        std::lock_guard lock(this->m_mutex);
        std::vector<typename Page::Entry> orphans;
        if (!m_root.remove(rect, ref, orphans)) return false;
        --m_size;
        m_root.condense_root();
        for (auto& orphan : orphans)
            place(orphan.rect, orphan.ref);
        m_root.condense_root();
        return true;
    }

    /**
     * Llama a @p func(rect, ref) por cada entrada que toca @p window, con el mutex tomado.
     * @return Cantidad de entradas encontradas.
     */
    template <typename Func> std::size_t search(const value_type& window, Func&& func) const {
        std::lock_guard lock(this->m_mutex);
        return m_size ? m_root.search(window, func) : 0;
    }

    /** Cantidad de entradas que tocan @p window. */
    [[nodiscard]] std::size_t count(const value_type& window) const {
        return search(window, [](const value_type&, const ref_type&) {});
    }

    /** Indica si existe una entrada con ese rectángulo y esa referencia. */
    [[nodiscard]] Bool contains(const value_type& rect, const ref_type& ref) const {
        Bool found = false;
        search(rect, [&](const value_type& r, const ref_type& f) { found = found || (r == rect && f == ref); });
        return found;
    }

    /** Entrada cuyo rectángulo está más cerca de (@p x, @p y); nada si el árbol está vacío. */
    [[nodiscard]] std::optional<Node> nearest(coord_type x, coord_type y) const {
        std::lock_guard lock(this->m_mutex);
        if (!m_size) return std::nullopt;
        coord_type best{};
        const typename Page::Entry* found = nullptr;
        m_root.nearest(x, y, best, found);
        return Node(found->rect, found->ref);
    }

    /** Menor rectángulo que contiene todas las entradas; uno vacío `{0,0,0,0}` si no hay. */
    [[nodiscard]] value_type bounds() const {
        std::lock_guard lock(this->m_mutex);
        return m_size ? m_root.mbr() : value_type{};
    }

    /** Elimina todas las entradas. */
    void clear() {
        std::lock_guard lock(this->m_mutex);
        m_root.reset();
        m_size = 0;
    }

    /** Cantidad de entradas. */
    [[nodiscard]] std::size_t size() const {
        std::lock_guard lock(this->m_mutex);
        return m_size;
    }
    /** Indica si no hay entradas. */
    [[nodiscard]] Bool empty() const { return size() == 0; }
    /** Cantidad de niveles; 0 si está vacío. */
    [[nodiscard]] std::size_t height() const {
        std::lock_guard lock(this->m_mutex);
        return m_size ? static_cast<std::size_t>(m_root.height()) : 0;
    }
    /** Máximo de entradas por nodo. */
    Index order() const { return m_root.capacity(); }

    /** Comprueba las invariantes del árbol y que el total de entradas coincida con `size()`. */
    [[nodiscard]] Bool validate() const {
        std::lock_guard lock(this->m_mutex);
        Index leaf_depth = -1;
        std::size_t total = 0;
        return m_root.check(0, leaf_depth, total, true) && total == m_size;
    }

    /** Escribe `RTREE <n>` y una línea `(minx miny maxx maxy,ref)` por entrada. */
    std::ostream& write_stream(std::ostream& os) const {
        std::lock_guard lock(this->m_mutex);
        os << "RTREE " << m_size << '\n';
        auto write = [&](const value_type& rect, const ref_type& ref) { os << Node(rect, ref) << '\n'; };
        if (m_size) m_root.each(write);
        return os;
    }

    /** Lee el formato de `write_stream`; si el texto es inválido deja el stream en fallo y el árbol sin cambios. */
    std::istream& read_stream(std::istream& is) {
        std::string tag;
        std::size_t n = 0;
        if (!(is >> tag >> n) || tag != "RTREE") {
            is.setstate(std::ios::failbit);
            return is;
        }
        RTree loaded(order());
        for (std::size_t i = 0; i < n; ++i) {
            Node node;
            if (!(is >> node) || !node.getValue().valid()) {
                is.setstate(std::ios::failbit);
                return is;
            }
            loaded.insert(node.getValue(), node.getRef());
        }
        swap(loaded);
        return is;
    }

    /**
     * Escribe el árbol en formato VTK ASCII: un polígono por entrada y por nodo, con el dato de celda `level`
     * (0 las entradas, 1 las hojas, y así hacia la raíz). Cada nivel se dibuja @p gap más arriba en z.
     */
    std::ostream& write_vtk(std::ostream& os, coord_type gap = 1) const {
        std::vector<std::pair<value_type, Index>> boxes;
        {
            std::lock_guard lock(this->m_mutex);
            if (m_size) m_root.levels(boxes);
        }
        const std::size_t n = boxes.size();
        os << "# vtk DataFile Version 3.0\nRTree\nASCII\nDATASET POLYDATA\nPOINTS " << 4 * n << " float\n";
        for (const auto& [r, level] : boxes) {
            coord_type z = static_cast<coord_type>(level) * gap;
            os << r.minx << ' ' << r.miny << ' ' << z << '\n'
               << r.maxx << ' ' << r.miny << ' ' << z << '\n'
               << r.maxx << ' ' << r.maxy << ' ' << z << '\n'
               << r.minx << ' ' << r.maxy << ' ' << z << '\n';
        }
        os << "POLYGONS " << n << ' ' << 5 * n << '\n';
        for (std::size_t i = 0; i < n; ++i)
            os << "4 " << 4 * i << ' ' << 4 * i + 1 << ' ' << 4 * i + 2 << ' ' << 4 * i + 3 << '\n';
        os << "CELL_DATA " << n << "\nSCALARS level int 1\nLOOKUP_TABLE default\n";
        for (const auto& box : boxes)
            os << box.second << '\n';
        return os;
    }

    /** Guarda el árbol en @p path en formato VTK. @throws std::runtime_error si no se puede escribir. */
    void save_vtk(const std::string& path, coord_type gap = 1) const {
        std::ofstream file(path, std::ios::trunc);
        if (!file) throw std::runtime_error("No se pudo crear " + path);
        write_vtk(file, gap);
        if (!file) throw std::runtime_error("No se pudo escribir " + path);
    }

    /** Vista del árbol para visualization.h: cada nodo muestra su rectángulo y, si es hoja, los ids de sus entradas. */
    struct View {
        using Handle = const Page*;
        /** Texto que separa los ids en la etiqueta de una hoja. */
        static constexpr std::string_view key_separator = ",";
        const RTree* tree;

        /** Nodo raíz. */
        Handle root() const { return &tree->m_root; }
        /** Hijos de @p page de izquierda a derecha; vacío en las hojas. */
        std::vector<Handle> children(Handle page) const {
            std::vector<Handle> kids;
            if (!page->is_leaf())
                for (Index i = 0; i < page->size(); ++i)
                    kids.push_back(page->entry(i).child.get());
            return kids;
        }
        /** Indica si el nodo existe y tiene entradas. */
        Bool valid(Handle page) const { return page && page->size() > 0; }
        /** Escribe `[minx miny maxx maxy]` y, en una hoja, los ids de sus entradas. */
        void label(std::ostream& os, Handle page) const {
            os << '[' << page->mbr() << ']';
            if (!page->is_leaf()) return;
            os << ' ';
            for (Index i = 0; i < page->size(); ++i)
                os << (i ? key_separator : "") << page->entry(i).ref;
        }
    };

    /** Devuelve la vista de árbol que usa `print_tree`. */
    View tree_view() const { return View{this}; }
};

#endif // CONTAINERS_RTREE_H
