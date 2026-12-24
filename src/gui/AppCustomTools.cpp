// La biblioteca de herramientas personalizadas y su pestaña (agregado del port, AGENTS.md 15.5).
#include <QDir>

#include "gui/App.h"
#include "gui/CustomToolsTab.h"
#include "gui/MainGUI.h"
#include "gui/ToolsDBTab.h"
#include "gui/Translation.h"

namespace flatcam::gui {

ToolLibrary& App::customTools() {
    if (!customToolsLoaded_) {
        customToolsLoaded_ = true;
        const QString path = dataPath() + "/custom_tools.json";
        if (QFile::exists(path)) {
            std::string err;
            if (!customTools_.loadFile(path.toStdString(), err))
                ui_->inform("[WARNING] " + tr_("The tool library could not be read.") + " " + path);
        }
    }
    return customTools_;
}

bool App::saveCustomTools() {
    customTools();  // que no se pise un archivo que todavía no se leyó
    QDir().mkpath(dataPath());
    std::string err;
    if (!customTools_.saveFile((dataPath() + "/custom_tools.json").toStdString(), err)) {
        ui_->inform("[ERROR_NOTCL] " + tr_("The tool library could not be saved."));
        return false;
    }
    return true;
}

bool App::addCustomToolToDatabase(const std::string& id, int target) {
    const CustomTool* t = customTools().findById(id);
    if (!t) return false;
    ToolsDBTab* db = openToolsDatabase();
    if (!db) return false;
    db->addCustomTool(*t, target);
    return true;
}

CustomToolsTab* App::customToolsTab() const {
    FCDetachableTab2* area = ui_->plot_tab_area;
    for (int i = 0; i < area->count(); ++i)
        if (auto* t = qobject_cast<CustomToolsTab*>(area->widget(i))) return t;
    return nullptr;
}

CustomToolsTab* App::openCustomTools() {
    FCDetachableTab2* area = ui_->plot_tab_area;
    if (CustomToolsTab* t = customToolsTab()) {
        t->refreshIfClean();  // con ediciones sin guardar solo se trae al frente
        area->setCurrentWidget(t);
        return t;
    }
    auto* tab = new CustomToolsTab(this);
    area->addTab(tab, tr_("Custom Tools"));
    area->setCurrentWidget(tab);
    return tab;
}

}  // namespace flatcam::gui
