/**
 * @file QRCodeTool.h
 * @brief Herramienta Código QR (port de `appTools/ToolQRCode.py`).
 *
* ### Origen y verificación
 * `QRCode` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolQRCode.py`): `execute`, `convert_svg_to_geo`, `make`, `on_mouse_move` y `on_mouse_release`; la
 * biblioteca `qrcode` 7.4.2 está portada en `src/tools/QrCode.*` (licencia BSD en `NOTICE`). Atajo Alt+Q.
 * `oracle_qrcode.py`: la misma versión, los mismos módulos, el SVG exportado texto por texto, la geometría y el Gerber.
 *
 * ### Desvíos y errores del original corregidos
 * Si el texto no entra, el port avisa y no espera el clic. El PNG sale siempre en 8 bits por canal. Corregidos: no se podía
 * cancelar (el botón derecho sin arrastre cancela), la geometría sólida quedaba sin unir y el cobre bajo el código quedaba
 * debajo (`GuiFixed.QRCodeCanBeCancelledAndIsUnited`). Los módulos miden `boxSize / 10`, como en el original.
 */
#pragma once

#include <QPointer>
#include <optional>

#include <QMetaObject>
#include <QPointF>

#include "gui/generated/QRCodeToolUIBase.h"
#include "gui/tools/ToolInfo.h"
#include "tools/QrCode.h"

namespace flatcam::gui {

class App;
class FlatCAMObj;

/**
 * @brief Panel y lógica del código QR (Alt+Q): arma el código con la biblioteca `qrcode` portada, lo muestra siguiendo
 * al mouse y con un clic lo inserta en el Gerber elegido (que se modifica, como el original); también exporta el código
 * a PNG y a SVG.
 */
class QRCodeTool : public QRCodeToolUIBase {
    Q_OBJECT
public:
    /** @brief Capa auxiliar de la vista previa. */
    static constexpr int kLayerId = -6;
    /** @brief Crea el panel. @param app Aplicación. @param parent Widget padre. */
    explicit QRCodeTool(App* app, QWidget* parent = nullptr);
    /** @brief Nombre y título de la pestaña. @return Los datos. */
    static ToolInfo info();
    /** @brief Prepara la herramienta al abrirla (`set_tool_ui`). */
    void setToolUi();
    /** @brief "Generar código QR" (`execute`): arma la geometría y espera el clic. @return `false` si no se pudo. */
    bool execute();
    /** @brief Un movimiento del mouse (`on_mouse_move`): dibuja el código ahí. @param world Posición (ajustada). */
    void onMove(const QPointF& world);
    /** @brief Un clic (`on_mouse_release`): con el izquierdo inserta el código. @param world Posición. @param b Botón. */
    void onRelease(const QPointF& world, Qt::MouseButton b);
    /** @brief Exporta a PNG (`job_thread_qr_png`). @param path Archivo. @return `true` si se guardó. */
    bool exportPng(const QString& path);
    /** @brief Exporta a SVG (`job_thread_qr_svg`). @param path Archivo. @return `true` si se guardó. */
    bool exportSvg(const QString& path);
    /** @brief Si espera el clic. @return `true` si lo espera. */
    bool isPlacing() const { return placing_; }

private:
    /** @brief El código del panel. @return La matriz, o vacío si no se pudo (con el mensaje). */
    std::optional<QrMatrix> makeMatrix();
    /** @brief `make(pos)`: inserta el código en el Gerber. @param pos Posición. */
    void make(const QPointF& pos);
    /** @brief Deja de seguir al mouse (`on_exit`). */
    void onExit();
    /** @brief Fondo transparente (`on_transparent_back_color`). @param on Marcado. */
    void onTransparent(bool on);

    App* app_;
    QPointer<FlatCAMObj> grb_;
    std::optional<QrGeometry> geo_;
    bool placing_{false};
    QString oldBackColor_;
    QMetaObject::Connection moveConn_, releaseConn_;
};

}  // namespace flatcam::gui
