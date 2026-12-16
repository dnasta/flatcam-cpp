/**
 * @file BookmarkManager.h
 * @brief Los marcadores de Ayuda (port de `Bookmark.py` y de `install_bookmarks` / `on_bookmarks_manager` /
 * `on_backup_site` de `app_Main.py`): el submenú Ayuda -> Marcadores con los de `global_bookmarks` y la pestaña
 * "Administrador de marcadores" para agregarlos, quitarlos, ordenarlos, exportarlos e importarlos.
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appGUI/Bookmark.py` (clase `BookmarkManager`: `on_add_entry`, `on_remove_entry`,
 * `on_export_bookmarks`, `on_import_bookmarks`, `rebuild_actions`, `build_bm_ui`) y `app_Main.py`.
 *
 * ### Qué hace
 * La pestaña trabaja sobre una copia de los marcadores (`bm_dict`: clave numérica como texto y par título/enlace, en el
 * orden del diccionario de Python); `rebuildActions` los escribe de vuelta en `global_bookmarks` y rearma el menú. El
 * menú tiene un límite de marcadores y FlatCAM y el sitio de respaldo son fijos.
 *
 * ### Unidades
 * No aplica.
 *
 * ### Verificación
 * `tests/tools/oracle_bookmarks.py` ejecuta `install_bookmarks`, `on_bookmarks_manager` y `BookmarkManager` originales
 * en 17 pasos encadenados (agregar, quitar, exportar, importar líneas raras, el límite del menú): el menú,
 * `global_bookmarks`, la tabla y los avisos son idénticos (`GuiBookmarks.*`).
 *
 * ### Desvíos conscientes
 * Los enlaces se abren con `QDesktopServices` (`App::openUrl`; en los tests, `App::urlOpener`): AGENTS.md 11.12 ac.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()` (`GuiFixed.BookmarksKeepTheUsersOnesExportImportAndLimit`): al arrancar
 * se pisan las claves "1" y "2"; el separador del menú se borra; exportar escribe la lista de Python y importar no la
 * entiende; importar borra los espacios del título y deja el salto de línea en el enlace; "Quitar" sin nada elegido avisa
 * que quitó; el límite del menú se cuenta antes de ordenar; una fila arrastrada pierde su enlace.
 */
#pragma once

#include <QWidget>
#include <utility>
#include <vector>

namespace flatcam::gui {

class App;
class FCButton;
class FCEntry;
class FCTable;

/** @brief Un marcador: título y enlace. */
using Bookmark = std::pair<QString, QString>;
/** @brief `bm_dict`: clave (un número como texto) y marcador, en el orden del diccionario de Python. */
using BookmarkDict = std::vector<std::pair<QString, Bookmark>>;

/** @brief La pestaña "Administrador de marcadores" (`BookmarkManager`). */
class BookmarkManager : public QWidget {
    Q_OBJECT
public:
    /** @brief Arma la pestaña con una copia de los marcadores. @param app La aplicación. @param storage `global_bookmarks`. */
    BookmarkManager(App* app, BookmarkDict storage);

    FCTable* table_widget{nullptr};   ///< La tabla (#, Título, Enlace).
    FCEntry* title_entry{nullptr};    ///< Título del marcador nuevo.
    FCEntry* link_entry{nullptr};     ///< Enlace del marcador nuevo.
    FCButton* add_entry_btn{nullptr};     ///< "Añadir entrada".
    FCButton* remove_entry_btn{nullptr};  ///< "Remover entrada".
    FCButton* export_list_btn{nullptr};   ///< "Exportar lista".
    FCButton* import_list_btn{nullptr};   ///< "Importar lista".

    /** @brief Los marcadores de la pestaña (`bm_dict`). @return El diccionario. */
    const BookmarkDict& bookmarks() const { return bm_; }
    /**
     * @brief `on_add_entry`: agrega un marcador (con los campos si no se dan).
     * @param title Título. @param link Enlace. @param fromArgs Si vienen dados (si no, los de los campos).
     * @param indexError Se pone en `true` si el original falla con `IndexError` (un enlace vacío).
     * @return `false` si falló (`'fail'`).
     */
    bool addEntry(const QString& title = {}, const QString& link = {}, bool fromArgs = false, bool* indexError = nullptr);
    /** @brief `on_remove_entry`: quita los marcadores de las filas elegidas (salvo FlatCAM y el sitio de respaldo). */
    void removeEntry();
    /** @brief `on_export_bookmarks`. @param filename Archivo (vacío: se pregunta). */
    void exportBookmarks(const QString& filename = {});
    /** @brief `on_import_bookmarks`. @param filename Archivo (vacío: se pregunta). */
    void importBookmarks(const QString& filename = {});
    /**
     * @brief `rebuild_actions`: los marcadores en el orden de la tabla, y el menú de nuevo.
     * @return `false` si una fila no tiene el enlace (el original falla con `AttributeError`).
     */
    bool rebuildActions();

private:
    void buildUi();
    void markRows();
    App* app_;
    BookmarkDict bm_;
};

}  // namespace flatcam::gui
