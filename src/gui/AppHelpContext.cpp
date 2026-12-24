// Manual del usuario: abrirlo (F1, Ayuda -> Manual del usuario) en la página que corresponde a lo que el usuario tiene a
// la vista, y el estado de los paneles y de Preferencias que las páginas muestran.
#include <QAbstractSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QRadioButton>
#include <QTextEdit>
#include <QUrl>

#include "gui/CustomToolsTab.h"
#include "gui/App.h"
#include "gui/sim/SimulatorTab.h"
#include "gui/AppTextEditor.h"
#include "gui/MainGUI.h"
#include "gui/PanelMembers.h"
#include "gui/Preferences.h"
#include "gui/Translation.h"
#include "gui/widgets/RadioSet.h"
#include "gui/help/ManualWindow.h"

namespace flatcam::gui {

namespace {

/// El estado de un control, como lo muestra el manual y con lo que se compara en `{{if ...}}`.
std::optional<HelpValue> widgetState(QObject* o) {
    if (!o) return std::nullopt;
    HelpValue v;
    if (auto* cb = qobject_cast<QCheckBox*>(o)) {
        const bool on = cb->isChecked();
        v.display = (on ? QString::fromUtf8("\u2611 ") : QString::fromUtf8("\u2610 ")) + (on ? tr_("enabled") : tr_("disabled"));
        v.matches = on ? QStringList{"on", "1", "true", "yes"} : QStringList{"off", "0", "false", "no"};
        return v;
    }
    if (auto* rs = qobject_cast<RadioSet*>(o)) {
        const auto buttons = rs->findChildren<QRadioButton*>();
        for (int i = 0; i < buttons.size(); ++i)
            if (buttons[i]->isChecked()) {
                v.display = buttons[i]->text().remove('&');
                v.matches = {QString::number(i), v.display, rs->value().toString()};
                return v;
            }
        v.display = "-";
        return v;
    }
    if (auto* c = qobject_cast<QComboBox*>(o)) {
        v.display = c->currentText();
        v.matches = {QString::number(c->currentIndex()), c->currentText(), c->currentData().toString()};
        return v;
    }
    if (auto* sp = qobject_cast<QAbstractSpinBox*>(o)) {
        v.display = sp->text();
        v.matches = {sp->text(), sp->text().trimmed()};
        return v;
    }
    if (auto* le = qobject_cast<QLineEdit*>(o)) {
        v.display = le->text().toHtmlEscaped();
        v.matches = {le->text()};
        return v;
    }
    if (auto* pe = qobject_cast<QPlainTextEdit*>(o)) {
        v.display = pe->toPlainText().left(60).toHtmlEscaped();
        v.matches = {pe->toPlainText()};
        return v;
    }
    if (auto* te = qobject_cast<QTextEdit*>(o)) {
        v.display = te->toPlainText().left(60).toHtmlEscaped();
        v.matches = {te->toPlainText()};
        return v;
    }
    if (QLineEdit* le = o->findChild<QLineEdit*>()) {  // FCColorEntry y similares
        v.display = le->text().toHtmlEscaped();
        v.matches = {le->text()};
        return v;
    }
    return std::nullopt;
}

}  // namespace

QString App::currentHelpPage() const {
    // Un editor abierto manda sobre lo demás.
    if (editorActive() && editedObject_) {
        switch (editedObject_->kind()) {
            case ObjectKind::Geometry: return "ed_geometry";
            case ObjectKind::Excellon: return "ed_excellon";
            case ObjectKind::Gerber: return "ed_gerber";
            default: break;
        }
    }
    if (QWidget* cur = ui_->plot_tab_area->currentWidget()) {
        if (cur->objectName() == "database_tab") return "tool_database";
        if (cur == codeEditor_.data()) return "ed_gcode";
        if (cur == static_cast<QWidget*>(simulatorTab())) return "simulator";
        if (cur == static_cast<QWidget*>(customToolsTab())) return "custom_tools";
        if (cur == const_cast<App*>(this)->shortcutsTab()) return "interface";
    }
    QWidget* tab = ui_->notebook->currentWidget();
    if (tab == ui_->tool_tab) {
        const QString name = ui_->tool_scroll_area->widget() ? ui_->tool_scroll_area->widget()->objectName() : QString();
        const std::pair<QString, const char*> tools[] = {
            {NccTool::info().toolName, "tool_ncc"}, {PaintTool::info().toolName, "tool_paint"},
            {IsolationTool::info().toolName, "tool_isolation"}, {DrillingTool::info().toolName, "tool_drilling"},
            {CutOutTool::info().toolName, "tool_cutout"}, {DblSidedTool::info().toolName, "tool_dblsided"},
            {TransformTool::info().toolName, "tool_transform"}, {DistanceTool::info().toolName, "tool_distance"},
            {DistanceMinTool::info().toolName, "tool_distancemin"}, {PropertiesTool::info().toolName, "tool_properties"},
            {PanelizeTool::info().toolName, "tool_panelize"}, {InvertTool::info().toolName, "tool_invert"},
            {CalculatorsTool::info().toolName, "tool_calculators"}, {CornersTool::info().toolName, "tool_corners"},
            {ExtractDrillsTool::info().toolName, "tool_extractdrills"}, {PunchTool::info().toolName, "tool_punch"},
            {SubTool::info().toolName, "tool_sub"}, {OptimalTool::info().toolName, "tool_optimal"},
            {EtchTool::info().toolName, "tool_etch"}, {AlignTool::info().toolName, "tool_align"},
            {FiducialsTool::info().toolName, "tool_fiducials"}, {QRCodeTool::info().toolName, "tool_qrcode"},
            {ThievingTool::info().toolName, "tool_thieving"}, {RulesTool::info().toolName, "tool_rules"},
            {SolderPasteTool::info().toolName, "tool_solderpaste"}, {CalibrationTool::info().toolName, "tool_calibration"},
            {PcbWizardTool::info().toolName, "tool_pcbwizard"}, {FilmTool::info().toolName, "tool_film"},
            {ImageTool::info().toolName, "tool_image"}};
        for (const auto& t : tools)
            if (t.first == name) return t.second;
        return "tools";
    }
    if (tab == ui_->properties_tab) {
        if (FlatCAMObj* o = activeObject()) {
            switch (o->kind()) {
                case ObjectKind::Gerber: return "obj_gerber";
                case ObjectKind::Excellon: return "obj_excellon";
                case ObjectKind::Geometry: return "obj_geometry";
                case ObjectKind::CNCJob: return "obj_cncjob";
                case ObjectKind::Script: return "obj_script";
                case ObjectKind::Document: return "obj_document";
            }
        }
    }
    if (prefs_ && prefs_->isOpen() && ui_->plot_tab_area->currentWidget() == prefs_->tab()) return "prefs";
    return "index";
}

std::function<std::optional<HelpValue>(const QString&, QChar, const QString&)> App::helpResolver() {
    // Los miembros de cada panel se arman una vez por pantalla del manual (armar el mapa de Preferencias cuesta).
    struct Cache {
        std::map<QString, std::map<std::string, QObject*>> panels;
        std::optional<std::map<std::string, QObject*>> prefs;
    };
    auto cache = std::make_shared<Cache>();
    QPointer<App> self(this);
    return [self, cache](const QString& pageId, QChar kind, const QString& name) -> std::optional<HelpValue> {
        if (!self) return std::nullopt;
        App* app = self.data();
        if (kind == 'w') {
            QString panelId = pageId, member = name;
            if (const int dot = name.indexOf('.'); dot > 0) {
                panelId = name.left(dot);
                member = name.mid(dot + 1);
            }
            auto it = cache->panels.find(panelId);
            if (it == cache->panels.end()) {
                QWidget* panel = app->helpPanel(panelId);
                std::map<std::string, QObject*> m;
                if (auto* pm = dynamic_cast<PanelMembers*>(panel)) m = pm->membersByName();
                it = cache->panels.emplace(panelId, std::move(m)).first;
            }
            const auto f = it->second.find(member.toStdString());
            return f == it->second.end() ? std::nullopt : widgetState(f->second);
        }
        // Preferencias: el control de la pestaña si está armada (sigue lo que se escribe), si no el valor aplicado.
        const std::string key = name.toStdString();
        if (app->prefs_ && app->prefs_->hasTab()) {
            if (!cache->prefs) cache->prefs = app->prefs_->tab()->allMembersByName();
            const auto fld = Preferences::fields().find(key);
            if (fld != Preferences::fields().end()) {
                const auto m = cache->prefs->find(fld->second.first);
                if (m != cache->prefs->end())
                    if (auto v = widgetState(m->second)) return v;
            }
        }
        const auto fld = Preferences::fields().find(key);
        if (fld == Preferences::fields().end()) return std::nullopt;
        HelpValue v;
        if (fld->second.second == "FCCheckBox") {
            const bool on = defBool(key);
            v.display = (on ? QString::fromUtf8("\u2611 ") : QString::fromUtf8("\u2610 ")) + (on ? tr_("enabled") : tr_("disabled"));
            v.matches = on ? QStringList{"on", "1", "true", "yes"} : QStringList{"off", "0", "false", "no"};
        } else {
            v.display = defStr(key).toHtmlEscaped();
            v.matches = {defStr(key)};
        }
        return v;
    };
}

QWidget* App::helpPanel(const QString& id) {
    const std::pair<const char*, QWidget*> tools[] = {
        {"tool_ncc", nccTool}, {"tool_paint", paintTool}, {"tool_isolation", isolationTool},
        {"tool_drilling", drillingTool}, {"tool_cutout", cutoutTool}, {"tool_dblsided", dblsidedTool},
        {"tool_panelize", panelizeTool}, {"tool_invert", invertTool}, {"tool_calculators", calculatorsTool},
        {"tool_corners", cornersTool}, {"tool_extractdrills", extractDrillsTool}, {"tool_punch", punchTool},
        {"tool_sub", subTool}, {"tool_optimal", optimalTool}, {"tool_etch", etchTool}, {"tool_align", alignTool},
        {"tool_fiducials", fiducialsTool}, {"tool_thieving", thievingTool}, {"tool_rules", rulesTool},
        {"tool_solderpaste", solderPasteTool}, {"tool_pcbwizard", pcbWizardTool},
        {"tool_calibration", calibrationTool}, {"tool_film", filmTool}, {"tool_image", imageTool},
        {"tool_qrcode", qrcodeTool}, {"tool_transform", transformTool}};
    for (const auto& t : tools)
        if (id == t.first) return t.second;
    FlatCAMObj* o = activeObject();
    if (!o) return nullptr;
    const std::pair<const char*, ObjectKind> objs[] = {{"obj_gerber", ObjectKind::Gerber},
                                                       {"obj_excellon", ObjectKind::Excellon},
                                                       {"obj_geometry", ObjectKind::Geometry},
                                                       {"obj_cncjob", ObjectKind::CNCJob},
                                                       {"obj_script", ObjectKind::Script},
                                                       {"obj_document", ObjectKind::Document}};
    for (const auto& e : objs)
        if (id == e.first && o->kind() == e.second) return o->builtUi();
    return nullptr;
}

ManualWindow* App::manualWindow() const { return manual_.data(); }

void App::openUserManual(const QString& pageId) {
    (void)pageId;  // sin Qt Help no se usa
#ifdef FLATCAM_HAVE_QTHELP
    if (!manual_) manual_ = new ManualWindow(language(), [this] { return helpResolver(); }, ui_.get());
    if (manual_->isReady()) {
        manual_->showPage(pageId.isEmpty() ? currentHelpPage() : pageId);
        manual_->show();
        manual_->raise();
        manual_->activateWindow();
        return;
    }
#endif
    QDesktopServices::openUrl(QUrl("https://github.com/dnasta/flatcam-cpp"));
}

}  // namespace flatcam::gui
