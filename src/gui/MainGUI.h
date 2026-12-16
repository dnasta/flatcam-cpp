/**
 * @file MainGUI.h
 * @brief Ventana principal de FlatCAM: la interfaz generada más su lógica (port de `MainGUI.py` y de `app_Main.py`).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appGUI/MainGUI.py` (clase `MainGUI`: menús, barras, pestañas, panel izquierdo,
 * barra de estado, `on_toggle_notebook`, `on_fullscreen`, `on_toggle_plotarea`, `on_toggle_grid`, `on_toggle_axis`,
 * `on_toggle_hud`, `set_ui_title`) y de `app_Main.py` (`App.inform`, `on_mouse_move_over_plot`, la grilla).
 *
 * ### Qué hace
 * Deriva de `MainGUIBase` (`src/gui/generated/MainGUIBase.*`), que está **generada** desde la interfaz original
 * real (volcada con PyQt5 por `tools/gui_dump/`: 345 acciones, 267 íconos, los mismos textos y atributos con los
 * nombres del original). Esta clase no repite nada de eso: solo agrega el canvas (`PlotCanvas`), las coordenadas del
 * cursor y el recuadro HUD, los botones de la barra de estado y los atajos que dependen del tamaño de la ventana.
 *
 * ### Unidades
 * Las posiciones del canvas y de la barra de estado son milímetros (el canvas no conoce las unidades de la
 * aplicación); las etiquetas de la barra se escriben en las unidades de la aplicación.
 *
 * ### Verificación
 * La ventana se compara con la del original por el volcado (los mismos widgets, textos, atajos y propiedades) y con las
 * capturas del usuario (`docs/fase4_gui_referencia.md`); `GuiCanvas.*` y `GuiEditViewMenus.*` en
 * `tests/gui/test_gui.cpp` prueban el ajuste a la grilla, los menús Ver y las coordenadas.
 *
 * ### Desvíos conscientes
 * - Estilo **Fusion** por defecto en todas las plataformas (el original usa el nativo): AGENTS.md 11.12 a.
 * - En macOS la barra de menús es la del sistema (11.12 b).
 * - El canvas es un `QOpenGLWidget` propio y no vispy (11.12 d).
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Ninguno propio de esta clase. Quedan los del tema (`is_theme_black` sin llamar) en `Preferences.h`.
 */
#pragma once

#include <QRect>
#include <QToolBar>
#include <vector>

#include "gui/generated/MainGUIBase.h"

namespace flatcam::gui {

class PlotCanvas;

/**
 * @brief Ventana principal: arma la interfaz idéntica a la del original (@ref MainGUIBase) y le agrega el canvas y el
 * comportamiento.
 *
 * Cubre el arranque (geometría de la primera ejecución, panel izquierdo oculto, ícono de la ventana), el canvas en
 * "Área de la parcela", las coordenadas del cursor en la barra de estado y el recuadro HUD, los botones de la barra de
 * estado (HUD, ejes, grilla, ajuste a la grilla), los menús Ver (pantalla completa, panel izquierdo, área de dibujo) y el
 * ajuste de las posiciones del mouse a la grilla. La lógica de los archivos, los objetos y las herramientas está en
 * @ref App, que recibe esta ventana; esta clase no conoce los objetos.
 */
class MainGUI : public MainGUIBase {
    Q_OBJECT
public:
    /** @brief Crea la ventana. @param parent Widget padre. */
    explicit MainGUI(QWidget* parent = nullptr);

    /** @brief El canvas del área de dibujo. @return El canvas. */
    PlotCanvas* plotCanvas() const { return plotcanvas_; }

    /** @brief Muestra u oculta el panel izquierdo (`on_toggle_notebook`). */
    void onToggleNotebook();
    /** @brief Pantalla completa sin marco, sin barras de herramientas (`on_fullscreen`). @param disable Salir de ella. */
    void onFullscreen(bool disable = false);
    /** @brief Saca o vuelve a poner la pestaña "Área de dibujo" (`on_toggle_plotarea`). */
    void onTogglePlotArea();
    /** @brief Ajuste a la grilla (`on_toggle_grid`: dispara el botón de la barra). */
    void onToggleGrid() { grid_snap_btn->trigger(); }
    /** @brief Líneas de la grilla (`on_toggle_grid_lines`). */
    void onToggleGridLines();
    /** @brief Líneas por el origen (`on_toggle_axis`), con el estilo del botón de la barra de estado. */
    void onToggleAxis();
    /** @brief Recuadro HUD (`on_toggle_hud`), con el estilo del botón de la barra de estado. */
    void onToggleHud();

    /**
     * @brief Cambia el título de la ventana (`set_ui_title`).
     * @param name Nombre del proyecto (por ejemplo "Proyecto nuevo: no guardado").
     */
    void setUiTitle(const QString& name);

    /**
     * @brief Muestra un mensaje en la barra de estado (`App.inform` → `FlatCAMInfoBar.set_status`).
     * @param msg Mensaje; si empieza con `[success]`, `[WARNING]`, `[ERROR]`, etc. se usa como nivel, como en el original.
     */
    void inform(const QString& msg);

    /**
     * @brief Ajusta una posición a la grilla si está activo "Ajustar a la grilla" (`App.grid_status` y
     * `AppGeoEditor.snap` con solo la grilla): `round(x / gx) * gx` con el redondeo de Python (al par en los empates);
     * con "enlazar" la Y usa la grilla X; una grilla 0 no ajusta.
     * @param p Posición.
     * @return La posición ajustada.
     */
    QPointF snapToGrid(const QPointF& p) const;

    /**
     * @brief Conecta o desconecta los manejadores del mouse de la aplicación (`on_mouse_move_over_plot`,
     * `on_mouse_click_over_plot`): las herramientas que usan el mouse por su cuenta, como Distancia, los desconectan.
     * @param on Conectados.
     */
    void setCanvasHandlersEnabled(bool on) { canvasHandlers_ = on; }
    /** @brief Si los manejadores del mouse de la aplicación están conectados. @return El estado. */
    bool canvasHandlersEnabled() const { return canvasHandlers_; }

    /**
     * @brief Escribe las etiquetas de posición de la barra de estado como `on_mouse_move_over_plot` (y `on_jump_to`):
     * la posición y la distancia a `rel_point1`.
     * @param world Posición en mm.
     */
    void updateCoordinates(QPointF world);

Q_SIGNALS:
    /** @brief Se mostró un mensaje con @ref inform (el texto completo, con su nivel). @param msg Mensaje. */
    void informed(const QString& msg);

private:
    void connectSignals();

    PlotCanvas* plotcanvas_{nullptr};
    bool canvasHandlers_{true};
    bool fullscreen_{false};          ///< `toggle_fscreen`.
    QRect normalGeometry_;            ///< Geometría antes de la pantalla completa.
    std::vector<QToolBar*> hiddenToolbars_;  ///< Barras visibles antes de la pantalla completa.
    QPointF relPoint1_{0, 0};  ///< Punto desde donde se miden Dx y Dy (`rel_point1`).
};

}  // namespace flatcam::gui
