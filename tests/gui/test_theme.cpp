// Temas de la interfaz: 3 familias x 2 variantes x 3 modos, cambiables al vuelo desde Ver -> Tema de la interfaz.
#include <QCheckBox>
#include <gtest/gtest.h>

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QSettings>
#include <QTemporaryDir>
#include <set>

#include "gui/App.h"
#include "gui/MainGUI.h"
#include "gui/ThemeManager.h"

using namespace flatcam::gui;

namespace {

std::vector<ThemeChoice> allThemes() {
    std::vector<ThemeChoice> v;
    for (auto f : {ThemeFamily::Modern, ThemeFamily::Classic, ThemeFamily::FlatCAM})
        for (auto var : {ThemeVariant::Light, ThemeVariant::Dark})
            for (auto m : {ThemeMode::Color, ThemeMode::Grayscale, ThemeMode::Monochrome}) v.push_back({f, var, m});
    return v;
}

void leafActions(QMenu* m, std::vector<QAction*>& out) {
    for (QAction* a : m->actions()) {
        if (a->menu()) leafActions(a->menu(), out);
        else if (a->isCheckable()) out.push_back(a);
    }
}

}  // namespace

TEST(Theme, EighteenCombinationsRoundTripThroughText) {
    std::set<QString> seen;
    for (const ThemeChoice& t : allThemes()) {
        const auto back = ThemeChoice::fromString(t.toString());
        ASSERT_TRUE(back.has_value());
        EXPECT_EQ(*back, t);
        seen.insert(t.toString());
    }
    EXPECT_EQ(seen.size(), 18u);
    EXPECT_FALSE(ThemeChoice::fromString("modern/light").has_value());
    EXPECT_FALSE(ThemeChoice::fromString("otro/light/color").has_value());
}

TEST(Theme, GrayscaleHasNoSaturationAndMonochromeIsBlackAndWhite) {
    for (const ThemeChoice& t : allThemes()) {
        const ThemeColors c = ThemeManager::colors(t);
        const std::vector<QColor> all = {c.window, c.base, c.altBase, c.text, c.textDim, c.border, c.accent,
                                         c.accentText, c.button, c.hover, c.pressed, c.paper};
        for (const QColor& q : all) {
            if (t.mode == ThemeMode::Grayscale) EXPECT_EQ(q.saturation(), 0) << t.toString().toStdString();
            if (t.mode == ThemeMode::Monochrome)
                EXPECT_TRUE(q == QColor(Qt::black) || q == QColor(Qt::white)) << t.toString().toStdString();
        }
        // Legibilidad: el texto nunca es igual a su fondo.
        EXPECT_NE(c.text, c.window) << t.toString().toStdString();
        EXPECT_NE(c.text, c.base) << t.toString().toStdString();
        EXPECT_NE(c.accentText, c.accent) << t.toString().toStdString();
    }
}

TEST(Theme, DarkVariantsHaveDarkBackgrounds) {
    for (const ThemeChoice& t : allThemes()) {
        const ThemeColors c = ThemeManager::colors(t);
        if (t.variant == ThemeVariant::Dark) EXPECT_LT(c.window.lightness(), 100) << t.toString().toStdString();
        else EXPECT_GT(c.window.lightness(), 200) << t.toString().toStdString();
    }
}

TEST(Theme, OnlyTheModernFamilyUsesStyleSheets) {
    for (const ThemeChoice& t : allThemes()) {
        const QString css = ThemeManager::styleSheet(t, ThemeManager::colors(t));
        if (t.family == ThemeFamily::Modern) {
            EXPECT_FALSE(css.isEmpty());
            EXPECT_FALSE(css.contains('{' + QString("window}"))) << "quedó una marca sin reemplazar";
            EXPECT_FALSE(css.contains("{accent")) << "quedó una marca sin reemplazar";
        } else {
            EXPECT_TRUE(css.isEmpty());
        }
    }
}

TEST(Theme, SavesAndLoadsFromSettings) {
    QTemporaryDir dir;
    const QString file = dir.path() + "/settings.ini";
    EXPECT_EQ(ThemeManager::load(file), ThemeChoice{});  // de fábrica: FlatCAM, Claro, Color
    const ThemeChoice t{ThemeFamily::Modern, ThemeVariant::Dark, ThemeMode::Monochrome};
    ThemeManager::save(file, t);
    EXPECT_EQ(ThemeManager::load(file), t);
}

