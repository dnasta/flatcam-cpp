/**
 * @file ObjectUIs.h
 * @brief Pestaña Propiedades de cada tipo de objeto: la interfaz generada más su `build_ui` (port de `ObjectUI.py` y de
 * los `build_ui` de `FlatCAMGerber.py`, `FlatCAMExcellon.py`, `FlatCAMGeometry.py` y `FlatCAMCNCJob.py`).
 *
 * ### Origen en el original
 * Los paneles (`GerberObjectUI`, `ExcellonObjectUI`, `GeometryObjectUI`, `CNCObjectUI`) están generados desde la interfaz
 * PyQt5 real por `tools/gui_dump/dump_panels.py` y `gen_cpp.py --panels` en `src/gui/generated/` (no se editan); estas
 * clases les agregan la lógica de cada objeto: llenar las tablas (`build_ui`), copiar opciones entre el panel y el
 * proyecto (`loadOptions` = `to_form`, `saveOptions` = `read_form`), convertir unidades (`scaleUnits`) y los
 * manejadores de los botones, que la aplicación fija con las funciones `onXxx`.
 *
 * ### Nivel Avanzado y errores del original
 * Qué se ve en cada nivel sale del `set_ui` original (AGENTS.md 11.12 ad, `oracle_app_level.py`, `GuiAppLevel.*`). Los
 * errores del original que tocan estos paneles (la casilla "Dibujar" sin conectar, las filas de la tabla de la
 * Geometría que no guardan lo editado, los combos de desplazamiento y tipo, etc.) están corregidos detrás de
 * `reproduceOriginalBugs()` (sección 14 de AGENTS.md, rondas 19 a 22 y 32).
 *
 * ### Verificación
 * `GuiApp.*`, `GuiAppLevel.*`, `GuiAudit.Round19*`, `Round20*`, `Round21*`, `Round25*` y `Round27*` (opciones de los
 * paneles, unidades y proyectos).
 */
#pragma once
#include "io/JsonValue.h"

#include <functional>

#include "gui/generated/CNCObjectUIBase.h"
#include "gui/generated/ExcellonObjectUIBase.h"
#include "gui/generated/GeometryObjectUIBase.h"
#include "gui/generated/GerberObjectUIBase.h"

namespace flatcam::gui {

class GerberObject;
class ExcellonObject;
class CNCJobObject;
class GeometryObject;
struct GeometryTool;

/** @brief Propiedades de un Gerber (`GerberObjectUI`). */
class GerberObjectUI : public GerberObjectUIBase {
    Q_OBJECT
public:
    /** @brief Crea el panel. @param parent Widget padre. */
    explicit GerberObjectUI(QWidget* parent = nullptr);

    /** @brief to_form de las opciones guardadas en el proyecto (los campos del panel). @param o Opciones. @param f Factor
     * de unidades de los largos. */
    void loadOptions(const JsonValue& o, double f);
    /** @brief read_form: escribe en las opciones los campos del panel. @param o Opciones. */
    void saveOptions(JsonValue& o) const;
    /**
     * @brief Carga el objeto en el panel (`build_ui`): nombre, dibujo y, si está visible, la tabla de aperturas.
     * @param obj Objeto.
     */
    void build(GerberObject& obj);
    /** @brief convert_units de las opciones del objeto: los márgenes del panel. @param factor Factor de escala. */
    void scaleUnits(double factor);

    /** @brief Qué hacer para volver a dibujar el objeto (lo fija la aplicación). */
    std::function<void()> onReplot;

private:
    /** @brief Arma la tabla de aperturas (código, tipo, tamaño, dimensiones, marcado) de `build_ui`. @param obj Objeto. */
    void buildAperturesTable(GerberObject& obj);
    GerberObject* obj_{nullptr};
    bool optionsLoaded_{false};  ///< Ya se cargaron las opciones del proyecto.
};

/** @brief Propiedades de un Excellon (`ExcellonObjectUI`). */
class ExcellonObjectUI : public ExcellonObjectUIBase {
    Q_OBJECT
public:
    /** @brief Crea el panel. @param parent Widget padre. */
    explicit ExcellonObjectUI(QWidget* parent = nullptr);

