/**
 * @file GeneralIterator.h
 * @ingroup containers
 * @brief Base CRTP de iteradores forward (`GeneralIterator`) para todos los contenedores.
 */

#ifndef __GENERAL_ITERATOR_H__
#define __GENERAL_ITERATOR_H__

#include <iostream>
#include <stdexcept>
#include <algorithm>

/**
 * @class GeneralIterator
 * @brief Iterador base CRTP que provee desreferencia y comparacion por puntero `m_ptr`.
 * @tparam Derived Tipo del iterador concreto derivado.
 * @tparam T Tipo de elemento apuntado (`GeneralNode<...>`).
 */
template <typename Derived, typename T>
class GeneralIterator {
public:
    using iterator_category = std::forward_iterator_tag;
    using difference_type   = std::ptrdiff_t;
    using value_type        = T;
    using pointer           = value_type *;
    using reference         = value_type&;
protected:
    pointer m_ptr;
    pointer m_pStart;
public:
    GeneralIterator(pointer ptr) : m_ptr(ptr), m_pStart(ptr) {}
    value_type& operator*() const { return *m_ptr; }
    // value_type* operator->()      { return m_ptr; }
    friend bool operator== (const Derived& a, const Derived& b) { return a.m_ptr == b.m_ptr; };
    friend bool operator!= (const Derived& a, const Derived& b) { return a.m_ptr != b.m_ptr; };
};

#endif // __GENERAL_ITERATOR_H__