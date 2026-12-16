/**
 * @file NccTool.h
 * @brief Herramienta NCC (limpieza de cobre): quita el cobre sobrante (port de `appTools/ToolNCC.py`).
 *
 * ### Origen en el original
 * `ToolNCC` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolNCC.py`): `set_tool_ui`, `build_ui`, `on_tool_add`,
 * `form_to_storage`, `on_ncc_click` y `clear_copper` / `clear_copper_rest`. El cálculo (región a limpiar, aislamiento,
 * `clear_polygon*`, `paint_connect`, resto) está en `src/tools/Ncc.*` sin Qt; acá van el panel, la tabla y la creación de
 * `<objeto>_ncc`.
 *
 * ### Qué soporta
 * Métodos Estándar, Semilla, Líneas y Combo; "Resto" (`gen_clear_area_rest`); selección "Sí mismo", "Selección de
 * área" (rectángulos o polígonos con `CanvasPicker`) y "Objeto de referencia"; la operación "Aislamiento"
 * (`tools_ncc_operation` = `iso`, que solo edita el tipo de fresado); el botón "Óptimo" y la casilla "Comprobar validez"
 * (diámetro seguro); la base de datos de herramientas; la tecla T (`onToolAdd`) y Supr (`onToolDelete`).
 *
 * ### Desvíos y errores del original (sección 14)
 * - Se calcula en el hilo de la interfaz con `BusyScope` (el original usa un hilo de trabajo).
 * - Corregido detrás de `reproduceOriginalBugs()`: al agregar desde la base el original copia los `tools_iso_*` y no los
 *   `tools_ncc_*`, y la comparación del objetivo de la base es contra un texto.
 * - La tecla Q convierte los campos y la tabla (`scaleUnits`; el original los deja en las unidades viejas).
 *
 * ### Verificación
 * `oracle_ncc.py`, `oracle_ncc_isolation.py`, `oracle_rest_machining.py`, `oracle_clearing_methods.py` y
 * `oracle_safe_tooldia.py`; de punta a punta contra el `.nc` de "luz de noche" (272 trazados = 272, `tests/test_luz_de_noche.cpp`).
 */
#pragma once

#include <optional>

#include "io/JsonValue.h"

#include <map>

#include "gui/generated/NccToolUIBase.h"
#include "gui/tools/ClearingTools.h"
#include "gui/tools/ToolInfo.h"

namespace flatcam::gui {

class App;
class FlatCAMObj;

/**
 * @brief Panel y lógica de NCC.
 *
 * Como el original: elige un Gerber o una Geometría (el activo si hay uno), arma la tabla con las herramientas de fábrica
 * (`tools_ncc_tools` = "1.0, 0.5"), guarda los parámetros de cada herramienta al editarlos y "Generar geometría" limpia
 * toda la región sin cobre con cada herramienta elegida, en el orden de la tabla, y crea `<objeto>_ncc`.
 *
 * Métodos Estándar, Semilla, Líneas y Combo; con "Resto" las herramientas limpian, de mayor a menor, lo que dejó la
 * anterior (`gen_clear_area_rest`).
 *
 * Selección "Sí mismo", "Selección de área" (rectángulos o polígonos con el mouse) u "Objeto de referencia".
 *
 * Desvíos conscientes: la verificación del diámetro seguro solo informa (como el original) y el cálculo corre en el hilo
 * de la interfaz con el indicador "Ocupado".
 */
class NccTool : public NccToolUIBase {
    Q_OBJECT
public:
    /**
     * @brief Botón "Óptimo" (`on_find_optimal_tooldia`): calcula el diámetro seguro del Gerber elegido y lo pone en el
     * campo de la herramienta nueva.
     * @return El diámetro encontrado, o nada si no se pudo calcular.
     */
    std::optional<double> findOptimalToolDia();
    /** @brief Crea el panel y conecta sus controles (tabla, métodos, selección y botones). @param app Aplicación. @param parent Widget padre. */
    explicit NccTool(App* app, QWidget* parent = nullptr);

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

    /** @brief Limpia el cobre (`on_ncc_click` → `clear_copper`). @return La Geometría creada, o `nullptr` si falló. */
    FlatCAMObj* clearCopper();

    /**
     * @brief Limpia el cobre de una región (`clear_copper` con la selección ya resuelta).
     * @param src Objeto de origen.
     * @param geometry Cobre.
     * @param ids Herramientas elegidas.
     * @param region Región con el margen ("Selección de área" u "Objeto de referencia"), o nada para "Sí mismo".
     * @return La Geometría creada, o `nullptr`.
     */
    FlatCAMObj* clearRegion(FlatCAMObj* src, const ShapeList& geometry, const std::vector<int>& ids,
                            const std::optional<Shape>& region);

    /** @brief Herramientas de la tabla (`ncc_tools`). @return El almacén. */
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
    void onTypeObjChanged();
    void onRestMachiningCheck(bool state);
    void onToggleReference();
    void updateUi();
    /// form_to_storage: el campo @p w que cambió pasa a las herramientas elegidas (solo ese, como el original).
    void formToStorage(QObject* w);
    void rebuild();

    App* app_;
    std::map<int, ClearingTool> tools_;
    bool muted_{false};
};

}  // namespace flatcam::gui
