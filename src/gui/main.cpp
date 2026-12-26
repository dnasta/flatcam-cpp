// Punto de entrada de FlatCAM-cpp (equivale a FlatCAM.py del original).
//
// Uso: FlatCAM [archivos...]                       abre los Gerber y Excellon indicados (según la extensión)
//      FlatCAM --screenshot <png> [ancho alto] [archivos...]
//                                                  abre la ventana (y los archivos), guarda una captura y sale
//      --select <nombre>   elige ese objeto en el árbol (muestra sus Propiedades)
//      --tool <ncc|paint|drill|cutout>   abre esa herramienta
//      --original-bugs     se comporta como el FlatCAM original (también FLATCAM_ORIGINAL_BUGS=1)
//      --log-x2-attributes avisa de cada atributo X2 (%TF, %TA, %TO, %TD) que el lector de Gerber ignora
#include <cstdio>
#include <QApplication>
#include <QFile>
#include <QStandardPaths>
#include <QTimer>
#include <cstring>

#include "core/OriginalBugs.h"
#include "gui/App.h"
#include "gui/shell/FCShell.h"
#include "gui/ThemeManager.h"
#include "gui/Translation.h"
#include "parsers/Gerber.h"

int main(int argc, char* argv[]) {
    // Qt saca "-style" de los argumentos al construir QApplication: hay que mirarlo antes.
    bool styleRequested = false;
    for (int i = 1; i < argc; ++i) styleRequested = styleRequested || std::strncmp(argv[i], "-style", 6) == 0;
    QApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication qapp(argc, argv);
    QApplication::setOrganizationName("Open Source");
    QApplication::setApplicationName("FlatCAM");
    Q_INIT_RESOURCE(flatcam);
    // Desvío consciente: el original usa el estilo nativo (en Windows, "windowsvista"). Para que la interfaz se vea igual
    // que en Windows en las tres plataformas se usa Fusion, salvo que se pida otro con -style.
    if (!styleRequested) QApplication::setStyle("Fusion");

    // apply_language: el idioma guardado (Preferencias -> General -> Idiomas) o, la primera vez, el del sistema.
    flatcam::gui::setLanguage(flatcam::gui::startupLanguage(
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/settings.ini"));
    QStringList args = QApplication::arguments().mid(1);
    // Tema de la interfaz: el guardado en settings.ini; --theme <familia/variante/modo> (o FLATCAM_THEME) lo cambia solo
    // para esta corrida (por ejemplo "modern/dark/mono"; sirve para las capturas).
    {
        using flatcam::gui::ThemeManager;
        const QString settings = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/settings.ini";
        flatcam::gui::ThemeChoice choice = ThemeManager::load(settings);
        QString forced = qEnvironmentVariable("FLATCAM_THEME");
        const int at = args.indexOf("--theme");
        if (at >= 0 && at + 1 < args.size()) {
            forced = args[at + 1];
            args.erase(args.begin() + at, args.begin() + at + 2);
        }
        if (const auto f = flatcam::gui::ThemeChoice::fromString(forced)) choice = *f;
        ThemeManager::instance().apply(choice);
    }
    // --tcl-check: comprueba que la consola Tcl arranca con la biblioteca del paquete (lo usa el CI de Windows).
    if (args.contains("--tcl-check")) {
        const QString r = flatcam::gui::tclSelfTest();
        std::fputs((r + "\n").toUtf8().constData(), stdout);
        const int at = args.indexOf("--tcl-check");
        if (at + 1 < args.size()) {  // en Windows la aplicación no tiene consola: el resultado va a un archivo
            QFile out(args[at + 1]);
            if (out.open(QIODevice::WriteOnly | QIODevice::Text)) out.write((r + "\n").toUtf8());
        }
        return r.startsWith("OK") ? 0 : 1;
    }
    // --original-bugs (o FLATCAM_ORIGINAL_BUGS=1): reproducir los errores del FlatCAM original (core/OriginalBugs.h).
    // Antes de crear la aplicación: los paneles leen el interruptor al armarse.
    if (args.removeAll("--original-bugs") > 0 || qEnvironmentVariableIntValue("FLATCAM_ORIGINAL_BUGS") == 1)
        flatcam::setReproduceOriginalBugs(true);
    // --log-x2-attributes: el lector de Gerber avisa de cada atributo X2 que ignora (de fábrica los calla).
    if (args.removeAll("--log-x2-attributes") > 0) flatcam::Gerber::setLogX2Attributes(true);
    flatcam::gui::App app;
    QString shotPath;
    const int shot = args.indexOf("--screenshot");
    if (shot >= 0 && shot + 1 < args.size()) {
        shotPath = args[shot + 1];
        int take = 2;
        bool okW = false, okH = false;
        if (shot + 3 < args.size()) {
            const int w = args[shot + 2].toInt(&okW), h = args[shot + 3].toInt(&okH);
            if (okW && okH) {
                app.ui()->resize(w, h);
                take = 4;
            }
        }
        args.erase(args.begin() + shot, args.begin() + shot + take);
    }
    auto takeOption = [&args](const QString& name) {
        const int i = args.indexOf(name);
        if (i < 0 || i + 1 >= args.size()) return QString();
        const QString v = args[i + 1];
        args.erase(args.begin() + i, args.begin() + i + 2);
        return v;
    };
    const QString select = takeOption("--select"), tool = takeOption("--tool");
    app.ui()->show();
    for (const QString& f : args) {
        // on_startup_args: un script se abre en el editor y se ejecuta (".flatscript" o ".tcl" en el nombre).
        if (f.toLower().contains(".flatscript") || f.toLower().contains(".tcl")) {
            app.onFileOpenScript(f);
            app.ui()->plot_tab_area->setCurrentWidget(app.ui()->plot_tab);
            app.onFileRunScript(f);
        } else {
            app.openByExtension(f);
        }
    }
    if (!select.isEmpty()) {
        if (auto* o = app.collection()->byName(select)) {
            app.ui()->collection_view->setCurrentIndex(app.collection()->indexOf(o));
            app.ui()->notebook->setCurrentWidget(app.ui()->properties_tab);
        }
    }
    if (tool == "ncc") {
        app.runTool(app.nccTool, flatcam::gui::NccTool::info());
        app.nccTool->setToolUi();
    } else if (tool == "paint") {
        app.runTool(app.paintTool, flatcam::gui::PaintTool::info());
        app.paintTool->setToolUi();
    }
    else if (tool == "drill") {
        app.runTool(app.drillingTool, flatcam::gui::DrillingTool::info());
        app.drillingTool->setToolUi();
    }
    else if (tool == "iso") {
        app.runTool(app.isolationTool, flatcam::gui::IsolationTool::info());
        app.isolationTool->setToolUi();
    } else if (tool == "2sided") {
        app.runTool(app.dblsidedTool, flatcam::gui::DblSidedTool::info());
        app.dblsidedTool->setToolUi();
    } else if (tool == "cutout") {
        app.runTool(app.cutoutTool, flatcam::gui::CutOutTool::info());
        app.cutoutTool->setToolUi();
    }
    if (!shotPath.isEmpty()) {
        QTimer::singleShot(1500, app.ui(), [&app, shotPath] {
            app.onZoomFit();
            QApplication::processEvents();
            app.ui()->grab().save(shotPath);
            app.discardChanges();  // sin preguntar si se guarda el proyecto
            QApplication::quit();
        });
    }
    return qapp.exec();
}
