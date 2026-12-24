// El simulador de CNC (fase S2): reproductor con reloj simulado, vista plana, texto con la línea en curso y pestaña.
#include <gtest/gtest.h>

#include <QPlainTextEdit>
#include <cmath>
#include <QEventLoop>
#include <QTimer>
#include <QTextBlock>
#include <QPushButton>

#include "gui/App.h"
#include "gui/AppTextEditor.h"
#include "gui/MainGUI.h"
#include "gui/Preferences.h"
#include "gui/PlotCanvas.h"
#include "gui/objects/CNCJobObject.h"
#include "gui/objects/ObjectCollection.h"
#include "gui/objects/ObjectUIs.h"
#include "gui/sim/SimCamera3D.h"
#include "gui/sim/SimPlayer.h"
#include "gui/sim/SimToolMesh.h"
#include "gui/sim/SimView3D.h"
#include "gui/sim/SimulatorTab.h"

using namespace flatcam;
using namespace flatcam::gui;

namespace {

const QString kDir = QString(FLATCAM_TEST_DATA_DIR);

CNCJobObject* firstJob(App& app, const QString& name = "luz de noche Pascual-Edge_Cuts.gbr_cutout_cnc") {
    EXPECT_TRUE(app.openProject(kDir + "/luz_de_noche/luz_de_noche_reducido.FlatPrj"));
    return dynamic_cast<CNCJobObject*>(app.collection()->byName(name));
}

struct FakeClock {
    double t{0.0};
    SimPlayer::Clock fn() { return [this] { return t; }; }
};

}  // namespace

TEST(GuiSimulator, PlayerAdvancesWithTheInjectedClockAndSpeed) {
    App app;
    CNCJobObject* job = firstJob(app);
    ASSERT_NE(job, nullptr);
    FakeClock clk;
    SimulatorTab tab(&app, job, clk.fn());
    SimPlayer* p = tab.player();
    ASSERT_GT(p->total(), 5.0);
    EXPECT_FALSE(p->playing());
    p->play();
    EXPECT_TRUE(p->playing());
    clk.t = 2.0;
    p->tick();
    EXPECT_NEAR(p->time(), 2.0, 1e-9);
    p->setSpeed(10.0);
    clk.t = 3.0;
    p->tick();
    EXPECT_NEAR(p->time(), 12.0, 1e-9);
    p->pause();
    clk.t = 100.0;
    p->tick();
    EXPECT_NEAR(p->time(), 12.0, 1e-9);  // en pausa no avanza
    // Al final se detiene solo.
    p->play();
    clk.t = 100.0 + p->total();
    p->tick();
    EXPECT_DOUBLE_EQ(p->time(), p->total());
    EXPECT_FALSE(p->playing());
    // Reproducir estando al final empieza de nuevo.
    p->play();
    EXPECT_DOUBLE_EQ(p->time(), 0.0);
    EXPECT_TRUE(p->playing());
}

TEST(GuiSimulator, SeekStepAndSpeedText) {
    App app;
    CNCJobObject* job = firstJob(app);
    FakeClock clk;
    SimulatorTab tab(&app, job, clk.fn());
    SimPlayer* p = tab.player();
    p->seek(-5.0);
    EXPECT_DOUBLE_EQ(p->time(), 0.0);
    p->seek(1e9);
    EXPECT_DOUBLE_EQ(p->time(), p->total());
    p->seek(p->total() / 2);
    const double mid = p->time();
    p->stepForward();
    EXPECT_GT(p->time(), mid);
    const double after = p->time();
    p->stepBack();
    EXPECT_LT(p->time(), after);
    EXPECT_TRUE(tab.setSpeedText("0.5x"));
    EXPECT_DOUBLE_EQ(p->speed(), 0.5);
    EXPECT_TRUE(tab.setSpeedText("2,5"));
    EXPECT_DOUBLE_EQ(p->speed(), 2.5);
    EXPECT_FALSE(tab.setSpeedText("abc"));
    EXPECT_FALSE(tab.setSpeedText("-3"));
    EXPECT_DOUBLE_EQ(p->speed(), 2.5);
    EXPECT_TRUE(tab.timeText().contains(" / "));
    EXPECT_TRUE(tab.liveText().contains("X "));
    EXPECT_FALSE(tab.liveText().contains("%%"));
}

