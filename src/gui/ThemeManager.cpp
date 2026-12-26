// Temas de la interfaz (ver ThemeManager.h).
#include "gui/ThemeManager.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QEvent>
#include <QImage>
#include <QMenu>
#include <QToolBar>
#include <QToolButton>
#include <QWidget>
#include <algorithm>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>

namespace flatcam::gui {

namespace {

const char* familyName(ThemeFamily f) {
    switch (f) {
        case ThemeFamily::Modern: return "modern";
        case ThemeFamily::Classic: return "classic";
        case ThemeFamily::FlatCAM: return "flatcam";
    }
    return "flatcam";
}
const char* variantName(ThemeVariant v) { return v == ThemeVariant::Dark ? "dark" : "light"; }
const char* modeName(ThemeMode m) {
    switch (m) {
        case ThemeMode::Color: return "color";
        case ThemeMode::Grayscale: return "gray";
        case ThemeMode::Monochrome: return "mono";
    }
    return "color";
}

QColor gray(const QColor& c) {
    // Luminancia de Rec. 601 sobre los componentes ya codificados (como hace cualquier conversión a grises simple).
    const int g = qRound(0.299 * c.red() + 0.587 * c.green() + 0.114 * c.blue());
    return QColor(g, g, g, c.alpha());
}

/// Colores de la combinación en modo Color.
ThemeColors baseColors(ThemeFamily f, ThemeVariant v) {
    const bool dark = v == ThemeVariant::Dark;
    ThemeColors c;
    auto set = [&c](const char* window, const char* base, const char* alt, const char* text, const char* dim,
                    const char* border, const char* accent, const char* accentText, const char* button,
                    const char* hover, const char* pressed, const char* disabled, const char* paper) {
        c.window = QColor(window);
        c.base = QColor(base);
        c.altBase = QColor(alt);
        c.text = QColor(text);
        c.textDim = QColor(dim);
        c.border = QColor(border);
        c.accent = QColor(accent);
        c.accentText = QColor(accentText);
        c.button = QColor(button);
        c.hover = QColor(hover);
        c.pressed = QColor(pressed);
        c.disabledText = QColor(disabled);
        c.paper = QColor(paper);
    };
    switch (f) {
        case ThemeFamily::Modern:
            if (dark)
                set("#171B26", "#1F2433", "#1A1F2D", "#E8ECF6", "#8D97B0", "#323A52", "#4C8DFF", "#FFFFFF", "#262C3F",
                    "#2F3852", "#3A4666", "#5C6580", "#141824");
            else
                set("#EEF2FA", "#FFFFFF", "#F4F7FD", "#1B2433", "#5F6B85", "#C8D2E8", "#2F6BFF", "#FFFFFF", "#FFFFFF",
                    "#DCE7FF", "#C5D6FF", "#A5AEC2", "#FFFFFF");
            break;
        case ThemeFamily::Classic:  // paleta estándar de Fusion
            if (dark)
                set("#353535", "#191919", "#353535", "#FFFFFF", "#BBBBBB", "#555555", "#2A82DA", "#000000", "#353535",
                    "#454545", "#252525", "#7F7F7F", "#1E1E1E");
            else
                set("#EFEFEF", "#FFFFFF", "#F7F7F7", "#000000", "#555555", "#A0A0A0", "#308CC6", "#FFFFFF", "#EFEFEF",
                    "#E4E4E4", "#D4D4D4", "#BEBEBE", "#FFFFFF");
            break;
        case ThemeFamily::FlatCAM:  // el aspecto de Windows que usa el original
            if (dark)
                set("#2B2B2B", "#1E1E1E", "#262626", "#E0E0E0", "#A0A0A0", "#555555", "#0078D7", "#FFFFFF", "#3C3C3C",
                    "#4A4A4A", "#2E2E2E", "#707070", "#1E1E1E");
            else
                set("#F0F0F0", "#FFFFFF", "#F5F5F5", "#000000", "#505050", "#ADADAD", "#0078D7", "#FFFFFF", "#E1E1E1",
                    "#E5F1FB", "#CCE4F7", "#A0A0A0", "#FFFFFF");
            break;
    }
    return c;
}

/// Blanco y negro: cada rol toma el fondo o el primer plano.
ThemeColors monochrome(bool dark) {
    const QColor bg = dark ? Qt::black : Qt::white, fg = dark ? Qt::white : Qt::black;
    ThemeColors c;
    c.window = c.base = c.altBase = c.button = c.hover = c.pressed = c.paper = bg;
    c.text = c.textDim = c.border = c.accent = fg;
    c.accentText = bg;
    c.disabledText = QColor(128, 128, 128);
    return c;
}

QString css(const QColor& c) { return c.alpha() == 255 ? c.name() : c.name(QColor::HexArgb); }

}  // namespace

QString ThemeChoice::toString() const {
    return QString("%1/%2/%3").arg(familyName(family), variantName(variant), modeName(mode));
}

std::optional<ThemeChoice> ThemeChoice::fromString(const QString& text) {
    const QStringList p = text.split('/');
    if (p.size() != 3) return std::nullopt;
    ThemeChoice t;
    if (p[0] == "modern") t.family = ThemeFamily::Modern;
    else if (p[0] == "classic") t.family = ThemeFamily::Classic;
    else if (p[0] == "flatcam") t.family = ThemeFamily::FlatCAM;
    else return std::nullopt;
    if (p[1] == "light") t.variant = ThemeVariant::Light;
    else if (p[1] == "dark") t.variant = ThemeVariant::Dark;
    else return std::nullopt;
    if (p[2] == "color") t.mode = ThemeMode::Color;
    else if (p[2] == "gray") t.mode = ThemeMode::Grayscale;
    else if (p[2] == "mono") t.mode = ThemeMode::Monochrome;
    else return std::nullopt;
    return t;
}

ThemeManager& ThemeManager::instance() {
    static ThemeManager m;
    return m;
}

ThemeColors ThemeManager::colors(const ThemeChoice& choice) {
    const bool dark = choice.variant == ThemeVariant::Dark;
    if (choice.mode == ThemeMode::Monochrome) return monochrome(dark);
    ThemeColors c = baseColors(choice.family, choice.variant);
    if (choice.mode == ThemeMode::Grayscale) {
        for (QColor* q : {&c.window, &c.base, &c.altBase, &c.text, &c.textDim, &c.border, &c.accent, &c.accentText,
                          &c.button, &c.hover, &c.pressed, &c.disabledText, &c.paper})
            *q = gray(*q);
    }
    return c;
}

QPalette ThemeManager::palette(const ThemeColors& c) {
    QPalette p;
    p.setColor(QPalette::Window, c.window);
    p.setColor(QPalette::WindowText, c.text);
    p.setColor(QPalette::Base, c.base);
    p.setColor(QPalette::AlternateBase, c.altBase);
    p.setColor(QPalette::Text, c.text);
    p.setColor(QPalette::Button, c.button);
    p.setColor(QPalette::ButtonText, c.text);
    p.setColor(QPalette::ToolTipBase, c.base);
    p.setColor(QPalette::ToolTipText, c.text);
    p.setColor(QPalette::Highlight, c.accent);
    p.setColor(QPalette::HighlightedText, c.accentText);
    p.setColor(QPalette::PlaceholderText, c.textDim);
    p.setColor(QPalette::BrightText, c.accentText);
    p.setColor(QPalette::Link, c.accent == c.text ? c.text : c.accent);
    // Relieves que Fusion usa para dibujar marcos y botones.
    const bool mono = c.window == c.base && c.text == c.border && c.window.saturation() == 0 &&
                      (c.window == QColor(Qt::white) || c.window == QColor(Qt::black));
    if (mono) {
        p.setColor(QPalette::Light, c.window);
        p.setColor(QPalette::Midlight, c.window);
        p.setColor(QPalette::Mid, c.border);
        p.setColor(QPalette::Dark, c.border);
        p.setColor(QPalette::Shadow, c.border);
    } else {
        p.setColor(QPalette::Light, c.window.lighter(120));
        p.setColor(QPalette::Midlight, c.window.lighter(108));
        p.setColor(QPalette::Mid, c.border);
        p.setColor(QPalette::Dark, c.border.darker(130));
        p.setColor(QPalette::Shadow, c.border.darker(180));
    }
    for (QPalette::ColorRole r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, r, c.disabledText);
    p.setColor(QPalette::Disabled, QPalette::Highlight, c.disabledText);
    return p;
}

QString ThemeManager::styleSheet(const ThemeChoice& choice, const ThemeColors& c) {
    if (choice.family != ThemeFamily::Modern) return QString();
    QString s = R"(
QWidget { color: {text}; }
QMainWindow, QDialog { background: {window}; }
QToolTip { background: {base}; color: {text}; border: 1px solid {border}; border-radius: 6px; padding: 4px 6px; }
QMenuBar { background: {base}; border-bottom: 1px solid {border}; }
QMenuBar::item { padding: 4px 10px; background: transparent; border-radius: 5px; }
QMenuBar::item:selected { background: {accent}; color: {accentText}; }
QMenu { background: {base}; border: 1px solid {border}; border-radius: 8px; padding: 5px; }
QMenu::item { padding: 5px 22px 5px 18px; border-radius: 5px; }
QMenu::item:selected { background: {accent}; color: {accentText}; }
QMenu::item:disabled { color: {disabledText}; background: transparent; }
QMenu::separator { height: 1px; background: {border}; margin: 5px 8px; }
QToolBar { background: {base}; border: 0; border-bottom: 1px solid {border}; spacing: 3px; padding: 3px; }
QToolButton { background: transparent; border: 1px solid transparent; border-radius: 6px; padding: 3px; }
QToolButton:hover { background: {hover}; border-color: {accent}; }
QToolButton:pressed, QToolButton:checked { background: {pressed}; border-color: {accent}; }
QPushButton { background: {button}; border: 1px solid {border}; border-radius: 6px; padding: 4px 12px; min-height: 18px; }
QPushButton:hover { background: {hover}; border-color: {accent}; }
QPushButton:pressed { background: {pressed}; }
QPushButton:default, QPushButton:checked { background: {accent}; color: {accentText}; border: 1px solid {accent}; }
QPushButton:disabled { color: {disabledText}; }
QLineEdit, QPlainTextEdit, QTextEdit, QTextBrowser, QAbstractSpinBox, QComboBox {
    background: {base}; border: 1px solid {border}; border-radius: 6px; padding: 2px 5px;
    selection-background-color: {accent}; selection-color: {accentText}; }
QLineEdit:focus, QPlainTextEdit:focus, QTextEdit:focus, QAbstractSpinBox:focus, QComboBox:focus { border: 2px solid {accent}; }
QLineEdit:disabled, QAbstractSpinBox:disabled, QComboBox:disabled { color: {disabledText}; }
QComboBox QAbstractItemView { background: {base}; border: 1px solid {border}; border-radius: 6px;
    selection-background-color: {accent}; selection-color: {accentText}; outline: 0; }
QGroupBox { border: 1px solid {border}; border-radius: 8px; margin-top: 10px; padding-top: 8px; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; color: {accent}; font-weight: bold; }
QTabWidget::pane { border: 1px solid {border}; border-radius: 8px; top: -1px; background: {window}; }
QTabBar::tab { background: transparent; border: 1px solid transparent; border-radius: 6px; padding: 4px 12px; margin: 2px 1px; }
QTabBar::tab:hover { background: {hover}; }
QTabBar::tab:selected { background: {accent}; color: {accentText}; border-color: {accent}; }
QHeaderView::section { background: {hover}; color: {text}; border: 0; border-bottom: 1px solid {border};
    border-right: 1px solid {border}; padding: 3px 6px; }
QTreeView::item:hover, QListView::item:hover, QTableView::item:hover { background: {hover}; }
QTreeView, QTableView, QListView, QTableWidget, QTreeWidget, QListWidget {
    background: {base}; alternate-background-color: {altBase}; border: 1px solid {border}; border-radius: 6px;
    selection-background-color: {accent}; selection-color: {accentText}; gridline-color: {border}; }
QScrollBar:vertical { background: transparent; width: 11px; margin: 1px; }
QScrollBar:horizontal { background: transparent; height: 11px; margin: 1px; }
QScrollBar::handle { background: {border}; border-radius: 4px; min-height: 24px; min-width: 24px; }
QScrollBar::handle:hover { background: {textDim}; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QStatusBar { background: {hover}; border-top: 1px solid {border}; }
QDockWidget { border: 1px solid {border}; }
QDockWidget::title { background: {hover}; color: {text}; padding: 4px; border-bottom: 1px solid {accent}; }
QProgressBar { background: {base}; border: 1px solid {border}; border-radius: 6px; text-align: center; }
QProgressBar::chunk { background: {accent}; border-radius: 5px; }
QSlider::groove:horizontal { height: 4px; background: {border}; border-radius: 2px; }
QSlider::handle:horizontal { background: {base}; border: 1px solid {textDim}; width: 14px; margin: -6px 0; border-radius: 7px; }
QSlider::sub-page:horizontal { background: {accent}; border-radius: 2px; }
QSplitter::handle { background: {window}; }
)";
    const struct { const char* key; const QColor& value; } map[] = {
        {"{window}", c.window}, {"{base}", c.base}, {"{altBase}", c.altBase}, {"{textDim}", c.textDim},
        {"{text}", c.text}, {"{border}", c.border}, {"{accentText}", c.accentText}, {"{accent}", c.accent},
        {"{button}", c.button}, {"{hover}", c.hover}, {"{pressed}", c.pressed}, {"{disabledText}", c.disabledText}};
    for (const auto& m : map) s.replace(m.key, css(m.value));
    return s;
}

ThemeChoice ThemeManager::load(const QString& settingsFile) {
    const QString v = QSettings(settingsFile, QSettings::IniFormat).value("ui_theme").toString();
    return ThemeChoice::fromString(v).value_or(ThemeChoice{});
}

void ThemeManager::save(const QString& settingsFile, const ThemeChoice& choice) {
    QSettings s(settingsFile, QSettings::IniFormat);
    s.setValue("ui_theme", choice.toString());
}

void ThemeManager::apply(const ThemeChoice& choice) {
    current_ = choice;
    colors_ = colors(choice);
    if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance())) {
        if (QApplication::style()->objectName().compare("fusion", Qt::CaseInsensitive) != 0 &&
            QStyleFactory::keys().contains("Fusion", Qt::CaseInsensitive))
            QApplication::setStyle("Fusion");
        QApplication::setPalette(palette(colors_));
        const QString ss = styleSheet(choice, colors_);
        app->setStyleSheet(ss);
        if (ss.isEmpty()) {
            // Al sacar la hoja de estilos del tema Moderno, Qt deja en algunos widgets (el árbol del Proyecto) la paleta
            // que ella les había puesto: se descartan las que ya no coinciden con la de la aplicación.
            const QPalette ap = QApplication::palette();
            for (QWidget* w : QApplication::allWidgets()) {
                const QPalette wp = w->palette();
                if (w->testAttribute(Qt::WA_SetPalette) &&
                    (wp.color(QPalette::Base) != ap.color(QPalette::Base) || wp.color(QPalette::Window) != ap.color(QPalette::Window)))
                    w->setPalette(QPalette());
                else if (!w->testAttribute(Qt::WA_SetPalette) &&
                         (wp.color(QPalette::Base) != ap.color(QPalette::Base) || wp.color(QPalette::Window) != ap.color(QPalette::Window)))
                    w->setPalette(ap);
            }
        }
    }
    if (!filterInstalled_ && QCoreApplication::instance()) {
        QCoreApplication::instance()->installEventFilter(this);
        filterInstalled_ = true;
    }
    iconCache_.clear();
    refreshIcons();
    Q_EMIT changed();
}

