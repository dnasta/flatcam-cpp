/**
 * @file IsolationTool.h
 * @brief Herramienta Isolation: recorridos alrededor de las pistas de un Gerber (port de `appTools/ToolIsolation.py`).
 *
 * ### Origen en el original
 * `ToolIsolation` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolIsolation.py`): `isolate`, `combined_normal`,
 * `combined_rest`, `generate_envelope`, `generate_rest_geometry`, `area_subtraction`, `area_intersection` y `poly2rings`.
 * El cálculo vive en `src/tools/Isolation.*` (sin Qt); acá van el panel, la tabla (`tools_iso_*`) y la creación de los
 * objetos de salida.
 *
 * ### Desvíos y errores del original (sección 14, "Isolation")
 * - La herramienta nueva tiene tipo `"           Iso"` (con espacios) y forma "V" en el original, y el rótulo "Ninguna
 *   herramienta seleccionada" lleva `color=#7777FF""`: se reproducen con `reproduceOriginalBugs()` y se corrigen en la
 *   aplicación.
 * - La selección por área y por polígono con el mouse usa `CanvasPicker`; con "Interiores", los agujeros se aíslan con
 *   diámetro negativo.
 * - Con pasadas separadas y un solo polígono el original falla al iterar y el port lo devuelve (sección 11, punto 11 de AGENTS.md).
 *
 * ### Verificación
 * `oracle_isolation.py` (27 escenarios) y `oracle_safe_tooldia.py`; con `B_Cu` real (vértice por vértice con GEOS 3.11).
 */
#pragma once

#include <optional>

#include "io/JsonValue.h"

#include <map>

#include "gui/generated/IsolationToolUIBase.h"
#include "gui/tools/ClearingTools.h"
#include "gui/tools/ToolInfo.h"

namespace flatcam::gui {

class App;
class FlatCAMObj;
class GerberObject;

/**
 * @brief Panel y lógica de Isolation, sobre el núcleo `flatcam::Isolation`.
 *
 * Como el original: tabla de herramientas con los valores de fábrica (`tools_iso_*`: una de 0,1 mm, una pasada, 10 %),
 * parámetros por herramienta y "Generar geometría": con "Combinar" crea `<objeto>_iso_combined` (o `_iso_rest` con
 * mecanizado de resto), con una herramienta por diámetro; sin combinar, un objeto por pasada
 * (`<objeto>_<diámetro>[_ext|_int]_iso[N]`). En el nivel Básico se ven las mismas opciones que en el original.
 *
 * Selección "Todos", "Selección de área" y "Selección de polígono" (con el mouse en el canvas; con "Interiores", los
 * agujeros) u "Objeto de referencia".
 *
 * Desvíos conscientes: el botón de buffer (`create_buffer_button`) todavía no actúa. La verificación del diámetro seguro
 * solo informa, como el original.
 */
class IsolationTool : public IsolationToolUIBase {
    Q_OBJECT
public:
    /**
     * @brief Botón "Óptimo" (`on_find_optimal_tooldia`): calcula el diámetro seguro del Gerber elegido y lo pone en el
     * campo de la herramienta nueva.
     * @return El diámetro encontrado, o nada si no se pudo calcular.
     */
    std::optional<double> findOptimalToolDia();
    /** @brief Crea el panel. @param app Aplicación. @param parent Widget padre. */
    explicit IsolationTool(App* app, QWidget* parent = nullptr);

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

    /** @brief Aísla el objeto elegido (`on_iso_button_click` → `isolate`). @return Los objetos creados. */
    std::vector<FlatCAMObj*> isolate();

    /**
     * @brief Aísla con la selección ya resuelta (`isolate`).
     * @param grb Gerber.
     * @param ids Herramientas elegidas.
     * @param geometry Figuras a aislar en lugar del cobre (polígonos elegidos u objeto de referencia), o nulo.
     * @param limitedArea Zona a la que se recortan los recorridos (selección de área), o vacía.
     * @param negativeDia Aislar hacia adentro (agujeros elegidos con "Interiores").
     * @return Los objetos creados.
     */
    std::vector<FlatCAMObj*> runIsolation(GerberObject* grb, const std::vector<int>& ids, const ShapeList* geometry,
                                          const ShapeList& limitedArea, bool negativeDia);

    /** @brief Herramientas de la tabla (`iso_tools`). @return El almacén. */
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
    void updateUi();
    /// form_to_storage: el campo @p w que cambió pasa a las herramientas elegidas (solo ese, como el original).
    void formToStorage(QObject* w);
    void rebuild();
    void onRestMachiningCheck(bool state);
    void onToggleReference();

    App* app_;
    std::map<int, ClearingTool> tools_;
    bool muted_{false};
    bool oldCombineState_{true};
};

}  // namespace flatcam::gui