TEST(GuiSimulator, TextLineFollowsTheTimeAndClickingALineSeeks) {
    App app;
    CNCJobObject* job = firstJob(app);
    FakeClock clk;
    SimulatorTab tab(&app, job, clk.fn());
    SimPlayer* p = tab.player();
    const GcodeSimulation& sim = tab.simulation();
    ASSERT_FALSE(sim.empty());
    p->seek(p->total() * 0.6);
    const int line = sim.stateAt(p->time()).line;
    EXPECT_EQ(tab.textEditor()->plainEditor()->textCursor().blockNumber() + 1, line);
    EXPECT_EQ(tab.textEditor()->plainEditor()->extraSelections().size(), 1);
    // Un clic en otra línea lleva el reproductor a ese instante.
    const int target = std::max(1, line / 2);
    QTextCursor c(tab.textEditor()->plainEditor()->document()->findBlockByNumber(target - 1));
    tab.textEditor()->plainEditor()->setTextCursor(c);
    EXPECT_NEAR(p->time(), sim.timeOfLine(target), 1e-9);
}

TEST(GuiSimulator, FlatViewKeepsFinishedChunksAsFixedLayersAndDropsThemWhenRewinding) {
    App app;
    CNCJobObject* job = firstJob(app, "luz de noche Pascual-PTH.drl_cnc");
    ASSERT_NE(job, nullptr);
    FakeClock clk;
    SimulatorTab tab(&app, job, clk.fn());
    SimPlayer* p = tab.player();
    PlotCanvas* cv = tab.canvas();
    EXPECT_TRUE(cv->hasLayer(SimFlatView::kRemainingLayer));
    EXPECT_TRUE(cv->hasLayer(SimFlatView::kToolLayer));
    EXPECT_FALSE(cv->hasLayer(SimFlatView::kTailLayer));  // en el instante 0 no hay nada hecho
    p->seek(p->total() * 0.5);
    EXPECT_TRUE(cv->hasLayer(SimFlatView::kTailLayer));
    const std::size_t lastSeg = tab.simulation().segments().size() - 1;
    p->toEnd();
    EXPECT_EQ(tab.flatView()->fixedChunks(), lastSeg / SimFlatView::kChunk);
    p->seek(0.0);
    EXPECT_EQ(tab.flatView()->fixedChunks(), 0u);
    EXPECT_FALSE(cv->hasLayer(SimFlatView::kTailLayer));
}

TEST(GuiSimulator, TheAppOpensOneTabAndClosesItWhenTheJobIsDeletedOrTheProjectIsNew) {
    App app;
    CNCJobObject* job = firstJob(app);
    ASSERT_NE(job, nullptr);
    ASSERT_NE(app.collection()->byName("luz de noche Pascual-PTH.drl_cnc"), nullptr);
    EXPECT_EQ(app.simulatorTab(), nullptr);
    {
        auto* view = app.ui()->collection_view;
        view->setCurrentIndex(app.collection()->indexOf(job));
        view->selectionModel()->select(app.collection()->indexOf(job), QItemSelectionModel::ClearAndSelect);
    }
    auto* ui = qobject_cast<CNCObjectUI*>(job->propertiesUi());
    ASSERT_NE(ui, nullptr);
    ASSERT_NE(ui->simulate_button, nullptr);
    ui->simulate_button->click();
    SimulatorTab* t = app.simulatorTab();
    ASSERT_NE(t, nullptr);
    EXPECT_EQ(t->job(), job);
    // Abrir otra vez no agrega otra pestaña: cambia de trabajo.
    auto* other = dynamic_cast<CNCJobObject*>(app.collection()->byName("luz de noche Pascual-PTH.drl_cnc"));
    ASSERT_NE(other, nullptr);
    EXPECT_EQ(app.openSimulator(other), t);
    EXPECT_EQ(t->job(), other);
    int tabs = 0;
    for (int i = 0; i < app.ui()->plot_tab_area->count(); ++i)
        if (qobject_cast<SimulatorTab*>(app.ui()->plot_tab_area->widget(i))) ++tabs;
    EXPECT_EQ(tabs, 1);
    // Borrar el que no se simula deja la pestaña; borrar el que se simula la cierra.
    app.deleteByName(job->name());
    EXPECT_EQ(app.simulatorTab(), t);
    app.deleteByName(other->name());
    QCoreApplication::processEvents();
    EXPECT_EQ(app.simulatorTab(), nullptr);
    // Nuevo proyecto también.
    CNCJobObject* j2 = firstJob(app);
    ASSERT_NE(j2, nullptr);
    app.openSimulator(j2);
    ASSERT_NE(app.simulatorTab(), nullptr);
    app.clearProject();
    QCoreApplication::processEvents();
    EXPECT_EQ(app.simulatorTab(), nullptr);
}

