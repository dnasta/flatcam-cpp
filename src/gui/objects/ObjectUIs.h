/**
 * @file ObjectUIs.h
 * @brief Pestaña Propiedades de cada tipo de objeto: la interfaz generada más su `build_ui` (port de `ObjectUI.py` y de
 * los `build_ui` de `FlatCAMGerber.py` y `FlatCAMExcellon.py`).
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

    /**
     * @brief Carga el objeto en el panel (`build_ui`): nombre, dibujo y, si está visible, la tabla de aperturas.
     * @param obj Objeto.
     */
    /** @brief to_form de las opciones guardadas en el proyecto (los campos del panel). @param o Opciones. @param f Factor
     * de unidades de los largos. */
    void loadOptions(const JsonValue& o, double f);
    /** @brief read_form: escribe en las opciones los campos del panel. @param o Opciones. */
    void saveOptions(JsonValue& o) const;
    void build(GerberObject& obj);
    /** @brief convert_units de las opciones del objeto: los márgenes del panel. @param factor Factor de escala. */
    void scaleUnits(double factor);

    /** @brief Qué hacer para volver a dibujar el objeto (lo fija la aplicación). */
    std::function<void()> onReplot;

private:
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

    /**
     * @brief Carga el objeto en el panel (`build_ui`): la tabla de herramientas ordenada por diámetro, con la cantidad de
     * agujeros y ranuras de cada una y los totales.
     * @param obj Objeto.
     */
    /** @brief to_form de las opciones guardadas en el proyecto (los campos del panel). @param o Opciones. @param f Factor
     * de unidades de los largos. */
    void loadOptions(const JsonValue& o, double f);
    /** @brief read_form: escribe en las opciones los campos del panel. @param o Opciones. */
    void saveOptions(JsonValue& o) const;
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
    /** @brief Carga el objeto (`build_ui`): tabla de herramientas y parámetros de la primera. @param obj Objeto. */
    /** @brief convert_units de las opciones: el diámetro nuevo, el pulido y la Z de las áreas. @param factor Factor. */
    void scaleUnits(double factor);
    /** @brief to_form de las opciones guardadas en el proyecto (los campos del panel). @param o Opciones. @param f Factor
     * de unidades de los largos. */
    void loadOptions(const JsonValue& o, double f);
    /** @brief read_form: escribe en las opciones los campos del panel. @param o Opciones. */
    void saveOptions(JsonValue& o) const;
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

    /**
     * @brief Carga el trabajo en el panel (`build_ui`): nombre y tabla de herramientas del taladrado.
     * @param obj Objeto.
     */
    void build(CNCJobObject& obj);

    /** @brief Qué hacer al apretar "Guardar código CNC" (lo fija la aplicación). */
    std::function<void()> onExport;
    /** @brief Qué hacer al apretar "Revisar código CNC" (`on_review_code_click`). */
    std::function<void()> onReview;
    /** @brief Qué hacer al apretar "Editor de código G" (`object2editor`). */
    std::function<void()> onEdit;
    /** @brief Vuelve a dibujar el trabajo (lo fija la aplicación). */
    std::function<void()> onReplot;
};

}  // namespace flatcam::gui
