/**
 * @file mixins.h
 * @ingroup core
 * @brief Mixins de consulta, mutación, serialización y visualización para `GeneralContainer`.
 */

#ifndef __MIXINS__
#define __MIXINS__
#include "../../foreach.h"
#include "container_core.h"
#include "file_io.h"
#include <ostream>
#include <istream>
#include <memory>

// Mixins de consulta

/**
 * @class Callable
 * @brief Mixin de consulta que permite aplicar funciones o predicados sobre el iterable.
 */
template <typename Traits>
class Callable : virtual public IterableCore<Traits> {
public:
    /**
     * @brief Ejecuta `func` sobre los elementos del iterable de forma thread-safe.
     * @tparam Func Tipo de función o predicado.
     * @tparam Args Tipos de argumentos adicionales.
     * @return El resultado de `::call()`.
     */
    template<typename Func, typename... Args>
    decltype(auto) call(Func func, Args&&... args) const {
        std::lock_guard lock(this->mutex());
        return ::call(this->begin(), this->end(), std::forward<Func>(func), std::forward<Args>(args)...);
    }
};

/**
 * @class Searchable
 * @brief Mixin de consulta que agrega búsqueda del primer nodo que cumple un predicado.
 */
template <typename Traits>
class Searchable : virtual public Callable<Traits> {
public:
    using Parent    = Callable<Traits>;
    using Node      = typename Parent::Node;

    /**
     * @brief Busca y retorna la referencia al primer nodo que satisface `func`.
     * @throws std::runtime_error Si ningún elemento cumple el predicado.
     */
    template <typename Func, typename... Args>
    Node& FirstThat(Func func, Args&&... args) const {
        return this->call(std::forward<Func>(func), std::forward<Args>(args)...);
    }
};

/**
 * @class Printable
 * @brief Mixin de consulta que habilita la impresión `[n1,n2,...]` mediante `operator<<`.
 */
template <typename Traits>
class Printable : virtual public IterableCore<Traits> {
    /** @brief Serializa todos los elementos del iterable en un flujo de salida. */
    friend std::ostream& operator<<(std::ostream& os, const Printable& iterable) {
        std::lock_guard lock(iterable.mutex());
        std::string sep = "";
        os << "[";
        for (const auto& e : iterable) { os << sep << e; sep = ","; };
        return os << "]";
    }
public:
    /** @brief Guarda el contenedor en `path` con el formato de `operator<<`, de forma atómica. @throws std::runtime_error si no se puede escribir. */
    template <typename Self>
    void save(this const Self& self, const std::string& path) {
        writeAtomically(path, [&](std::ostream& out) { out << self; });
    }

    /** @brief Guarda una línea `valor,ref` por elemento, de forma atómica; se lee con `loadRecords`. @throws std::runtime_error si no se puede escribir. */
    template <typename Self>
    void saveRecords(this const Self& self, const std::string& path) {
        writeAtomically(path, [&](std::ostream& out) {
            std::lock_guard lock(self.mutex());
            for (const auto& e : self) {
                const auto& value = e.getValue();
                out << streamValue(value) << "," << e.getRef() << "\n";
            }
        });
    }
};

// Mixins de contenedor

/**
 * @class Applicable
 * @brief Mixin de mutación que aplica una función a cada elemento y reconstruye invariantes con `rebuild()`.
 */
template <typename Traits>
class Applicable : virtual public ContainerCore<Traits>,
                   virtual public Callable<Traits> {
public:
    /**
     * @brief Aplica `func` a todos los elementos bajo bloqueo y llama a `rebuild()`.
     */
    template <typename Func, typename... Args>
    void ApplyFunction(Func func, Args&&... args) {
        std::lock_guard lock(this->mutex());
        this->call(std::forward<Func>(func), std::forward<Args>(args)...);
        this->rebuild();
    }
};

/**
 * @class Reversible
 * @brief Mixin de contenedor que provee iteración inversa (`rbegin()`, `rend()`, `reversed()`, `rcall()`).
 */
template <typename Traits>
class Reversible : virtual public ContainerCore<Traits> {
public:
    using BackwardIterator = typename Traits::BackwardIterator;
    using Node             = typename Traits::Node;

    /** @brief Retorna un iterador al inicio del recorrido inverso. */
    virtual BackwardIterator rbegin() const = 0;
    /** @brief Retorna un iterador al final del recorrido inverso. */
    virtual BackwardIterator rend()   const = 0;

    /**
     * @brief Retorna una vista de solo lectura en sentido inverso.
     * @return Instancia de `BaseView` sobre `[rbegin(), rend())`.
     */
    auto reversed() const {
        std::lock_guard lock(this->mutex());
        using ReverseView = typename Traits::template View<Node, BackwardIterator>;
        return ReverseView(this->mutex(), rbegin(), rend());
    }

