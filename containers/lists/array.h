#ifndef __ARRAY_H__
#define __ARRAY_H__
#include <algorithm>
#include <compare>
#include <concepts>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include "../core/GeneralIterator.h"
#include "../../types.h"

/**
 * Iterador de acceso aleatorio de Array sobre memoria contigua.
 * @tparam T Tipo de elemento; si es constante, el iterador no permite modificarlo.
 */
template <typename T>
class ArrayIterator : public GeneralIterator<ArrayIterator<T>, T> {
public:
    using MySelf            = ArrayIterator<T>;
    using Parent            = GeneralIterator<MySelf, T>;
    using iterator_category = std::random_access_iterator_tag;
    using iterator_concept  = std::random_access_iterator_tag;
    using difference_type   = Offset;
    using value_type        = std::remove_const_t<T>;

    /** Crea el iterador apuntando a @p ptr; sin argumento es un iterador nulo. */
    ArrayIterator(T* ptr = nullptr) : Parent(ptr) {}

    ArrayIterator& operator++() { ++this->m_ptr; return *this; }
    ArrayIterator& operator--() { --this->m_ptr; return *this; }
    ArrayIterator operator++(Int) { MySelf previous = *this; ++*this; return previous; }
    ArrayIterator operator--(Int) { MySelf previous = *this; --*this; return previous; }

    ArrayIterator& operator+=(Offset n) { this->m_ptr += n; return *this; }
    ArrayIterator& operator-=(Offset n) { this->m_ptr -= n; return *this; }
    friend ArrayIterator operator+(MySelf it, Offset n) { return it += n; }
    friend ArrayIterator operator+(Offset n, MySelf it) { return it += n; }
    friend ArrayIterator operator-(MySelf it, Offset n) { return it -= n; }
    friend Offset operator-(const MySelf& a, const MySelf& b) { return a.m_ptr - b.m_ptr; }

    /** Elemento a @p n posiciones del actual. */
    T& operator[](Offset n) const { return this->m_ptr[n]; }
    friend std::strong_ordering operator<=>(const MySelf& a, const MySelf& b) { return a.m_ptr <=> b.m_ptr; }
};

/** Rasgos válidos para Array: valor e iteradores, sin nodo. */
template <typename Traits>
concept ArrayTraitsConcept = requires {
    typename Traits::value_type;
    typename Traits::ForwardIterator;
    typename Traits::ConstForwardIterator;
};

/**
 * Tipos que configuran un Array: valor e iteradores.
 * @tparam T Tipo del valor.
 */
template <typename T> struct ArrayTraits {
    using value_type = T;
    using ForwardIterator = ArrayIterator<T>;
    using ConstForwardIterator = ArrayIterator<const T>;
};

/**
 * Arreglo dinámico de elementos guardados tal cual, sin nodo ni ref. A diferencia de Vector no toma mutex:
 * sirve como almacenamiento interno de un contenedor que ya se sincroniza (por ejemplo, las páginas de BTree).
 * @tparam Traits Tipo de valor e iteradores.
 */
template <typename Traits>
    requires ArrayTraitsConcept<Traits>
class Array {
public:
    using value_type            = Traits::value_type;
    using ForwardIterator       = Traits::ForwardIterator;
    using ConstForwardIterator  = Traits::ConstForwardIterator;
private:
    value_type  *m_data     = nullptr;   // puntero al arreglo dinámico
    Count        m_size     = 0,         // cantidad actual
                 m_capacity = 0;         // capacidad

    template <typename Self>
    using IteratorFor = std::conditional_t<std::is_const_v<Self>, ConstForwardIterator, ForwardIterator>;

    /** Amplía la capacidad a @p new_cap moviendo los elementos; no hace nada si ya es suficiente. */
    void resize(Count new_cap) {
        if (new_cap <= m_capacity) return;
        auto new_data = std::make_unique<value_type[]>(new_cap);
        for (Count i = 0; i < m_size; ++i)
            new_data[i] = std::move_if_noexcept(m_data[i]);
        delete[] m_data;
        m_data = new_data.release();
        m_capacity = new_cap;
    }

    template <typename V>
    void push_back_impl(V&& value) {
        if (m_size == m_capacity)
            resize(m_capacity == 0 ? 10 : m_capacity * 2);
        m_data[m_size++] = std::forward<V>(value);
    }

public:
    /** Crea un arreglo vacío. */
    Array() = default;

    /** Crea un arreglo con @p size elementos inicializados por defecto. */
    explicit Array(Count size) {
        resize(size);
        m_size = size;
    }

    /** Crea un arreglo con los elementos de @p values. */
    Array(std::initializer_list<value_type> values) {
        resize(static_cast<Count>(values.size()));
        for (const value_type& value : values)
            m_data[m_size++] = value;
    }

    /** Libera la memoria. */
    ~Array() { delete[] m_data; }

    /** Copia los elementos de @p other con la capacidad ajustada a su tamaño. */
    Array(const Array& other)
        requires std::copyable<value_type>
    {
        if (other.m_size == 0) return;
        auto data = std::make_unique<value_type[]>(other.m_size);
        for (Count i = 0; i < other.m_size; ++i)
            data[i] = other.m_data[i];
        m_data = data.release();
        m_size = m_capacity = other.m_size;
    }

    /** Mueve el contenido de @p other, que queda vacío. */
    Array(Array&& other) noexcept { swap(other); }

    /** Asigna por copia o por movimiento (copy-and-swap). */
    Array& operator=(Array other) noexcept {
        swap(other);
        return *this;
    }

    /** Intercambia el contenido con @p other. */
    void swap(Array& other) noexcept {
        std::swap(m_data, other.m_data);
        std::swap(m_size, other.m_size);
        std::swap(m_capacity, other.m_capacity);
    }