namespace {
/// Color de un píxel de ícono según el tema (r, g, b, a sin premultiplicar).
/// Paleta de tonos de los íconos del modo Color: 8 tonos, más profundos en claro y más vivos en oscuro.
QColor iconHue(int hue, bool dark) {
    static const char* light[8] = {"#1F6FEB", "#1F9D55", "#E8710A", "#8E44AD", "#0E9AA7", "#D63B3B", "#D6336C", "#4C5BD4"};
    static const char* darkc[8] = {"#6CB0FF", "#52D68F", "#FFA64D", "#C792EA", "#4DD0E1", "#FF8080", "#FF85B3", "#93A0FF"};
    return QColor((dark ? darkc : light)[((hue % 8) + 8) % 8]);
}

QRgb recolor(QRgb px, const ThemeChoice& t, const QColor& tint) {
    const int a = qAlpha(px);
    if (a == 0) return px;
    const QColor c(qRed(px), qGreen(px), qBlue(px));
    const int lum = qRound(0.299 * c.red() + 0.587 * c.green() + 0.114 * c.blue());
    const int sat = c.saturation();
    const bool dark = t.variant == ThemeVariant::Dark;
    if (t.mode == ThemeMode::Monochrome) {
        bool white;  // ¿el píxel va blanco?
        if (dark) white = sat > 40 || lum < 140;  // trazos oscuros y colores -> blanco
        else white = lum >= 140 && sat <= 40;     // en claro solo lo claro y neutro queda blanco
        const int v = white ? 255 : 0;
        return qRgba(v, v, v, a);
    }
    int r = c.red(), g = c.green(), b = c.blue();
    if (t.mode == ThemeMode::Color && tint.isValid()) {
        if (sat > 40) {
            // Los colores que ya trae el ícono se conservan, salvo el azul (el de casi todos los de FlatCAM), que pasa al
            // tono de su grupo conservando su claridad y saturación: así la barra no es toda azul.
            const int h = c.hsvHue();
            if (h >= 180 && h <= 270 && tint.hsvHue() >= 0) {
                QColor n;
                n.setHsv(tint.hsvHue(), std::max(c.hsvSaturation(), 120), c.value(), a);
                return qRgba(n.red(), n.green(), n.blue(), a);
            }
            return px;
        }
        const double k = lum / 255.0;  // trazo oscuro -> el tono; relleno claro -> blanco
        return qRgba(qRound(tint.red() * (1 - k) + 255 * k), qRound(tint.green() * (1 - k) + 255 * k),
                     qRound(tint.blue() * (1 - k) + 255 * k), a);
    }
    if (t.mode == ThemeMode::Grayscale) r = g = b = lum;
    if (dark && sat <= 40) {  // grises y negros -> claros (los colores intensos se conservan)
        r = 255 - r;
        g = 255 - g;
        b = 255 - b;
    } else if (dark && t.mode == ThemeMode::Grayscale) {
        r = g = b = std::max(lum, 110);  // un color oscuro no debe perderse sobre el fondo oscuro
    }
    return qRgba(r, g, b, a);
}
}  // namespace