    /**
     * @brief Igual que `call()`, pero recorriendo el contenedor en sentido inverso (`rbegin()`/`rend()`).
     */
    template<typename Func, typename... Args>
    decltype(auto) rcall(Func func, Args&&... args) const {
        return reversed().call(std::forward<Func>(func), std::forward<Args>(args)...);
    }
};

/**
 * @class Readable
 * @brief Mixin de contenedor que habilita la deserialización desde un flujo de entrada con formato `[n1,n2,...]`.
 */
template <typename Traits>
class Readable : virtual public ContainerCore<Traits> {
    /**
     * @brief Lee `[n1,n2,...]` desde `is` y reemplaza el contenido del contenedor.
     *
     * Lee en dos fases: primero todos los nodos a un buffer y, solo si el formato es válido,
     * vacía el contenedor y los inserta. Si el texto es inválido deja `is` en fallo y el
     * contenedor sin cambios.
     */
    friend std::istream& operator>>(std::istream& is, Readable& container) {
        using Node = typename Traits::Node;
        typename Node::Delim d;
        size_t n = 0, cap = 8;
        auto buffer = std::make_unique<Node[]>(cap);

        // Fase 1: leer sin tocar el contenedor
        bool ok = (is >> d) && d == '[' && (is >> d);
        if (ok && d != ']') {
            is.unget();
            ok = false;
            Node node;
            while (is >> node >> d && (d == ',' || d == ']')) {
                if (n == cap) {
                    auto bigger = std::make_unique<Node[]>(cap *= 2);
                    for (size_t i = 0; i < n; ++i) bigger[i] = std::move(buffer[i]);
                    buffer = std::move(bigger);
                }
                buffer[n++] = node;
                if (d == ']') { ok = true; break; }
            }
        }
        if (!ok) {
            is.setstate(std::ios::failbit);
            return is;
        }

        // Fase 2: el formato es válido, recién se reemplaza el contenido
        std::lock_guard lock(container.mutex());
        container.clear();
        for (size_t i = 0; i < n; ++i)
            container.push_back(buffer[i].getValue(), buffer[i].getRef());
        return is;
    }
public:
    /**
     * @brief Lee el contenedor desde `path` (formato de `save`). Si falla, el contenedor no cambia.
     * @throws std::runtime_error si el archivo no existe o su formato es inválido.
     */
    template <typename Self>
    void load(this Self& self, const std::string& path) {
        std::ifstream in = openInput(path);
        if (!(in >> self)) throw std::runtime_error(path + ": formato invalido");
    }

    /**
     * @brief Lee un archivo escrito a mano con una línea `valor` o `valor,ref` por elemento.
     *
     * Salta las líneas vacías y las que empiezan con `#`. Sin ref, se usa el número de registro.
     * Si una línea es inválida no se inserta nada y el contenedor no cambia.
     * @param path Archivo de registros.
     * @return Cantidad de registros leídos.
     * @throws std::runtime_error si el archivo no existe o una línea es inválida (indica cuál).
     */
    template <typename Self>
    size_t loadRecords(this Self& self, const std::string& path) {
        using Node = GeneralNode<typename Traits::value_type>;   // mismo formato (v,ref) para todos
        std::ifstream in = openInput(path);
        std::ostringstream text;   // los registros pasan al formato [(v,ref),...] y se leen con >>
        std::string line, error;
        size_t lineNo = 0, count = 0;
        text << "[";
        while (std::getline(in, line)) {
            ++lineNo;
            typename Traits::value_type value{};
            Ref ref = (Ref)count;
            RecordLine kind = parseRecord(line, value, ref, error);
            if (kind == RecordLine::Skip) continue;
            if (kind == RecordLine::Bad)
                throw std::runtime_error(path + ":" + std::to_string(lineNo) + ": " + error);
            text << (count ? "," : "") << Node(value, ref);
            ++count;
        }
        text << "]";
        std::istringstream all(text.str());
        if (!(all >> self)) throw std::runtime_error(path + ": registros invalidos");
        return count;
    }
};

/**
 * @class Drawable
 * @brief Mixin de visualización que proyecta el contenedor a un grafo usando un `Layout` y lo dibuja con un `Renderer`.
 */
template <typename Traits>
class Drawable : virtual public ContainerCore<Traits> {
public:
    /**
     * @brief Construye la representación visual del contenedor y la renderiza.
     * @param layout Objeto/functor que transforma el contenedor en `VisualGraph`.
     * @param renderer Objeto encargado de renderizar el `VisualGraph` resultante.
     */
    template <typename Self, typename Layout, typename Renderer>
    decltype(auto) draw(this Self&& self, Layout&& layout, Renderer&& renderer) {
        auto graph = [&]() {
            std::lock_guard lock(self.mutex());
            return layout(self);
        }();
        return renderer.render(graph);
    }
};

#endif