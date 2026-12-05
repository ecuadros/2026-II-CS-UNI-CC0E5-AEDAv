/**
 * @file ContainerCore.h
 * @ingroup containers
 * @brief Nucleo polimorfico y sincronizacion base (`ContainerCore`) para todos los contenedores.
 */

#ifndef __CONTAINER_CORE__
#define __CONTAINER_CORE__
#include <mutex>
#include <utility>
#include "../types.h"

/**
 * @class ContainerCore
 * @brief Clase base abstracta virtual que centraliza tipos, mutex recursivo e interfaz minima de contenedor.
 * @tparam Traits Estructura de rasgos del contenedor (`value_type`, `Node`, `ForwardIterator`).
 */
template <typename Traits>
class ContainerCore {
public:
    using value_type        = Traits::value_type;
    using Node              = Traits::Node;
    using NodePtr           = Node*;
    using Delim             = Node::Delim;
    using ForwardIterator   = Traits::ForwardIterator;
protected:
    mutable std::recursive_mutex m_mutex;

    void copy_from(const ContainerCore& other) {
        if (this == &other) return;
        std::scoped_lock lock(this->m_mutex, other.m_mutex);
        this->clear();
        for (const auto& node : other)
            this->push_back(node.getValue(), node.getRef());
    }

    template <typename Derived, typename StealFunc>
    void move_from(Derived& other, StealFunc steal_fn) noexcept {
        if (this == &other) return;
        std::scoped_lock lock(this->m_mutex, static_cast<ContainerCore&>(other).m_mutex);
        this->clear();
        steal_fn();
    }
public:
    ContainerCore() = default;
    virtual ~ContainerCore() = default;

    ContainerCore(const ContainerCore&) {}
    ContainerCore& operator=(const ContainerCore&) { return *this; }

    virtual bool empty() const {
        std::lock_guard lock(this->m_mutex);
        return this->begin() == this->end();
    }
    virtual void clear() = 0;
    virtual void push_back(const value_type& value, Ref ref) = 0;

    virtual ForwardIterator begin() const = 0;
    virtual ForwardIterator end() const = 0;

    template <typename Func>
    decltype(auto) with_lock(Func&& fn) const {
        std::lock_guard lock(this->m_mutex);
        return fn();
    }
};

#endif