QIcon ThemeManager::themedIcon(const QIcon& original, int hue) const {
    if (original.isNull()) return original;
    const QString key = QString::number(original.cacheKey()) + current_.toString() + QString::number(hue);
    if (auto it = iconCache_.find(key); it != iconCache_.end()) return *it;
    QIcon out;
    const QColor tint = current_.mode == ThemeMode::Color ? iconHue(hue, current_.variant == ThemeVariant::Dark) : QColor();
    QList<QSize> sizes = original.availableSizes();
    if (sizes.isEmpty()) sizes << QSize(64, 64);
    for (const QSize& sz : sizes) {
        QImage img = original.pixmap(sz).toImage().convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < img.height(); ++y) {
            auto* line = reinterpret_cast<QRgb*>(img.scanLine(y));
            for (int x = 0; x < img.width(); ++x) line[x] = recolor(line[x], current_, tint);
        }
        out.addPixmap(QPixmap::fromImage(img));
        {  // deshabilitado: el mismo ícono a media opacidad (el que genera Qt desaparece sobre fondos oscuros)
            QImage dis = img;
            for (int y = 0; y < dis.height(); ++y) {
                auto* line = reinterpret_cast<QRgb*>(dis.scanLine(y));
                for (int x = 0; x < dis.width(); ++x)
                    line[x] = qRgba(qRed(line[x]), qGreen(line[x]), qBlue(line[x]), qAlpha(line[x]) * 45 / 100);
            }
            out.addPixmap(QPixmap::fromImage(dis), QIcon::Disabled);
        }
        if (current_.mode == ThemeMode::Monochrome) {
            // Fila seleccionada: el fondo de la selección es del color del texto, así que el ícono va invertido.
            for (int y = 0; y < img.height(); ++y) {
                auto* line = reinterpret_cast<QRgb*>(img.scanLine(y));
                for (int x = 0; x < img.width(); ++x)
                    line[x] = qRgba(255 - qRed(line[x]), 255 - qGreen(line[x]), 255 - qBlue(line[x]), qAlpha(line[x]));
            }
            out.addPixmap(QPixmap::fromImage(img), QIcon::Selected);
        }
    }
    iconCache_.insert(key, out);
    return out;
}

