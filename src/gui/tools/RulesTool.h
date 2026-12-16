/**
 * @file RulesTool.h
 * @brief Verificación de reglas (port de `ToolRulesCheck`, Alt+R) sobre `RulesCheck`: crea el Documento
 * `Rules_check_results` con el informe.
 *
* ### Origen en el original
 * `ToolRulesCheck` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolRulesCheck.py`): `execute`, los `check_*` y `on_tool_finished`. Los controles están en
 * `src/tools/RulesCheck.*` (sin Qt); acá van el panel y la creación del Documento con el informe HTML.
 *
 * ### Errores del original corregidos (sección 14, "Verificación de reglas")
 * Cobre-cobre y serigrafía-serigrafía hacían fallar todo; serigrafía-contorno usaba el valor de cobre-contorno; en el
 * tamaño de pistas y de agujeros solo entraba el primer objeto; el informe del anillo mínimo fallaba con un `Point`.
 * El título de la regla se pasa a mayúsculas como `str.upper()` (también las letras con tilde).
 *
 * ### Verificación
 * `oracle_rules.py` (12 casos) y `GuiFixed.RulesCopperToCopperAndSilkToOutline`.
 */
#pragma once

#include "gui/generated/RulesToolUIBase.h"
#include "gui/tools/ToolInfo.h"

namespace flatcam::gui {

class App;
class FlatCAMObj;

/** @brief El panel de Verificación de reglas. */
class RulesTool : public RulesToolUIBase {
    Q_OBJECT
public:
    /** @brief Crea el panel. @param app La aplicación. @param parent Padre. */
    explicit RulesTool(App* app, QWidget* parent = nullptr);
    /** @brief Nombre y pestaña. @return Los textos. */
    static ToolInfo info();
    /** @brief `set_tool_ui`. */
    void setToolUi();
    /** @brief `execute` + `on_tool_finished`. @return El Documento creado, o nulo. */
    FlatCAMObj* execute();

private:
    App* app_;
};

}  // namespace flatcam::gui
