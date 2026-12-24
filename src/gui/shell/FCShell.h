/**
 * @file FCShell.h
 * @brief La consola Tcl (port de `appTools/ToolShell.py`: `TermWidget` y `FCShell`, y de `_BrowserTextEdit` /
 * `_ExpandableTextEdit` de `GUIElements`): el visor con los mensajes, la línea de comandos con historial y
 * autocompletado, y el intérprete Tcl real con los comandos de FlatCAM registrados.
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appTools/ToolShell.py` (`TermWidget`, `FCShell`: `exec_command`, `_append_to_browser`,
 * `append_output`, `append_error`, `append_warning`, `append_success`, `append_selected`, `_build_help`, `get_tcl_version`) y
 * `appGUI/GUIElements.py` (`_BrowserTextEdit`, `_ExpandableTextEdit`). La ejecución de scripts línea por línea es
 * `ScriptObject.handle_run_code` y `app_Main.App.on_filerunscript`.
 *
 * ### Qué hace
 * - `ShellBrowser` es el visor (copiar, elegir todo, guardar el registro, borrar) y `ShellEdit` la línea de
 *   comandos que crece con el texto, con historial y autocompletado con `myKeywords`.
 * - `FCShell` crea un intérprete Tcl **real** (`Tcl_CreateInterp`, decisión del usuario: Tcl 8.6 o 9; el original usa el
 *   Tcl 8.6 de `tkinter`), registra en él los comandos de `createTclCommands` y redefine `puts` para que devuelva el
 *   texto, como el original. Lo escrito se evalúa y el resultado (salvo "None") se agrega al visor; un error muestra
 *   "ERROR Report: " y el `errorInfo` de Tcl. Los mensajes de `App::inform` van también a la consola con el estilo de su
 *   nivel.
 * - Con `exec_command` se ejecuta sin eco (lo usan los scripts); los scripts juntan las líneas solo mientras la orden no
 *   está completa (`Tcl_CommandComplete`).
 *
 * ### Unidades
 * No aplica; los comandos usan las unidades de la aplicación.
 *
 * ### Verificación
 * `tests/tools/oracle_tcl_shell.py` ejecuta la consola original (`FCShell` con el Tcl 8.6 de `tkinter`) con la
 * aplicación simulada: la ayuda y la descripción de los 89 alias, el texto de la consola después de 31 órdenes escritas
 * como el usuario y `ScriptObject.handle_run_code` con un script de varias líneas y errores. Son idénticos con el
 * Tcl 9.1 del port (`GuiTclShell.*`, `tests/gui/test_tcl_shell.cpp`).
 *
 * ### Desvíos conscientes (AGENTS.md 11.12 ae)
 * - `version` no se conecta a flatcam.org (el original manda el número de serie y estadísticas).
 * - Si Archivo -> Ejecutar script no puede leer el archivo, el original cierra el programa (`sys.exit(2)`); el port avisa.
 * - Un error de Python que no es `TclErrorException` se muestra sin el traceback.
 * - `FCShell` le pone `tcl_library` a la biblioteca de scripts de Tcl que va dentro del paquete de macOS.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()` (`GuiFixed.TclScriptsBooleansSetPathAndImportSvg`): `handle_run_code` junta
 * cada línea que da error con las siguientes; `set_path` manda sus errores sin el estilo de error.
 */
#pragma once

#include <QStringListModel>
#include <QTextEdit>
#include <QWidget>
#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <vector>

struct Tcl_Interp;

