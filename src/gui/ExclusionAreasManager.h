/**
 * @file ExclusionAreasManager.h
 * @brief Áreas de exclusión de la aplicación (`app.exc_areas`, de `appCommon/Common.py`): agregarlas con el mouse,
 * borrarlas, dibujarlas y la tabla de los paneles de Perforación y Geometría.
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appCommon/Common.py` (clase `ExclusionAreas`: `on_add_area_click`,
 * `on_clear_area_click`, `on_mouse_release`, `area_disconnect`, `on_delete_sel_areas`, `draw_selection_shape`) y los
 * paneles de `ToolDrilling` y de `GeometryObject` que la usan. Los viajes que rodean o pasan por encima de las áreas se
 * calculan en el núcleo (`cam/ExclusionAreas.h`, `travel_coordinates`).
 *
 * ### Qué hace
 * Es el almacén único `exclusion_areas_storage`, compartido por todos los CNC Job aunque se hayan agregado desde otro
 * panel y aunque la casilla del panel esté apagada (la casilla solo muestra la sección). La estrategia y la Z se leen
 * del panel al terminar de dibujar. Elige las zonas con `CanvasPicker`.
 *
 * ### Unidades
 * Las de la aplicación; la tecla Q y el cambio de preferencias las convierten (`scaleUnits`).
 *
 * ### Verificación
 * `tests/tools/oracle_exclusion.py` toma `travel_coordinates`, `nearest_point` y `farthest_point` originales con `ast`;
 * `oracle_geometry_modes.py` y `oracle_drill.py` comparan los G-code de punta a punta (AGENTS.md 7). En la GUI,
 * `GuiAudit.ToggleUnitsScalesTheExclusionAreas` y `Round34*` (el clic en el encabezado de la tabla).
 *
 * ### Desvíos conscientes
 * Las zonas elegidas de la tabla no se dibujan resaltadas (AGENTS.md 14, ronda 34). Un tramo del viaje que corre sobre el
 * contorno de un área hace fallar al original (itera un `LineString`); el port lo ignora (11.12 o).
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()`: el viaje que empieza o termina dentro del área agrandada pasaba en
 * línea recta; con profundidad múltiple el viaje entre pasadas rodeaba el área con la fresa abajo.
 */
#pragma once

#include <QObject>
#include <QString>
#include <functional>
#include <vector>

#include "cam/ExclusionAreas.h"

class QPushButton;
class QWidget;

namespace flatcam::gui {

class MainGUI;
class CanvasPicker;
class FCTable;
class FCDoubleSpinner;
class RadioSet;
class FCCheckBox;

/**
 * @brief Almacén único de áreas de exclusión (`exclusion_areas_storage`), compartido por todas las herramientas: los
 * CNC Job de Perforación y de Geometría esquivan todas, sin importar desde dónde se agregaron.
 */
class ExclusionAreasManager : public QObject {
    Q_OBJECT
public:
    /**
     * @brief Crea el almacén.
     * @param ui Ventana (mensajes y canvas).
     * @param picker Selector de zonas con el mouse.
     * @param parent Padre.
     */
    ExclusionAreasManager(MainGUI* ui, CanvasPicker* picker, QObject* parent = nullptr);

    /** @brief Las áreas. @return El almacén. */
    const std::vector<ExclusionArea>& areas() const { return areas_; }

    /**
     * @brief Agrega áreas con el mouse (`on_add_area_click`): rectángulos de dos clics o polígonos, según
     * @p shapeRadio; el clic derecho termina. Al terminar, si alguna corta la geometría del objeto se borran todas.
     * @param shapeRadio Forma (`square` o `polygon`).
     * @param overZ Z por encima.
     * @param strategy Estrategia (`over` o `around`).
     * @param cncButton Botón de generar el CNC Job (queda en naranja si hay áreas).
     * @param solidGeometry Geometría del objeto (para el control de superposición).
     * @param objType `"excellon"` o `"geometry"`.
     */
    void startAdding(RadioSet* shapeRadio, FCDoubleSpinner* overZ, RadioSet* strategy, QPushButton* cncButton,
                     ShapeList solidGeometry, const QString& objType);

    /** @brief Borra todas (`on_clear_area_click`). */
    void clearAll();

    /**
     * @brief Cambia las unidades de las zonas (la tecla Q, importar preferencias con otras unidades): escala cada zona
     * desde el origen y su Z de paso. El original no las convierte (sección 14): con Q quedaban en las unidades viejas.
     * @param factor Factor (1 / 25,4 o 25,4).
     */
    void scaleUnits(double factor);

    /**
     * @brief Borra las de las filas elegidas (`delete_sel_shapes`).
     * @param rows Filas de la tabla.
     */
    void deleteRows(std::vector<int> rows);

    /**
     * @brief Llena la tabla de un panel (#, Objeto, Estrategia, Por encima de Z), como `build_ui`.
     * @param table Tabla.
     */
    void fillTable(FCTable* table) const;

    /**
     * @brief Conecta la sección "Agregar áreas de exclusión" de un panel (Perforación o Geometría), como sus `ui_connect`:
     * la casilla muestra la sección (`OptionalHideInputSection`), "Alrededor" deshabilita la Z, "Agregar área", "Borrar
     * todas" y "Borrar elegidas", y la tabla se rehace cuando cambia el almacén.
     * @param cb Casilla "Agregar áreas de exclusión".
     * @param frame Sección que muestra la casilla.
     * @param shapeRadio Forma de las zonas.
     * @param strategy Estrategia.
     * @param overZLabel Rótulo de la Z.
     * @param overZ Z por encima.
     * @param add Botón "Agregar área".
     * @param deleteAll Botón "Borrar todas".
     * @param deleteSelected Botón "Borrar elegidas".
     * @param cncButton Botón de generar el CNC Job.
     * @param table Tabla de áreas.
     * @param solidGeometry Geometría del objeto del panel (para el control de superposición).
     * @param objType `"excellon"` o `"geometry"`.
     */
    void bindPanel(FCCheckBox* cb, QWidget* frame, RadioSet* shapeRadio, RadioSet* strategy, QWidget* overZLabel,
                   FCDoubleSpinner* overZ, QPushButton* add, QPushButton* deleteAll, QPushButton* deleteSelected,
                   QPushButton* cncButton, FCTable* table, std::function<ShapeList()> solidGeometry,
                   const QString& objType);

Q_SIGNALS:
    /** @brief Cambió el almacén (`e_shape_modified`). */
    void changed();

private:
    void redraw();

    MainGUI* ui_;
    CanvasPicker* picker_;
    std::vector<ExclusionArea> areas_;
};

}  // namespace flatcam::gui
