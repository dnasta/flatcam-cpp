/**
 * @file SubTool.h
 * @brief Herramienta Restar (port de `appTools/ToolSub.py`).
 *
* ### Origen y verificación
 * `ToolSub` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolSub.py`): `on_subtract_gerber_click` y `on_subtract_geo_click`; el cálculo está en `src/tools/Subtract.*`.
 * Atajo Alt+W. `oracle_sub.py` ejecuta `aperture_intersection`, `new_gerber_object` y `toolgeo_intersection` originales.
 *
 * ### Errores del original corregidos (sección 14)
 * Geometría menos Geometría nunca creaba nada (con las correcciones crea `<objetivo>_sub`), cada figura del sustraendo se
 * restaba por separado, un elemento cubierto entero quedaba como estaba y de un elemento partido solo entraba el primer
 * polígono (`SubtractFixed.*`, `GuiFixed.SubtractGeometryFromGeometry`).
 */
#pragma once

#include "gui/generated/SubToolUIBase.h"
#include "gui/tools/ToolInfo.h"

namespace flatcam::gui {

class App;
class FlatCAMObj;

/**
 * @brief Panel y lógica de Restar: Gerber menos Gerber crea `<objetivo>_sub` (y, con "Borrar fuentes", borra los dos).
 *
 * Error del original que se reproduce con `reproduceOriginalBugs()` (corregido en la aplicación): Geometría menos
 * Geometría nunca crea nada. Si el sustraendo es "multigeo" avisa
 * que no puede serlo; si no, falla al copiar las herramientas del objetivo (`for key, v in tools[tool]` recorre las
 * claves de un diccionario como si fueran pares). Como las Geometrías del port no distinguen "multigeo", se toma como
 * tal a un sustraendo con más de una herramienta. La resta en sí está portada (`subtractGeometry`) para cuando se
 * corrija.
 */
class SubTool : public SubToolUIBase {
    Q_OBJECT
public:
    /** @brief Crea el panel. @param app Aplicación. @param parent Widget padre. */
    explicit SubTool(App* app, QWidget* parent = nullptr);
    /** @brief Nombre y título de la pestaña. @return Los datos. */
    static ToolInfo info();
    /** @brief Prepara la herramienta al abrirla (`set_tool_ui`). */
    void setToolUi();
    /** @brief "Restar" de Gerber (`on_subtract_gerber_click`). @return El Gerber nuevo, o `nullptr`. */
    FlatCAMObj* subtractGerber();
    /** @brief "Restar" de Geometría (`on_subtract_geo_click`). @return Siempre `nullptr`, como el original. */
    FlatCAMObj* subtractGeometry();

private:
    App* app_;
};

}  // namespace flatcam::gui
