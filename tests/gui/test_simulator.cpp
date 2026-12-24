// El simulador de CNC (fase S2): reproductor con reloj simulado, vista plana, texto con la línea en curso y pestaña.
#include <gtest/gtest.h>

#include <QPlainTextEdit>
#include <QTextBlock>
#include <QPushButton>

#include "gui/App.h"
#include "gui/AppTextEditor.h"
#include "gui/MainGUI.h"
#include "gui/PlotCanvas.h"
#include "gui/objects/CNCJobObject.h"
#include "gui/objects/ObjectCollection.h"
#include "gui/objects/ObjectUIs.h"
#include "gui/sim/SimPlayer.h"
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
