/**
 * @file file_io.h
 * @ingroup core
 * @brief Escritura atómica, mensajes de error sin excepciones y lectura de registros `valor,ref` escritos a mano.
 */

#ifndef __FILE_IO_H__
#define __FILE_IO_H__
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include "general_node.h"

/**
 * @brief Anota el motivo de un error en `why` (si no es `nullptr`) y devuelve `false`.
 *
 * Las funciones de archivos no lanzan excepciones: devuelven `false` y explican el motivo con esto.
 */
inline bool failWith(std::string* why, const std::string& text) {
    if (why) *why = text;
    return false;
}

/**
 * @brief Escribe `path` de forma atómica: primero en `path.tmp` y, si todo salió bien, lo renombra.
 *
 * Si la escritura falla a la mitad, `path` conserva su contenido anterior y el temporal se borra.
 * No lanza excepciones: usa las versiones de `std::filesystem` con `std::error_code`.
 * @param path Archivo destino.
 * @param write Función que recibe el `std::ostream` del temporal y escribe en él.
 * @param why Si no es `nullptr`, recibe el motivo cuando falla.
 * @return `true` si `path` quedó con el contenido nuevo; `false` si no se pudo crear, escribir o renombrar.
 */
template <typename Writer>
[[nodiscard]] bool writeAtomically(const std::string& path, Writer write, std::string* why = nullptr) {
    std::string tmp = path + ".tmp";
    std::error_code error;
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) return failWith(why, "no se puede escribir " + path);
        write(out);
        out.flush();
        if (!out) {
            out.close();
            std::filesystem::remove(tmp, error);
            return failWith(why, "error al escribir " + path);
        }
    }   // aquí se cierra el temporal
    std::filesystem::rename(tmp, path, error);   // atómico dentro del mismo sistema de archivos
    if (error) {
        std::string reason = error.message();
        std::filesystem::remove(tmp, error);
        return failWith(why, "no se puede reemplazar " + path + ": " + reason);
    }
    return true;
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
