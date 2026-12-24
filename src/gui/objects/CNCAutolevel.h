/**
 * @file CNCAutolevel.h
 * @brief La autonivelación del panel del CNC Job (port de la parte de `appObjects/FlatCAMCNCJob.py` que la maneja) sobre
 * `Autolevel`: los puntos de sondeo en grilla o con clics, sus celdas, la tabla, el G-code de sondeo para guardar o ver,
 * el mapa de alturas y el control de GRBL por el puerto serie (si Qt trae QtSerialPort).
 *
 * ### Origen en el original
 * Los métodos `on_add_al_probepoints`, `on_mouse_click_release`, `on_key_press`, `import_height_map`,
 * `on_save_probing_gcode`, `probing_gcode_text`, `on_grbl_jog` y los de la conexión con GRBL de `FlatCAMCNCJob.py`
 * (consulta de parámetros, despertar, sondeo con `G38.2`). El cálculo (grilla, celdas de Voronoi, G-code de sondeo,
 * mapa de alturas) vive en `src/cam/Autolevel.*`, sin Qt; acá solo está la interfaz.
 *
 * ### Desvíos y errores del original
 * - Como el original, aplicar la nivelación al G-code no hace nada (`autolevell_*` son `pass`): solo muestra "Finished
 *   autolevelling."; el botón solo se ve en el nivel Avanzado. Aplicar el mapa de alturas es una función de la próxima
 *   versión (AGENTS.md, sección 15.1).
 * - Los mensajes de GRBL se informan por `shell` (consola y barra de estado); los puertos se listan con `QSerialPortInfo`; sin
 *   QtSerialPort no se puede conectar.
 * - Errores del original corregidos detrás de `reproduceOriginalBugs()` (sección 14, Autonivelación): el primer punto del
 *   modo manual era `(xmin, xmin)`, el avance manual de GRBL mandaba `X(5.0,)`, conectar daba "conectado" sin respuesta
 *   del controlador y `send_grbl_command` fallaba en cuanto GRBL respondía.
 *
 * ### Verificación
 * `oracle_autolevel.py` (grillas, métodos, G-code de sondeo, mapa de alturas y comandos de avance) y `GuiAutolevel.*` y `GuiFixed.AutolevelManualFirstPointIsTheCorner`.
 * El control de una máquina real no se puede probar acá: se prueba sin puerto con `jogCommands`.
 */
#pragma once

#include <memory>
#include <optional>
#include <vector>

#include <QMetaObject>
#include <QObject>
#include <QPointF>
#include <QStringList>
#include <algorithm>

#include "cam/Autolevel.h"

class QSerialPort;

namespace flatcam::gui {

class App;
class CNCJobObject;
class CNCObjectUI;

/** @brief El estado de autonivelación de un CNC Job y los manejadores de su panel. */
class CNCAutolevel : public QObject {
    Q_OBJECT
public:
    /** @brief Crea el controlador. @param app Aplicación. @param job El CNC Job. */
    CNCAutolevel(App* app, CNCJobObject* job);
    /** @brief Destructor. */
    ~CNCAutolevel() override;

    /** @brief Conecta el panel y lo carga como `set_ui` (una vez por panel). @param ui El panel. */
    void attach(CNCObjectUI* ui);
    /** @brief `on_add_al_probepoints`. */
    void addProbePoints();
    /** @brief El clic de `on_mouse_click_release` en el modo manual. @param world Posición. @param button Botón.
     *  @param dragged Arrastre. */
    void onRelease(const QPointF& world, Qt::MouseButton button, bool dragged);
    /** @brief `on_key_press` mientras se agregan puntos. @param key Tecla. @return Si se usó. */
    bool handleKey(int key);
    /** @brief Lee la Z de una respuesta de GRBL al sondeo (`[PRB:x,y,z:1]`).
     *  @param lines Líneas de la respuesta.
     *  @param ok Si no es nulo, `true` si el sondeo tocó (`:1`).
     *  @return La Z de máquina, o nada si no hay una línea `[PRB:...]` bien formada. */
    static std::optional<double> parseGrblProbe(const QStringList& lines, bool* ok = nullptr);
    /** @brief Pasa las Z medidas por GRBL a alturas de los puntos (respecto del primero) y arma el mapa del CNC Job.
     *  @param zs Una Z por punto, en el orden de la tabla.
     *  @return Si había una Z por cada punto. */
    bool applyProbedHeights(const std::vector<double>& zs);
    /** @brief `import_height_map`. @param filename Archivo. @return Si se leyó. */
    bool importHeightMap(const QString& filename);
    /** @brief `on_save_probing_gcode` sin el diálogo. @param filename Archivo. @return Si se escribió. */
    bool saveProbingGcode(const QString& filename);
    /** @brief El G-code de sondeo (`probing_gcode_text`). @return El texto. */
    const QString& probingGcode() const { return probingText_; }
    /** @brief Los puntos (`al_voronoi_geo_storage`). @return Los puntos. */
    const std::vector<ProbePoint>& points() const { return points_; }
    /** @brief Si se están agregando puntos con el mouse. @return `mouse_events_connected`. */
    bool isPicking() const { return picking_; }
    /** @brief `on_grbl_jog` sin puerto: los comandos que mandaría. @param direction Dirección. @return Comandos. */
    QStringList jogCommands(const QString& direction) const;

private:
    void buildTable();
    /** @brief Arma el mapa de alturas con las alturas importadas y se lo da al CNC Job (o lo quita si no hay). */
    void updateHeightMap();
    void onModeRadio(const QString& v);
    void onMethodRadio(const QString& v);
    void onControllerChange();
    void showProbingGeo(bool state);
    void regenerateGcode();
    void finishPicking(bool rebuild);
    std::optional<BoundingBox> cutBounds() const;
    bool mm() const;
    // GRBL
    void searchPorts(bool muted);
    void connectPort();
    std::optional<QStringList> sendCommand(const QString& cmd, bool echo = true);
    QStringList wake();
    std::optional<double> getParameter(QString param);
    void grblAutolevel();
    void saveHeightMap();
    void shell(const QString& msg);

    App* app_;
    CNCJobObject* job_;
    CNCObjectUI* ui_{nullptr};
    std::vector<ProbePoint> points_;            ///< `al_voronoi_geo_storage`, por número desde 1.
    std::vector<Point2D> bilinear_;             ///< `al_bilinear_geo_storage`.
    QString probingText_;                       ///< `probing_gcode_text`.
    QString grblProbeResult_;                   ///< `grbl_probe_result`.
    std::vector<double> grblProbeZ_;            ///< Las Z de máquina que midió GRBL, una por punto.
    bool picking_{false};
    QMetaObject::Connection conn_;
    std::unique_ptr<QSerialPort> port_;
};

}  // namespace flatcam::gui
