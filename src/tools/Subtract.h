/**
 * @file Subtract.h
 * @brief Restar un objeto de otro (port de `ToolSub.aperture_intersection`, `new_gerber_object` y
 * `toolgeo_intersection`, `appTools/ToolSub.py`).
 *
 * ### Origen en el original
 * `ToolSub` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolSub.py`): `aperture_intersection` resta las figuras del
 * Gerber sustraendo de cada elemento de cada apertura del objetivo, `new_gerber_object` arma el objeto nuevo y
 * `toolgeo_intersection` resta Geometría de Geometría. La creación del objeto y el "Borrar origen" están en
 * `gui/tools/SubTool.*`.
 *
 * ### Unidades
 * Las del objeto (mm de forma habitual); la geometría sólida se engrosa y se achica 1e-7 de esas unidades para unir
 * fisuras.
 *
 * ### Verificación
 * `tests/tools/oracle_sub.py` ejecuta los tres métodos originales: cobre menos máscara y al revés, cobre menos logo, y
 * geometrías con y sin "Cerrar trayectos". Mismas aperturas, elementos y áreas. Hizo falta reproducir el `MultiPolygon`
 * de Shapely 1.8, que de un `MultiPolygon` dentro de la lista se queda solo con la primera parte.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()` (`SubtractFixed.*`): Geometría menos Geometría nunca crea nada;
 * cada figura del sustraendo se resta por separado (ahora la unión de las que tocan); un elemento cubierto entero queda
 * como estaba (ahora desaparece); de un elemento partido solo entra el primer polígono, y si es el primero de la lista
 * falla (ahora entran todas las partes); la geometría sólida perdía lo borrado (LPC) del objetivo; lo que no se tocó
 * perdía su trazo de seguimiento.
 */
#pragma once

#include <map>
#include <string>

#include "core/Shape.h"
#include "parsers/Gerber.h"

namespace flatcam {

/** @brief El Gerber restado. */
struct SubtractGerberResult {
    std::map<std::string, Aperture> apertures;  ///< Las aperturas que quedaron con geometría (y la "0" con lo modificado).
    ShapeList solid;                            ///< Geometría sólida (las figuras engrosadas y achicadas 1e-7).
    bool failed{false};                         ///< El original falla al armar la geometría (no crea el objeto).
};

/**
 * @brief Gerber menos Gerber: cada elemento de cada apertura del objetivo pierde lo que tapan las figuras sólidas
 * (y de borrado) del sustraendo. Los elementos sin cambios quedan en su apertura; los modificados pasan a la apertura "0"
 * (tipo `REG`). Los elementos nuevos solo llevan su figura sólida y de borrado (no la de seguimiento), como el original.
 *
 * Errores del original que se reproducen (con `reproduceOriginalBugs()` activo): cada figura del sustraendo se resta por
 * separado y el resultado es la unión de esas restas (con dos figuras superpuestas sobre un elemento, no se resta lo que
 * tapa cada una); un elemento que queda vacío no cuenta como modificado y queda como estaba; al armar la geometría
 * sólida, de un elemento que quedó partido en varios polígonos solo entra el primero (el `MultiPolygon` de Shapely 1.8), y
 * si es el primer elemento, falla (`SubtractGerberResult::failed`). Con las correcciones activas (la aplicación) se resta
 * la unión de las figuras que tocan, el elemento cubierto desaparece, entran todas las partes, los elementos sin cambios
 * conservan su trazo y la geometría sólida se arma en el orden del archivo (`ApertureGeometry::seq`) restando lo borrado.
 *
 * @param target El objetivo. @param sub El sustraendo. @return El resultado; las aperturas sin elementos se descartan.
 * @throws GeometryError Si GEOS falla en una resta o una unión.
 * @note No modifica ninguno de los dos Gerber.
 */
SubtractGerberResult subtractGerber(const Gerber& target, const Gerber& sub);

/**
 * @brief Geometría menos Geometría (`toolgeo_intersection`): con @p closePaths, la unión de todo menos el sustraendo (una
 * figura); si no, los anillos de cada polígono y cada línea, de a uno, menos el sustraendo (quedan líneas).
 * @param geo La geometría del objetivo. @param subUnion La unión del sustraendo. @param closePaths "Cerrar trayectos".
 * @return Las figuras resultantes (las vacías no se agregan). Los tipos que no son polígono ni línea se ignoran.
 * @throws GeometryError Si GEOS falla.
 */
ShapeList subtractGeometry(const ShapeList& geo, const Shape& subUnion, bool closePaths);

}  // namespace flatcam
