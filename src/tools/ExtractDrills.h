/**
 * @file ExtractDrills.h
 * @brief Extraer taladros de los pads de un Gerber (port de `ToolExtractDrills.on_extract_drills_click`,
 * `appTools/ToolExtractDrills.py`).
 *
 * ### Origen en el original
 * `ToolExtractDrills.on_extract_drills_click` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolExtractDrills.py`):
 * recorre las aperturas del Gerber, filtra por tipo de pad (circular, oblongo, cuadrado, rectangular, otros), calcula el
 * diámetro del agujero y junta los destellos (`flash`) de cada apertura en las herramientas de un Excellon nuevo. El
 * objeto Excellon lo crea `gui/tools/ExtractDrillsTool.*` (atajo Alt+E, aunque el menú dice Alt+I).
 *
 * ### Unidades
 * mm (las del Gerber); los diámetros iguales se agrupan comparando `decimals` cifras.
 *
 * ### Verificación
 * `tests/tools/oracle_extract_drills.py` sobre los dos cobres del usuario con los tres modos y los filtros: mismas
 * herramientas, diámetros y agujeros.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()` (`ExtractDrillsFixed.*`): el primer agujero de cada herramienta no
 * cuenta para saber si se extrajo algo (un solo pad ahora se extrae); sin punto en el nombre del objeto el nombre
 * resultante queda vacío (GUI); al abrir la herramienta el tipo de agujero no actualiza los campos (GUI).
 */
#pragma once

#include <optional>
#include <vector>

#include "core/Types.h"
#include "parsers/Gerber.h"

namespace flatcam {

/** @brief Los parámetros de Extraer taladros (`tools_edrills_*`). */
struct ExtractDrillsSettings {
    /** @brief Cómo se calcula el diámetro de cada agujero. */
    enum class Mode {
        Fixed,        ///< Un diámetro fijo para todos (`fixed`).
        Ring,         ///< El pad menos dos veces el anillo de su tipo (`ring`).
        Proportional  ///< Una proporción del pad (`prop`).
    };
    Mode mode{Mode::Fixed};      ///< Modo.
    double fixedDia{0.5};        ///< Diámetro fijo, en mm.
    double ringCircular{0.2};    ///< Anillo de los pads circulares, en mm.
    double ringOblong{0.2};      ///< Anillo de los oblongos, en mm.
    double ringSquare{0.2};      ///< Anillo de los cuadrados, en mm.
    double ringRectangular{0.2}; ///< Anillo de los rectangulares, en mm.
    double ringOther{0.2};       ///< Anillo de los demás, en mm.
    double factor{50.0};         ///< Proporción, en %.
    bool circular{true};         ///< Incluir pads circulares (C).
    bool oblong{true};           ///< Incluir oblongos (O).
    bool square{true};           ///< Incluir cuadrados (R con lados iguales).
    bool rectangular{true};      ///< Incluir rectangulares.
    bool other{true};            ///< Incluir los demás (P, macros...).
    int decimals{4};             ///< `app.decimals`.
};

/** @brief Una herramienta del Excellon extraído. */
struct ExtractedTool {
    int id{1};                     ///< Número.
    double dia{0.0};               ///< Diámetro, en mm.
    std::vector<Point2D> drills;   ///< Agujeros (los flashes de los pads).
};

/**
 * @brief Las herramientas del Excellon con los agujeros de los flashes de los pads elegidos, en el orden de las
 * aperturas del archivo. Con los modos de anillo y proporcional los diámetros iguales (a @c decimals cifras) van en la
 * misma herramienta.
 *
 * Con `Fixed` hay una sola herramienta con todos los flashes de las aperturas que pasan los filtros. Con `Ring` y
 * `Proportional` el diámetro sale de la medida del pad (diámetro en C; el lado menor en O y R; la caja de la figura en
 * una macro `AM`; el tamaño en las demás) menos dos veces el anillo, o por el factor.
 *
 * Error del original (corregido si `reproduceOriginalBugs()` es falso): el primer agujero de cada herramienta no cuenta
 * para saber si se extrajo algo (el original crea la lista `solid_geometry` vacía con el primero y agrega desde el
 * segundo), así que si ninguna herramienta (ninguna apertura, en los modos de anillo y proporcional) tiene dos o más
 * agujeros, no se crea nada.
 * @param g El Gerber. @param s Parámetros.
 * @return Las herramientas, o vacío si no se extrajo nada ("No drills extracted").
 */
std::optional<std::vector<ExtractedTool>> extractDrills(const Gerber& g, const ExtractDrillsSettings& s);

}  // namespace flatcam