    /** Reserva espacio para al menos @p new_cap elementos sin cambiar el tamaño. */
    void reserve(Count new_cap) { resize(new_cap); }

    /** Añade un elemento al final; si no hay espacio duplica la capacidad (10 la primera vez). */
    void push_back(const value_type& value) { push_back_impl(value); }

    /** Añade un elemento al final moviendo @p value. */
    void push_back(value_type&& value) { push_back_impl(std::move(value)); }

    /** Construye y añade un elemento al final. */
    template <typename... Args>
    value_type& emplace_back(Args&&... args) {
        push_back_impl(value_type(std::forward<Args>(args)...));
        return m_data[m_size - 1];
    }

    /** Elimina el último elemento. @throws std::out_of_range si está vacío. */
    void pop_back() {
        if (m_size == 0) throw std::out_of_range("Array vacio");
        m_data[--m_size] = value_type{};
    }

    /** Elimina todos los elementos manteniendo la capacidad reservada. */
    void clear() {
        for (Count i = 0; i < m_size; ++i)
            m_data[i] = value_type{};
        m_size = 0;
    }

    /** Inserta @p value antes de @p pos y devuelve un iterador al elemento insertado. */
    ForwardIterator insert(ForwardIterator pos, value_type value) {
        Count idx = static_cast<Count>(pos - begin());
        if (m_size == m_capacity)
            resize(m_capacity == 0 ? 10 : m_capacity * 2);
        for (Count i = m_size; i > idx; --i)
            m_data[i] = std::move(m_data[i - 1]);
        m_data[idx] = std::move(value);
        ++m_size;
        return begin() + static_cast<Offset>(idx);
    }

    /** Inserta el rango `[first, last)` antes de @p pos. */
    template <typename It>
    ForwardIterator insert(ForwardIterator pos, It first, It last) {
        Count idx = static_cast<Count>(pos - begin());
        Count extra = static_cast<Count>(std::distance(first, last));
        if (extra == 0) return begin() + static_cast<Offset>(idx);
        if (m_size + extra > m_capacity) {
            Count new_cap = m_capacity == 0 ? 10 : m_capacity;
            while (new_cap < m_size + extra) new_cap *= 2;
            resize(new_cap);
        }
        for (Count i = m_size; i > idx; --i)
            m_data[i + extra - 1] = std::move(m_data[i - 1]);
        Count cur = idx;
        for (; first != last; ++first, ++cur)
            m_data[cur] = *first;
        m_size += extra;
        return begin() + static_cast<Offset>(idx);
    }

    /** Elimina el elemento en @p pos y devuelve el iterador al siguiente. */
    ForwardIterator erase(ForwardIterator pos) {
        return erase(pos, pos + 1);
    }

    /** Elimina el rango `[first, last)` y devuelve el iterador al elemento que quedó en @p first. */
    ForwardIterator erase(ForwardIterator first, ForwardIterator last) {
        Count start = static_cast<Count>(first - begin());
        Count stop = static_cast<Count>(last - begin());
        if (stop <= start) return begin() + static_cast<Offset>(start);
        Count removed = stop - start;
        for (Count i = stop; i < m_size; ++i)
            m_data[i - removed] = std::move(m_data[i]);
        for (Count i = m_size - removed; i < m_size; ++i)
            m_data[i] = value_type{};
        m_size -= removed;
        return begin() + static_cast<Offset>(start);
    }

    /** Reemplaza el contenido por los elementos de `[first, last)`. */
    template <typename It>
    void assign(It first, It last) {
        clear();
        Count n = static_cast<Count>(std::distance(first, last));
        if (n > m_capacity) resize(n);
        for (; first != last; ++first)
            m_data[m_size++] = *first;
    }

    /**
     * Devuelve el primer elemento.
     * @throws std::out_of_range si el arreglo está vacío.
     */
    template <typename Self>
    [[nodiscard]] auto& front(this Self& self) { return self.at(0); }

    /**
     * Devuelve el elemento en la posición @p index; constante si el arreglo lo es.
     * @throws std::out_of_range si @p index está fuera de rango.
     */
    template <typename Self>
    [[nodiscard]] auto& at(this Self& self, Count index) {
        if (index >= self.m_size) throw std::out_of_range("Indice fuera de rango");
        return self.m_data[index];
    }

    /** Equivale a at(): también comprueba el rango. */
    template <typename Self>
    [[nodiscard]] auto& operator[](this Self& self, Count index) { return self.at(index); }

    /**
     * Devuelve el último elemento.
     * @throws std::out_of_range si el arreglo está vacío.
     */
    template <typename Self>
    [[nodiscard]] auto& back(this Self& self) { return self.at(self.m_size - 1); }

    /** Cantidad de elementos. */
    [[nodiscard]] Count size()  const { return m_size; }
    /** Indica si no hay elementos. */
    [[nodiscard]] Bool  empty() const { return m_size == 0; }

    /** Indica si ambos arreglos tienen los mismos elementos en el mismo orden. */
    friend Bool operator==(const Array& a, const Array& b)
        requires std::equality_comparable<value_type>
    {
        return a.m_size == b.m_size && std::equal(a.m_data, a.m_data + a.m_size, b.m_data);
    }

    /** Iterador al primer elemento; es constante si el arreglo lo es. */
    template <typename Self> auto begin(this Self& self) { return IteratorFor<Self>(self.m_data); }
    /** Iterador a la posición siguiente al último elemento. */
    template <typename Self> auto end(this Self& self) { return IteratorFor<Self>(self.m_data + self.m_size); }
};

#endif // __ARRAY_H__