namespace flatcam::gui {

class App;
class FCLabel;
class MyCompleter;
class TclCommand;

/** @brief El visor de la consola (`_BrowserTextEdit`): copiar, elegir todo, guardar el registro y borrar. */
class ShellBrowser : public QTextEdit {
    Q_OBJECT
public:
    /** @brief Crea el visor. @param version Versión de FlatCAM. @param app La aplicación. */
    ShellBrowser(QString version, App* app);
    /** @brief `clear`: borra y vuelve a poner el encabezado. */
    void clearLog();

protected:
    /** @brief El menú: Copiar, Elegir todo, Guardar registro, Borrar todo. @param e Evento. */
    void contextMenuEvent(QContextMenuEvent* e) override;
    /** @brief Ctrl+A, Ctrl+C, Ctrl+S, Supr y S (mostrar u ocultar la consola). @param e Evento. */
    void keyPressEvent(QKeyEvent* e) override;

private:
    void copyText();
    QString version_;
    App* app_;
};

class FCShell;

/** @brief La línea de comandos (`_ExpandableTextEdit`): crece con el texto, historial y autocompletado. */
class ShellEdit : public QTextEdit {
    Q_OBJECT
public:
    /** @brief Crea la línea. @param shell La consola. */
    explicit ShellEdit(FCShell* shell);
    /** @brief `set_model_data`: las palabras del autocompletado. @param words Palabras. */
    void setModelData(const QStringList& words);
    /** @brief `sizeHint`: el alto del texto. @return El tamaño. */
    QSize sizeHint() const override;

Q_SIGNALS:
    /** @brief Flecha abajo en la última línea. */
    void historyNext();
    /** @brief Flecha arriba en la primera línea. */
    void historyPrev();

protected:
    /** @brief Enter ejecuta; arriba/abajo, el historial; el autocompletado. @param e Evento. */
    void keyPressEvent(QKeyEvent* e) override;
    /** @brief El completador sigue a esta línea. @param e Evento. */
    void focusInEvent(QFocusEvent* e) override;
    /** @brief Solo se pega texto plano. @param source Datos. */
    void insertFromMimeData(const QMimeData* source) override;

private:
    void fitToDocument();
    void insertCompletion(const QString& completion);
    FCShell* shell_;
    int fittedHeight_{1};
    MyCompleter* completer_;
    QStringListModel* model_;
};

/**
 * @brief La consola Tcl (`FCShell`).
 *
 * Como el original: un intérprete Tcl (`tkinter.Tcl()`) con los comandos de FlatCAM y `puts` redefinido para que
 * devuelva el texto; lo que se escribe se evalúa y el resultado (salvo "None") se agrega al visor; un error muestra
 * "ERROR Report: " y el `errorInfo` de Tcl.
 */
class FCShell : public QWidget {
    Q_OBJECT
public:
    /** @brief Crea la consola y registra los comandos. @param app La aplicación. @param version Versión. */
    FCShell(App* app, const QString& version);
    ~FCShell() override;
    /** @brief El intérprete. @return El intérprete. */
    Tcl_Interp* interp() const { return interp_; }
    /** @brief El visor (`_browser`). @return El visor. */
    ShellBrowser* browser() const { return browser_; }
    /** @brief La línea de comandos (`_edit`). @return La línea. */
    ShellEdit* commandLine() const { return edit_; }
    /** @brief Los comandos por alias (`tcl_commands_storage`). @return Los comandos. */
    const std::map<QString, TclCommand*>& commands() const { return byAlias_; }

    /** @brief `exec_current_command`: el texto de la línea al historial y al visor, y se ejecuta. */
    void execCurrentCommand();
    /**
     * @brief `exec_command`: evalúa el texto en Tcl y, salvo con @p noEcho, muestra el resultado o el error.
     * @param text Texto. @param noEcho Sin escribir en el visor (los scripts).
     * @return El resultado (o el `errorInfo` si falló).
     */
    QString execCommand(const QString& text, bool noEcho = false);
    /**
     * @brief Evalúa en Tcl (`tcl.eval`). @param text Texto. @param[out] ok Si no hubo error.
     * @return El resultado de Tcl.
     */
    QString eval(const QString& text, bool* ok = nullptr);
    /** @brief Si el texto es una orden completa de Tcl (`Tcl_CommandComplete`). @param text Texto. @return Completa. */
    static bool isComplete(const QString& text);

    /** @brief `append_output`. @param text Texto. */
    void appendOutput(const QString& text) { append("out", text); }
    /** @brief `append_raw` (HTML tal cual). @param text Texto. */
    void appendRaw(const QString& text) { append("raw", text); }
    /** @brief `append_success`. @param text Texto. */
    void appendSuccess(const QString& text) { append("success", text); }
    /** @brief `append_selected` (no muestra nada). @param text Texto. */
    void appendSelected(const QString& text) { append("selected", text); }
    /** @brief `append_warning`. @param text Texto. */
    void appendWarning(const QString& text) { append("warning", text); }
    /** @brief `append_error`. @param text Texto. */
    void appendError(const QString& text) { append("err", text); }
    /** @brief `open_processing`: la línea se deshabilita y muestra "...procesando...". @param detail Detalle. */
    void openProcessing(const QString& detail = {});
    /** @brief `close_processing`. */
    void closeProcessing();

private:
    void append(const QString& style, QString text);
    void onHistoryNext();
    void onHistoryPrev();
    App* app_;
    ShellBrowser* browser_;
    ShellEdit* edit_;
    FCLabel* deleteLine_;
    QStringList history_{QString()};
    int historyIndex_{0};
    Tcl_Interp* interp_{nullptr};
    std::vector<std::unique_ptr<TclCommand>> commands_;
    std::map<QString, TclCommand*> byAlias_;
};

/** @brief Prueba la Tcl como la usa la consola (biblioteca de scripts, `clock`, codificaciones), sin ventana.
 *  @return "OK <ruta de la biblioteca>" o el motivo del fallo. */
QString tclSelfTest();

}  // namespace flatcam::gui