namespace {

/** Altura (z) máxima y radio máximo de una malla de la herramienta. */
void meshExtent(const std::vector<float>& m, double& zMax, double& rMax, double& rAtTip) {
    zMax = 0;
    rMax = 0;
    rAtTip = 1e9;
    for (std::size_t i = 0; i + 5 < m.size(); i += 6) {
        zMax = std::max<double>(zMax, m[i + 2]);
        rMax = std::max<double>(rMax, std::hypot(m[i], m[i + 1]));
        if (m[i + 2] < 1e-6) rAtTip = std::min<double>(rAtTip, std::hypot(m[i], m[i + 1]));
    }
}

}  // namespace

TEST(GuiSimulator, ToolMeshesFollowTheToolType) {
    double zMax, rMax, rTip;
    // Punta plana: cilindro del diámetro de la herramienta.
    SimToolShape flat;
    flat.diameter = 1.2;
    auto m = buildToolMesh(flat);
    ASSERT_FALSE(m.empty());
    EXPECT_EQ(m.size() % 18, 0u);  // triángulos con seis números por vértice
    meshExtent(m, zMax, rMax, rTip);
    EXPECT_NEAR(rMax, 0.6, 1e-5);
    EXPECT_NEAR(zMax, toolMeshLength(flat), 1e-5);
    // Fresa en V: la punta de 0,1 y el ángulo de 30 grados dan la altura del cono.
    SimToolShape v;
    v.kind = SimToolKind::VBit;
    v.diameter = 0.8;
    v.tipDiameter = 0.1;
    v.tipAngle = 30.0;
    const double h = (0.4 - 0.05) / std::tan(15.0 * M_PI / 180.0);
    EXPECT_NEAR(toolTipHeight(v), h, 1e-9);
    m = buildToolMesh(v);
    meshExtent(m, zMax, rMax, rTip);
    EXPECT_NEAR(rMax, 0.4, 1e-5);
    EXPECT_NEAR(rTip, 0.0, 1e-5);  // el centro de la punta plana
    bool coneRing = false;  // hay vértices a z = 0 con el radio de la punta
    for (std::size_t i = 0; i + 5 < m.size(); i += 6)
        if (m[i + 2] < 1e-6 && std::abs(std::hypot(m[i], m[i + 1]) - 0.05) < 1e-5) coneRing = true;
    EXPECT_TRUE(coneRing);
    EXPECT_GE(toolMeshLength(v), h);
    // Broca: punta de 118 grados que termina en un punto.
    SimToolShape d;
    d.kind = SimToolKind::Drill;
    d.diameter = 1.0;
    EXPECT_NEAR(toolTipHeight(d), 0.5 / std::tan(59.0 * M_PI / 180.0), 1e-9);
    m = buildToolMesh(d);
    meshExtent(m, zMax, rMax, rTip);
    EXPECT_NEAR(rTip, 0.0, 1e-9);
    EXPECT_NEAR(rMax, 0.5, 1e-5);
    // Láser: cilindro delgado, nunca más ancho que 1 mm.
    SimToolShape l;
    l.kind = SimToolKind::Laser;
    l.diameter = 5.0;
    m = buildToolMesh(l);
    meshExtent(m, zMax, rMax, rTip);
    EXPECT_LE(rMax, 0.5 + 1e-6);
    // Las normales son unitarias.
    for (std::size_t i = 0; i + 5 < m.size(); i += 6)
        EXPECT_NEAR(std::sqrt(m[i + 3] * m[i + 3] + m[i + 4] * m[i + 4] + m[i + 5] * m[i + 5]), 1.0, 1e-4);
}

