/**
 * @file demo_tags.h
 * @brief Etiquetas por familia de contenedor y concepts C++23 para pruebas genericas modulares.
 */

#ifndef __DEMO_TAGS_H__
#define __DEMO_TAGS_H__

#include <concepts>
#include <iostream>
#include <type_traits>
#include "../types.h"

namespace demo {

/** @brief Etiqueta para contenedores lineales y adaptadores secuenciales (Vector, Listas, Heaps). */
struct SequenceTag {};

/** @brief Etiqueta para arboles balanceados/ordenados (BinaryTree, AVLTree, BPlusTree). */
struct OrderedTreeTag {};

/** @brief Etiqueta para indices espaciales 3D basados en MBR (RTree). */
struct SpatialTreeTag {};

/** @brief Etiqueta para grafos ponderados 3D (DirectedGraph, UndirectedGraph). */
struct GraphTag {};

/** @brief Concepto para contenedores que soportan serializacion `operator<<` y `operator>>`. */
template <typename C>
concept StreamSerializable = requires(std::ostream& os, std::istream& is, C& c, const C& cc) {
    os << cc;
    is >> c;
};

/** @brief Concepto para contenedores con recorrido bidireccional (`rcall`). */
template <typename C>
concept ReversibleContainer = requires(const C& c) {
    c.rbegin();
    c.rend();
};

/** @brief Concepto para arboles con altura y visualizacion vertical (BinaryTree, AVLTree, BPlusTree). */
template <typename C>
concept OrderedTreeLike = requires(const C& c) {
    c.height();
    c.PrintVertical();
};

/** @brief Concepto para arboles autobalanceados que exponen `isBalanced()` (AVLTree, BPlusTree). */
template <typename C>
concept BalancedTreeLike = OrderedTreeLike<C> && requires(const C& c) {
    c.isBalanced();
};

/** @brief Concepto para arboles B+ con consultas por rango. */
template <typename C>
concept RangeTreeLike = OrderedTreeLike<C> && requires(const C& c, const typename C::value_type& k) {
    c.rangeSearch(k, k);
};

/** @brief Concepto para indices espaciales 3D (R-Tree). */
template <typename C>
concept SpatialTreeLike = requires(const C& c) {
    c.height();
    c.isValid();
    c.pointQuery(0.0, 0.0, 0.0);
};

/** @brief Concepto para grafos 3D ponderados. */
template <typename C>
concept GraphLike = requires(const C& c, const C& other) {
    c.vertexCount();
    c.edgeCount();
    c.equals(other);
};

/** @brief Concepto para contenedores que admiten `insert(key, ref)` concurrente y `size()`. */
template <typename C>
concept ConcurrentInsertable = requires(C& c, const typename C::value_type& v, Ref r) {
    c.insert(v, r);
    c.size();
};

/** @brief Trait principal que asigna automaticamente una etiqueta por familia a cada contenedor. */
template <typename C>
struct ContainerTag {
    using type = SequenceTag;
};

template <GraphLike C>
struct ContainerTag<C> {
    using type = GraphTag;
};

template <SpatialTreeLike C>
struct ContainerTag<C> {
    using type = SpatialTreeTag;
};

template <OrderedTreeLike C>
    requires (!SpatialTreeLike<C> && !GraphLike<C>)
struct ContainerTag<C> {
    using type = OrderedTreeTag;
};

/** @brief Alias conveniente para obtener la etiqueta de un contenedor. */
template <typename C>
using ContainerTagT = typename ContainerTag<std::remove_cvref_t<C>>::type;

}

#endif
