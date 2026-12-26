/**
 * @file GcodeDictionary.h
 * @brief Diccionario de comandos de código G (y de los dialectos de los postprocesadores): qué hace cada comando, sus
 *        parámetros y qué postprocesadores lo escriben.
 *
 * Es el único origen de los textos que muestran el editor de código G (tooltips, lista de comandos, buscador) y la
 * sección «Comandos de código G» de la Ayuda. Los textos están en inglés; la interfaz los traduce con `tr_()` a los 9
 * idiomas (`tools/gui_dump/port_strings.json`). No depende de Qt.
 *
 * Alcance: todos los comandos que escriben los 20 postprocesadores de FlatCAM (`tools/gen_gcode_usage.py` anota cuáles
 * los emiten) más los comunes del código G que el editor y el simulador entienden y que FlatCAM no genera (arcos,
 * planos, sondeo `G38.2`). Es una descripción de los comandos, no un intérprete: eso lo hace `GcodeSimulation`.
 */
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace flatcam {

/** @brief Un parámetro de un comando (`X`, `F`, `P`...). */
struct GcodeParam {
    std::string letter;  ///< La letra (`X`) o, en los comandos con argumentos por posición, el nombre (`n`).
    std::string name;    ///< Nombre corto, en inglés (`X position`).
    std::string desc;    ///< Qué significa, en inglés.
    bool optional{true};  ///< Si se puede omitir.
    bool positional{false};  ///< Argumento por posición (HPGL, ISEL...), no una palabra con letra.
    std::string example;     ///< Un valor de ejemplo (`10.5`).
};

/** @brief Un comando. */
struct GcodeCommand {
    std::string id;         ///< Clave canónica (`G1`, `M3`, `FASTABS`, `RZ` para el `Z x,y,z;` de Roland).
    std::vector<std::string> spellings;  ///< Cómo se escribe (`G01`, `G1`).
    std::string group;      ///< Grupo (`Motion`, `Spindle and tool`...), en inglés.
    std::string title;      ///< Nombre corto (`Linear move`).
    std::string summary;    ///< Una frase.
    std::string detail;     ///< Explicación detallada.
    std::vector<GcodeParam> params;  ///< Parámetros.
    std::vector<std::string> postprocessors;  ///< Postprocesadores de FlatCAM que lo escriben (vacío: no lo genera FlatCAM).
    std::string syntax;     ///< Forma general (`G01 X Y Z F`).
    std::string example;    ///< Ejemplo (`G01 X10.5 Y-3 F500`).
};

/** @brief Un trozo de una línea de código G. */
struct GcodeToken {
    /** @brief Clase de trozo. */
    enum class Kind {
        Comment,   ///< `(texto)` o `;texto`.
        Command,   ///< `G01`, `M3`, `T1`, `FASTABS`, `PU;`...
        Param,     ///< `X1.5`, `F500`... (palabra con letra y valor).
        Number,    ///< Valor suelto (argumento por posición).
        Other      ///< Lo que no se entiende.
    };
    Kind kind{Kind::Other};  ///< Clase.
    int start{0};            ///< Posición en la línea.
    int length{0};           ///< Largo.
    std::string text;        ///< El texto del trozo.
    const GcodeCommand* command{nullptr};  ///< En `Command`: su definición, si está en el diccionario.
};

/** @brief El diccionario (único, de solo lectura). */
class GcodeDictionary {
public:
    /** @brief El diccionario. @return La instancia. */
    static const GcodeDictionary& instance();

    /** @brief Todos los comandos, ordenados por grupo y código. @return La lista. */
    const std::vector<GcodeCommand>& commands() const { return commands_; }
    /** @brief Los grupos, en el orden en que se listan. @return Los nombres (en inglés). */
    std::vector<std::string> groups() const;

    /**
     * @brief Busca un comando por cómo se escribe.
     * @param word Una palabra como `G01`, `g1`, `M03`, `FASTABS` o `PU;` (sin distinguir mayúsculas; los ceros a la izquierda
     * no cuentan). @return Su definición, o nulo.
     */
    const GcodeCommand* find(std::string_view word) const;
    /** @brief Busca por clave canónica (`G1`). @param id Clave. @return La definición, o nulo. */
    const GcodeCommand* findById(std::string_view id) const;
    /** @brief El parámetro de un comando con esa letra. @param c Comando. @param letter Letra. @return El parámetro, o nulo. */
    static const GcodeParam* param(const GcodeCommand& c, char letter);

    /**
     * @brief Parte una línea en trozos.
     * @param line La línea (sin salto de línea). @return Los trozos: comentarios, comandos, parámetros y números.
     * Un `;` es comentario si abre la línea o va después de un espacio (salvo `;;^`, que es de Roland); pegado a un valor
     * (`PU;`, `V15.0;`) termina la orden. Las líneas sin comando propio (`X1 Y2`) devuelven solo parámetros.
     */
    static std::vector<GcodeToken> tokenize(std::string_view line);

    /**
     * @brief El comando que gobierna una línea: el primero que trae o, si solo tiene coordenadas, el último movimiento
     * (`G0`..`G3`) de las líneas anteriores (los movimientos son modales).
     * @param lines Las líneas del texto. @param index La línea (desde 0). @return Su definición, o nulo.
     */
    const GcodeCommand* governingCommand(const std::vector<std::string>& lines, int index) const;

    /** @brief Comandos que empiezan con un texto (para completar). @param prefix Comienzo (sin distinguir mayúsculas).
     * @return Los que coinciden, en el orden de la lista. */
    std::vector<const GcodeCommand*> withPrefix(std::string_view prefix) const;

    /** @brief Clave canónica de una palabra (`g01` -> `G1`, `pu;` -> `PU`). @param word Palabra. @return La clave. */
    static std::string canonical(std::string_view word);

private:
    GcodeDictionary();
    std::vector<GcodeCommand> commands_;
};

}  // namespace flatcam
