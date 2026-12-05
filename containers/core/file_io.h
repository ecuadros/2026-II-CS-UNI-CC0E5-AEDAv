/**
 * @file file_io.h
 * @ingroup core
 * @brief Apertura de archivos con error claro y lectura de registros `valor,ref` escritos a mano.
 */

#ifndef __FILE_IO_H__
#define __FILE_IO_H__
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include "general_node.h"

/** @brief Abre `path` para leer; lanza `std::runtime_error` si no se puede. */
inline std::ifstream openInput(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("no se puede abrir " + path);
    return in;
}

/** @brief Abre `path` para escribir (lo vacía); lanza `std::runtime_error` si no se puede. */
inline std::ofstream openOutput(const std::string& path) {
    std::ofstream out(path, std::ios::trunc);
    if (!out) throw std::runtime_error("no se puede escribir " + path);
    return out;
}

/** @brief Quita espacios, tabs y `\r` (archivos de Windows) a ambos lados. */
inline std::string trimText(const std::string& text) {
    size_t from = text.find_first_not_of(" \t\r");
    if (from == std::string::npos) return "";
    size_t to = text.find_last_not_of(" \t\r");
    return text.substr(from, to - from + 1);
}

/** @brief Resultado de leer una línea de registros. */
enum class RecordLine { Skip, Ok, Bad };

/**
 * @brief Lee una línea `valor` o `valor,ref` de un archivo de registros.
 *
 * Las líneas vacías y las que empiezan con `#` se saltan. Un `string` puede ir entre comillas
 * (para que lleve comas) o sin ellas (hasta la coma). Otros tipos se leen con su `operator>>`.
 * @param line Línea del archivo.
 * @param value Valor leído.
 * @param ref Ref leída; si la línea no la trae, no se modifica.
 * @param error Motivo, si la línea es inválida.
 * @return `Skip`, `Ok` o `Bad`.
 */
template <typename T>
RecordLine parseRecord(const std::string& line, T& value, Ref& ref, std::string& error) {
    std::string text = trimText(line);
    if (text.empty() || text[0] == '#') return RecordLine::Skip;

    std::istringstream ls(text);
    if constexpr (std::is_same_v<T, std::string>) {
        if (text[0] == '"') {
            ls >> std::quoted(value);
        } else {
            size_t comma = text.find(',');
            value = trimText(text.substr(0, comma));
            ls.seekg(comma == std::string::npos ? text.size() : comma);
        }
    } else {
        ls >> value;
    }
    if (!ls) { error = "valor invalido"; return RecordLine::Bad; }

    ls >> std::ws;
    if (ls.eof()) return RecordLine::Ok;   // sin ref
    if (ls.get() != ',') { error = "se esperaba ',' despues del valor"; return RecordLine::Bad; }
    if (!(ls >> ref)) { error = "ref invalida"; return RecordLine::Bad; }
    ls >> std::ws;
    if (!ls.eof()) { error = "texto de sobra al final"; return RecordLine::Bad; }
    return RecordLine::Ok;
}

#endif // __FILE_IO_H__