TEST(Theme, IconsFollowTheTheme) {
    QPixmap black(16, 16);
    black.fill(Qt::black);
    const QIcon orig(black);
    ThemeManager& tm = ThemeManager::instance();
    const ThemeChoice before = tm.current();
    tm.apply({ThemeFamily::Classic, ThemeVariant::Light, ThemeMode::Color});
    EXPECT_GT(tm.themedIcon(orig, 1).pixmap(16, 16).toImage().pixelColor(8, 8).saturation(), 100);  // negro -> el tono
    tm.apply({ThemeFamily::Classic, ThemeVariant::Dark, ThemeMode::Color});
    EXPECT_GT(tm.themedIcon(orig, 1).pixmap(16, 16).toImage().pixelColor(8, 8).lightness(), 100);  // tono claro sobre oscuro
    tm.apply({ThemeFamily::Classic, ThemeVariant::Dark, ThemeMode::Grayscale});
    EXPECT_GT(tm.themedIcon(orig).pixmap(16, 16).toImage().pixelColor(8, 8).lightness(), 200);  // negro -> blanco
    tm.apply({ThemeFamily::Classic, ThemeVariant::Dark, ThemeMode::Monochrome});
    const QColor px = tm.themedIcon(orig).pixmap(16, 16).toImage().pixelColor(8, 8);
    EXPECT_TRUE(px == QColor(Qt::white));
    tm.apply(before);
}

TEST(Theme, ViewMenuHasEighteenRadioEntriesThatSwitchTheThemeLive) {
    App app;
    QMenu* root = app.ui()->menuview->findChild<QMenu*>("menuview_theme");
    ASSERT_NE(root, nullptr);
    std::vector<QAction*> leaves;
    leafActions(root, leaves);
    ASSERT_EQ(leaves.size(), 18u);
    std::set<QString> data;
    for (QAction* a : leaves) data.insert(a->data().toString());
    EXPECT_EQ(data.size(), 18u);
    int checked = 0;
    for (QAction* a : leaves) checked += a->isChecked() ? 1 : 0;
    EXPECT_EQ(checked, 1);

    const ThemeChoice target{ThemeFamily::Modern, ThemeVariant::Dark, ThemeMode::Grayscale};
    for (QAction* a : leaves)
        if (a->data().toString() == target.toString()) a->trigger();
    EXPECT_EQ(ThemeManager::instance().current(), target);
    EXPECT_EQ(QApplication::palette().color(QPalette::Window), ThemeManager::colors(target).window);
    EXPECT_FALSE(qApp->styleSheet().isEmpty());
    checked = 0;
    for (QAction* a : leaves) checked += a->isChecked() ? 1 : 0;
    EXPECT_EQ(checked, 1);
    // La zona de dibujo toma el fondo del tema.
    EXPECT_EQ(ThemeManager::instance().paper(), ThemeManager::colors(target).paper);
    // Vuelve al tema de fábrica para no afectar a los demás tests.
    ThemeManager::instance().apply(ThemeChoice{});
    EXPECT_TRUE(qApp->styleSheet().isEmpty());
}

TEST(Theme, ToolbarIconsGetATintPerGroupInColorMode) {
    App app;
    ThemeManager::instance().apply({ThemeFamily::Modern, ThemeVariant::Light, ThemeMode::Color});
    app.ui()->show();
    QApplication::processEvents();
    auto sat = [](QAction* a) {
        const QImage im = a->icon().pixmap(24, 24).toImage();
        int best = 0;
        for (int y = 0; y < im.height(); ++y)
            for (int x = 0; x < im.width(); ++x)
                if (qAlpha(im.pixel(x, y)) > 200) best = std::max(best, QColor(im.pixel(x, y)).saturation());
        return best;
    };
    int tinted = 0, total = 0;
    for (QAction* a : app.ui()->findChildren<QAction*>()) {
        if (a->icon().isNull() || a->isSeparator()) continue;
        ++total;
        if (sat(a) > 60) ++tinted;
    }
    EXPECT_GT(total, 50);
    EXPECT_GT(tinted * 10, total * 8) << tinted << " de " << total << " íconos con color";
    ThemeManager::instance().apply(ThemeChoice{});
}

namespace {
// Fracción de píxeles casi blancos del panel izquierdo (Proyecto, Propiedades, Herramienta).
double whiteFraction(App& app) {
    app.ui()->resize(1000, 600);
    app.ui()->show();
    app.ui()->notebook->setVisible(true);
    app.ui()->notebook->setMinimumSize(300, 560);
    for (int i = 0; i < 3; ++i) QApplication::processEvents();
    const QImage img = app.ui()->notebook->grab().toImage();
    EXPECT_GT(img.width() * img.height(), 10000) << "el panel izquierdo no se ve";
    long white = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            const QColor c = img.pixelColor(x, y);
            if (c.red() > 235 && c.green() > 235 && c.blue() > 235) ++white;
        }
    return static_cast<double>(white) / (static_cast<double>(img.width()) * img.height());
}
}  // namespace

