/**
 * @file Panelize.h
 * @brief Panelizar: copias de un objeto en filas y columnas (port de `ToolPanelize.on_panelize`, `appTools/ToolPanelize.py`).
 *
 * ### Origen en el original
 * `ToolPanelize.on_panelize` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolPanelize.py`) con sus `job_init_excellon`
 * y `job_init_geometry`: calcula cuántas copias entran y a qué distancia, y arma el objeto nuevo copiando (con
 * `translate`) los agujeros y ranuras del Excellon, la geometría sólida y las aperturas de un Gerber, o la geometría de
 * cada herramienta de una Geometría. La herramienta y la creación del objeto están en `gui/tools/PanelizeTool.*`
 * (Alt+Z).
 *
 * ### Unidades
 * Las del objeto (mm de forma habitual).
 *
 * ### Verificación
 * `tests/tools/oracle_panelize.py` ejecuta `on_panelize` original completo con una interfaz simulada (8 casos): Gerber
 * como Gerber y como Geometría, restricción de área, Excellon con agujeros y ranuras, y Geometría con y sin "Optimizar".
 * Las copias, las aperturas, los agujeros y ranuras y la unión de los cortes coinciden.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos (`GuiFixed.PanelizeOptimizationDefaultAndGeometryAsGerber`): "Optimizar" queda siempre marcado (el valor
 * de las preferencias); una Geometría panelizada como Gerber da un Gerber vacío (ahora sus figuras van en la región
 * "0"); avisa "No object Box" con la referencia "caja". Además, en el comando Tcl `panelize` el original terminaba
 * siempre en un error de formato y borraba el Excellon.
 */
#pragma once

#include <algorithm>
#include <map>
#include <memory>

#include "core/Shape.h"
#include "core/Types.h"
#include "parsers/Excellon.h"
#include "parsers/Gerber.h"

namespace flatcam {

/** @brief Los parámetros del panel (`tools_panelize_*`). */
struct PanelizeSettings {
    double spacingColumns{0.0};  ///< Espacio entre columnas, en mm.
    double spacingRows{0.0};     ///< Espacio entre filas, en mm.
    int columns{1};              ///< Columnas.
    int rows{1};                 ///< Filas.
    bool constrain{false};       ///< Limitar el panel a un área.
    double constrainX{200.0};    ///< Ancho del área, en mm.
    double constrainY{290.0};    ///< Alto del área, en mm.
    bool optimize{true};         ///< Unir los tramos que se superponen (Geometrías).
};

/** @brief La grilla del panel: cuántas copias y a qué distancia. */
struct PanelLayout {
    int columns{1};          ///< Columnas (menos si no entran en el área).
    int rows{1};             ///< Filas.
    double stepX{0.0};       ///< Distancia entre columnas: ancho de la caja más el espacio.
    double stepY{0.0};       ///< Distancia entre filas.
    bool constrained{false}; ///< Si se redujeron las filas o columnas para entrar en el área.
};

/**
 * @brief Las filas, columnas y pasos del panel a partir de la caja de referencia (`box.bounds()`), con el ajuste al área.
 *
 * Con `constrain`, mientras el largo total (`ancho * columnas + espacio * (columnas - 1)`) supere el área se quita una
 * columna (y lo mismo con las filas). Con un paso nulo o negativo quitar columnas no achica nada, así que se para en
 * una (o en 0 si el área es negativa), para que no se desborde el contador.
 * @param box Caja de referencia. @param s Parámetros. @return La grilla.
 */
PanelLayout panelLayout(const BoundingBox& box, const PanelizeSettings& s);

/**
 * @brief `job_init_excellon`: las mismas herramientas con los agujeros y las ranuras de cada copia (fila por fila, de
 * abajo hacia arriba; en cada fila, de izquierda a derecha), con la geometría creada y los ceros y las unidades del original.
 * @param src El Excellon. @param l La grilla. @return El Excellon nuevo.
 */
std::unique_ptr<Excellon> panelizeExcellon(const Excellon& src, const PanelLayout& l);

/**
 * @brief `job_init_geometry` con un Gerber: la geometría sólida y la de cada apertura (sólida, de seguimiento y de borrado)
 * de cada copia. El resultado no tiene geometría de seguimiento general, como el original.
 *
 * Cada copia del panel sigue a la anterior en `ApertureGeometry::seq` (el orden del archivo que usa la exportación para
 * lo borrado con LPC); sin eso, el panel exportado ponía los agujeros antes que el cobre.
 * @param src El Gerber. @param l La grilla.
 * @param solid Sale la geometría sólida. @param apertures Salen las aperturas con su geometría.
 */
void panelizeGerber(const Gerber& src, const PanelLayout& l, ShapeList& solid, std::map<std::string, Aperture>& apertures);

/**
 * @brief `job_init_geometry` con una Geometría multiherramienta: la geometría de cada herramienta en cada copia; después
 * las líneas de cada herramienta se unen (`linemerge` y `unary_union`), antes acercadas entre sí con `snap(1e-7)` si
 * @p optimize, y van primero, seguidas de las demás figuras.
 * @param tools La geometría de cada herramienta. @param l La grilla. @param optimize "Optimizar".
 * @return La geometría de cada herramienta del panel.
 * @throws GeometryError Si GEOS falla.
 */
std::map<int, ShapeList> panelizeGeometryTools(const std::map<int, ShapeList>& tools, const PanelLayout& l, bool optimize);

/**
 * @brief Las copias de una lista de figuras (una Geometría de una sola herramienta o un Gerber como Geometría).
 * @param shapes Las figuras. @param l La grilla. @return Las figuras de todas las copias.
 */
ShapeList panelizeShapes(const ShapeList& shapes, const PanelLayout& l);

}  // namespace flatcam
