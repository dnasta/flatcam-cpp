/**
 * @file ProjectFile.h
 * @brief Lectura y escritura de proyectos de FlatCAM (`.FlatPrj`): JSON, comprimido con XZ/LZMA o no.
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/app_Main.py` (`App.save_project`, `App.open_project`, `App.save_project_slot`):
 * `json.dumps(d, default=to_dict, indent=2, sort_keys=True)` y `lzma.open(filename, "w", preset=...)` para guardar;
 * `json.loads` sobre el archivo (descomprimido con `lzma` si hace falta) para abrir. Los objetos que se guardan
 * (`to_dict` / `from_dict`) están en `gui/ProjectIO.*`; este archivo solo trata el JSON y la compresión.
 *
 * ### Qué hace y qué no
 * - **Leer:** detecta el encabezado XZ (`FD 37 7A 58 5A 00`) y descomprime en streaming con liblzma; interpreta el JSON
 *   de Python (incluidos `NaN`, `Infinity`, `-Infinity`, escapes de la forma barra-u-XXXX con pares sustitutos y un sustituto suelto,
 *   que se conserva como en Python); permite **descartar** partes sin guardarlas (`JsonSkipFn`). El anidamiento está
 *   limitado a 1.000 niveles (error "maximum recursion depth exceeded", como `RecursionError` de Python): un archivo
 *   malicioso no desborda la pila.
 * - **Escribir:** idéntico byte a byte a `json.dumps(indent=2, sort_keys=True)` (`ensure_ascii`, números con el texto
 *   que traen), comprimido con XZ (CRC64) con el nivel de `global_compression_level`.
 * - **No** valida el contenido de un proyecto ni conoce los objetos.
 *
 * ### Unidades
 * No aplica (los números van tal cual).
 *
 * ### Verificación
 * `tests/test_project_file.cpp` (`ProjectFile.*`, `ProjectFileCompact.*`, `GuiProject.CompactFormat*`): el escritor
 * reproduce byte por byte el JSON de Python del proyecto real reducido de "luz de noche", y los proyectos guardados con
 * la casilla de compatibilidad los abre el FlatCAM original (`tests/tools/check_project_in_original.py`).
 *
 * ### Desvíos conscientes
 * - El **formato compacto** (ver la clase) no lo abre el FlatCAM original; la casilla "Guardar compatible con FlatCAM
 *   original" (`global_project_compat`) escribe como el original.
 * - Un byte que no es UTF-8 válido (un comentario en latin-1 dentro de un texto) se escribe como el carácter de latin-1
 *   (escape barra-u-00XX) sin comerse los bytes siguientes; `0x7F` se escribe como escape barra-u-007f, como `json.dumps`.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Ninguno propio de este archivo.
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
 * `solid_geometry`). Devuelve `true` para saltearlo: queda como nulo. Lo usa `gui/ProjectIO` para no cargar
 * `gcode_parsed` ni las copias de geometría que no se usan (un proyecto real de 1,7 GB entra en 1,8 GB de memoria).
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
     *
     * La lectura es en streaming (bloques de 1 MB): no hace falta tener el JSON entero en memoria.
     * @param path Ruta del archivo.
     * @param[out] root El documento.
     * @param[out] error Motivo si falla ("no se pudo abrir ...", error de sintaxis, XZ dañado...).
     * @param skip Valores a descartar (opcional).
     * @return `true` si se pudo leer.
     * @note No lanza excepciones: todo error se informa por @p error.
     */
    static bool read(const std::string& path, JsonValue& root, std::string& error, const JsonSkipFn& skip = {});

    /**
     * @brief Interpreta un texto JSON (el mismo analizador que `read`, sin descompresión).
     * @param text Texto.
     * @param[out] root El documento.
     * @param[out] error Motivo si falla.
     * @param skip Valores a descartar (opcional).
     * @return `true` si es JSON válido (con texto de más al final es un error).
     */
    static bool parse(const std::string& text, JsonValue& root, std::string& error, const JsonSkipFn& skip = {});

    /**
     * @brief Texto JSON como `json.dumps(value, indent=2, sort_keys=True)` de Python (claves ordenadas, `ensure_ascii`).
     *
     * Los números se escriben con su texto original, los textos con escapes barra-u-XXXX para lo que no es ASCII imprimible (con
     * pares sustitutos fuera del plano básico) y la sangría es de 2 espacios.
     * @param value Documento.
     * @param sortKeys `false` para el orden de inserción (`json.dump(..., indent=2)` sin `sort_keys`).
     * @param compact `true` para el formato compacto (referencias a las cadenas largas repetidas, ver la clase).
     * @return El texto.
     */
    static std::string dump(const JsonValue& value, bool sortKeys = true, bool compact = false);

    /**
     * @brief Guarda un proyecto.
     *
     * Escribe `dump(root, true, compact)`, sin comprimir o con XZ (`lzma_easy_encoder`, CRC64).
     * @param path Ruta.
     * @param root Documento.
     * @param compressed Comprimir con XZ (`global_save_compressed`).
     * @param level Nivel de compresión 0 a 9 (`global_compression_level`; se acota a ese rango).
     * @param[out] error Motivo si falla.
     * @param compact `true` para el formato compacto (ver la clase); `false` escribe como el original.
     * @return `true` si se pudo escribir.
     * @note El texto completo se arma en memoria antes de comprimirlo.
     */
    static bool write(const std::string& path, const JsonValue& root, bool compressed, int level, std::string& error,
                      bool compact = false);
};

}  // namespace flatcam