QColor ThemeManager::themedPlotColor(const QColor& c) const {
    switch (current_.mode) {
        case ThemeMode::Color: return c;
        case ThemeMode::Grayscale: return gray(c);
        case ThemeMode::Monochrome: {
            QColor f = current_.variant == ThemeVariant::Dark ? QColor(Qt::white) : QColor(Qt::black);
            f.setAlpha(c.alpha());
            return f;
        }
    }
    return c;
}

void ThemeManager::themeWidgetIcons(QObject* obj) {
    const QString tag = current_.toString();
    // Varias casillas del original fijan `color: black` (invisible sobre un fondo oscuro): siguen el color de texto del tema.
    if (auto* w = qobject_cast<QWidget*>(obj)) {
        const QString ss = w->styleSheet();
        if (ss.contains("color: black")) {
            QString fixed = ss;
            fixed.replace("color: black", "color: palette(text)");
            w->setStyleSheet(fixed);
        }
    }
    auto doAction = [&](QAction* a, int hue) {
        if (a->isSeparator() || a->property("fc_icon_theme").toString() == tag) return;
        if (!a->property("fc_icon_orig").isValid()) a->setProperty("fc_icon_orig", a->icon());
        a->setIcon(themedIcon(a->property("fc_icon_orig").value<QIcon>(), hue));
        a->setProperty("fc_icon_theme", tag);
    };
    if (auto* tb = qobject_cast<QToolBar*>(obj)) {  // un tono por grupo (los separadores delimitan los grupos)
        // Cada barra parte de un tono propio (por su nombre): las de la ventana principal son muchas barras de un solo
        // grupo, y con el mismo punto de partida saldrían todas del mismo color.
        int group = static_cast<int>(qHash(tb->objectName()) % 8);
        for (QAction* a : tb->actions()) {
            if (a->isSeparator()) ++group;
            else doAction(a, group);
        }
        return;
    }
    if (auto* m = qobject_cast<QMenu*>(obj)) {  // un tono por menú
        const int hue = static_cast<int>(qHash(m->title()) % 8);
        for (QAction* a : m->actions()) doAction(a, hue);
        return;
    }
    if (auto* w = qobject_cast<QWidget*>(obj)) {
        for (QAction* a : w->actions()) {
            // Las acciones de una barra o de un menú toman el tono de su grupo, no el 0 (esa barra o ese menú puede
            // mostrarse después que esta ventana).
            bool owned = false;
            for (QObject* o : a->associatedObjects()) owned = owned || qobject_cast<QToolBar*>(o) || qobject_cast<QMenu*>(o);
            if (!owned) doAction(a, 0);
        }
        if (auto* b = qobject_cast<QAbstractButton*>(w)) {
            auto* tbn = qobject_cast<QToolButton*>(b);
            if (tbn && tbn->defaultAction()) return;  // el ícono viene de su acción, que ya se adaptó
            if (b->property("fc_icon_theme").toString() != tag) {
                if (!b->property("fc_icon_orig").isValid()) b->setProperty("fc_icon_orig", b->icon());
                b->setIcon(themedIcon(b->property("fc_icon_orig").value<QIcon>(), 0));
                b->setProperty("fc_icon_theme", tag);
            }
        }
    }
}

void ThemeManager::refreshIcons() {
    const QWidgetList all = QApplication::allWidgets();
    for (QWidget* w : all)  // primero las barras: sus grupos fijan el tono de las acciones que también están en menús
        if (qobject_cast<QToolBar*>(w)) themeWidgetIcons(w);
    for (QWidget* w : all) themeWidgetIcons(w);
}

bool ThemeManager::eventFilter(QObject* obj, QEvent* ev) {
    if (ev->type() == QEvent::Show) themeWidgetIcons(obj);
    return QObject::eventFilter(obj, ev);
}

}  // namespace flatcam::gui
