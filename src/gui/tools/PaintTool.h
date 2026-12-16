/**
 * @file PaintTool.h
 * @brief Herramienta Paint: cubre los polígonos de un objeto con trayectorias (port de `appTools/ToolPaint.py`).
 *
 * ### Origen en el original
 * `ToolPaint` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolPaint.py`): `set_tool_ui`, `build_ui`, `on_tool_add`,
 * `on_paint_button_click`, `paint_polygon_worker`, `paint_geo` y `paint_geo_rest`. El cálculo está en `src/tools/Paint.*`
 * (sin Qt); acá van el panel, la tabla y la creación de `<objeto>_mt_paint`.
 *
 * ### Qué soporta
 * Selección "Todos", "Selección de polígono" (clics), "Selección de área" y "Objeto de referencia"; métodos Estándar,
 * Semilla, Líneas, "Líneas láser" (solo con un Gerber; con una Geometría, si estaba elegido pasa a Combo) y Combo;
 * "Resto"; la base de datos de herramientas; la tecla T y Supr.
 *
 * ### Desvíos y errores del original (sección 14)
 * - Las herramientas nuevas usan la forma "C1" de las preferencias; el original las crea con forma "V" (corregido
 *   detrás de `reproduceOriginalBugs()`).
 * - Las rarezas del método "Líneas láser" (regiones, macros y trazos de una sola línea) están en `src/tools/Paint.h`.
 * - Se calcula en el hilo de la interfaz con `BusyScope`.
 *
 * ### Verificación
 * `oracle_paint.py`, `oracle_laser_lines.py`, `oracle_clearing_methods.py`, `oracle_rest_machining.py` y, de punta a
 * punta, el Logo de "luz de noche" (72 trazados y 13.553 puntos iguales; `tests/test_luz_de_noche.cpp`).
 */
#pragma once

#include "io/JsonValue.h"

#include <map>

#include "gui/generated/PaintToolUIBase.h"
#include "gui/tools/ClearingTools.h"
#include "gui/tools/ToolInfo.h"

namespace flatcam::gui {

class App;
class FlatCAMObj;

/**
 * @brief Panel y lógica de Paint.
 *
 * Como el original: elige un Gerber o una Geometría (el activo si hay uno), arma la tabla de herramientas con los
 * valores de fábrica (`tools_paint_*`), guarda los parámetros de cada herramienta al editarlos y "Generar geometría"
 * pinta todos los polígonos con cada herramienta elegida, en el orden de la tabla, y crea `<objeto>_mt_paint`.
 *
 * Selección "Todos", "Selección de polígono" (clics en el canvas), "Selección de área" (rectángulos o polígonos) u
 * "Objeto de referencia". Métodos Estándar, Semilla, Líneas y Combo; con "Resto" las herramientas pintan, de mayor a menor, lo que dejó la
 * anterior (`job_rest_clear`).
 *
 * Desvíos conscientes: el cálculo corre en el hilo de la interfaz con el indicador "Ocupado" y el método "Líneas láser"
 * solo se ofrece con un Gerber.
 */
class PaintTool : public PaintToolUIBase {
    Q_OBJECT
public:
    /** @brief Crea el panel. @param app Aplicación. @param parent Widget padre. */
    explicit PaintTool(App* app, QWidget* parent = nullptr);

    /** @brief Nombre y título de la pestaña. @return Los datos. */
    static ToolInfo info();

    /** @brief Prepara la herramienta al abrirla (`set_tool_ui`). */
    void setToolUi();

    /**
     * @brief Cambia de unidades lo que ya tiene el panel (los campos con dimensiones y la tabla de herramientas), al
     * cambiar las unidades de la aplicación (corregido, sección 14: el original los deja como estaban).
     * @param factor 25,4 o 1 / 25,4.
     */
    void scaleUnits(double factor);

    /**
     * @brief `self.units` de la herramienta: vacío hasta que se abre por primera vez (lo usan los avisos de `paint` de la
     * consola Tcl, que pasan por `paint_geo`).
     * @return Las unidades en mayúsculas, o vacío.
     */
    const QString& toolUnits() const { return units_; }

    /**
     * @brief Pinta (`on_paint_button_click`). Con "Selección de polígono" o "Selección de área" empieza a elegir en el
     * canvas y pinta al terminar (devuelve `nullptr`).
     * @return La Geometría creada, o `nullptr` si falló o si se está eligiendo en el canvas.
     */
    FlatCAMObj* paint();

    /**
     * @brief Pinta unas figuras con las herramientas elegidas (`paint_geo`).
     * @param src Objeto de origen (para el nombre).
     * @param geometry Figuras a pintar.
     * @param ids Herramientas, en el orden de la tabla.
     * @return La Geometría creada, o `nullptr`.
     */
    FlatCAMObj* paintGeometry(FlatCAMObj* src, const ShapeList& geometry, const std::vector<int>& ids);

    /** @brief Herramientas de la tabla (`paint_tools`). @return El almacén. */
    const std::map<int, ClearingTool>& tools() const { return tools_; }

    /**
     * @brief Agrega una herramienta con los valores por defecto (`on_tool_default_add`).
     * @param dia Diámetro.
     * @return `false` si ya había una igual o el diámetro es cero.
     */
    bool addTool(double dia);
    /**
     * @brief Agrega una herramienta de la base de datos: la de fábrica y, encima, sus datos.
     * @param tool Herramienta de la base.
     * @param dia Diámetro.
     * @param prefix Prefijo de los datos propios que se copian (vacío: todos).
     * @return `true` si se agregó.
     */
    bool addDbTool(const JsonValue& tool, double dia, const std::string& prefix);
    /**
     * @brief Agregar una herramienta (`on_tool_add`): primero la busca en la base de datos de herramientas y, si no
     * está, agrega la de fábrica con ese diámetro. Lo usan el botón y la tecla T.
     * @param newDia Diámetro.
     */
    void onToolAdd(double newDia);
    /** @brief Borra las herramientas elegidas de la tabla (`on_tool_delete`): el botón y la tecla Supr. */
    void onToolDelete();

private:
    QString units_;  ///< `self.units`.
    void onTypeObjChanged();
    void onRestMachiningCheck(bool state);
    void fillReferenceCombo();
    void onSelection();
    void updateUi();
    /// form_to_storage: el campo @p w que cambió pasa a las herramientas elegidas (solo ese, como el original).
    void formToStorage(QObject* w);
    void rebuild();

    App* app_;
    std::map<int, ClearingTool> tools_;
    bool muted_{false};
};

}  // namespace flatcam::gui
