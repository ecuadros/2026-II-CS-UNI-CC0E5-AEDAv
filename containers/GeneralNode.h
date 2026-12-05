/**
 * @file GeneralNode.h
 * @ingroup containers
 * @brief Unidad logica de almacenamiento `(valor, referencia)` compartida por contenedores e iteradores.
 */

#ifndef __GENERAL_NODE_H__
#define __GENERAL_NODE_H__
#include <iostream>
#include <iomanip>
#include <string>
#include <type_traits>
#include "../types.h"

/**
 * @struct GeneralNode
 * @brief Encapsula un valor de tipo `T` y una referencia numerica `Ref`, con soporte de serializacion.
 * @tparam T Tipo de dato almacenado.
 */
template <typename T>
struct GeneralNode{
private:
    T   m_value;
    Ref m_ref;

public:
    GeneralNode() = default;
    GeneralNode(const T& value, Ref ref) : m_value(value), m_ref(ref) {}
    T    getValue() const { return m_value; }
    Ref  getRef()   const { return m_ref;   }
    T&   value()          { return m_value; }
    Ref& ref()            { return m_ref;   }

    using Delim = std::istream::char_type;

    friend std::ostream &operator <<(std::ostream &os, const GeneralNode<T> &node) {
        os << "(";
        if constexpr (std::is_same_v<T, std::string>) os << std::quoted(node.m_value);
        else os << node.m_value;
        return os << "," << node.m_ref << ")";
    }

    /**
     * @brief Deserializa una entrada `(valor,ref)` validando delimitadores obligatorios.
     * @param is Flujo de entrada origen.
     * @param node Nodo destino a poblar.
     * @return Referencia al flujo de entrada.
     */
    friend std::istream &operator >>(std::istream &is, GeneralNode<T> &node){
        Delim openDelim{};
        Delim sepDelim{};
        Delim closeDelim{};
        if (!(is >> openDelim) || openDelim != '(') {
            is.setstate(std::ios::failbit);
            return is;
        }
        if constexpr (std::is_same_v<T, std::string>) is >> std::quoted(node.m_value);
        else is >> node.m_value;
        if (!is || !(is >> sepDelim >> node.m_ref >> closeDelim) || sepDelim != ',' || closeDelim != ')') {
            is.setstate(std::ios::failbit);
        }
        return is;
    }
};

#endif
