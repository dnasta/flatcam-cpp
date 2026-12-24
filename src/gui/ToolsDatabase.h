/**
 * @file ToolsDatabase.h
 * @brief Base de datos de herramientas (`tools_db.FlatDB` de `appDatabase.py`): el archivo, las herramientas nuevas, la
 * búsqueda por diámetro al agregar una herramienta y cómo se aplican sus datos.
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appDatabase.py` (`ToolsDB2` y los bloques `on_tool_add_from_db_clicked` de
 * `ToolNCC`, `ToolPaint`, `ToolIsolation`, `ToolCutOut` y `GeometryObject.on_tool_add_from_db_clicked`): la búsqueda de una
 * herramienta con el mismo diámetro (o que lo cubre con su tolerancia `tol_min` / `tol_max`) y el destino elegido en
 * `tool_target`.
 *
 * ### Qué hace
 * Es la parte sin ventana de la base: la ruta del archivo (`tools_db.FlatDB` en la carpeta de datos), leer y guardar el
 * JSON (`json.dump` con sangría 2, en el orden de las herramientas), crear la herramienta nueva `new_tool_<n>` con las
 * preferencias, buscar por diámetro y copiar los datos de la herramienta encontrada a la del panel.
 *
 * ### Unidades
 * Las de la aplicación al buscar; la base guarda los números tal cual.
 *
 * ### Verificación
 * `GuiFixed.ToolsDatabaseIsSearchedByTheToolNumber` y `GuiAudit.ToolsDatabase*` (ver `ToolsDBTab.h`).
 *
 * ### Desvíos conscientes
 * En Geometría "Buscar y agregar" y "Borrar" son agregados del port (AGENTS.md 13, ítem 2).
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()`: NCC, Paint y Corte comparan el objetivo con un texto (el original nunca
 * encuentra: se comparan los números 5, 4 y 6); NCC copia además los `tools_ncc_*` y no los `tools_iso_*`; en Geometría la
 * búsqueda toma datos de la última herramienta recorrida y no de la encontrada.
 */
#pragma once

#include <QString>
#include <functional>
#include <optional>

#include "io/JsonValue.h"

namespace flatcam::gui {

struct ClearingTool;
}  // namespace flatcam::gui

namespace flatcam {
struct CustomTool;
}  // namespace flatcam

namespace flatcam::gui {

/**
 * @brief El archivo de la base (un objeto JSON: `"1": {...}, "2": {...}`, cada uno con `name`, `tooldia`, `offset`,
 * `offset_value`, `type`, `tool_type` y `data`).
 *
 * `data['tool_target']` es el índice del combo "Objetivo": 0 General, 1 Fresado, 2 Perforación, 3 Aislamiento, 4 Pintura,
 * 5 NCC, 6 Corte.
 */
class ToolsDatabase {
public:
    /** @brief Ruta del archivo (`tools_database_path`). @param dataPath Carpeta de datos. @return La ruta. */
    static QString fileName(const QString& dataPath);

    /** @brief Crea el archivo vacío (`{}`) si no existe, como al arrancar el original. @param dataPath Carpeta de datos. */
    static void ensureFile(const QString& dataPath);

    /**
     * @brief Lee la base.
     * @param path Ruta.
     * @param[out] db La base.
     * @param[out] error "Could not load the file." o "Failed to parse Tools DB file." (en inglés: se traducen al mostrarlos).
     * @return `true` si se pudo leer.
     */
    static bool load(const QString& path, JsonValue& db, QString& error);

    /**
     * @brief Guarda la base (`json.dump(..., indent=2)`, en el orden de las herramientas).
     * @param path Ruta.
     * @param db La base.
     * @return `true` si se pudo escribir.
     */
    static bool save(const QString& path, const JsonValue& db);

    /**
     * @brief Herramienta nueva de la base (`ToolsDB2.on_tool_add`): `new_tool_<n>` con las preferencias.
     * @param db La base (para numerar el nombre).
     * @param defaults Las opciones de la aplicación (`app.defaults`).
     * @return La herramienta.
     */
    static JsonValue newTool(const JsonValue& db, const JsonValue& defaults);

    /**
     * @brief Entrada de la base para una herramienta personalizada (agregado del port, `AGENTS.md` 15.5): parte de una
     * herramienta nueva con las preferencias y le pone el nombre, el diámetro, la forma y los avances, Z y velocidad de la
     * herramienta, más `custom_tool_id` (con eso los paneles que la usan saben de qué herramienta viene).
     * @param db La base (para numerar).
     * @param defaults Las opciones de la aplicación.
     * @param tool La herramienta personalizada (en mm y mm/min).
     * @param target Índice del objetivo (`tool_target`, 0 a 6).
     * @param factor Factor de longitudes: 1 en milímetros, 1 / 25,4 en pulgadas.
     * @return La entrada.
     */
    static JsonValue fromCustomTool(const JsonValue& db, const JsonValue& defaults, const CustomTool& tool, int target,
                                    double factor);

    /** @brief Resultado de buscar una herramienta por diámetro. */
    enum class Lookup {
        NotLoaded,   ///< No se pudo leer el archivo.
        ParseError,  ///< El archivo no es JSON.
        NotFound,    ///< Ninguna herramienta de ese objetivo tiene ese diámetro (ni lo cubre su tolerancia).
        Multiple,    ///< Más de una.
        Found        ///< Una sola.
    };

    /** @brief La búsqueda y la herramienta encontrada. */
    struct LookupResult {
        Lookup status{Lookup::NotFound};  ///< Resultado.
        JsonValue tool;                   ///< La herramienta (si @ref Lookup::Found).
        std::optional<double> updatedDia; ///< Diámetro de la base si se encontró por la tolerancia.
    };

    /**
     * @brief Busca por diámetro como `on_tool_add` de las herramientas: la del mismo diámetro (redondeado), o la que lo
     * cubre con su tolerancia `[tol_min, tol_max]`, entre las del objetivo que acepta @p targetMatches.
     * @param path Ruta del archivo.
     * @param targetMatches Si la herramienta sirve, según su `data['tool_target']`. El original compara con un número en
     *        Aislamiento y Fresado, y con un texto en NCC, Pintura y Corte (como se guardan números, ahí nunca encuentra).
     * @param truncatedDia Diámetro redondeado a 4 decimales.
     * @return El resultado.
     */
    static LookupResult lookup(const QString& path, const std::function<bool(const JsonValue&)>& targetMatches,
                               double truncatedDia);

    /**
     * @brief Aplica una herramienta de la base a una de Paint, NCC o Isolation: diámetro, desplazamiento, tipo, forma y los
     * datos (los de fresado y los de @p prefix; con @p prefix vacío, todos).
     * @param tool Herramienta de la base.
     * @param t Herramienta del panel.
     * @param prefix Prefijo de los datos propios que se copian (`tools_iso`), o vacío para copiar todos.
     */
    static void applyTo(const JsonValue& tool, ClearingTool& t, const std::string& prefix = {});
};

}  // namespace flatcam::gui