TEST(Theme, LeftPanelStaysDarkWhenSwitchingFromLightToDarkAfterPanelsWereBuilt) {
    App app;
    ThemeManager::instance().apply(ThemeChoice{ThemeFamily::FlatCAM, ThemeVariant::Light, ThemeMode::Color});
    app.openByExtension(QString(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz de noche Pascual-B_Cu.gbr");
    app.openByExtension(QString(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz de noche Pascual-PTH.drl");
    QApplication::processEvents();
    // Muestra cada pestaña con el tema claro para que se armen sus widgets, y después pasa a oscuro.
    const int tabs = app.ui()->notebook->count();
    for (int i = 0; i < tabs; ++i) {
        app.ui()->notebook->setCurrentIndex(i);
        whiteFraction(app);
    }
    for (auto fam : {ThemeFamily::Modern, ThemeFamily::Classic, ThemeFamily::FlatCAM})
        for (auto mode : {ThemeMode::Color, ThemeMode::Grayscale, ThemeMode::Monochrome}) {
            ThemeManager::instance().apply(ThemeChoice{fam, ThemeVariant::Light, ThemeMode::Color});
            ThemeManager::instance().apply(ThemeChoice{fam, ThemeVariant::Dark, mode});
            for (int i = 0; i < tabs; ++i) {
                app.ui()->notebook->setCurrentIndex(i);
                const double w = whiteFraction(app);
                if (mode == ThemeMode::Monochrome) continue;  // el monocromático oscuro tiene texto blanco
                EXPECT_LT(w, 0.05) << ThemeChoice{fam, ThemeVariant::Dark, mode}.toString().toStdString() << " tab " << i;
            }
        }
    ThemeManager::instance().apply(ThemeChoice{});
}

TEST(Theme, EmptyPropertiesPaneFollowsTheThemeFromTheStartAndWhenSwitching) {
    App app;
    for (auto fam : {ThemeFamily::Modern, ThemeFamily::Classic, ThemeFamily::FlatCAM}) {
        ThemeManager::instance().apply(ThemeChoice{fam, ThemeVariant::Dark, ThemeMode::Color});
        app.ui()->notebook->setCurrentIndex(1);
        EXPECT_LT(whiteFraction(app), 0.05) << "oscuro " << int(fam);
        ThemeManager::instance().apply(ThemeChoice{fam, ThemeVariant::Light, ThemeMode::Color});
        ThemeManager::instance().apply(ThemeChoice{fam, ThemeVariant::Dark, ThemeMode::Color});
        EXPECT_LT(whiteFraction(app), 0.05) << "claro a oscuro " << int(fam);
    }
    ThemeManager::instance().apply(ThemeChoice{});
}

TEST(Theme, LeavingTheModernStyleSheetLeavesNoStalePalettes) {
    App app;
    app.openByExtension(QString(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz de noche Pascual-B_Cu.gbr");
    ThemeManager::instance().apply(ThemeChoice{ThemeFamily::Modern, ThemeVariant::Dark, ThemeMode::Color});
    for (int tab = 0; tab < 2; ++tab) {
        app.ui()->notebook->setCurrentIndex(tab);
        whiteFraction(app);
    }
    ThemeManager::instance().apply(ThemeChoice{ThemeFamily::Classic, ThemeVariant::Light, ThemeMode::Color});
    ThemeManager::instance().apply(ThemeChoice{ThemeFamily::Classic, ThemeVariant::Dark, ThemeMode::Color});
    for (int tab = 0; tab < 2; ++tab) {
        app.ui()->notebook->setCurrentIndex(tab);
        EXPECT_LT(whiteFraction(app), 0.05) << "pestaña " << tab;
    }
    ThemeManager::instance().apply(ThemeChoice{});
}

TEST(Theme, FixedBlackTextOfSomeCheckBoxesFollowsTheTheme) {
    App app;
    QCheckBox cb("x");
    cb.setStyleSheet("QCheckBox {font-weight: bold; color: black}");
    ThemeManager::instance().apply(ThemeChoice{ThemeFamily::Modern, ThemeVariant::Dark, ThemeMode::Color});
    cb.show();
    QApplication::processEvents();
    EXPECT_EQ(cb.styleSheet().indexOf("color: black"), -1);
    EXPECT_NE(cb.styleSheet().indexOf("palette(text)"), -1);
    ThemeManager::instance().apply(ThemeChoice{});
}
