/**
 * @file general_node.h
 * @ingroup core
 * @brief Definición del nodo base genérico `GeneralNode` para los contenedores.
 */

#ifndef __GENERAL_NODE_H__
#define __GENERAL_NODE_H__
#include <iomanip>
#include <iostream>
#include <string>
#include <type_traits>
#include "../../types.h" // Ref

/** @brief Lee un carácter y deja `is` en fallo si no es `expected`. */
inline bool readDelim(std::istream& is, char expected) {
    char c;
    if (is >> c && c == expected) return true;
    is.setstate(std::ios::failbit);
    return false;
}

/** @brief Para `<<` y `>>`: los `string` van entre comillas para poder leerlos con espacios y comas. */
template <typename U>
decltype(auto) streamValue(U& val) {
    if constexpr (std::is_same_v<std::remove_const_t<U>, std::string>) return std::quoted(val);
    else return (val);
}

/**
 * @struct GeneralNode
 * @brief Nodo base que encapsula un valor de tipo `T` y una referencia entera `Ref`.
 *
 * @tparam T Tipo del dato almacenado en el nodo.
 */
template <typename T>
struct GeneralNode{
protected:
    T   m_value;    /**< Valor almacenado en el nodo. */
    Ref m_ref;      /**< Referencia o identificador asociado al valor. */

public:
    using value_type = T;

    /** @brief Constructor por defecto (requerido por `resize()`). */
    GeneralNode() = default;

    /**
     * @brief Construye un nodo a partir de un valor y su referencia.
     * @param value Valor a almacenar.
     * @param ref Identificador o referencia asociada.
     */
    GeneralNode(const T& value, Ref ref) : m_value(value), m_ref(ref) {}

    /** @brief Retorna una copia del valor almacenado. */
    T    getValue() const { return m_value; }
    /** @brief Retorna la referencia asociada al nodo. */
    Ref  getRef()   const { return m_ref;   }
    /** @brief Retorna una referencia mutable al valor almacenado. */
    T&   value()          { return m_value; }
    /** @brief Retorna una referencia de solo lectura al valor almacenado. */
    const T& value() const { return m_value; }
    /** @brief Retorna una referencia mutable a `m_ref`. */
    Ref& ref()            { return m_ref;   }

    using Delim = std::istream::char_type;

    /** @brief Serializa el nodo con formato `(valor,ref)` en un flujo de salida. */
    friend std::ostream &operator <<(std::ostream &os, const GeneralNode<T> &node) {
        os << "(" << streamValue(node.m_value) << "," << node.getRef() << ")";
        return os;
    }

    /** @brief Deserializa un nodo con formato `(valor,ref)`; si un delimitador no coincide, `is` queda en fallo. */
    friend std::istream &operator >>(std::istream &is, GeneralNode<T> &node){
        readDelim(is, '(') && is >> streamValue(node.m_value) && readDelim(is, ',') &&
            is >> node.m_ref && readDelim(is, ')');
        return is;
    }
};

#endif // __GENERAL_NODE_H__