TEST(GuiSimulator, ToolShapeComesFromTheCncJob) {
    CncToolRow row;
    row.dia = 0.8;
    row.toolType = "V";
    row.data = JsonValue::object();
    row.data.set("vtipdia", JsonValue::real(0.2));
    row.data.set("vtipangle", JsonValue::real(60.0));
    SimToolShape s = toolShapeFor(&row, false, false);
    EXPECT_EQ(s.kind, SimToolKind::VBit);
    EXPECT_DOUBLE_EQ(s.diameter, 0.8);
    EXPECT_DOUBLE_EQ(s.tipDiameter, 0.2);
    EXPECT_DOUBLE_EQ(s.tipAngle, 60.0);
    row.toolType = "C1";
    EXPECT_EQ(toolShapeFor(&row, false, false).kind, SimToolKind::Flat);
    EXPECT_EQ(toolShapeFor(&row, true, false).kind, SimToolKind::Drill);
    EXPECT_EQ(toolShapeFor(&row, false, true).kind, SimToolKind::Laser);
    EXPECT_EQ(toolShapeFor(nullptr, false, false).kind, SimToolKind::Flat);
}

TEST(GuiSimulator, CameraOrbitsPansZoomsAndFrames) {
    SimCamera3D c;
    c.fit(QVector3D(-10, -5, -2), QVector3D(10, 5, 2));
    EXPECT_NEAR(c.state().target.x(), 0, 1e-5);
    // El punto mirado cae en el centro de la pantalla.
    auto project = [&](const QVector3D& p) { return (c.projection(1.5) * c.view()).map(p); };
    EXPECT_NEAR(project(c.state().target).x(), 0.0, 1e-4);
    EXPECT_NEAR(project(c.state().target).y(), 0.0, 1e-4);
    // La caja entera entra en la vista.
    for (float x : {-10.f, 10.f})
        for (float y : {-5.f, 5.f})
            for (float z : {-2.f, 2.f}) {
                const QVector3D q = project({x, y, z});
                EXPECT_LT(std::abs(q.x()), 1.0f);
                EXPECT_LT(std::abs(q.y()), 1.0f);
            }
    // La elevación se acota y el acimut da la vuelta.
    c.orbit(0, 500);
    EXPECT_NEAR(c.state().elevation, 89.9, 1e-9);
    c.orbit(0, -1000);
    EXPECT_NEAR(c.state().elevation, -89.9, 1e-9);
    c.orbit(400, 0);
    EXPECT_LT(std::abs(c.state().azimuth), 360.0);
    // Vistas rápidas: arriba mira hacia -Z con Y hacia arriba de la pantalla; de frente, el ojo queda en -Y.
    c.setPreset(SimViewPreset::Top);
    EXPECT_GT(c.eye().z(), c.state().target.z() + 0.99 * c.state().distance);
    const QMatrix4x4 vTop = c.view();
    EXPECT_GT(vTop.map(c.state().target + QVector3D(0, 1, 0)).y(), vTop.map(c.state().target).y());
    c.setPreset(SimViewPreset::Front);
    EXPECT_LT(c.eye().y(), c.state().target.y() - 0.99 * c.state().distance);
    c.setPreset(SimViewPreset::Side);
    EXPECT_GT(c.eye().x(), c.state().target.x() + 0.99 * c.state().distance);
    // Acercar achica la distancia; desplazar mueve el punto en el plano de la pantalla.
    const double d0 = c.state().distance;
    c.zoom(2.0);
    EXPECT_NEAR(c.state().distance, d0 / 2.0, 1e-9);
    const QVector3D t0 = c.state().target;
    c.setPreset(SimViewPreset::Top);
    c.pan(0.1, 0.0, 1.0);  // el arrastre a la derecha mueve el punto a la izquierda
    EXPECT_LT(c.state().target.x(), t0.x());
    EXPECT_NEAR(c.state().target.z(), t0.z(), 1e-5);
    // La ortográfica no cambia dónde cae el punto mirado.
    c.setOrthographic(true);
    EXPECT_NEAR((c.projection(1.0) * c.view()).map(c.state().target).x(), 0.0, 1e-4);
}

