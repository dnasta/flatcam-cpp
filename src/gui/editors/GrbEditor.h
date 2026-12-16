/**
 * @file GrbEditor.h
 * @brief El editor de Gerber (port de `appEditors/AppGerberEditor.py`) sobre `GrbEditorModel`: la tabla de
 * aperturas, pads y grillas de pads, pistas, regiones, discos y semidiscos, poligonizar, engrosar, escalar, marcar
 * áreas, la goma, mover, copiar, borrar y transformar.
 *
 * ### Origen en el original
 * `AppGerberEditor` (`reference/FlatCAM_2024_4/FlatCAM/appEditors/AppGerberEditor.py`): `edit_fcgerber`,
 * `update_fcgerber`, `new_edited_gerber`, `on_aperture_add`, `on_aperture_delete`, `on_row_selected`, los eventos del
 * canvas y las herramientas de dibujo. El modelo sin Qt está en `src/editors/GrbEditorModel.*`; acá van los paneles
 * generados (`GrbEditorUIBase`, `GrbTransformToolUIBase`) y los atajos de `MainGUI.keyPressEvent` (rama `grb_editor`:
 * Ctrl+E borrador, Alt+A marcar área, Alt+N poligonizar, Shift+M distancia mínima y K ajuste a esquinas; ronda 35 de la
 * auditoría).
 *
 * ### Desvíos y errores del original corregidos (sección 13, ítem 8, y sección 14)
 * - Al guardar se crea `<nombre>_edit` (o el número siguiente): el original falla con `NameError` si ya existe.
 * - El panel de Transformaciones solo usa el origen o el centro de lo elegido; marcar área no escribe las áreas en el
 *   canvas; la edición de una apertura desde la tabla no está.
 * - Corregidos: al terminar una pista su último tramo se agregaba dos veces, con la grilla apagada la región repetía cada
 *   punto y engrosar también engrosaba las líneas de seguimiento (`GrbEditorFixed.*`). Los controles del arreglo
 *   circular se muestran con `on_array_type_radio` (ronda 32).
 *
 * ### Verificación
 * `oracle_grb_editor.py` (la carga con la resta de los borrados, los pads C/R/O, los semidiscos y `new_edited_gerber`
 * sobre los dos cobres del usuario).
 */
#pragma once

#include <map>
#include <memory>
#include <optional>

#include <QObject>
#include <QPointer>
#include <QPointF>
#include <algorithm>

#include "editors/GrbEditorModel.h"
#include "gui/generated/GrbEditorUIBase.h"
#include "gui/generated/GrbTransformToolUIBase.h"

class QAction;

namespace flatcam::gui {

class App;
class GerberObject;

/**
 * @brief `AppGerberEditor`: edita un Gerber; al guardar crea `<nombre>_edit` (o el número siguiente), como el original.
 */
class GrbEditor : public QObject {
    Q_OBJECT
public:
    /** @brief Crea el editor. @param app La aplicación. */
    explicit GrbEditor(App* app);
    /** @brief Destructor. */
    ~GrbEditor() override;

    /** @brief Si está activo. @return `true` si lo está. */
    bool active() const { return active_; }
    /** @brief El panel (`grb_edit_widget`). @return El panel. */
    GrbEditorUIBase* panel() const { return ui_; }
    /** @brief El modelo. @return El modelo. */
    GrbEditorModel& model() { return model_; }

    /** @brief `edit_fcgerber`. @param obj El objeto. */
    void edit(GerberObject* obj);
    /** @brief `update_fcgerber` + `new_edited_gerber`. @param obj El objeto. */
    void save(GerberObject* obj);
    /** @brief `deactivate_grb_editor`. */
    void deactivate();
    /** @brief `on_array_type_radio`: los controles del arreglo lineal o del circular. @param val `linear` o `circular`. */
    void onArrayType(const QString& val);
    /** @brief La rama `grb_editor` de `MainGUI.keyPressEvent`. @param key Tecla. @param modifiers Modificadores.
     *  @return Si se usó. */
    bool handleKey(int key, Qt::KeyboardModifiers modifiers);
    /** @brief `select_tool`. @param name `select`, `pad`, `array`, `track`, `region`, `poligonize`, `semidisc`,
     *  `disc`, `buffer`, `scale`, `markarea`, `eraser`, `copy`, `transform` o `move`. */
    void selectTool(const QString& name);
    /** @brief La herramienta activa. @return El nombre. */
    QString activeToolName() const;
    /** @brief `on_aperture_add`. @param code Código (vacío: el del campo). */
    void addAperture(const QString& code = QString());
    /** @brief `on_aperture_delete` de las filas elegidas. */
    void deleteApertures();
    /** @brief `on_row_selected`. @param row Fila. */
    void rowSelected(int row);
    /** @brief `build_ui`. */
    void buildUi();
    /** @brief `plot_all`. */
    void replot();
    /** @brief El último objeto creado al guardar. @return El objeto. */
    class FlatCAMObj* lastCreated() const { return lastCreated_; }

    /** @name Eventos del canvas (públicos para los tests) */
    ///@{
    /** @brief `on_canvas_click`. @param world Posición. @param button Botón. */
    void onPress(const QPointF& world, Qt::MouseButton button);
    /** @brief `on_canvas_move`. @param world Posición. @param leftDragging Arrastrando. */
    void onMove(const QPointF& world, bool leftDragging);
    /** @brief `on_grb_click_release`. @param world Posición. @param button Botón. @param dragged Arrastre. */
    void onRelease(const QPointF& world, Qt::MouseButton button, bool dragged);
    ///@}

private:
    struct Tool;
    void onToolSelect(const QString& name);
    void newTool(const QString& name);
    void finishTool();
    void updateUtility(const Point2D& data);
    void deleteUtility();
    std::vector<std::string> tableSelectedCodes() const;
    void selectRowsOfSelection();
    void transform(const QString& op);

    App* app_;
    QPointer<GrbEditorUIBase> ui_;
    QPointer<GrbTransformToolUIBase> transformUi_;
    GrbEditorModel model_;
    std::unique_ptr<Tool> tool_;
    std::map<QString, QAction*> buttons_;
    std::optional<std::string> lastAperture_;  ///< `last_aperture_selected`.
    std::vector<GrbShapePtr> marked_;          ///< `geo_to_delete` de marcar área.
    GerberObject* obj_{nullptr};
    class FlatCAMObj* lastCreated_{nullptr};
    QString editedName_;
    int bendMode_{1};                          ///< `bend_mode`.
    bool active_{false};
    bool inAction_{false};
    bool toolbarOldState_{false};
    std::optional<bool> selectionType_;
    Point2D pos_{0, 0};
    Point2D mouse_{0, 0};
};

}  // namespace flatcam::gui
