/**
 * @file InvertGerber.h
 * @brief Invertir un Gerber: la caja del objeto, agrandada un margen, menos su cobre (port de
 * `ToolInvertGerber.on_grb_invert`, `appTools/ToolInvertGerber.py`).
 *
 * ### Origen en el original
 * `ToolInvertGerber.on_grb_invert` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolInvertGerber.py`): arma un rectángulo
 * con los límites del Gerber, lo engrosa con el margen y el tipo de esquina elegidos, le resta cada polígono de la
 * geometría sólida y deja el resultado en la apertura "0" de un Gerber nuevo (la creación del objeto la hace la capa de
 * la GUI, `gui/tools/InvertTool.*`).
 *
 * ### Unidades
 * Todo en las unidades del objeto (mm de forma habitual); el margen y los límites están en la misma unidad.
 *
 * ### Verificación
 * `tests/tools/oracle_invert.py` ejecuta el original sobre el contorno de "luz de noche" (con los tres tipos de esquina)
 * y el logo del dosificador. Con GEOS 3.12 es idéntico salvo una figura; con 3.15 la resta da otros vértices con la
 * misma geometría (menos de media micra cuadrada de diferencia).
 *
 * ### Errores del original
 * No hay ninguno que se corrija en esta herramienta: el comportamiento es el del original.
 */
#pragma once

#include "core/Shape.h"
#include "core/Types.h"

namespace flatcam {

/**
 * @brief Las figuras del Gerber invertido: la caja de @p bounds engrosada @p margin (con las esquinas de @p join y
 * @p steps segmentos por cuarto de círculo) menos cada polígono de @p solid, de a uno; un margen que redondeado a
 * @p decimals es 0 vale 1e-10, como el original.
 *
 * La resta se hace polígono por polígono (como el bucle del original), no con la unión de todos: el resultado puede
 * quedar en varias partes, y se devuelve cada una como una figura.
 *
 * @param solid La geometría sólida del Gerber (lista plana de polígonos). @param bounds Sus límites, en mm.
 * @param margin Margen que se le suma a la caja, en mm (puede ser 0 o negativo). @param join Tipo de esquina del
 * engrosado (redonda, inglete o bisel). @param steps `gerber_circle_steps`: segmentos por cuarto de círculo.
 * @param decimals `app.decimals`: decimales con los que se decide si el margen es "cero".
 * @return Los polígonos (la apertura "0" del Gerber nuevo); si la resta queda en una sola figura sin partes, esa
 *         figura (nunca una lista vacía, aunque la figura sea vacía).
 * @throws GeometryError Si GEOS falla al engrosar o restar.
 * @note Con `margin == 0` el original usa 1e-10 para que el engrosado no devuelva la caja sin cambios.
 */
ShapeList invertGerber(const ShapeList& solid, const BoundingBox& bounds, double margin, JoinStyle join, int steps = 64,
                       int decimals = 4);

}  // namespace flatcam