TEST(GuiSimulator, SwitchingBetweenFlatAnd3DKeepsPositionAndSpeed) {
    App app;
    CNCJobObject* job = firstJob(app);
    FakeClock clk;
    SimulatorTab tab(&app, job, clk.fn());
    SimPlayer* p = tab.player();
    EXPECT_FALSE(tab.is3D());
    p->setSpeed(5.0);
    p->seek(p->total() * 0.4);
    const double t = p->time();
    tab.setView3D(true);
    EXPECT_TRUE(tab.is3D());
    EXPECT_DOUBLE_EQ(p->time(), t);
    EXPECT_DOUBLE_EQ(p->speed(), 5.0);
    // La vista 3D sigue el tiempo mientras está a la vista, y lo hecho crece.
    const std::size_t doneMid = tab.view3D()->doneCutSegments() + tab.view3D()->doneTravelSegments();
    EXPECT_GT(doneMid, 0u);
    p->seek(p->total() * 0.8);
    EXPECT_GT(tab.view3D()->doneCutSegments() + tab.view3D()->doneTravelSegments(), doneMid);
    p->seek(0.0);
    EXPECT_EQ(tab.view3D()->doneCutSegments() + tab.view3D()->doneTravelSegments(), 0u);
    // Lo que pasó con la 3D a la vista se ve al volver a la plana.
    p->seek(p->total() * 0.9);
    tab.setView3D(false);
    EXPECT_FALSE(tab.is3D());
    EXPECT_TRUE(tab.canvas()->hasLayer(SimFlatView::kTailLayer));
    EXPECT_DOUBLE_EQ(p->time(), p->total() * 0.9);
    // La herramienta del Corte es una fresa de punta plana; la del taladro, una broca.
    EXPECT_NE(tab.toolShape(1).kind, SimToolKind::Drill);
    SimulatorTab drill(&app, dynamic_cast<CNCJobObject*>(app.collection()->byName("luz de noche Pascual-PTH.drl_cnc")),
                       clk.fn());
    EXPECT_EQ(drill.toolShape(1).kind, SimToolKind::Drill);
}

TEST(GuiSimulator, Camera3DQuickViewsAndResetThroughTheView) {
    App app;
    CNCJobObject* job = firstJob(app);
    SimulatorTab tab(&app, job);
    SimView3D* v = tab.view3D();
    v->viewPreset(SimViewPreset::Top);
    EXPECT_NEAR(v->camera().state().elevation, 89.9, 1e-9);
    v->setOrthographic(true);
    EXPECT_TRUE(v->camera().state().orthographic);
    int signals = 0;
    QObject::connect(v, &SimView3D::cameraChanged, [&] { ++signals; });
    v->resetCamera();
    EXPECT_EQ(signals, 1);
    EXPECT_NEAR(v->camera().state().elevation, 35.0, 1e-9);
    // Cambiar de CNC Job encuadra la cámara al recorrido nuevo.
    const QVector3D before = v->camera().state().target;
    tab.setJob(dynamic_cast<CNCJobObject*>(app.collection()->byName("luz de noche Pascual-PTH.drl_cnc")));
    EXPECT_NE(v->camera().state().target, before);
}

TEST(GuiSimulator, MaterialFollowsThePlayerThicknessAndTheCheckbox) {
    App app;
    CNCJobObject* job = firstJob(app);
    FakeClock clk;
    SimulatorTab tab(&app, job, clk.fn());
    SimPlayer* p = tab.player();
    tab.setView3D(true);
    ASSERT_TRUE(tab.material().ready());
    EXPECT_TRUE(tab.materialShown());
    EXPECT_EQ(tab.material().map().touchedCells(), 0u);
    p->seek(p->total() * 0.5);
    const std::size_t mid = tab.material().map().touchedCells();
    EXPECT_GT(mid, 0u);
    p->seek(p->total());
    EXPECT_GT(tab.material().map().touchedCells(), mid);
    // El contorno atraviesa la placa de lado a lado.
    EXPECT_GT(tab.material().map().throughCells(), 0u);
    // Hacia atrás el material vuelve a como estaba.
    p->seek(p->total() * 0.5);
    EXPECT_EQ(tab.material().map().touchedCells(), mid);
    // Una plaqueta más gruesa que la profundidad del corte no queda atravesada.
    tab.setMaterialThickness(50.0);
    EXPECT_DOUBLE_EQ(tab.material().settings().thickness, 50.0);
    p->seek(p->total());
    EXPECT_EQ(tab.material().map().throughCells(), 0u);
    // Sin la casilla no se calcula nada nuevo.
    tab.setMaterialShown(false);
    p->seek(0.0);
    p->seek(p->total());
    EXPECT_FALSE(tab.materialShown());
}

