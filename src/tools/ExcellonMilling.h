/**
 * @file ExcellonMilling.h
 * @brief "Geometría de fresado" del panel de un Excellon: fresar los agujeros o las ranuras en vez de taladrarlos
 * (port de `ExcellonObject.generate_milling_drills` y `generate_milling_slots`, `appObjects/FlatCAMExcellon.py`).
 *
 * ### Origen en el original
 * `ExcellonObject.generate_milling_drills` y `generate_milling_slots` (`reference/FlatCAM_2024_4/FlatCAM/appObjects/
 * FlatCAMExcellon.py`). Ojo: `ToolMilling` no se instala en la 2024.4 (no está en `install_tools` y su botón del panel
 * está deshabilitado; usa la estructura vieja `self.drills`), así que el fresado que se usa es el de la sección
 * "Geometría de fresado" del panel del Excellon, que es lo que porta este archivo. La Geometría resultante la arma
 * `App::millExcellon` (GUI).
 *
 * ### Unidades
 * mm (o las del Excellon); los diámetros de las herramientas y de la fresa en la misma unidad.
 *
 * ### Verificación
 * `tests/tools/oracle_milling.py` ejecuta los dos métodos originales (con `ast`) sobre el PTH del usuario y dos Excellon
 * con ranuras (8 casos, incluidos la fresa igual al agujero, más grande y sin herramientas): mismos anillos vértice
 * por vértice con GEOS 3.12 y 3.15, también los errores.
 *
 * ### Errores del original
 * Ninguno corregido acá. Los comandos Tcl `milldrills` y `millslots` del original fallan siempre; el port los hace
 * fresar como el panel (sección 14 de AGENTS.md, en `shell/TclCommandsCam.cpp`).
 */
#pragma once

#include <string>
#include <vector>

#include "core/Shape.h"
#include "parsers/Excellon.h"

namespace flatcam {

/** @brief Resultado de fresar agujeros o ranuras. */
struct MillingResult {
    /** @brief Por qué no se generó. */
    enum class Error {
        None,            ///< Se generó.
        NoTools,         ///< No hay herramientas elegidas.
        ToolTooLarge     ///< La fresa es más grande que un agujero o una ranura.
    };
    Error error{Error::None};  ///< El error, si hubo.
    int tool{0};               ///< La herramienta que no admite la fresa (la primera que da `ToolTooLarge`).
    ShapeList rings;           ///< Los recorridos (anillos): la `solid_geometry` de la Geometría nueva.
    /** @brief Si se generó. @return `true` si sí. */
    bool ok() const { return error == Error::None; }
};

/**
 * @brief `generate_milling_drills`: el recorrido de la fresa dentro de cada agujero de las herramientas elegidas, el
 * contorno de `Point.buffer(radio del agujero - radio de la fresa)` (16 segmentos por cuarto de círculo, el valor por
 * defecto de Shapely); si los radios son iguales, `buffer(1e-7)`.
 *
 * Primero se verifica que la fresa no sea más grande que ninguna de las herramientas elegidas; recién después se
 * generan los anillos, herramienta por herramienta y agujero por agujero.
 * @param exc El Excellon. @param tools Las herramientas (números del archivo), en el orden de la tabla. Todas tienen
 * que existir en @p exc. @param tooldia Diámetro de la fresa, en mm.
 * @return El resultado (`NoTools` si @p tools está vacío; `ToolTooLarge` con la herramienta culpable en `tool`).
 * @throws std::out_of_range Si una herramienta de @p tools no está en el Excellon.
 */
MillingResult millDrills(const Excellon& exc, const std::vector<int>& tools, double tooldia);

/**
 * @brief `generate_milling_slots`: el recorrido dentro de cada ranura, el contorno de la línea de la ranura engrosada
 * `radio de la ranura - radio de la fresa + 0,0001` (los diámetros redondeados a @p decimals; con @p stepsPerCircle
 * segmentos por cuarto de círculo, como el original con `geo_steps_per_circle`).
 *
 * El 0,0001 compensa el error de redondeo al pasar de pulgadas a mm y al revés; con él la comparación de la fresa
 * contra la ranura admite 0,0001 de tolerancia. Si el engrosado es exactamente 0 se usa 1e-7.
 * @param exc El Excellon. @param tools Las herramientas. @param tooldia Diámetro de la fresa, en mm.
 * @param decimals `app.decimals`. @param stepsPerCircle `geometry_circle_steps`.
 * @return El resultado.
 * @throws std::out_of_range Si una herramienta de @p tools no está en el Excellon.
 */
MillingResult millSlots(const Excellon& exc, const std::vector<int>& tools, double tooldia, int decimals = 4,
                        int stepsPerCircle = 64);

}  // namespace flatcam
