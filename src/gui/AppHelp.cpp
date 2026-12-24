// Menú Ayuda: on_about (AboutDialog), el manual del usuario, los enlaces y on_shortcut_list (ShortcutsTab).
#include <QDesktopServices>
#include <QIcon>
#include <QFile>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QTextEdit>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <geos_c.h>
#include <lzma.h>

#include "gui/App.h"
#include "gui/MainGUI.h"
#include "gui/Translation.h"
#include "gui/generated/AboutDialogUIBase.h"

namespace flatcam::gui {

namespace {

#ifndef FLATCAM_APP_VERSION
#define FLATCAM_APP_VERSION "1.0.2"
#endif

// Enlaces de la Ayuda (en el original eran de flatcam.org, Bitbucket y YouTube; el port apunta a su repositorio).
const char* kRepoUrl = "https://github.com/dnasta/flatcam-cpp";
const char* kDownloadUrl = "https://github.com/dnasta/flatcam-cpp/releases";
const char* kGerberSpecUrl =
    "https://www.ucamco.com/files/downloads/file/81/The_Gerber_File_Format_specification.pdf?7ac957791daba2cdf4c2c913f67a43da";
const char* kExcellonSpecUrl = "https://www.ucamco.com/files/downloads/file/305/the_xnc_file_format_specification.pdf";
/// Manual publicado en la web (GitHub Pages), en una carpeta por idioma de la interfaz (los mismos códigos).
QString onlineManualUrl(const QString& lang) {
    static const char* const kLangs[] = {"en", "es", "de", "fr", "it", "pt_BR", "ro", "ru", "tr"};
    QString l = "en";
    for (const char* c : kLangs)
        if (lang == c) l = lang;
    return "https://dnasta.github.io/flatcam-cpp/" + l + "/index.html";
}
const char* kBugReportUrl = "https://github.com/dnasta/flatcam-cpp/issues";

/// El botón "Cerrar" de un diálogo generado (en el original es una variable local, no un atributo).
void connectClose(QDialog* d) {
    const auto buttons = d->findChildren<QPushButton*>();
    if (!buttons.isEmpty()) QObject::connect(buttons.back(), &QPushButton::clicked, d, &QDialog::accept);
}

}  // namespace

std::unique_ptr<QDialog> App::aboutDialog() {
    auto d = std::make_unique<AboutDialogUIBase>(ui_.get());
    d->setupUi();
    connectClose(d.get());
    const QString repo = kRepoUrl;
    // Desvío: la ventana habla de FlatCAM C++ (versión, enlaces y créditos del port), no de FlatCAM en Python.
    for (QLabel* l : d->findChildren<QLabel*>()) {
        if (l->text().contains("2024.4 β </strong>(64bit)")) {
            l->setText(QString("FlatCAM C++ <strong>%1</strong> (%2)<br><a href = \"%3\">%3</a>")
                           .arg(FLATCAM_APP_VERSION, tr_("port of FlatCAM 2024.4 β"), repo));
        } else if (l->text().contains("bitbucket.org/jpcgt/flatcam/src/Beta")) {
            l->setText(QString("<font size=8><B>FlatCAM C++</B></font><BR>%1<BR><BR><BR>"
                               "<a href = \"%2\"><B>%3</B></a><BR><a href = \"%4\"><b>%5</B></a><BR>"
                               "<a href = \"%6\"><B>%7</B></a><BR>")
                           .arg(tr_("Native C++ port of FlatCAM 2024.4 β: 2D computer-aided printed circuit board "
                                    "manufacturing"),
                                repo, tr_("Source code"), kDownloadUrl, tr_("Download"),
                                QString(kBugReportUrl), tr_("Report an issue")));
        } else if (l->text().startsWith("<table>")) {
            // "Componentes" lista las bibliotecas del port (C++), no las de Python.
            l->setText(QString("<table><tr><td>Qt</td><td>%1</td></tr><tr><td>GEOS</td><td>%2</td></tr>"
                               "<tr><td>liblzma</td><td>%3</td></tr></table>")
                           .arg(qVersion(), GEOSversion(), lzma_version_string()));
        } else if (l->text().startsWith("Licensed under the MIT license") ||
                   l->text().contains("opensource.org/licenses/mit-license")) {
            // Los dos avisos de copyright (el del port y el del FlatCAM original) encabezan la licencia MIT.
            l->setText(QString("<b>%1:</b> Copyright (c) 2026 dnasta<br><b>%2:</b> Copyright (c) 2014-2016 Juan Pablo "
                               "Caram; 2019-2024 Marius Adrian Stanciu %3<br><br>")
                               .arg(tr_("Copyright of the C++ port"), tr_("Copyright of the original FlatCAM"),
                                    tr_("and contributors"))
                       + l->text());
        }
    }
    // Créditos: el autor del port va arriba de los programadores del FlatCAM original.
    if (QGridLayout* g = d->prog_grid_lay) {
        struct Cell { QLayoutItem* it; int r, c, rs, cs; };
        std::vector<Cell> cells;
        for (int i = 0; i < g->count(); ++i) {
            Cell x{g->itemAt(i), 0, 0, 1, 1};
            g->getItemPosition(i, &x.r, &x.c, &x.rs, &x.cs);
            cells.push_back(x);
        }
        for (const Cell& x : cells) g->removeItem(x.it);
        for (const Cell& x : cells) g->addWidget(x.it->widget(), x.r == 0 ? 0 : x.r + 2, x.c, x.rs, x.cs);
        g->addWidget(new QLabel("Dario Nasta"), 1, 0);
        g->addWidget(new QLabel(tr_("Author of the C++ port, fixes and features")), 1, 1);
        g->addWidget(new QLabel(), 2, 0);
    }
    return d;
}

QWidget* App::shortcutsTab() {
    if (shortcutsTab_) return shortcutsTab_;
    // ShortcutsTab (MainGUI.py): el título y las dos columnas, con los textos de resources/shortcuts.json
    // (tools/gui_dump/extract_shortcuts.py, sacados del original ya traducidos).
    QFile f(":/shortcuts.json");
    QJsonObject texts;
    if (f.open(QIODevice::ReadOnly)) texts = QJsonDocument::fromJson(f.readAll()).object();
    auto* tab = new QWidget(ui_.get());
    auto* lay = new QVBoxLayout();
    lay->setContentsMargins(2, 2, 2, 2);
    tab->setLayout(lay);
    auto* hlay = new QHBoxLayout();
    auto* title = new QTextEdit(texts.value("title").toString());
    title->setTextInteractionFlags(Qt::NoTextInteraction);
    title->setFrameStyle(QFrame::NoFrame);
    title->setMaximumHeight(30);
    QFont font = title->font();
    font.setPointSize(12);
    title->setFont(font);
    lay->addWidget(title);
    lay->addLayout(hlay);
    for (const char* key : {"app", "editor"}) {
        auto* t = new QTextEdit();
        t->setTextInteractionFlags(Qt::NoTextInteraction);
        t->setText(texts.value(key).toString());
        t->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        hlay->addWidget(t);
    }
    shortcutsTab_ = tab;
    return tab;
}

void App::onShortcutList() {
    QWidget* tab = shortcutsTab();
    ui_->plot_tab_area->addTab(tab, tr_("Key Shortcut List"));
    ui_->coords_toolbar->hide();
    ui_->delta_coords_toolbar->hide();
    ui_->plot_tab_area->setCurrentWidget(tab);
}

void App::setupHelpMenu() {
    connect(ui_->menuhelp_about, &QAction::triggered, this, [this] { aboutDialog()->exec(); });
    // "Cómo ..." y "Canal de YouTube" ya no están en el menú (pedido del usuario).
    ui_->menuhelp->removeAction(ui_->menuhelp_readme);
    ui_->menuhelp->removeAction(ui_->menuhelp_videohelp);
    ui_->menuhelp_manual->setText(tr_("User Manual") + "\tF1");
    ui_->menuhelp_manual->setToolTip(tr_("User Manual") + "\tF1");
    connect(ui_->menuhelp_manual, &QAction::triggered, this, [this] { openUserManual(); });
    // "Ayuda en línea": el manual publicado en la web, en el idioma de la interfaz (si no existe esa carpeta, la web ofrece inglés).
    auto* online = new QAction(QIcon(QStringLiteral(":/images/globe16.png")), tr_("Online Help (web)"), ui_.get());
    ui_->menuhelp->insertAction(ui_->menuhelp_report_bug, online);
    connect(online, &QAction::triggered, this, [this] { openUrl(onlineManualUrl(language())); });
    auto link = [this](QAction* a, const char* url) {
        connect(a, &QAction::triggered, this, [url] { QDesktopServices::openUrl(QUrl(url)); });
    };
    link(ui_->menuhelp_report_bug, kBugReportUrl);
    link(ui_->menuhelp_exc_spec, kExcellonSpecUrl);
    link(ui_->menuhelp_gerber_spec, kGerberSpecUrl);
    connect(ui_->menuhelp_shortcut_list, &QAction::triggered, this, [this] { onShortcutList(); });
}

void App::openHelpLink(int which) {
    if (which == 0) openUserManual();
}

}  // namespace flatcam::gui
