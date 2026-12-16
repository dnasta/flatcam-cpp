/**
 * @file SolderPaste.h
 * @brief Pasta de soldar (port de `ToolSolderPaste.on_create_geo` y de `CNCjob.generate_gcode_from_solderpaste_geo` /
 * `create_soldepaste_gcode`): el recorrido de dispensado sobre cada pad y su G-code con el postprocesador Paste_1.
 *
 * ### Origen en el original
 * `ToolSolderPaste.on_create_geo` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolSolderPaste.py`) arma, para cada
 * boquilla de la tabla, los trazos de dispensado sobre los pads de la máscara; `CNCjob.generate_gcode_from_solderpaste_geo`
 * y `create_soldepaste_gcode` (`camlib.py`) los convierten en G-code con las órdenes de `SolderPastePreprocessor`
 * (`Paste_1`, interfaz propia de `appPreProcessor.py`). La tabla de boquillas, el objeto Geometría y el CNC Job se
 * crean en `gui/tools/SolderPasteTool.*`.
 *
 * ### Unidades
 * mm (o pulgadas si la aplicación está en pulgadas: @p mm decide el redondeo de las diagonales).
 *
 * ### Verificación
 * `tests/tools/oracle_solderpaste.py` ejecuta `on_create_geo` y `generate_gcode_from_solderpaste_geo` originales con
 * Paste_1 sobre la máscara del dosificador: los mismos trazos (como conjunto: cambia el orden de los pads) y el mismo
 * G-code (con empates de `rtree`, como conjunto de líneas).
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()`: si la boquilla no entra en el pad, el original reusa el trazo del
 * pad anterior (ahora no hay trazo y el pad pasa a la boquilla siguiente); con `cncjob_coords_type = G91` escribía
 * coordenadas incrementales bajo el `G90` de la cabecera de Paste_1 (ahora siempre absolutas). El nombre del CNC Job
 * (`<objeto>_cnc_solderpaste`) se corrige en la GUI.
 */
#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "cam/Preprocessor.h"
#include "core/Shape.h"

namespace flatcam {

/** @brief Una boquilla de la Geometría de pasta: su número, su diámetro y los trazos. */
struct PasteTool {
    int uid;           ///< Número de la herramienta de la tabla.
    double dia;        ///< Diámetro (redondeado a los decimales).
    ShapeList paths;   ///< Trazos de dispensado.
};

/** @brief Resultado de @ref solderPasteGeometry. */
struct PasteGeometry {
    std::vector<PasteTool> tools;  ///< Las boquillas, de la más grande a la más chica.
    std::string error;             ///< Vacío si salió bien; si no, el mensaje del original (no se crea la Geometría).
};

/**
 * @brief `on_create_geo`: para cada pad (el exterior de cada polígono del Gerber) la diagonal más larga dentro del pad
 * o, si las dos miden lo mismo (redondeadas a 1 decimal en mm), la línea media del lado largo; recortada al pad
 * achicado medio diámetro. Las boquillas van de la más grande a la más chica; un pad donde no entra queda para la
 * siguiente.
 *
 * Mensajes de error (en inglés, como el original): `"No Nozzle tools in the tool table."` si ninguna boquilla tiene
 * diámetro positivo; `"Cancelled. Empty file, it has no geometry"` si ninguna boquilla produjo trazos; y `"Some or all
 * pads have no solder due of inadequate nozzle diameters..."` si al terminar con todas las boquillas quedaron pads sin
 * trazo.
 * @param solid La geometría sólida del Gerber. @param nozzles Número y diámetro de cada boquilla de la tabla, en
 * orden. @param decimals `app.decimals`. @param mm Unidades en mm (con pulgadas la comparación de diagonales usa 2
 * decimales en vez de 1).
 * @return Las boquillas con sus trazos, o el error (puede traer boquillas y a la vez un error: pads sin cubrir).
 * @throws GeometryError Si GEOS falla.
 */
PasteGeometry solderPasteGeometry(const ShapeList& solid, const std::vector<std::pair<int, double>>& nozzles,
                                  int decimals, bool mm);

/**
 * @brief `generate_gcode_from_solderpaste_geo`: el G-code de una boquilla (el trazo más cercano cada vez).
 *
 * Arma la cabecera (`startCode`, `spindleOffCode`, `toolchangeCode`), recorre los trazos desde (0, 0) eligiendo siempre
 * el de extremo más cercano (`EndpointStorage`, que ante un empate toma el primero insertado) y escribe por cada uno la
 * secuencia de Paste_1 (bajar, dispensar, subir); un trazo de un solo punto se dispensa en el lugar. Cierra con
 * `liftCode` y `endCode`.
 * @param paths Los trazos. @param p Los parámetros (los de pasta de la herramienta y `toolC`); se pasa por valor porque
 * se le escriben `x` e `y` en cada orden. @param g90 `cncjob_coords_type` == `G90`; con las correcciones activas se
 * ignora y siempre se escribe en absolutas.
 * @return El G-code, una orden por línea.
 */
std::string solderPasteGcode(const ShapeList& paths, PreprocessorParams p, bool g90);

}  // namespace flatcam
