#include "gui/App.h"

#include <QAction>
#include <QApplication>
#include <QEvent>
#include <QIcon>
#include <QMenu>
#include <QSystemTrayIcon>
#include <QTimer>
#include <set>

#include "core/OriginalBugs.h"

#include "core/Shape.h"
#include "gui/MainGUI.h"
#include "gui/Preferences.h"
#include "gui/Translation.h"
#include "gui/objects/FlatCAMObj.h"
#include "gui/objects/ObjectCollection.h"
#include "gui/widgets/KeySensitiveListView.h"

namespace flatcam::gui {

namespace {

/// `MainGUI.eventFilter`: con global_toggle_tooltips apagado se descartan todos los avisos emergentes.
class TooltipFilter : public QObject {
public:
    explicit TooltipFilter(QObject* parent) : QObject(parent) {}

protected:
    bool eventFilter(QObject*, QEvent* ev) override {
        return ev->type() == QEvent::ToolTip && !defBool("global_toggle_tooltips");
    }
};

}  // namespace

void App::setupGeneralOptions() {
    // global_toggle_tooltips: el filtro mira la opción en cada aviso, así que no hace falta reconectarlo.
    qApp->installEventFilter(new TooltipFilter(this));
    // autosave_timer (save_project_auto_update se llama al arrancar y al guardar las preferencias).
    autosaveTimer_ = new QTimer(this);
    connect(autosaveTimer_, &QTimer::timeout, this, [this] { saveProjectAuto(); });
    connect(prefs_, &Preferences::saved, this, [this] { applyGeneralOptions(); });
    applyGeneralOptions();
    // El menú Objetos sigue a la colección: agregar, borrar, renombrar y vaciar.
    auto rebuild = [this] { rebuildObjectsMenu(); };
    connect(collection_, &QAbstractItemModel::rowsInserted, this, rebuild);
    connect(collection_, &QAbstractItemModel::rowsRemoved, this, rebuild);
    connect(collection_, &QAbstractItemModel::rowsMoved, this, rebuild);
    connect(collection_, &QAbstractItemModel::modelReset, this, rebuild);
    connect(collection_, &ObjectCollection::objectRenamed, this, [this](FlatCAMObj*, const QString&) { rebuildObjectsMenu(); });
    connect(ui_->collection_view->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            [this] { syncObjectsMenuChecks(); });
    rebuildObjectsMenu();
}

void App::rebuildObjectsMenu() {
    QMenu* menu = ui_->menuobjects;
    menu->clear();  // borra también Seleccionar todo / Deseleccionar todo: se vuelven a crear
    static const QStringList icons = {":/images/flatcam_icon16.png", ":/images/drill16.png", ":/images/geometry16.png",
                                      ":/images/cnc16.png", ":/images/script_new16.png", ":/images/notes16_1.png"};
    // Gerber, Excellon, CNC Job, Geometría, Script y Documento, con un separador después de cada grupo.
    static const ObjectKind order[] = {ObjectKind::Gerber, ObjectKind::Excellon, ObjectKind::CNCJob,
                                       ObjectKind::Geometry, ObjectKind::Script, ObjectKind::Document};
    bool first = true;
    for (ObjectKind k : order) {
        if (!first) menu->addSeparator();
        first = false;
        for (FlatCAMObj* o : collection_->objects()) {
            if (o->kind() != k) continue;
            const int repeats = (k == ObjectKind::Gerber && reproduceOriginalBugs()) ? 2 : 1;  // el original repite los Gerber
            for (int i = 0; i < repeats; ++i) {
                QAction* a = menu->addAction(QIcon(icons[static_cast<int>(k)]), o->name());
                a->setCheckable(true);
                QPointer<FlatCAMObj> p(o);
                connect(a, &QAction::triggered, this, [this, p](bool checked) {
                    if (p) setActive(p, checked);
                });
            }
        }
    }
    menu->addSeparator();
    ui_->menuobjects_selall = menu->addAction(QIcon(":/images/select_all.png"), tr_("Select All"));
    ui_->menuobjects_unselall = menu->addAction(QIcon(":/images/deselect_all32.png"), tr_("Deselect All"));
    connect(ui_->menuobjects_selall, &QAction::triggered, this, [this] { onObjectsSelection(true); });
    connect(ui_->menuobjects_unselall, &QAction::triggered, this, [this] { onObjectsSelection(false); });
    syncObjectsMenuChecks();
}

void App::syncObjectsMenuChecks() {
    std::set<QString> names;
    for (FlatCAMObj* o : selectedObjects()) names.insert(o->name());
    for (QAction* a : ui_->menuobjects->actions())
        if (a->isCheckable()) a->setChecked(names.count(a->text()) > 0);
}

void App::onObjectsSelection(bool on) {
    const bool any = !collection_->objects().empty();
    for (FlatCAMObj* o : collection_->objects()) setActive(o, on);
    if (any) ui_->inform(on ? QString("[selected] ") + tr_("All objects are selected.") : tr_("Objects selection is cleared."));
    else if (!on) ui_->inform(QString());
}

void App::applyGeneralOptions() {
    // save_project_auto_update.
    autosaveTimer_->stop();
    if (defBool("global_autosave")) {
        autosaveTimer_->setInterval(std::max(1000, static_cast<int>(defNum("global_autosave_timeout", 300000))));
        autosaveTimer_->start();
    }
    // global_allow_edit_in_project_tab: los nombres se editan en el árbol con un clic sobre lo elegido.
    ui_->collection_view->setEditTriggers(defBool("global_allow_edit_in_project_tab")
                                              ? QAbstractItemView::SelectedClicked
                                              : QAbstractItemView::NoEditTriggers);
    // global_systray_icon: el ícono de la bandeja (FlatCAMSystemTray) con "Ejecutar script", "Abrir" y "Salir".
    if (defBool("global_systray_icon") && QSystemTrayIcon::isSystemTrayAvailable()) {
        if (!trayIcon_) {
            trayIcon_ = new QSystemTrayIcon(QIcon(":/images/flatcam_icon32_green.png"), this);
            auto* menu = new QMenu(ui_.get());
            connect(menu->addAction(QIcon(":/images/script14.png"), tr_("Run Script ...")), &QAction::triggered, this,
                    [this] { onFileRunScript(); });
            menu->addSeparator();
            QMenu* open = menu->addMenu(QIcon(":/images/folder32_bis.png"), tr_("Open"));
            connect(open->addAction(QIcon(":/images/folder16.png"), tr_("Open Project") + " ..."), &QAction::triggered,
                    this, [this] { onFileOpenProject(); });
            open->addSeparator();
            connect(open->addAction(QIcon(":/images/flatcam_icon24.png"), tr_("Open Gerber") + " ..."),
                    &QAction::triggered, this, [this] { onFileOpenGerber(); });
            connect(open->addAction(QIcon(":/images/open_excellon32.png"), tr_("Open Excellon") + " ..."),
                    &QAction::triggered, this, [this] { onFileOpenExcellon(); });
            connect(open->addAction(QIcon(":/images/code.png"), tr_("Open G-Code") + " ..."), &QAction::triggered,
                    this, [this] { onFileOpenGcode(); });
            connect(menu->addAction(QIcon(":/images/power16.png"), tr_("Exit")), &QAction::triggered, this,
                    [this] { ui_->close(); });
            trayIcon_->setContextMenu(menu);
        }
        trayIcon_->show();
    } else if (trayIcon_) {
        trayIcon_->hide();
    }
}

void App::saveProjectAuto() {
    // Solo si hubo cambios, el proyecto ya se guardó alguna vez (si no, se abriría el diálogo) y nada lo bloquea.
    if (!blockAutosave_ && shouldWeSave_ && !projectFilename_.isEmpty()) onFileSaveProject();
}

void App::updateHover(const QPointF& world) {
    if (!defBool("global_hover")) {
        if (hoverObj_) {
            hoverObj_.clear();
            ui_->plotCanvas()->removeLayer(kHoverLayerId);
        }
        return;
    }
    const std::vector<FlatCAMObj*> sel = selectedObjects();
    FlatCAMObj* under = nullptr;
    for (FlatCAMObj* o : collection_->objects()) {
        if (!o->plotEnabled() || std::find(sel.begin(), sel.end(), o) != sel.end()) continue;
        const QRectF b = o->bounds();
        if (b.isNull() && b.width() == 0 && b.height() == 0) continue;
        if (b.contains(world)) {
            under = o;
            break;
        }
    }
    if (under == hoverObj_.data() && (under || !ui_->plotCanvas()->hasLayer(kHoverLayerId))) return;
    hoverObj_ = under;
    if (!under) {
        ui_->plotCanvas()->removeLayer(kHoverLayerId);
        return;
    }
    // draw_hover_shape: la caja del objeto (menos 0,1 y más 0,2 en mm), color #d1e0e0 con 0,2 y 0,8 de opacidad.
    const QRectF b = under->bounds();
    Shape rect = Shape::polygon({{b.left(), b.top()}, {b.right(), b.top()}, {b.right(), b.bottom()}, {b.left(), b.bottom()}});
    const bool mm = defStr("units").toUpper() == "MM";
    Shape buffered = rect.buffer(mm ? -0.1 : -0.00393).buffer(mm ? 0.2 : 0.00787);
    if (buffered.isEmpty() || !buffered.isValid()) buffered = rect;
    PlotGroup g;
    QRectF ignored;
    FlatCAMObj::addShapeTo(buffered, g, ignored, true);
    g.lineColor = colorFromFlatCam("#d1e0e0cc");
    g.fillColor = colorFromFlatCam("#d1e0e033");
    PlotLayerData d;
    d.groups = {g};
    ui_->plotCanvas()->setLayer(kHoverLayerId, std::move(d));
}

}  // namespace flatcam::gui
