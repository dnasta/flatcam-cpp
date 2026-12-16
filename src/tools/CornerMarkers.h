/**
 * @file CornerMarkers.h
 * @brief Marcas de esquina (port de `ToolCorners.add_markers`, `add_corners_geo` y `on_create_drill_object`,
 * `appTools/ToolCorners.py`).
 *
 * ### Origen en el original
 * `ToolCorners` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolCorners.py`): `add_markers` calcula las líneas de
 * cada esquina elegida de la caja del Gerber, `add_corners_geo` las agrega al cobre (en una apertura circular del grosor
 * de la marca) y `on_create_drill_object` arma un Excellon con un agujero donde se cruzan las marcas. La herramienta y
 * los objetos nuevos viven en `gui/tools/CornersTool.*`.
 *
 * ### Unidades
 * mm (las del Gerber).
 *
 * ### Verificación
 * `tests/tools/oracle_corners.py` ejecuta `add_markers`, `add_corners_geo` y `on_create_drill_object` originales:
 * semicruz y cruz, apertura existente y nueva, taladros; mismas líneas, aperturas y polígonos.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()` (`CornerMarkersFixed.*`): el número de la apertura nueva sale de
 * `max()` de los números como texto (ahora el máximo numérico); en una apertura nueva se engrosa con biseles (ahora
 * siempre con ingletes); y el botón "Reiniciar herramienta" no estaba conectado (GUI).
 */
#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/Shape.h"
#include "core/Types.h"
#include "parsers/Gerber.h"

namespace flatcam {

/** @brief Qué esquinas de la caja llevan marca. */
struct CornerSelection {
    bool topLeft{false};      ///< Arriba a la izquierda (`tl`).
    bool topRight{false};     ///< Arriba a la derecha (`tr`).
    bool bottomLeft{false};   ///< Abajo a la izquierda (`bl`).
    bool bottomRight{false};  ///< Abajo a la derecha (`br`).
    /** @brief Si hay alguna. @return `true` si sí. */
    bool any() const { return topLeft || topRight || bottomLeft || bottomRight; }
};

/**
 * @brief Las líneas de las marcas (dos por esquina: horizontal y vertical, en el orden tl, tr, bl, br): en "L" hacia
 * adentro (`s`, semicruz) o en cruz (`c`), corridas afuera de la caja el margen más medio grosor.
 *
 * Cada brazo mide @p length / 2 desde el punto de la esquina (la cruz va a ambos lados del punto, así que mide
 * @p length en total).
 * @param b La caja del Gerber. @param sel Esquinas. @param cross Cruz en vez de semicruz.
 * @param thickness Grosor, en mm. @param length Largo, en mm. @param margin Margen, en mm.
 * @return Las líneas (vacía si no hay esquinas).
 */
ShapeList cornerLines(const BoundingBox& b, const CornerSelection& sel, bool cross, double thickness, double length,
                      double margin);

/** @brief El Gerber con las marcas. */
struct CornersGerber {
    ShapeList solid;                             ///< Geometría sólida (`unary_union` del cobre y las marcas).
    ShapeList follow;                            ///< Geometría de seguimiento: la del Gerber más las líneas.
    std::map<std::string, Aperture> apertures;   ///< Aperturas, con las marcas en la de su grosor.
};

/**
 * @brief `add_corners_geo`: las marcas se engrosan medio grosor (`steps` segmentos por cuarto de círculo) y se agregan a
 * la apertura circular de ese tamaño, si hay una (con esquinas en inglete), o a una nueva con el número siguiente al
 * mayor (el máximo numérico, desde 10; el original comparaba los números como texto y engrosaba con biseles).
 * @param g El Gerber (no se modifica). @param lines Las líneas (de `cornerLines`). @param thickness Grosor, en mm.
 * @param steps `gerber_circle_steps`.
 * @return El Gerber nuevo.
 * @throws GeometryError Si GEOS falla.
 */
CornersGerber addCornerMarkers(const Gerber& g, const ShapeList& lines, double thickness, int steps = 64);

/**
 * @brief `on_create_drill_object`: un agujero en cada esquina elegida (tl, tr, bl, br), donde se cruzan las marcas.
 * @param b La caja. @param sel Esquinas. @param thickness Grosor, en mm. @param margin Margen, en mm.
 * @return Los agujeros, en el orden tl, tr, bl, br.
 */
std::vector<Point2D> cornerDrills(const BoundingBox& b, const CornerSelection& sel, double thickness, double margin);

}  // namespace flatcam