    /** @brief to_form de las opciones guardadas en el proyecto (los campos del panel). @param o Opciones. @param f Factor
     * de unidades de los largos. */
    void loadOptions(const JsonValue& o, double f);
    /** @brief read_form: escribe en las opciones los campos del panel. @param o Opciones. */
    void saveOptions(JsonValue& o) const;
    /**
     * @brief Carga el objeto en el panel (`build_ui`): la tabla de herramientas ordenada por diámetro, con la cantidad de
     * agujeros y ranuras de cada una y los totales.
     * @param obj Objeto.
     */
    void build(ExcellonObject& obj);
    /** @brief convert_units de las opciones del objeto: los diámetros del fresado. @param factor Factor de escala. */
    void scaleUnits(double factor);
    /** @brief Las herramientas de las filas elegidas, en el orden de la tabla (`get_selected_tools_list`). @return Ids. */
    std::vector<int> selectedTools() const;
    /** @brief Lo que hacen "Fresar agujeros" (`false`) y "Fresar ranuras" (`true`); lo fija la aplicación. */
    std::function<void(bool slots)> onMill;
    /** @brief Vuelve a dibujar el objeto (lo fija la aplicación). */
    std::function<void()> onReplot;

private:
    void onRowSelectionChange();
    ExcellonObject* obj_{nullptr};
    bool optionsLoaded_{false};  ///< Ya se cargaron las opciones del proyecto.
};

/**
 * @brief Propiedades de una Geometría (`GeometryObjectUI` + `build_ui`, `update_ui`, `gui_form_to_storage` y
 * `update_common_param_in_storage` de `FlatCAMGeometry.py`).
 *
 * La tabla muestra las herramientas (las columnas Compensar y Tipo quedan ocultas en el nivel Básico); al elegir una, el
 * formulario muestra sus parámetros, y lo que se cambia se guarda en la herramienta de la fila actual. Los parámetros
 * comunes (cambio de herramienta, Z de cambio, Z final, X,Y final y postprocesador) se guardan en todas.
 */
class GeometryObjectUI : public GeometryObjectUIBase {
    Q_OBJECT
public:
    /** @brief Crea el panel. @param parent Widget padre. */
    explicit GeometryObjectUI(QWidget* parent = nullptr);
    /** @brief convert_units de las opciones: el diámetro nuevo, el pulido y la Z de las áreas. @param factor Factor. */
    void scaleUnits(double factor);
    /** @brief to_form de las opciones guardadas en el proyecto (los campos del panel). @param o Opciones. @param f Factor
     * de unidades de los largos. */
    void loadOptions(const JsonValue& o, double f);
    /** @brief read_form: escribe en las opciones los campos del panel. @param o Opciones. */
    void saveOptions(JsonValue& o) const;
    /** @brief Carga el objeto (`build_ui`): tabla de herramientas y parámetros de la primera. @param obj Objeto. */
    void build(GeometryObject& obj);
    /** @brief Herramientas elegidas en la tabla, o la única si no hay selección (`on_generatecnc_button_click`). @return Los identificadores. */
    std::vector<int> toolsForCnc() const;
    /** @brief Qué hacer al apretar "Generar objeto CNCJob" (lo fija la aplicación). */
    std::function<void()> onGenerateCnc;
    /** @brief Mensajes en la barra de estado (lo fija la aplicación). */
    std::function<void(const QString&)> inform;
    /** @brief "Agregar desde la base" (abre la pestaña de la base; lo fija la aplicación). */
    std::function<void()> onAddFromDb;
    /** @brief Cambiaron las herramientas (para volver a dibujar; lo fija la aplicación). */
    std::function<void()> onToolsChanged;
    /** @brief Carpeta de datos (donde está `tools_db.FlatDB`). */
    QString dataPath;

    /**
     * @brief "Buscar y agregar" (`on_tool_add`): la herramienta de la base de ese diámetro (objetivo Fresado) o, si no
     * está, una copia de la última (`on_tool_default_add`).
     * @param dia Diámetro.
     */
    void addTool(double dia);
    /** @brief Borra las herramientas elegidas (`on_tool_delete`). */
    void deleteTools();
    /** @brief Copia las herramientas elegidas (`on_tool_copy`). */
    void copyTools();
    /** @brief Elige todas las filas o ninguna (`on_toggle_all_rows`). */
    void toggleAllRows();

private:
    void updateUi();
    void formToStorage();
    void formToTool(GeometryTool& t);
    void commonToStorage();
    void onToolEdit(QTableWidgetItem* item);
    void onCellWidgetChange(QComboBox* cw);
    void onOffsetValueEdited();
    void applyParamToAll();
    void updateCutz();
    double clampVCut(double cut) const;
    void updateVShape(const QString& toolType);
    /// `on_pp_changed`; @p fromBuild al cargar el panel (no restaura las casillas que hpgl fuerza).
    void onPpChanged(bool fromBuild = false);
    std::vector<int> selectedRows() const;
    int toolAt(int row) const;
    GeometryObject* obj_{nullptr};
    bool optionsLoaded_{false};  ///< Ya se cargaron las opciones del proyecto.
    bool wasHpgl_{false};             ///< El postprocesador anterior era hpgl (solo entonces se restauran las casillas).
    bool oldPpState_{false};          ///< `old_pp_state`: profundidad múltiple antes de elegir hpgl.
    bool oldToolchangeState_{false};  ///< `old_toolchangeg_state`: cambio de herramienta antes de elegir hpgl.
    double oldCutz_{0};               ///< `old_cutz`: la Z de corte antes de elegir una punta en V.
    bool muted_{false};
};

/** @brief Propiedades de un CNC Job (`CNCObjectUI`). */
class CNCObjectUI : public CNCObjectUIBase {
    Q_OBJECT
public:
    /** @brief Crea el panel. @param parent Widget padre. */
    explicit CNCObjectUI(QWidget* parent = nullptr);

    QPushButton* simulate_button{nullptr};  ///< "Simulador" (agregado del port).

    /**
     * @brief Carga el trabajo en el panel (`build_ui`): nombre y tabla de herramientas del taladrado.
     * @param obj Objeto.
     */
    void build(CNCJobObject& obj);

    /** @brief Qué hacer al apretar "Guardar código CNC" (lo fija la aplicación). */
    std::function<void()> onExport;
    /** @brief Qué hacer al apretar "Revisar código CNC" (`on_review_code_click`). */
    std::function<void()> onReview;
    std::function<void()> onSimulate;  ///< Abre el simulador (agregado del port).
    /** @brief Qué hacer al apretar "Editor de código G" (`object2editor`). */
    std::function<void()> onEdit;
    /** @brief Vuelve a dibujar el trabajo (lo fija la aplicación). */
    std::function<void()> onReplot;
};

}  // namespace flatcam::gui
