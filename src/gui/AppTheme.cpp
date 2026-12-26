// Ver -> Tema de la interfaz (ver ThemeManager.h): 18 combinaciones que se cambian al vuelo.
#include <QActionGroup>
#include <QMenu>
#include <QStandardPaths>

#include "gui/App.h"
#include "gui/MainGUI.h"
#include "gui/ThemeManager.h"
#include "gui/Translation.h"

namespace flatcam::gui {

void App::setupThemeMenu() {
    struct Item {
        ThemeFamily f;
        const char* name;
    };
    const Item families[] = {{ThemeFamily::Modern, "Modern"}, {ThemeFamily::Classic, "Classic"}, {ThemeFamily::FlatCAM, "FlatCAM"}};
    const struct {
        ThemeVariant v;
        const char* name;
    } variants[] = {{ThemeVariant::Light, "Light"}, {ThemeVariant::Dark, "Dark"}};
    const struct {
        ThemeMode m;
        const char* name;
    } modes[] = {{ThemeMode::Color, "Color"}, {ThemeMode::Grayscale, "Grayscale"}, {ThemeMode::Monochrome, "Monochrome"}};

    ThemeManager& tm = ThemeManager::instance();
    auto* group = new QActionGroup(this);
    group->setExclusive(true);
    QMenu* root = ui_->menuview->addMenu(tr_("Interface theme"));
    root->setObjectName("menuview_theme");
    ui_->menuview->insertSeparator(root->menuAction());
    for (const Item& fam : families) {
        QMenu* fm = root->addMenu(tr_(fam.name));
        for (const auto& var : variants) {
            QMenu* vm = fm->addMenu(tr_(var.name));
            for (const auto& mode : modes) {
                ThemeChoice choice{fam.f, var.v, mode.m};
                QAction* a = vm->addAction(tr_(mode.name));
                a->setCheckable(true);
                a->setData(choice.toString());
                a->setActionGroup(group);
                a->setChecked(choice == tm.current());
                connect(a, &QAction::triggered, this, [this, choice] {
                    ThemeManager::instance().apply(choice);
                    ThemeManager::save(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/settings.ini", choice);
                    ui_->plotCanvas()->update();
                });
            }
        }
    }
    // El tema puede cambiar por fuera del menú (opción --theme, pruebas): el tilde sigue al tema en uso.
    connect(&tm, &ThemeManager::changed, this, [group] {
        const QString now = ThemeManager::instance().current().toString();
        for (QAction* a : group->actions()) a->setChecked(a->data().toString() == now);
    });
}

}  // namespace flatcam::gui
