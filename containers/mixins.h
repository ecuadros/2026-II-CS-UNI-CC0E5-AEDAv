/**
 * @file mixins.h
 * @ingroup containers
 * @brief Mixins reutilizables (`Callable`, `Applicable`, `Searchable`, `ReverseCallable`, `Printable`, `Readable`).
 */

#ifndef __MIXINS__
#define __MIXINS__
#include <ios>
#include <istream>
#include <ostream>
#include <vector>
#include "../foreach.h"
#include "ContainerCore.h"

/**
 * @class Callable
 * @brief Provee `call()` thread-safe sobre el rango `[begin(), end())`.
 */
template <typename Traits>
class Callable : virtual public ContainerCore<Traits>  {
public:
    template<typename Func, typename... Args>
    decltype(auto) call(Func func, Args&&... args) {
        std::lock_guard lock(this->m_mutex);
        return ::call(this->begin(), this->end(), std::forward<Func>(func), std::forward<Args>(args)...);
    }
};

/**
 * @class Applicable
 * @brief Mixin de mutacion por lotes mediante `ApplyFunction()`.
 */
template <typename Traits>
class Applicable : virtual public Callable<Traits> {
public:
    template <typename Func, typename... Args>
    void ApplyFunction(Func func, Args&&... args) { this->call(func, std::forward<Args>(args)...); }
};

/**
 * @class Searchable
 * @brief Mixin de busqueda del primer nodo que satisface un predicado.
 */
template <typename Traits>
class Searchable : virtual public Callable<Traits>  {
public:
    using Parent    = Callable<Traits>;
    using Node      = typename Parent::Node;

    template <typename Func, typename... Args>
    Node& FirstThat(Func func, Args&&... args) { return this->call(func, std::forward<Args>(args)...); }
};

/**
 * @class ReverseCallable
 * @brief Provee `rcall()` thread-safe sobre el rango inverso `[rbegin(), rend())`.
 */
template <typename Traits>
class ReverseCallable : virtual public ContainerCore<Traits>  {
public:
    using BackwardIterator = typename Traits::BackwardIterator;
public:
    /**
     * @brief Ejecuta `func` recorriendo el contenedor en sentido inverso (`rbegin()`/`rend()`).
     * @tparam Func Tipo de callable invocable sobre `Node&`.
     * @tparam Args Argumentos adicionales reenviados.
     * @return Resultado devuelto por la funcion global `call()`.
     */
    template<typename Func, typename... Args>
    decltype(auto) rcall(Func func, Args&&... args) {
        std::lock_guard lock(this->m_mutex);
        return ::call(rbegin(), rend(), std::forward<Func>(func), std::forward<Args>(args)...);
    }

    virtual BackwardIterator rbegin() const = 0;
    virtual BackwardIterator rend() const = 0;
};

/**
 * @class Printable
 * @brief Mixin de serializacion en flujo `[n1,n2,...]` via `operator<<`.
 */
template <typename Traits>
class Printable : virtual public ContainerCore<Traits> {
    friend std::ostream& operator<<(std::ostream& os, const Printable& container) {
        std::lock_guard lock(container.m_mutex);
        std::string sep = "";
        os << "[";
        for (const auto& e : container) {
            if constexpr (requires { e.m_isLeaf; }) {
                if (!e.m_isLeaf) continue;
            }
            os << sep << e;
            sep = ",";
        }
        return os << "]";
    }
};

/**
 * @class Readable
 * @brief Mixin de deserializacion atomica desde flujo `[n1,n2,...]` via `operator>>`.
 */
template <typename Traits>
class Readable : virtual public ContainerCore<Traits> {
    friend std::istream& operator>>(std::istream& is, Readable& container) {
        is >> std::ws;
        if (!is || is.peek() != '[') {
            is.setstate(std::ios::failbit);
            return is;
        }
        typename Traits::Node::Delim ch{};
        is.get(ch);
        is >> std::ws;

        std::vector<typename Traits::Node> buffer;
        if (is.peek() == ']') {
            is.get(ch);
        } else {
            typename Traits::Node node;
            typename Traits::Node::Delim delim{};
            while (true) {
                if (!(is >> node) || !(is >> delim)) {
                    is.setstate(std::ios::failbit);
                    return is;
                }
                buffer.push_back(std::move(node));
                if (delim == ']') break;
                if (delim != ',') {
                    is.setstate(std::ios::failbit);
                    return is;
                }
            }
        }

        std::lock_guard lock(container.m_mutex);
        container.clear();
        for (const auto& entry : buffer) {
            container.push_back(entry.getValue(), entry.getRef());
        }
        return is;
    }
};

#endif
