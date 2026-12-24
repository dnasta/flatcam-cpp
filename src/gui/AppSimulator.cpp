// La pestaña "Simulador" en la aplicación (agregado del port, AGENTS.md 15.4): abrirla desde un CNC Job y cerrarla.
#include "gui/App.h"
#include "gui/MainGUI.h"
#include "gui/Translation.h"
#include "gui/objects/CNCJobObject.h"
#include "gui/sim/SimulatorTab.h"

namespace flatcam::gui {

SimulatorTab* App::simulatorTab() const {
    FCDetachableTab2* area = ui_->plot_tab_area;
    for (int i = 0; i < area->count(); ++i)
        if (auto* t = qobject_cast<SimulatorTab*>(area->widget(i))) return t;
    return nullptr;
}

SimulatorTab* App::openSimulator(CNCJobObject* job) {
    if (!job) return nullptr;
    FCDetachableTab2* area = ui_->plot_tab_area;
    if (SimulatorTab* t = simulatorTab()) {
        t->setJob(job);
        area->setCurrentWidget(t);
        return t;
    }
    auto* tab = new SimulatorTab(this, job);
    area->addTab(tab, tr_("Simulator"));
    area->setCurrentWidget(tab);
    connect(tab, &SimulatorTab::jobGone, this, [this] { closeSimulator(); });
    return tab;
}

void App::closeSimulator() {
    FCDetachableTab2* area = ui_->plot_tab_area;
    for (int i = 0; i < area->count(); ++i)
        if (qobject_cast<SimulatorTab*>(area->widget(i))) {
            area->closeTab(i);
            return;
        }
}

}  // namespace flatcam::gui
