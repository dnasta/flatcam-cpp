/**
 * @file CutOutTool.h
 * @brief Herramienta de Corte: contorno con puentes alrededor de un Gerber o una Geometría (port de
 * `appTools/ToolCutOut.py`).
 */
#pragma once

#include <optional>

#include "io/JsonValue.h"

#include "gui/generated/CutOutToolUIBase.h"
#include "gui/tools/ToolInfo.h"

namespace flatcam::gui {

class App;
class FlatCAMObj;

/**
 * @brief Panel y lógica de la herramienta de Corte.
 *
 * Como el original: elige un Gerber o una Geometría (el activo si hay uno), y "Generar geometría de forma libre" o
 * "Generar geometría rectangular" crean `<objeto>_cutout`, una Geometría con una herramienta del diámetro elegido cuyos
 * parámetros son los `geometry_*` de fábrica con la Z de corte y la profundidad múltiple del panel (`cut_tool_dict`).
 * Con puentes finos agrega la herramienta 9999 con la Z de los puentes; con "mouse bites" crea además el Excellon
 * `<objeto>_mouse_bites` con los agujeros de los puentes.
 *
 * Desvíos conscientes: los puentes manuales, la base de datos de herramientas y el cursor grande no están todavía (sus
 * controles se ven pero no actúan).
 */
class CutOutTool : public CutOutToolUIBase {
    Q_OBJECT
public:
    /** @brief Crea el panel. @param app Aplicación. @param parent Widget padre. */
    explicit CutOutTool(App* app, QWidget* parent = nullptr);

    /** @brief Nombre y título de la pestaña. @return Los datos. */
    static ToolInfo info();

    /** @brief Prepara la herramienta al abrirla (`set_tool_ui`): objeto activo y valores de fábrica. */
    void setToolUi();

    /**
     * @brief Cambia de unidades lo que ya tiene el panel (los campos con dimensiones y la tabla de herramientas), al
     * cambiar las unidades de la aplicación (corregido, sección 14: el original los deja como estaban).
     * @param factor 25,4 o 1 / 25,4.
     */
    void scaleUnits(double factor);

    /** @brief Corte libre (`on_freeform_cutout`). @return La Geometría creada, o `nullptr` si falló. */
    FlatCAMObj* freeformCutout();

    /** @brief Corte rectangular (`on_rectangular_cutout`). @return La Geometría creada, o `nullptr` si falló. */
    FlatCAMObj* rectangularCutout();

private:
    /// update_ui(tool_dict): los parámetros del corte desde un diccionario (`tools_cutout_*`).
    void applyCutoutData(const JsonValue& data);
    double dia_value() const;
    void onTypeObjChanged();
    FlatCAMObj* cutout(bool rectangular);

    App* app_;
    /// cut_tool_dict: la herramienta que vino de la base (vacía con la de fábrica); pasa a la Geometría del corte.
    std::optional<JsonValue> dbTool_;
};

}  // namespace flatcam::gui
