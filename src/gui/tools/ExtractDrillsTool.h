/**
 * @file ExtractDrillsTool.h
 * @brief Herramienta Extraer taladros (port de `appTools/ToolExtractDrills.py`).
 *
* ### Origen y verificación
 * `ToolExtractDrills.on_extract_drills_click` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolExtractDrills.py`); el cálculo está en `src/tools/ExtractDrills.*`.
 * El atajo es Alt+E (el menú dice Alt+I, pero `keyPressEvent` usa E). `oracle_extract_drills.py` sobre los dos cobres del
 * usuario con los tres modos y los filtros.
 *
 * ### Errores del original corregidos (sección 14)
 * El primer agujero de cada herramienta no contaba (un solo pad no se extraía), un nombre sin punto quedaba vacío y al
 * abrir la herramienta el tipo de agujero no actualizaba los campos (`ExtractDrillsFixed.*`).
 */
#pragma once

#include "gui/generated/ExtractDrillsToolUIBase.h"
#include "gui/tools/ToolInfo.h"

namespace flatcam::gui {

class App;
class FlatCAMObj;

/**
 * @brief Panel y lógica de Extraer taladros: un Excellon con un agujero en cada flash de los pads elegidos de un Gerber,
 * con un diámetro fijo, el pad menos un anillo o una proporción del pad. El objeto se llama como el Gerber sin la
 * extensión (todo lo que sigue al último punto; sin punto, sin nombre, como el original).
 */
class ExtractDrillsTool : public ExtractDrillsToolUIBase {
    Q_OBJECT
public:
    /** @brief Crea el panel. @param app Aplicación. @param parent Widget padre. */
    explicit ExtractDrillsTool(App* app, QWidget* parent = nullptr);
    /** @brief Nombre y título de la pestaña. @return Los datos. */
    static ToolInfo info();
    /** @brief Prepara la herramienta al abrirla (`set_tool_ui`). */
    void setToolUi();
    /** @brief "Extraer taladros" (`on_extract_drills_click`). @return El Excellon nuevo, o `nullptr`. */
    FlatCAMObj* extract();

private:
    void onHoleSizeToggle(const QString& v);
    App* app_;
};

}  // namespace flatcam::gui