TEST(GuiSimulator, PreferencesDriveTheSimulatorAndTheCameraIsSaved) {
    App app;
    Preferences* pr = app.preferences();
    // De fábrica.
    EXPECT_FALSE(app.defaults()["sim_view_3d"].toBool(true));
    EXPECT_TRUE(app.defaults()["sim_show_material"].toBool(false));
    EXPECT_DOUBLE_EQ(app.defaults()["sim_cam_azimuth"].toDouble(), -45.0);
    for (const char* k : {"sim_view_3d", "sim_ortho", "sim_show_material", "sim_material_thickness", "sim_rapid_speed",
                          "sim_acceleration", "sim_toolchange_time", "sim_cam_azimuth", "sim_cam_elevation", "sim_cam_zoom"})
        ASSERT_EQ(Preferences::fields().count(k), 1u) << k;
    CNCJobObject* job = firstJob(app);
    FakeClock clk;
    double flatTotal = 0.0;
    {
        SimulatorTab tab(&app, job, clk.fn());
        EXPECT_FALSE(tab.is3D());
        flatTotal = tab.player()->total();
    }
    // Con aceleración el total crece; la vista y la cámara salen de las Preferencias.
    pr->set("sim_acceleration", flatcam::JsonValue::real(200.0));
    pr->set("sim_view_3d", flatcam::JsonValue::boolean(true));
    pr->set("sim_ortho", flatcam::JsonValue::boolean(true));
    pr->set("sim_cam_azimuth", flatcam::JsonValue::real(10.0));
    pr->set("sim_cam_elevation", flatcam::JsonValue::real(60.0));
    pr->set("sim_cam_zoom", flatcam::JsonValue::real(0.5));
    pr->set("sim_material_thickness", flatcam::JsonValue::real(2.4));
    pr->set("sim_show_material", flatcam::JsonValue::boolean(false));
    SimulatorTab tab(&app, job, clk.fn());
    EXPECT_TRUE(tab.is3D());
    EXPECT_GT(tab.player()->total(), flatTotal);
    const SimCameraState& c = tab.view3D()->camera().state();
    EXPECT_DOUBLE_EQ(c.azimuth, 10.0);
    EXPECT_DOUBLE_EQ(c.elevation, 60.0);
    EXPECT_TRUE(c.orthographic);
    EXPECT_NEAR(tab.view3D()->cameraZoom(), 0.5, 1e-9);
    EXPECT_FALSE(tab.materialShown());
    EXPECT_DOUBLE_EQ(tab.materialThickness(), 2.4);
    // Mover la cámara la guarda (con una demora corta) en las Preferencias.
    tab.view3D()->viewPreset(SimViewPreset::Top);
    {
        QEventLoop loop;
        QTimer::singleShot(1200, &loop, &QEventLoop::quit);
        loop.exec();
    }
    EXPECT_NEAR(app.defaults()["sim_cam_elevation"].toDouble(), 89.9, 1e-9);
    EXPECT_NEAR(app.defaults()["sim_cam_zoom"].toDouble(), 0.5, 1e-9);
    // "Restablecer cámara" de la pestaña de Preferencias.
    pr->open();
    ASSERT_NE(pr->tab()->sim_group_reset_camera_button, nullptr);
    pr->tab()->sim_group_reset_camera_button->click();
    EXPECT_DOUBLE_EQ(pr->tab()->sim_group_azimuth_entry->value(), -45.0);
    EXPECT_DOUBLE_EQ(pr->tab()->sim_group_elevation_entry->value(), 35.0);
    EXPECT_DOUBLE_EQ(pr->tab()->sim_group_zoom_entry->value(), 1.0);
}
