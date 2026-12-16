/**
 * @file DrillingTool.h
 * @brief Herramienta de Perforación: genera el CNC Job de taladrado de un Excellon (port de `appTools/ToolDrilling.py`).
 *
 * ### Origen en el original
 * `ToolDrilling` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolDrilling.py`): `set_tool_ui`, `build_tool_ui`,
 * `on_cnc_button_click`, `process_slot_as_drills` y `on_tool_db_load` / `replace_tools`. El G-code lo arma
 * `CncJob::generateFromExcellon` (`src/cam/CncJob.*`) con el optimizador propio de agujeros (`PathOptimizer`, en lugar de
 * OR-Tools; decisión del usuario).
 *
 * ### Qué soporta
 * Los postprocesadores de Excellon (todos menos `hpgl`, que es solo para geometrías), las áreas de exclusión de la aplicación (`ExclusionAreasManager`),
 * el taladrado de ranuras como agujeros (nivel Avanzado), la carga automática desde la base de datos y el cambio de
 * herramienta.
 *
 * ### Desvíos y errores del original (sección 14 y 11.12 ac)
 * - Las herramientas se renumeran 1, 2, 3... en el orden de la tabla (`build_tool_ui`); con "no" el orden es el de
 *   definición en el archivo. Con dos herramientas del mismo diámetro el original las duplica (no se reproduce).
 * - La Z de viaje, la inicial, la de cambio y la final se controlan sin "machinist" (rondas 15 a 17 de la auditoría).
 * - "Taladrar ranuras" en una ranura diagonal y `replace_tools` con dos herramientas de un diámetro están corregidos
 *   detrás de `reproduceOriginalBugs()`.
 * - La tecla Q convierte los parámetros (`scaleUnits`; el original los deja y el G-code en pulgadas sale con las Z en mm).
 *
 * ### Verificación
 * `oracle_drill.py` (17 postprocesadores, áreas de exclusión), `oracle_drill_renumber.py` (`GuiDrillRenumber.*`),
 * `oracle_app_level.py` (`GuiAppLevel.*`) y, de punta a punta, el `.nc` de "luz de noche" (mismos 120 agujeros;
 * `tests/test_luz_de_noche.cpp`).
 */
#pragma once

#include <QPointer>
#include <map>

#include "cam/CncJob.h"
#include "gui/generated/DrillingToolUIBase.h"
#include "gui/tools/ToolInfo.h"
#include "io/JsonValue.h"

namespace flatcam::gui {

class App;
class ExcellonObject;

/**
 * @brief Panel y lógica de la herramienta de Perforación.
 *
 * Como el original: elige un Excellon, muestra sus herramientas (ordenadas según "Orden de la Herram", con los totales),
 * guarda los parámetros de cada herramienta (los de fábrica, `tools_drill_*`, con su tipo de Python para que el G-code
 * imprima "2" o "2.0" igual que FlatCAM) y los edita en el formulario: lo que se cambia va a las herramientas
 * seleccionadas, y los parámetros comunes (cambio de herramienta, Z final, X,Y final, postprocesador) a todas. "Generar
 * objeto CNCJob" crea `<objeto>_cnc` con el optimizador propio de agujeros (en lugar de OR-Tools).
 *
 * Desvío consciente: el orden de los agujeros lo da el optimizador propio (`PathOptimizer`), no OR-Tools; los tests
 * comparan el G-code como conjunto de líneas.
 */
class DrillingTool : public DrillingToolUIBase {
    Q_OBJECT
public:
    /** @brief Crea el panel. @param app Aplicación. @param parent Widget padre. */
    explicit DrillingTool(App* app, QWidget* parent = nullptr);

    /** @brief Nombre y título de la pestaña. @return Los datos. */
    static ToolInfo info();

    /** @brief Prepara la herramienta al abrirla (`run` → `set_tool_ui`): lista de objetos y postprocesadores. */
    void setToolUi();

    /** @brief Genera el CNC Job (`on_cnc_button_click`). @return El objeto creado, o `nullptr` si falló. */
    class FlatCAMObj* generateCnc();
    /**
     * @brief Convierte los parámetros de cada herramienta (Z, avances, X,Y) al cambiar las unidades (corregido,
     * sección 14: el original los deja y el G-code en pulgadas sale con las Z en mm) y vuelve a mostrarlos.
     * @param factor 25,4 o 1 / 25,4.
     */
    void scaleUnits(double factor);

private:
    /// Parámetros de una herramienta (`excellon_tools[tool]['data']`).
    struct ToolData {
        DrillToolSettings s;
        bool drillSlots{false};
        double drillOverlap{0.0};
        bool lastDrill{true};
    };

    static JsonValue drillDataJson(const ToolData& d, const std::string& pp);
    void onObjectChanged();
    void buildToolUi();
    void onRowSelectionChange();
    void storageToForm(const ToolData& d);
    /** Los campos comunes (Z de cambio, Z y X,Y finales, Z de inicio, sonda) desde unos parámetros. */
    void commonToForm(const ToolData& d);
    void formToStorage(QObject* sender);
    void onPpChanged();
    std::vector<int> selectedToolIds() const;
    ToolData defaultToolData() const;

    App* app_;
    QPointer<ExcellonObject> excellon_;
    std::map<int, ToolData> storage_;   ///< Por número de herramienta del Excellon.
    std::vector<int> tableOrder_;       ///< Herramienta de cada fila de la tabla.
    /// El orden de `excellon_tools` del original: lo deja cada `build_tool_ui` (y `rebuild_ui` al arrastrar filas).
    std::vector<int> baseOrder_;
    void rebuildUi();
    void loadToolsFromDb();
    double toolDia(int id) const;
    std::map<int, double> diaOverride_;  ///< Diámetros que cambió la base de herramientas (replace_tools).
    /// Los parámetros de cada objeto ya visto (por su id): el original los guarda en `excellon_obj.tools`, así que volver
    /// a elegir un objeto conserva lo editado.
    std::map<int, std::map<int, ToolData>> storageCache_;
    int storageOwner_{-1};  ///< Id del objeto de `storage_`.

public:
    /**
     * @brief `process_slot_as_drills`: los agujeros con que se taladra una ranura.
     * @param start Inicio. @param stop Fin. @param overlap Paso entre agujeros (`(1 - solape) * diámetro`).
     * @param addLastPoint "Último taladro": agregar el final.
     * @return Las posiciones.
     */
    static std::vector<Point2D> slotAsDrills(const Point2D& start, const Point2D& stop, double overlap,
                                             bool addLastPoint);

private:
    bool muted_{false};
};

}  // namespace flatcam::gui
