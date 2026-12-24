/**
 * @file SimulatorTab.h
 * @brief La pestaña "Simulador": reproduce el G-code de un CNC Job con un reproductor, la vista plana, el texto del
 * G-code con la línea en curso resaltada y los datos en vivo.
 *
 * Es un agregado del port (no existe en el original; `AGENTS.md`, sección 15.4, fase S2). El tiempo que muestra es una
 * **estimación** (avance y velocidad de rápidos, sin aceleración).
 */
#pragma once

#include <QPointer>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QTimer>
#include <QWidget>
#include <memory>

#include "cam/GcodeSimulation.h"
#include "cam/MaterialRemoval.h"
#include "gui/sim/SimFlatView.h"
#include "gui/sim/SimPlayer.h"
#include "gui/sim/SimToolMesh.h"

class QComboBox;
class QLabel;
class QPushButton;
class QSlider;
class QStackedWidget;

namespace flatcam::gui {

class App;
class AppTextEditor;
class CNCJobObject;
class PlotCanvas;
class SimZGauge;
class SimView3D;

/** @brief La pestaña del simulador. */
class SimulatorTab : public QWidget {
    Q_OBJECT
public:
    /**
     * @brief Crea la pestaña.
     * @param app La aplicación.
     * @param job El CNC Job a simular.
     * @param clock Reloj del reproductor (vacío: el del sistema; los tests lo inyectan).
     */
    SimulatorTab(App* app, CNCJobObject* job, SimPlayer::Clock clock = {});
    /** @brief Destructor. */
    ~SimulatorTab() override;

    /** @brief El CNC Job que se simula. @return El objeto o nulo. */
    CNCJobObject* job() const { return job_; }
    /** @brief Cambia el CNC Job (carga su G-code y vuelve al principio). @param job El objeto. */
    void setJob(CNCJobObject* job);
    /** @brief Vuelve a llenar el combo con los CNC Job del proyecto (conserva el elegido si sigue). */
    void refreshJobs();
    /** @brief El reproductor. @return El reproductor. */
    SimPlayer* player() { return &player_; }
    /** @brief La simulación. @return La simulación. */
    const GcodeSimulation& simulation() const { return sim_; }
    /** @brief El texto del G-code. @return El editor. */
    AppTextEditor* textEditor() const { return text_; }
    /** @brief El canvas de la vista plana. @return El canvas. */
    PlotCanvas* canvas() const { return canvas_; }
    /** @brief La vista 3D. @return El widget. */
    SimView3D* view3D() const { return view3d_; }
    /** @brief Si se ve la vista 3D (si no, la plana). @return `true` si es la 3D. */
    bool is3D() const { return is3d_; }
    /** @brief Elige la vista; el reproductor, la posición y la velocidad no cambian. @param on `true`: 3D. */
    void setView3D(bool on);
    /** @brief La forma de la herramienta `T` del CNC Job que se simula. @param tool Número. @return La forma. */
    SimToolShape toolShape(int tool) const;
    /** @brief La herramienta personalizada de la herramienta @p tool del trabajo (por su `custom_tool_id`). @param tool Número. @return La herramienta o nula. */
    const CustomTool* customToolFor(int tool) const;
    /** @brief Si se muestra el material que se corta en la vista 3D. @return `true` si sí. */
    bool materialShown() const { return showMaterial_; }
    /** @brief Muestra u oculta el material (casilla "Material"). @param on `true`: se ve. */
    void setMaterialShown(bool on);
    /** @brief Espesor de la plaqueta simulada, en mm. @return Milímetros. */
    double materialThickness() const { return matSettings_.thickness; }
    /** @brief Cambia el espesor de la plaqueta y rehace el material. @param mm Milímetros (mayor que 0). */
    void setMaterialThickness(double mm);
    /** @brief El material simulado (para los tests). @return El material. */
    MaterialSimulation& material() { return material_; }
    /** @brief La vista plana. @return La vista. */
    SimFlatView* flatView() { return view_.get(); }
    /** @brief El texto de los datos en vivo (para los tests). @return Una línea por dato. */
    QString liveText() const;
    /** @brief El rótulo del tiempo ("00:05 / 01:20"). @return El texto. */
    QString timeText() const;
    /** @brief Pone la velocidad desde el texto del combo ("2x", "0.5"). @param text Texto. @return Si se entendió. */
    bool setSpeedText(const QString& text);

Q_SIGNALS:
    /** @brief Se borró el CNC Job que se simulaba (la aplicación cierra la pestaña). */
    void jobGone();

private:
    void build();
    void loadJob();
    void setupMaterial();
    void saveViewPrefs();
    void scheduleCameraSave();
    void onTime(double t);
    void onPlaying(bool on);
    void onCursorMoved();
    void highlightLine(int line);
    double toDisplay(double mm) const;
    QString unitsText() const;

    App* app_;
    QPointer<CNCJobObject> job_;
    GcodeSimulation sim_;
    MaterialSimulation material_;
    MaterialSettings matSettings_;
    bool showMaterial_{true};
    QCheckBox* orthoBox_{nullptr};
    QCheckBox* matBox_{nullptr};
    QDoubleSpinBox* thickSpin_{nullptr};
    QTimer* camTimer_{nullptr};
    bool restoring_{false};  ///< Se están poniendo los valores de las Preferencias (no se guardan de vuelta).
    SimPlayer player_;
    PlotCanvas* canvas_{nullptr};
    SimView3D* view3d_{nullptr};
    QStackedWidget* stack_{nullptr};
    QWidget* view3dBar_{nullptr};
    QPushButton* btn2d_{nullptr};
    QPushButton* btn3d_{nullptr};
    bool is3d_{false};
    double time_{0.0};
    std::unique_ptr<SimFlatView> view_;
    AppTextEditor* text_{nullptr};
    SimZGauge* zGauge_{nullptr};
    QComboBox* jobCombo_{nullptr};
    QComboBox* speedCombo_{nullptr};
    QSlider* slider_{nullptr};
    QPushButton* playButton_{nullptr};
    QLabel* timeLabel_{nullptr};
    QLabel* liveLabel_{nullptr};
    QLabel* infoLabel_{nullptr};
    bool updating_{false};
    bool resumeAfterDrag_{false};
    int lastLine_{-1};
    QStringList warnings_;
};

}  // namespace flatcam::gui
