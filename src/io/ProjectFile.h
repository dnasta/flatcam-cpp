/**
 * @file ProjectFile.h
 * @brief Lectura y escritura de proyectos de FlatCAM (`.FlatPrj`): JSON, comprimido con XZ/LZMA o no.
 */
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "io/JsonValue.h"

namespace flatcam {

/**
 * @brief Decide si un valor se descarta al leer, sin guardarlo en memoria.
 *
 * Recibe la ruta de claves hasta el valor (las listas aportan `"[]"`) y el objeto que lo contiene, con los miembros
 * ya leídos (las claves de los proyectos vienen ordenadas, así que por ejemplo `kind` ya está cuando llega
 * `solid_geometry`). Devuelve `true` para saltearlo: queda como nulo.
 */
using JsonSkipFn = std::function<bool(const std::vector<std::string>& path, const JsonValue& parent)>;

/**
 * @brief Lee y escribe los archivos de proyecto de FlatCAM.
 *
 * El original guarda `json.dumps(d, default=to_dict, indent=2, sort_keys=True)`, comprimido con `lzma.open` (formato
 * XZ) si `global_save_compressed` está activo (el valor por defecto). Un proyecto puede pesar más de un gigabyte sin
 * comprimir (el NCC por láser guarda tres copias de su geometría), por eso la lectura es en streaming y permite
 * descartar lo que no hace falta sin guardarlo. Las figuras van como `{"__class__": "Shply", "__inst__": "<WKT>"}`.
 *
 * **Formato compacto** (desvío consciente, el FlatCAM original no lo abre). Un proyecto guarda cada geometría varias
 * veces (la del objeto y la de cada herramienta, idénticas byte a byte): más del 90 % del archivo son esas cadenas WKT.
 * Con `compact` el escritor "registra", por orden de aparición en el documento (claves ordenadas), toda cadena valor
 * cuyo texto escrito entre las comillas mida 4096 bytes o más (las claves no cuentan); la primera aparición se
 * escribe normal y las siguientes iguales (mismo contenido) se escriben como el objeto `{"__ref__": N}`, con N el
 * ordinal (0, 1, 2...) de la cadena registrada. El lector hace el mismo registro, con el mismo umbral y en el mismo
 * orden, y reemplaza cada objeto cuyo único miembro es `__ref__` (un entero) por esa cadena, compartiendo la memoria
 * (`JsonValue::sharedString`). **Valores descartados:** el lector no sabe si una referencia apunta a una cadena que cae
 * en una parte que descarta (`JsonSkipFn`), así que registra también las cadenas largas descartadas (las lee a un
 * búfer, las comparte con una igual ya registrada y las libera al terminar la lectura); es la estrategia más simple y
 * correcta. En los proyectos reales no usa más memoria que antes (las copias descartadas son iguales a otras ya
 * guardadas y comparten el texto: medido, igual o menos pico), pero con muchas cadenas largas DISTINTAS dentro de lo
 * descartado el pico sube (un archivo sintético de 400 MB pasó de 3 a 546 MB). **Marca:** un documento que usa
 * referencias (o escapes) lleva como primera clave `"__compact__": true`; el lector solo interpreta `{"__ref__": N}`
 * como referencia después de verla, así que en un archivo compatible o viejo ese objeto es un dato común. Un objeto de
 * usuario con esa forma se escribe en el compacto como `{"__ref__": {"__literal__": X}}` y se lee de vuelta tal cual.
 * Un archivo sin referencias (viejo, o nuevo sin cadenas repetidas) es idéntico al formato de siempre.
 */
class ProjectFile {
public:
    /**
     * @brief Lee un proyecto (comprimido o no; se reconoce por el encabezado XZ).
     * @param path Ruta.
     * @param[out] root El documento.
     * @param[out] error Motivo si falla.
     * @param skip Valores a descartar (opcional).
     * @return `true` si se pudo leer.
     */
    static bool read(const std::string& path, JsonValue& root, std::string& error, const JsonSkipFn& skip = {});

    /**
     * @brief Interpreta un texto JSON.
     * @param text Texto.
     * @param[out] root El documento.
     * @param[out] error Motivo si falla.
     * @param skip Valores a descartar (opcional).
     * @return `true` si es JSON válido.
     */
    static bool parse(const std::string& text, JsonValue& root, std::string& error, const JsonSkipFn& skip = {});

    /**
     * @brief Texto JSON como `json.dumps(value, indent=2, sort_keys=True)` de Python (claves ordenadas, `ensure_ascii`).
     * @param value Documento.
     * @param sortKeys `false` para el orden de inserción (`json.dump(..., indent=2)` sin `sort_keys`).
     * @param compact `true` para el formato compacto (referencias a las cadenas largas repetidas, ver la clase).
     * @return El texto.
     */
    static std::string dump(const JsonValue& value, bool sortKeys = true, bool compact = false);

    /**
     * @brief Guarda un proyecto.
     * @param path Ruta.
     * @param root Documento.
     * @param compressed Comprimir con XZ (`global_save_compressed`).
     * @param level Nivel de compresión 0 a 9 (`global_compression_level`).
     * @param[out] error Motivo si falla.
     * @param compact `true` para el formato compacto (ver la clase); `false` escribe como el original.
     * @return `true` si se pudo escribir.
     */
    static bool write(const std::string& path, const JsonValue& root, bool compressed, int level, std::string& error,
                      bool compact = false);
};

}  // namespace flatcam
