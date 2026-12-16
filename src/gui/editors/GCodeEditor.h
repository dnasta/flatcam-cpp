/**
 * @file GCodeEditor.h
 * @brief El editor de G-code de los CNC Job (port de `appEditors/appGCodeEditor.py`): el texto del trabajo en una
 * pestaña "Editor de código" (`AppTextEditor`) y su panel (`GCodeEditorUI`, generado desde el original) con la tabla de
 * herramientas, que elige en el texto el G-code de cada una, y los dos fragmentos de código.
 *
 * ### Origen en el original
 * `AppGCodeEditor` (`reference/FlatCAM_2024_4/FlatCAM/appEditors/appGCodeEditor.py`): `edit_fcgcode`, `update_fcgcode`,
 * `on_row_selection_change`, `on_toggle_all_rows`, `insert_gcode` y `deactivate`. Se entra con E, Editar, el botón
 * "Editor de código G" del panel o el menú del Proyecto (`App::objectToEditor`) y se sale con Ctrl+S o "Salir del editor".
 *
 * ### Errores del original corregidos (sección 14, "Editor de G-code y exportación")
 * "Insertar código" no hacía nada y el segundo botón no estaba conectado (ahora insertan su fragmento en el cursor);
 * elegir una herramienta de un CNC Job leído de un proyecto fallaba; lo guardado no se exportaba ni se guardaba en el
 * proyecto (ahora se exporta y va como `source_file`); al vaciar la tabla la selección del texto quedaba; cada clic en
 * "Revisar código" agregaba otra pestaña.
 *
 * ### Verificación
 * `oracle_gcode_editor.py` abre los dos CNC Job del proyecto del usuario y ejecuta `edit_fcgcode`, `on_row_selection_change`
 * con 13 combinaciones de filas, `on_toggle_all_rows`, `update_fcgcode` y `on_review_code_click`: idénticos posición por
 * posición (`GuiGCodeEditor.*`); `GuiFixed.GCodeEditorInsertsSavesAndExportsTheEditedCode`.
 */
#pragma once

#include <QObject>
#include <QPointer>

#include "gui/generated/GCodeEditorUIBase.h"

namespace flatcam::gui {

class App;
class AppTextEditor;
class CNCJobObject;

/** @brief El panel del editor de G-code (`AppGCodeEditorUI`). */
class GCodeEditorUI : public GCodeEditorUIBase {
    Q_OBJECT
public:
    /** @brief Crea y arma el panel. @param parent Padre. */
    explicit GCodeEditorUI(QWidget* parent = nullptr) : GCodeEditorUIBase(parent) { setupUi(); }
};

/**
 * @brief El editor de G-code (`AppGCodeEditor`).
 *
 * Como el original: al entrar carga `source_file` del CNC Job (el G-code armado al crear el objeto) en una pestaña
 * nueva; elegir filas en la tabla selecciona en el texto el G-code completo, la cabecera, el código de inicio o el de
 * cada herramienta (subrayado); al salir guardando, el texto pasa a `source_file`. El nombre del panel no se usa (el
 * editor no renombra el objeto). "Insertar código" (`insert_gcode`) es `pass` en el original; con las correcciones
 * activas inserta el fragmento en el cursor.
 */
class GCodeEditor : public QObject {
    Q_OBJECT
public:
    /** @brief Crea el editor y su panel. @param app La aplicación. */
    explicit GCodeEditor(App* app);
    /** @brief Destructor. */
    ~GCodeEditor() override;
    /** @brief El panel (`edit_widget`). @return El panel. */
    GCodeEditorUI* panel() const { return ui_; }
    /** @brief La pestaña con el texto (`gcode_editor_tab`), si está abierta. @return El editor o nulo. */
    AppTextEditor* tab() const;
    /** @brief El objeto que se edita. @return El objeto o nulo. */
    CNCJobObject* object() const { return obj_; }

    /** @brief `edit_fcgcode`: arma la pestaña y el panel y carga el texto. @param obj El CNC Job. */
    void edit(CNCJobObject* obj);
    /** @brief `update_fcgcode`: el texto de la pestaña pasa a `source_file`. @param obj El CNC Job. */
    void save(CNCJobObject* obj);
    /** @brief `deactivate`. */
    void deactivate();
    /** @brief Cierra la pestaña `gcode_editor_tab` (lo hace `editor2object` al salir). */
    void closeTab();

    /** @brief `on_row_selection_change`: selecciona en el texto lo de las filas elegidas. */
    void onRowSelectionChange();
    /** @brief `on_toggle_all_rows`: un clic en el encabezado elige todas las filas o ninguna. */
    void onToggleAllRows();

private:
    void setUi();
    void buildUi();
    void buildCncToolsTable();
    void buildExcellonCncTools();
    App* app_;
    GCodeEditorUI* ui_;
    QPointer<AppTextEditor> tab_;
    QPointer<CNCJobObject> obj_;  ///< QPointer: el CNC Job se puede borrar con el editor abierto (desde Tcl).
    QString editedObjName_;
};

}  // namespace flatcam::gui
