/**
 * @file ToolsDBTab.h
 * @brief Pestaña "Base de datos de herramientas" (port de `ToolsDB2` de `appDatabase.py`), sobre el panel generado
 * desde el original (`ToolsDB2UIBase`).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appDatabase.py` (clase `ToolsDB2`: `setup_db_ui`, `on_tool_add`, `on_tool_copy`,
 * `on_tool_delete`, `on_save_tools_db`, `on_export_tools_db_file`, `on_import_tools_db_file`, `on_tool_requested_from_app`,
 * `ok_to_add`) y el menú de la pestaña. El archivo y la búsqueda están en `ToolsDatabase.h`.
 *
 * ### Qué hace
 * Es el editor de la base: lista de herramientas (ID y nombre), su formulario según el objetivo (General, Fresado,
 * Perforación, Aislamiento, Pintura, NCC o Corte), agregar, copiar, borrar, guardar, importar y exportar, y
 * "Transferir la herramienta" a la herramienta que la pidió (NCC, Paint, Isolation, Corte o Geometría; la pestaña
 * recuerda quién la pidió con `setToolRequest`).
 *
 * ### Unidades
 * Los diámetros y profundidades de la base se guardan tal cual, en las unidades en que se cargaron.
 *
 * ### Verificación
 * `GuiAudit.ToolsDatabase*` (`tests/gui/test_audit_gui.cpp`): `ToolsDatabaseRenumbersAKeyGapWhenOpened`,
 * `ToolsDatabaseSendsToTheLastRequester`, `ToolsDatabaseFromTheMenuDoesNotAddOnDoubleClick`,
 * `ToolsDatabaseRequestedShowsTransferAndCancel`.
 *
 * ### Desvíos conscientes
 * Al abrir (o importar) una base con huecos en las claves se renumera (solo con las correcciones). Ctrl+S y Ctrl+C con
 * la pestaña a la vista guardan la base y copian herramientas, como `keyPressEvent` del original.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()`: NCC, Paint y Corte comparan el objetivo de la base con un texto y
 * nunca encuentran; abrir la base desde el menú o con Ctrl+D agregaba la herramienta con un doble clic y la cerraba.
 */
#pragma once

#include <functional>
#include <utility>
#include <vector>

#include "cam/CustomTool.h"
#include "gui/generated/ToolsDB2UIBase.h"
#include "io/JsonValue.h"

namespace flatcam::gui {

class App;

/**
 * @brief Editor de la base: lista de herramientas (ID y nombre), su formulario (descripción, fresado, NCC, pintura,
 * aislamiento, perforación y corte, según el objetivo), agregar, copiar, borrar, guardar, importar y exportar, y "Transferir
 * la herramienta" a la herramienta que abrió la pestaña.
 */
class ToolsDBTab : public ToolsDB2UIBase {
    Q_OBJECT
public:
    /**
     * @brief Crea la pestaña y lee la base (`setup_db_ui`).
     * @param app La aplicación.
     * @param onToolRequest Qué hacer con la herramienta elegida ("Transferir la herramienta"; `callback_on_tool_request`).
     * @param parent Padre.
     */
    ToolsDBTab(App* app, std::function<void(const JsonValue&)> onToolRequest, QWidget* parent = nullptr);

    /** @brief La base en memoria (`db_tool_dict`). @return La base. */
    const JsonValue& tools() const { return db_; }
    /** @brief Si hay cambios sin guardar (`tools_db_changed_flag`). @return `true` si los hay. */
    bool changed() const { return changed_; }

    /** @brief Agrega una herramienta (`on_tool_add`). */
    void addTool();
    /**
     * @brief Agrega una herramienta personalizada a la base (agregado del port, `AGENTS.md` 15.5) y guarda la base.
     * @param tool La herramienta (en mm).
     * @param target Índice del objetivo (0 a 6).
     */
    void addCustomTool(const CustomTool& tool, int target);
    /** @brief Copia las elegidas (`on_tool_copy`). */
    void copyTools();
    /** @brief Borra las elegidas (`on_tool_delete`). */
    void deleteTools();
    /** @brief Renumera las claves 1..n en su orden (solo con las correcciones). */
    void renumberKeys();
    /** @brief Guarda la base (`on_save_tools_db`). @param silent Sin mensaje. */
    void save(bool silent = false);
    /** @brief "Transferir la herramienta" (`on_tool_requested_from_app`). */
    void requestTool();
    /** @brief Cambia a quién se le manda la herramienta pedida. @param f El destino nuevo. */
    void setToolRequest(std::function<void(const JsonValue&)> f) { onToolRequest_ = std::move(f); }
    /**
     * @brief `ok_to_add`: si un doble clic en una fila transfiere la herramienta (una vez). En verdadero, como las
     * herramientas del original al pedirla, esconde los botones de la base y muestra "Transferir la herramienta" y
     * "Cancelar".
     * @param ok El valor.
     */
    void setOkToAdd(bool ok);
    /** @brief `ok_to_add`. @return Si un doble clic transfiere la herramienta. */
    bool okToAdd() const { return okToAdd_; }

private:
    void buildDbUi();
    void storageToForm(const JsonValue& tool);
    void onTargetChanged(int target);
    void onWidgetChanged(QWidget* w);
    void markEdited(bool silent = false);
    void calculateToolDia();
    JsonValue* currentTool();

    App* app_;
    std::function<void(const JsonValue&)> onToolRequest_;
    bool okToAdd_ = false;
    JsonValue db_ = JsonValue::object();
    int currentId_{0};
    bool changed_{false};
    bool muted_{false};
    std::vector<std::pair<const char*, QWidget*>> fields_;  ///< form_fields: clave -> widget.
};

}  // namespace flatcam::gui
