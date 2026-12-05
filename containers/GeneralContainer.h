/**
 * @file GeneralContainer.h
 * @ingroup containers
 * @brief Rasgos de ordenamiento, concepto `IsContainerCore` y ensamblador de mixins (`GeneralContainer`).
 */

#ifndef __GENERAL_CONTAINER_H__
#define __GENERAL_CONTAINER_H__
#include "ContainerCore.h"

/**
 * @struct DefaultTraits
 * @brief Rasgos base que definen `value_type` y el comparador `Compare`.
 */
template <typename T, typename _Compare>
struct DefaultTraits {
    using value_type    = T;
    using Compare       = _Compare;
};

/** @brief Rasgos de orden ascendente (`std::less<T>`). */
template <typename T, typename _Compare = std::less<T>>
using AscendingTraits = DefaultTraits<T, _Compare>;

/** @brief Rasgos de orden descendente (`std::greater<T>`). */
template <typename T, typename _Compare = std::greater<T>>
using DescendingTraits = DefaultTraits<T, _Compare>;

/** @brief Concepto que valida que cada mixin herede de `ContainerCore<Traits>`. */
template <template <typename> typename T, typename Traits>
concept IsContainerCore = std::derived_from<T<Traits>, ContainerCore<Traits>>;

/**
 * @class GeneralContainer
 * @brief Contenedor base que compone virtualmente `ContainerCore<Traits>` y una lista variadica de mixins.
 * @tparam Traits Estructura de rasgos del contenedor.
 * @tparam Mixins Lista de mixins que satisfacen `IsContainerCore`.
 */
template <typename Traits, template <typename> typename... Mixins>
    requires (IsContainerCore<Mixins, Traits> && ...)
class GeneralContainer :
    virtual public ContainerCore<Traits>,
    virtual public Mixins<Traits>... {
public:
    using Core = ContainerCore<Traits>;
    using typename Core::value_type;
    using typename Core::Node;
    using typename Core::Delim;
    using typename Core::ForwardIterator;
public:
    GeneralContainer() : Mixins<Traits>()... {}
    using Mixins<Traits>::Mixins...;
};

#endif // __GENERAL_CONTAINER_H__