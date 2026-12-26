/**
 * @file App.h
 * @brief La aplicación: objetos del proyecto, apertura de archivos y dibujo (port de partes de `app_Main.App`,
 * `appHandlers/AppIO` y `appObjects/AppObject`).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/app_Main.py` (clase `App`: `open_gerber`, `open_excellon`, `open_gcode`,
 * `open_project`, `save_project`, `on_delete`, `on_copy_command`, `on_toolbar_replot`, `inform`, el cambio de unidades
 * y los editores), `appHandlers/AppIO.py` (apertura y exportación de archivos), `appObjects/AppObject.py`
 * (`new_object`) y `appCommon/Common.py`. La clase `App` del original tiene unas 10.000 líneas; acá se reparte en
 * varios `.cpp` de `src/gui/` (el archivo de cada grupo está indicado en los `@name` de abajo y en el listado de la
 * sección 5 de AGENTS.md).
 *
 * ### Qué hace
 * - Une la ventana principal (`MainGUI`), la colección de objetos del proyecto (`ObjectCollection`) y el canvas.
 * - Abre y guarda archivos (Gerber, Excellon, G-code, proyectos `.FlatPrj`, SVG, DXF, HPGL2, PDF, imágenes, scripts),
 *   crea objetos nuevos, los copia, borra, une y convierte, y registra los archivos recientes.
 * - Lleva las opciones de la aplicación (`app.defaults`, ver `Preferences.h`) y las unidades (G20/G21).
 * - Entra y sale de los editores (Geometría, Excellon, Gerber y el de G-code), elige objetos con el mouse y arma los
 *   menús Archivo, Editar, Ver, el menú del canvas y el menú contextual del Proyecto.
 * - Es el puente entre las herramientas (`src/gui/tools/`), la consola Tcl (`src/gui/shell/`) y el núcleo sin Qt.
 *
 * ### Unidades
 * Los objetos se guardan en las unidades de la aplicación (`MM` o `IN`); cada objeto recuerda las suyas y, al abrir un
 * Gerber o un Excellon en otras unidades, se convierte (como `new_object` con `convert_units`). Ver `AppUnits.cpp`.
 *
 * ### Verificación
 * Los tests de la GUI (`tests/gui/test_gui.cpp`, `test_audit_gui.cpp`, `test_new_objects.cpp`, `test_scripts.cpp`,
 * `test_tool_keys.cpp`...) corren con `QT_QPA_PLATFORM=offscreen`. Los flujos que reproducen resultados del original se
 * comparan con sus oráculos de Python (ver las secciones 7 y 11.12 de AGENTS.md); por ejemplo, `GuiProject.*` abre y
 * guarda el proyecto real del usuario y `tests/tools/check_project_in_original.py` comprueba que el FlatCAM original
 * abre lo que guarda el port.
 *
 * ### Desvíos conscientes
 * - Los archivos se leen en el hilo de la interfaz con el indicador de actividad encendido; el original usa hilos de
 *   trabajo (AGENTS.md 11.12 f).
 * - Los proyectos se guardan de fábrica en formato compacto (cadenas largas repetidas como referencias), que el
 *   original no abre; la opción `global_project_compat` escribe como el original (AGENTS.md 11.13).
 * - Al reabrir un proyecto el port reconstruye el código de inicio de los CNC Job, que el original pierde (decisión del
 *   usuario, AGENTS.md 11.13).
 * - Las carpetas de datos son las del sistema (QStandardPaths), no `~/.FlatCAM`, para no pisar las del FlatCAM en
 *   Python (AGENTS.md 11.13).
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Los que dependen de esta clase quedan detrás de `reproduceOriginalBugs()` (`core/OriginalBugs.h`): apagado en la
 * aplicación, que sale corregida, y encendido en los tests y con `--original-bugs`. Ejemplos: un clic sobre el objeto
 * ya elegido avisa que está elegido en vez de deseleccionarlo; Geometría a Excellon compara el diámetro sin redondear;
 * Archivo -> Abrir de un `.tap` prueba los dos lectores; borrar con un editor abierto borra el objeto editado.
 */
#pragma once

#include "cam/CustomTool.h"
#include "gui/PlotCanvas.h"

#include <vector>

#include <set>

#include <optional>

#include <functional>

#include "io/JsonValue.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <memory>
#include <algorithm>

#include "gui/MainGUI.h"
#include "gui/help/ManualTemplate.h"
#include "gui/objects/ObjectCollection.h"
#include "gui/tools/ToolPanels.h"

class QTimer;
class QSystemTrayIcon;

namespace flatcam::gui {

/**
 * @brief Une la ventana principal con los objetos del proyecto.
 *
 * Abre Gerber y Excellon desde el menú Archivo, la barra de herramientas o arrastrándolos a la ventana; crea el objeto,
 * lo agrega al árbol del proyecto, lo dibuja con sus colores y encuadra la vista, con los mismos mensajes que el
 * original. Desvío consciente: el original lee los archivos en hilos de trabajo; acá se leen en el hilo de la
 * interfaz con el indicador de actividad encendido (el Gerber más grande del usuario tarda 0,6 s).
 *
 * **Reparto de la clase en archivos** (los métodos públicos están agrupados acá por tema):
 * `App.cpp` (objetos, archivos, proyectos, dibujo), `AppEditors.cpp` (entrar y salir de los editores),
 * `AppProjectMenu.cpp` (menú contextual del Proyecto), `AppCanvasSelection.cpp` (elegir con el mouse),
 * `AppEditMenu.cpp` (Archivo -> Nuevo, Editar, Ver y menú del canvas), `AppJoin.cpp` y `AppConvert.cpp` (unir y convertir),
 * `AppImport.cpp` y `AppExport.cpp` (importar y exportar), `AppScripts.cpp` (scripts y documentos), `AppRecent.cpp`
 * (recientes), `AppUnits.cpp` (unidades), `AppHelp.cpp` (Ayuda), `AppGeneralOptions.cpp` (opciones generales de
 * Preferencias: sugerencias, autoguardado, hover, bandeja).
 *
 * **Propiedad y tiempos de vida.** `App` es dueña de la ventana (`ui_`); la colección es dueña de los objetos. Las
 * herramientas, los editores y las pestañas guardan los objetos que usan con `QPointer` (un objeto puede borrarse desde
 * la consola Tcl, Nuevo proyecto o Restar con "Borrar origen"), nunca con punteros crudos.
 *
 * **Opciones.** Las opciones de la aplicación (`app.defaults`) son las de `Preferences`; las opciones "del proyecto"
 * (`app.options`) viajan con cada `.FlatPrj`. Exportar y guardar comprimido usan las primeras, como `self.defaults` del
 * original.
 */
class App : public QObject {
    Q_OBJECT
public:
    /** @brief Crea la aplicación con su ventana. @param parent Objeto padre. */
    explicit App(QObject* parent = nullptr);
    ~App() override;

    /** @brief La ventana principal. @return La ventana. */
    MainGUI* ui() const { return ui_.get(); }

    /** @brief Los objetos del proyecto. @return La colección. */
    ObjectCollection* collection() const { return collection_; }

    /**
     * @brief Abre un Gerber (`open_gerber`): lo lee, crea el objeto, lo dibuja y encuadra.
     * @param filename Ruta del archivo.
     * @param outname Nombre del objeto (`outname`); vacío: el del archivo.
     * @return El objeto creado, o `nullptr` si falló (el motivo queda en la barra de estado).
     */
    FlatCAMObj* openGerber(const QString& filename, const QString& outname = QString());

    /**
     * @brief Abre un Excellon (`open_excellon`).
     * @param filename Ruta del archivo.
     * @param outname Nombre del objeto (`outname`); vacío: el del archivo.
     * @return El objeto creado, o `nullptr` si falló.
     */
    FlatCAMObj* openExcellon(const QString& filename, const QString& outname = QString());
    /**
     * @brief Abre un G-code como CNC Job (`open_gcode`): el texto tal cual (al exportarlo se le agrega la cabecera).
     * @param filename Archivo. @param outname Nombre del objeto; vacío: el del archivo.
     * @return El objeto, o nulo si no es G-code (una línea con '%', MOIN o MOMM).
     */
    FlatCAMObj* openGcode(const QString& filename, const QString& outname = QString());
    /** @brief Archivo -> Abrir G-Code (`on_fileopengcode`). */
    void onFileOpenGcode();

    /**
     * @brief Abre un archivo según su extensión, como al soltarlo sobre la ventana (`dropEvent` de `MainGUI`).
     * @param filename Ruta del archivo.
     * @return El objeto creado, o `nullptr` si la extensión no corresponde o falló.
     */
    FlatCAMObj* openByExtension(const QString& filename);

    /**
     * @brief Abre un proyecto de FlatCAM (`open_project`): borra el proyecto actual y crea sus objetos.
     * @param filename Ruta del `.FlatPrj` (comprimido o no).
     * @param cli Desde la consola Tcl (`cli=True`): como el original, no empieza un proyecto nuevo (solo borra el
     * recuadro de selección y agrega los objetos al proyecto actual) ni cambia el título.
     * @return `true` si se pudo leer (los objetos que no se pudieron crear quedan avisados).
     */
    bool openProject(const QString& filename, bool cli = false);

    /** @brief Pide el proyecto con el diálogo de archivos (`on_file_openproject`). */
    void onFileOpenProject();

    /**
     * @brief Guarda el proyecto (`save_project`): todos los objetos y las opciones, comprimido con XZ como el original
     * (`global_save_compressed`, nivel `global_compression_level`). Con `global_project_compat` apagada (de fábrica) usa
     * el formato compacto (cadenas largas repetidas como referencias, `ProjectFile`): el archivo es mucho más chico
     * pero el FlatCAM original no lo abre; encendida, escribe como el original.
     * @param filename Ruta del `.FlatPrj`.
     * @return `true` si se pudo escribir.
     */
    bool saveProject(const QString& filename);

    /** @brief Guarda en el archivo del proyecto, o pregunta dónde si no tiene (`on_file_saveproject`). */
    void onFileSaveProject();

    /** @brief Pregunta dónde guardar el proyecto (`on_file_saveprojectas`). */
    void onFileSaveProjectAs();

    /**
     * @brief Borra los objetos elegidos (`on_delete`).
     * @param force Si es `false`, pregunta antes (`global_delete_confirmation`).
     * @return `true` si se borró algo.
     */
    bool deleteSelected(bool force = false);
    /** @brief `collection.delete_by_name`: borra un objeto sin preguntar. @param name Nombre. @return Si estaba. */
    bool deleteByName(const QString& name);

    /** @name Editores (AppEditors.cpp) */
    ///@{
    /**
     * @brief `object2editor`: abre el objeto elegido en su editor (Geometría, Excellon o Gerber): la pestaña
     * Propiedades pasa a llamarse "Editor" (en rojo), la de Proyecto se deshabilita y se esconde la barra de herramientas.
     */
    void objectToEditor();
    /**
     * @brief "Caja delimitadora" y "Regiones sin cobre" del panel del Gerber (on_generatebb_button_click,
     *        on_generatenoncopper_button_click).
     * @param obj El Gerber. @param noncopper La caja menos el cobre. @param margin Margen. @param rounded Esquinas
     *        redondeadas.
     */
    void generateBoxRegion(FlatCAMObj* obj, bool noncopper, double margin, bool rounded);
    /**
     * @brief `editor2object`: sale del editor; pregunta si se guarda lo editado.
     * @param save La respuesta (vacía: la pregunta con un diálogo). @param cleanup Salir sin preguntar ni guardar.
     * @return `false` si no había un editor abierto o se canceló.
     */
    bool editorToObject(std::optional<bool> save = std::nullopt, bool cleanup = false);
    /** @brief Si hay un editor abierto (`call_source != 'app'`). @return `true` si lo hay. */
    bool editorActive() const;
    /** @brief `call_source`: `app`, `geo_editor`, `exc_editor` o `grb_editor`. @return El valor. */
    const QString& callSource() const { return callSource_; }
    /** @brief Pide borrar el objeto editado al salir del editor (un Gerber o Excellon que quedó vacío). */
    void requestDeleteEditedObject() { pendingDelete_ = true; }
    class GeoEditor* geoEditor{nullptr};  ///< `geo_editor`.
    class ExcEditor* excEditor{nullptr};  ///< `exc_editor`.
    class GrbEditor* grbEditor{nullptr};  ///< `grb_editor`.
    class GCodeEditor* gcodeEditor{nullptr};  ///< `gcode_editor`.
    ///@}

    /** @brief Copia los Gerber, Excellon y Geometrías elegidos como `<nombre>_copy` (`on_copy_command`). @return Las copias. */
    std::vector<FlatCAMObj*> copySelected();

    /** @brief Muestra u oculta los objetos elegidos (`on_enable_sel_plots` / `on_disable_sel_plots`). @param on Mostrar. */
    void setSelectedPlots(bool on);

    /**
     * @brief Cambia el color de los objetos elegidos (`on_set_color_action_triggered`).
     * @param action `Red`, `Blue`, `Yellow`, `Green`, `Purple`, `Brown`, `White`, `Black`, `Custom`, `Opacity` o `Default`.
     */
    void setSelectedColor(const QString& action);

    /** @brief Muestra el texto fuente del objeto en una pestaña del área de dibujo (`on_view_source`). @param obj Objeto. */
    void viewSource(FlatCAMObj* obj);

    /** @brief Guarda el objeto activo según su tipo (`on_project_context_save`). */
    void saveSelected();

    /** @brief Ajusta las acciones del menú contextual a lo elegido (`on_menu_request`). */
    void updateProjectMenu();

    QAction* menuProjectEnable{nullptr};       ///< "Habilitar Parcela".
    QAction* menuProjectDisable{nullptr};      ///< "Desactivar parcela".
    QMenu* menuProjectColor{nullptr};          ///< Submenú "Establecer color".
    QAction* menuProjectGenerateCnc{nullptr};  ///< "Crear CNCJob".
    QAction* menuProjectViewSource{nullptr};   ///< "Ver fuente".
    QAction* menuProjectEdit{nullptr};         ///< "Editar": abre el objeto en su editor (@ref objectToEditor).
    QAction* menuProjectCopy{nullptr};         ///< "Copiar".
    QAction* menuProjectDelete{nullptr};       ///< "Borrar".
    QAction* menuProjectSave{nullptr};         ///< "Guardar".
    QAction* menuProjectProperties{nullptr};   ///< "Propiedades".
    QAction* menuProjectSimulate{nullptr};     ///< "Simular" (agregado del port).

    /**
     * @brief Carpeta de datos de la aplicación (`data_path`): la de la aplicación en el sistema, salvo que se cambie.
     * @return La ruta.
     */
    QString dataPath() const;

    /** @brief Cambia la carpeta de datos (para los tests) y vuelve a armar los recientes. @param path Ruta. */
    void setDataPath(const QString& path);

    /**
     * @brief Anota un archivo abierto en los recientes (`register_recent`): `recent_projects.json` para los proyectos y
     * `recent.json` para el resto, los últimos 10 (`global_recent_limit`), y rearma los menús.
     * @param kind `project`, `gerber`, `excellon`...
     * @param filename Ruta.
     */
    void registerRecent(const QString& kind, const QString& filename);

    /** @brief Arma los menús Archivo → Proyectos recientes y Archivos recientes (`setup_recent_items`). */
    void setupRecentItems();

    /** @brief Quita todos los objetos (`on_file_new` sin preguntar). */
    void clearProject();

    /** @brief Archivo del proyecto abierto o guardado (`project_filename`), vacío si no hay. @return La ruta. */
    const QString& projectFilename() const { return projectFilename_; }

    /** @brief Pide los Gerber con el diálogo de archivos (`on_fileopengerber`). */
    void onFileOpenGerber();

    /** @brief Pide los Excellon con el diálogo de archivos (`on_fileopenexcellon`). */
    void onFileOpenExcellon();

    /** @brief Encuadra todos los objetos (`on_zoom_fit`). */
    void onZoomFit();

    /**
     * @brief Muestra en la pestaña Propiedades el panel del objeto elegido, o el panel vacío si no hay ninguno
     * (`on_list_selection_change` + `build_ui` / `setup_default_properties_tab`).
     * @param obj Objeto, o `nullptr`.
     */
    void showProperties(FlatCAMObj* obj);

    /**
     * @brief Abre una herramienta en la pestaña Herramienta (`AppTool.run` y el `run` de cada herramienta).
     *
     * Si el panel izquierdo está cerrado lo abre; si la misma herramienta ya está a la vista en su pestaña, cierra el panel
     * (como el original con `toggle`). Pone el panel, le da el nombre de la herramienta y cambia el título de la pestaña.
     * @param panel Panel de la herramienta.
     * @param info Nombre y título.
     * @param toggle Si es `true` se comporta como el botón (abre o cierra).
     */
    void runTool(QWidget* panel, const ToolInfo& info, bool toggle = true);

    /**
     * @brief Agrega un objeto creado por una herramienta (`new_object` → `on_object_created`): al árbol, lo dibuja y
     * encuadra.
     * @param obj Objeto.
     * @param plot `plot` de `new_object`: con `false` no se encuadra (los objetos vacíos de Archivo -> Nuevo).
     * @return El objeto agregado.
     */
    FlatCAMObj* addObject(std::unique_ptr<FlatCAMObj> obj, bool plot = true);

    /**
     * @brief Agrega un Gerber o Excellon que crea una herramienta y le pone como texto fuente el exportado, como el
     * original (`source_file = export_gerber/export_excellon(local_use=...)`); sin eso "Guardar", "Ver fuente" y el
     * proyecto quedaban con el texto vacío.
     * @param obj Objeto nuevo.
     * @return El objeto agregado.
     */
    FlatCAMObj* addObjectWithSource(std::unique_ptr<FlatCAMObj> obj);

    /**
     * @brief Lleva el cursor a un punto (`on_jump_to` con `custom_location`): mueve el puntero, opcionalmente centra la
     * vista y actualiza las etiquetas de posición de la barra de estado.
     * @param location Punto en mm.
     * @param fitCenter Si se centra la vista en un cuadrado de 40 mm alrededor del punto.
     */
    void jumpTo(const QPointF& location, bool fitCenter = true);

    /** @brief Opciones de la aplicación: las del proyecto abierto o, si no hay, las preferencias. @return Las opciones. */
    const JsonValue& appOptions() const;
    /**
     * @brief `on_toggle_units`: pasa la aplicación a las unidades elegidas en la pestaña (pregunta antes), convierte
     * todos los objetos y, salvo con @p noPref, escala las preferencias con dimensiones.
     * @param noPref Sin escalar las preferencias (la tecla Q).
     */
    void onToggleUnits(bool noPref = false);
    /**
     * @brief Después de importar o restaurar las preferencias: si cambiaron las unidades, los objetos y las
     * herramientas abiertas pasan a las nuevas (sin escalar las preferencias recién cargadas) y se actualiza el rótulo.
     * Con un editor abierto no se llega acá (importar y restaurar se rechazan). El original solo cambia la opción (no convierte nada).
     * @param oldUnits Las unidades de antes ("MM" o "IN").
     */
    void followLoadedUnits(const QString& oldUnits);
    /** @brief `on_toggle_units_click`: tecla Q y Editar -> Cambiar unidades. */
    void onToggleUnitsClick();
    /**
     * @brief Archivo -> Copia de seguridad -> Importar preferencias (`on_import_preferences`): carga un `.FlatConfig`
     * sobre las opciones (como al arrancar, una de otra versión se descarta) y marca las preferencias como editadas.
     * @param filename Archivo; vacío abre el diálogo.
     */
    void onImportPreferences(QString filename = {});
    /**
     * @brief Archivo -> Copia de seguridad -> Exportar preferencias (`on_export_preferences`): lee la pestaña y guarda las
     * opciones en un `.FlatConfig`.
     * @param filename Archivo; vacío abre el diálogo (en la carpeta de datos, `preferences_<fecha>`).
     * @return Si se guardó.
     */
    bool onExportPreferences(QString filename = {});
    /**
     * @brief "Fresar agujeros" / "Fresar ranuras" del panel de un Excellon (`generate_milling_drills` / `_slots`): una
     * Geometría `<nombre>_mill` o `<nombre>_mill_slot` con el recorrido de la fresa.
     * @param exc El Excellon. @param tools Herramientas elegidas. @param tooldia Diámetro de la fresa.
     * @param slots Ranuras en vez de agujeros. @param outname Nombre del objeto (vacío: el del original).
     * @return El objeto nuevo, o `nullptr` si falla.
     */
    FlatCAMObj* millExcellon(ExcellonObject* exc, const std::vector<int>& tools, double tooldia, bool slots,
                             const QString& outname = {});
    /** @brief `set_screen_units`: el rótulo de unidades de la barra de estado. @param units "MM" o "IN". */
    void setScreenUnits(const QString& units);
    /** @brief En los tests: respuesta al aviso de cambiar las unidades. @param a `true` = Aceptar. */
    void setUnitsAutoAnswer(std::optional<bool> a) { unitsAutoAnswer_ = a; }
    /** @brief Respuesta automática al aviso de unidades. @return La respuesta, o vacío si se pregunta. */
    std::optional<bool> unitsAutoAnswer() const { return unitsAutoAnswer_; }
    /** @brief Las preferencias (`app.defaults` y la pestaña Preferencias). @return El gestor. */
    class Preferences* preferences() const { return prefs_; }
    /** @brief Las opciones de la aplicación (`app.defaults`). @return Las opciones. */
    const JsonValue& defaults() const;

    /** @brief Objetos elegidos en el árbol, en su orden (`collection.get_selected`). @return Los objetos. */
    std::vector<FlatCAMObj*> selectedObjects() const;

    /**
     * @brief Refleja los objetos elegidos alrededor del centro de la caja que los contiene a todos (`on_flipx` con
     * `Axis::Y`: invierte las X; `on_flipy` con `Axis::X`: invierte las Y).
     * @param axis Eje del reflejo.
     * @return `true` si había objetos y se reflejaron.
     */
    bool flip(Axis axis);

    /** @brief Objeto elegido en el árbol (`collection.get_active`). @return El objeto, o `nullptr`. */
    FlatCAMObj* activeObject() const;

    /**
     * @brief Guarda el G-code de un CNC Job (`on_exportgcode_button_click` → `export_gcode_handler`).
     * @param job Objeto.
     * @param filename Archivo; si está vacío se pregunta con el diálogo de guardar.
     * @return `true` si se guardó.
     */
    bool exportGcode(class CNCJobObject* job, QString filename = QString());
    /**
     * @brief `on_review_code_click` del CNC Job: el G-code (con sus fragmentos) en una pestaña "Revisión de código" de
     * solo lectura, sin guardar, abrir ni reemplazar.
     * @param job Objeto.
     * @return La pestaña.
     */
    class AppTextEditor* reviewGcode(class CNCJobObject* job);

    /**
     * @brief Abre la pestaña "Simulador" con un CNC Job (agregado del port, `AGENTS.md` 15.4); si ya está abierta, la
     * muestra y cambia de trabajo.
     * @param job Objeto.
     * @return La pestaña.
     */
    class SimulatorTab* openSimulator(class CNCJobObject* job);
    /** @brief Cierra la pestaña "Simulador" si está abierta. */
    void closeSimulator();
    /** @brief La pestaña "Simulador" si está abierta. @return La pestaña o nula. */
    class SimulatorTab* simulatorTab() const;

    /**
     * @brief La biblioteca de herramientas personalizadas (`AGENTS.md` 15.5). Se lee de `custom_tools.json` en la carpeta de
     * datos la primera vez que se pide.
     * @return La biblioteca.
     */
    ToolLibrary& customTools();
    /** @brief Escribe la biblioteca en `custom_tools.json` de la carpeta de datos. @return `true` si se escribió. */
    bool saveCustomTools();
    /**
     * @brief Agrega una herramienta personalizada a la base de herramientas (abre su pestaña si hace falta).
     * @param id Identificador en la biblioteca.
     * @param target Índice del objetivo de la base (0 General, 1 Fresado, 2 Perforación, 3 Aislamiento, 4 Pintura, 5 NCC, 6 Corte).
     * @return `true` si se agregó.
     */
    bool addCustomToolToDatabase(const std::string& id, int target);
    /** @brief Abre (o muestra) la pestaña "Herramientas personalizadas". @return La pestaña. */
    class CustomToolsTab* openCustomTools();
    /** @brief La pestaña "Herramientas personalizadas" si está abierta. @return La pestaña o nula. */
    class CustomToolsTab* customToolsTab() const;

    /**
     * @brief Abre la pestaña "Base de datos de herramientas" (`on_tools_database`); si ya está abierta no hace nada.
     * @param onToolRequest Qué hacer con la herramienta que se transfiere (la herramienta que la abrió); vacío: la
     *        Geometría activa (`on_geometry_tool_add_from_db_executed`).
     * @param fromTool La pidió una herramienta o el botón "Agregar desde la base" de la Geometría (`ok_to_add = True`):
     *        un doble clic en una fila transfiere la herramienta. Desde el menú o con Ctrl+D, no.
     * @return La pestaña, o `nullptr` si no se pudo leer la base.
     */
    class ToolsDBTab* openToolsDatabase(std::function<void(const JsonValue&)> onToolRequest = {}, bool fromTool = false);
    /** @brief Cierra la pestaña de la base, si está abierta. */
    void closeToolsDatabase();

    /**
     * @brief Genera el CNC Job de una Geometría (`on_generatecnc_button_click` → `mtool_gen_cncjob`) y lo agrega.
     * @param geo Geometría.
     * @param toolIds Herramientas elegidas.
     * @param polish Panel de la Geometría si hay que agregar el pulido ("Agregar acabado"), o nulo.
     * @return El objeto creado, o `nullptr` si falló (el motivo queda en la barra de estado).
     */
    FlatCAMObj* generateCncJob(class GeometryObject* geo, const std::vector<int>& toolIds,
                               class GeometryObjectUI* polish = nullptr);

    NccTool* nccTool;            ///< Panel de NCC.
    PaintTool* paintTool;        ///< Panel de pintura.
    DrillingTool* drillingTool;  ///< Panel de perforación.
    CutOutTool* cutoutTool;      ///< Panel de corte.
    DblSidedTool* dblsidedTool;  ///< Panel de PCB a 2 caras.
    PanelizeTool* panelizeTool;  ///< Panel de Panelizar.
    InvertTool* invertTool;      ///< Panel de Invertir Gerber.
    CalculatorsTool* calculatorsTool;  ///< Panel de Calculadoras.
    CornersTool* cornersTool;          ///< Panel de Marcas de esquina.
    ExtractDrillsTool* extractDrillsTool;  ///< Panel de Extraer taladros.
    PunchTool* punchTool;                  ///< Panel de Perforar Gerber.
    SubTool* subTool;                      ///< Panel de Restar.
    OptimalTool* optimalTool;              ///< Panel de Óptimo.
    EtchTool* etchTool;                    ///< Panel de Compensación de grabado.
    AlignTool* alignTool;                  ///< Panel de Alinear objetos.
    FiducialsTool* fiducialsTool;          ///< Panel de Fiduciales.
    ThievingTool* thievingTool;            ///< Panel de Robo de cobre.
    RulesTool* rulesTool;                  ///< Panel de Verificación de reglas.
    SolderPasteTool* solderPasteTool;      ///< Panel de Pasta de soldar.
    PcbWizardTool* pcbWizardTool;          ///< Panel del Asistente de PCB.
    CalibrationTool* calibrationTool;      ///< Panel de Calibración.
    FilmTool* filmTool;                    ///< Panel de Film.
    ImageTool* imageTool;                  ///< Panel de Importar imagen.
    QRCodeTool* qrcodeTool;                ///< Panel del código QR.
    class TransformTool* transformTool;  ///< Panel de Transformaciones.
    class DistanceTool* distanceTool;  ///< Herramienta Distancia.
    class DistanceMinTool* distanceMinTool;  ///< Herramienta Distancia mínima.
    class MoveTool* moveTool;  ///< Herramienta Mover (sin panel).
    class PropertiesTool* propertiesTool;  ///< Herramienta Propiedades.
    IsolationTool* isolationTool;  ///< Panel de aislamiento.

    /** @brief Selección interactiva de zonas y polígonos en el canvas. @return El selector. */
    class CanvasPicker* picker() const { return picker_; }
    /** @brief Áreas de exclusión de la aplicación (`app.exc_areas`). @return El almacén. */
    class ExclusionAreasManager* excAreas() const { return excAreas_; }

    /** @brief Posición del último clic izquierdo en el canvas (`app.pos`). @return La posición en mm. */
    QPointF lastClickPosition() const { return lastClick_; }

    /**
     * @brief Un objeto cambió su geometría (`object_changed` + `plot`): se vuelve a dibujar y, si está a la vista, se
     * recargan sus Propiedades.
     * @param obj Objeto.
     */
    void objectChanged(FlatCAMObj* obj);

    /** @name Selección con el mouse en el canvas (AppCanvasSelection.cpp; públicos para los tests) */
    ///@{
    /**
     * @brief `on_mouse_click_over_plot`: guarda la posición del clic (`app.pos`). @param world Posición (ajustada a la
     * grilla). @param button Botón.
     */
    void onCanvasPress(const QPointF& world, Qt::MouseButton button);
    /**
     * @brief `on_mouse_move_over_plot`: con el botón izquierdo apretado dibuja el rectángulo de selección (azul de
     * izquierda a derecha, que elige lo que queda adentro; verde de derecha a izquierda, que elige lo que toca).
     * @param world Posición. @param leftDragging Si se mueve con el botón izquierdo apretado (`event.is_dragging`).
     */
    void onCanvasMove(const QPointF& world, bool leftDragging);
    /**
     * @brief `on_mouse_click_release_over_plot`: Shift copia las coordenadas del clic; un doble clic abre Propiedades;
     * un rectángulo elige por área; un clic elige el objeto que está debajo (Ctrl: suma a la selección).
     * @param world Posición. @param button Botón. @param modifiers Teclas apretadas.
     * @param dragged Si el botón derecho arrastró (desplazar la vista): entonces no se abre el menú del canvas.
     */
    void onCanvasRelease(const QPointF& world, Qt::MouseButton button, Qt::KeyboardModifiers modifiers,
                         bool dragged = false);
    /** @brief `on_mouse_double_click_over_plot`. @param button Botón. */
    void onCanvasDoubleClick(Qt::MouseButton button);
    /** @brief `delete_selection_shape`: borra los recuadros de selección. */
    void deleteSelectionShape();
    /** @brief `draw_selection_shape`: el recuadro alrededor de un objeto. @param obj Objeto. */
    void drawSelectionShape(FlatCAMObj* obj);
    /** @brief Capa auxiliar de los recuadros de selección (la `sel_shapes` de `ToolMove`). */
    static constexpr int kSelectionLayerId = -4;
    ///@}

    /** @name Opciones generales de Preferencias (AppGeneralOptions.cpp) */
    ///@{
    /** @brief Conecta las opciones global_toggle_tooltips, global_autosave*, global_allow_edit_in_project_tab y
     *  global_systray_icon, y las aplica. */
    void setupGeneralOptions();
    /** @brief Aplica de nuevo las opciones generales (al guardar las preferencias): el autoguardado, la edición de
     *  nombres en el árbol y el ícono de la bandeja. */
    void applyGeneralOptions();
    /** @brief `save_project_auto`: guarda el proyecto si hay cambios, se guardó alguna vez y nada lo bloquea. */
    void saveProjectAuto();
    /** @brief Efecto de pasar el mouse (`global_hover`): recuadro sobre el objeto no elegido bajo el cursor.
     *  @param world Posición en el canvas. */
    void updateHover(const QPointF& world);
    /** @brief `on_collection_updated`: rehace el menú Objetos (un ítem tildable por objeto, por grupos, y
     *  Seleccionar todo / Deseleccionar todo). */
    void rebuildObjectsMenu();
    /** @brief `on_row_selected`: tilda en el menú Objetos los objetos elegidos. */
    void syncObjectsMenuChecks();
    /** @brief `on_objects_selection`: elegir o deseleccionar todos los objetos. @param on `true` elige todos. */
    void onObjectsSelection(bool on);
    /** @brief Capa auxiliar del recuadro de hover (`hover_shapes`). */
    static constexpr int kHoverLayerId = -10;
    ///@}

    /** @name Menús Archivo, Editar y Ver y el menú del canvas (AppEditMenu.cpp) */
    ///@{
    /** @brief Archivo -> Nuevo proyecto (`on_file_new_click`): si hay objetos pregunta si guardar. */
    void onFileNewClick();
    /**
     * @brief Vuelve al estado inicial (`on_file_new`): sin objetos, sin proyecto, solo el área de dibujo.
     * @param cli Desde la consola Tcl (`cli=True`): no cierra las pestañas del área de dibujo.
     */
    void onFileNew(bool cli = false);
    /** @brief Muestra los objetos (`enable_plots`). @param objs Objetos. */
    void enablePlots(const std::vector<FlatCAMObj*>& objs);
    /** @brief Oculta los objetos (`disable_plots`). @param objs Objetos. */
    void disablePlots(const std::vector<FlatCAMObj*>& objs);
    /** @brief Invierte la visibilidad de los elegidos (`toggle_plots`). */
    void togglePlots();
    /** @brief Objetos que no están elegidos (`get_non_selected`). @return Los objetos. */
    std::vector<FlatCAMObj*> nonSelectedObjects() const;
    /** @brief Vuelve a dibujar todo y encuadra (`plot_all`). */
    void plotAll();
    /** @brief Borra los dibujos de todos los objetos (`clear_plots`); siguen en el Proyecto. */
    void clearPlots();
    /** @brief Muestra u oculta el contorno de la hoja (`on_workspace_toggle`, A4 vertical de fábrica). */
    void onWorkspaceToggle();
    /** @brief El cursor según las preferencias (`on_cursor_type`, `cursor_color_3D`). */
    void applyCursorPreferences();
    /** @brief Cursor grande o chico (`on_cursor_type`), sin tocar las preferencias. @param big `true` para la cruz grande. */
    void setCursorBig(bool big) { cursorBig_ = big; applyCursorPreferences(); }
    /** @brief Si el cursor es la cruz grande. @return `true` si sí. */
    bool cursorBig() const { return cursorBig_; }
    /** @brief `on_workspace`: dibuja o borra la hoja según la casilla de Preferencias y lee la pestaña. */
    void onWorkspace();
    /** @brief `on_workspace_modified`: cambió el tamaño o la orientación de la hoja. */
    void onWorkspaceModified();
    /** @brief `draw_workspace`: dibuja la hoja `global_workspaceT` con su orientación. */
    void drawWorkspace();
    /** @brief `delete_workspace`. */
    void deleteWorkspace();
    /**
     * @brief Tamaño de una hoja (`pagesize_dict`).
     * @param name "A4", "LETTER"... @return Ancho y alto en mm, o vacío si no está.
     */
    static std::optional<std::pair<double, double>> pageSize(const QString& name);
    /** @brief Elige todos los objetos con su recuadro (`on_selectall`). */
    void onSelectAll();
    /** @brief Lleva los elegidos al origen (`on_move2origin`): la esquina inferior izquierda de su caja va a (0, 0). */
    void onMove2Origin();
    /** @brief Espera un clic y lo convierte en el origen (`on_set_origin`): mueve todos los objetos. */
    void onSetOrigin();
    /**
     * @brief Mueve todos los objetos para que el punto pase a ser el origen (`on_set_zero_click`).
     * @param p Punto.
     * @param replot Si redibuja todo y encuadra (`noplot = False`; el comando `set_origin` no redibuja).
     */
    void setOriginAt(const QPointF& p, bool replot = true);
    /**
     * @brief Los avisos que dan los métodos de transformación de cada objeto en el original: `GeometryObject.scale` /
     * `offset` ("Done."), `camlib.Geometry.mirror` / `rotate` / `skew` ("Object was mirrored/rotated/skewed...") y
     * todos los del Gerber ("Done."); los del Excellon no avisan.
     * @param o Objeto. @param op `scale`, `offset`, `mirror`, `rotate` o `skew`.
     */
    void informTransformed(const FlatCAMObj* o, const QString& op);
    /** @brief Editar -> Saltar a (`on_jump_to`): pide la posición con `DialogBoxRadio`. */
    void onJumpTo();
    /** @brief Editar -> Ubicar (`on_locate`): una esquina o el centro del objeto activo. */
    void onLocate();
    /** @brief Editar -> Unir Geo/Gerber/Exc -> Geo (`on_edit_join`). @param given Los objetos (vacío: los elegidos; desde Tcl, sin dibujar). @param outname Nombre (vacío: el del original). @return La Geometría nueva, o nulo si falló. */
    FlatCAMObj* joinGeometry(const std::vector<FlatCAMObj*>* given = nullptr, const QString& outname = {});
    /** @brief Editar -> Unir Exc -> Exc (`on_edit_join_exc`). @param given Los objetos (vacío: los elegidos). @param outname Nombre. @return El Excellon nuevo, o nulo si falló. */
    FlatCAMObj* joinExcellon(const std::vector<FlatCAMObj*>* given = nullptr, const QString& outname = {});
    /** @brief Editar -> Unir Gerber -> Gerber (`on_edit_join_grb`). @param given Los objetos (vacío: los elegidos). @param outname Nombre. @return El Gerber nuevo, o nulo si falló. */
    FlatCAMObj* joinGerber(const std::vector<FlatCAMObj*>* given = nullptr, const QString& outname = {});
    /** @brief Editar -> Convertir -> a Geometría (`convert_any2geo`), un `<nombre>_conv` por objeto. @return Los nuevos. */
    std::vector<FlatCAMObj*> convertToGeometry();
    /** @brief Editar -> Convertir -> a Gerber (`convert_any2gerber`): Geometría o Excellon. @return Los nuevos. */
    std::vector<FlatCAMObj*> convertToGerber();
    /** @brief Editar -> Convertir -> a Excellon (`convert_any2excellon`): Gerber o Geometría. @return Los nuevos. */
    std::vector<FlatCAMObj*> convertToExcellon();
    /**
     * @brief Opciones -> Girar la selección (`on_rotate`): alrededor del centro de la caja de los elegidos.
     * @param preset Ángulo (sin él, se pide con `FCInputDoubleSpinner`).
     */
    void onRotateSelection(std::optional<double> preset = std::nullopt);
    /**
     * @brief Opciones -> Inclinar en X / Y (`on_skewx`, `on_skewy`): desde la esquina inferior izquierda de los elegidos.
     * @param axis `'X'` o `'Y'`. @param preset Ángulo (sin él, se pide con `FCInputDoubleSpinner`).
     */
    void onSkewSelection(char axis, std::optional<double> preset = std::nullopt);
    /** @brief El diálogo Acerca de (`on_about`), sin mostrar. @return El diálogo. */
    std::unique_ptr<class QDialog> aboutDialog();
    /** @brief La pestaña con la lista de atajos (`ShortcutsTab`). @return La pestaña. */
    QWidget* shortcutsTab();
    /** @brief Ayuda -> Lista de atajos (`on_shortcut_list`, F3): agrega la pestaña al área de dibujo. */
    void onShortcutList();
    /** @brief F1 (0): abre el manual del usuario en la página de lo que está a la vista. @param which Cuál. */
    void openHelpLink(int which);
    /**
     * @brief Abre el manual del usuario (Qt Help). Si el programa se armó sin Qt Help abre la página del proyecto.
     * @param pageId Página (`tool_ncc`, `index`...); vacía: la que corresponde a lo que está a la vista (@ref currentHelpPage).
     */
    void openUserManual(const QString& pageId = QString());
    /** @brief La página del manual de lo que el usuario tiene a la vista (editor, herramienta, objeto, Preferencias). @return El identificador de la página. */
    QString currentHelpPage() const;
    /** @brief Arma la función que da, para el manual, el estado de los controles de los paneles y de Preferencias. @return La función. */
    std::function<std::optional<HelpValue>(const QString&, QChar, const QString&)> helpResolver();
    /** @brief El panel de una página del manual (`tool_ncc`...: la herramienta; `obj_*`: el objeto activo de ese tipo). @param id La página. @return El panel o nulo. */
    QWidget* helpPanel(const QString& id);
    /** @brief La ventana del manual, si se abrió (para probar). @return Puntero nulo si no está abierta. */
    class ManualWindow* manualWindow() const;
    /** @brief Los marcadores (`global_bookmarks`), en el orden del diccionario. @return Clave y marcador. */
    std::vector<std::pair<QString, std::pair<QString, QString>>> bookmarks() const;
    /** @brief Cambia `global_bookmarks`. @param dict Los marcadores. */
    void setBookmarks(const std::vector<std::pair<QString, std::pair<QString, QString>>>& dict);
    /**
     * @brief `install_bookmarks`: los marcadores en Ayuda -> Marcadores (los primeros `global_bookmarks_limit`).
     * @param dict Los marcadores nuevos (vacío: se agregan FlatCAM y el sitio de respaldo a los que hay).
     */
    void installBookmarks(std::optional<std::vector<std::pair<QString, std::pair<QString, QString>>>> dict = std::nullopt);
    /** @brief `on_bookmarks_manager`: la pestaña "Administrador de marcadores" (una sola). @return La pestaña o nulo. */
    class BookmarkManager* onBookmarksManager();
    /** @brief `on_backup_site`: el aviso del sitio de respaldo. */
    void onBackupSite();
    /** @brief Abre un enlace en el navegador (`webbrowser.open`), o con @ref urlOpener si está puesto. @param url Enlace. */
    void openUrl(const QString& url);
    /** @brief Reemplaza al navegador al abrir enlaces (para las pruebas). */
    std::function<void(const QString&)> urlOpener;

    /** @brief Elige o deja de elegir un objeto en el árbol del Proyecto. @param obj Objeto. @param active Elegido. */
    void setActive(FlatCAMObj* obj, bool active);
    /** @brief La consola Tcl (`app.shell`). @return La consola. */
    class FCShell* shell() const { return shell_; }
    /**
     * @brief `shell_message`: un mensaje en la consola (con el estilo de su nivel) y, con @p show, la muestra.
     * @param msg Mensaje. @param show Mostrar la consola. @param style `out`, `err`, `warning`, `success` o `selected`.
     * @param newLine Con un fin de línea.
     */
    void shellMessage(const QString& msg, bool show = false, const QString& style = "out", bool newLine = true);
    /** @brief `toggle_shell_ui`: muestra u oculta la consola Tcl. */
    void toggleShell();
    /**
     * @brief `save_to_file`: guarda un texto en HTML o texto plano (Guardar registro de la consola).
     * @param html El HTML. @param text El texto. @param filename Archivo (vacío: se pregunta).
     */
    void saveToFile(const QString& html, const QString& text, QString filename = {});
    /**
     * @brief `final_save`: antes de salir, si hay cambios sin guardar pregunta si se guarda el proyecto.
     * @return `true` si se puede salir (se guardó, se eligió "No" o no había cambios); `false` con "Cancelar".
     */
    bool finalSave();
    /** @brief Si hay cambios sin guardar (`should_we_save`). @return El estado. */
    bool shouldWeSave() const { return shouldWeSave_; }
    /** @brief Olvida los cambios sin guardar: al cerrar no se pregunta (el modo `--screenshot` de las pruebas). */
    void discardChanges() { shouldWeSave_ = false; }
    /** @brief Marca que hay cambios sin guardar (`should_we_save = True`). */
    void markChanged() { shouldWeSave_ = true; }
    /**
     * @brief Texto exportado de un Gerber o Excellon (`export_gerber` / `export_excellon` con los formatos
     * `gerber_exp_*` / `excellon_exp_*`). @param obj Objeto. @return El texto, o vacío.
     */
    QString exportedText(FlatCAMObj* obj) const;
    /** @brief Regenera el texto fuente de un Gerber o Excellon movido, como el original (`local_use`). @param obj Objeto. */
    void refreshSourceFile(FlatCAMObj* obj);
    /** @brief La última carpeta usada para guardar (`get_last_save_folder`). @return La carpeta. */
    QString lastFolder() const;
    /** @brief Cambia la última carpeta usada (`global_last_folder`). @param folder Carpeta. */
    void setLastFolder(const QString& folder) { lastFolder_ = folder; }
    /** @brief Exporta un Gerber o Excellon a un archivo. @param obj Objeto. @param filename Archivo. @return Si se escribió. */
    bool exportObject(FlatCAMObj* obj, const QString& filename);
    /** @brief Archivo -> Exportar -> Gerber / Excellon (`on_file_exportgerber`, `on_file_exportexcellon`). @param kind Tipo. */
    void onFileExport(ObjectKind kind);
    /** @brief Exporta un objeto a SVG (`export_svg`). @param obj Objeto. @param filename Archivo. @return Si se escribió. */
    bool exportSvgFile(FlatCAMObj* obj, const QString& filename);
    /** @brief El SVG de un CNC Job (`CNCjob.export_svg` + `App.export_svg`). @param job El trabajo.
     *  @return El texto, o vacío si el original falla (un taladrado: los agujeros son polígonos). */
    std::string cncSvgText(const CNCJobObject* job) const;
    /** @brief Archivo -> Exportar -> SVG (`on_file_exportsvg`). */
    void onFileExportSvg();
    /** @brief Exporta una Geometría a DXF (`export_dxf`). @param geo Geometría. @param filename Archivo. @return Si se escribió. */
    bool exportDxfFile(class GeometryObject* geo, const QString& filename);
    /** @brief Archivo -> Exportar -> DXF (`on_file_exportdxf`); también "Guardar" de una Geometría. */
    void onFileExportDxf();
    /** @brief Guarda lo que muestra el canvas en un PNG, sin transparencia. @param filename Archivo. @return Si se escribió. */
    bool exportPngFile(const QString& filename);
    /** @brief Archivo -> Exportar -> PNG (`on_file_exportpng`). */
    void onFileExportPng();
    /**
     * @brief Importa un SVG (`import_svg`) como Geometría o como Gerber. @param filename Archivo.
     * @param asGerber Como Gerber. @param outname Nombre del objeto; vacío: el del archivo.
     * @return El objeto, o nulo si falló.
     */
    FlatCAMObj* importSvg(const QString& filename, bool asGerber, const QString& outname = QString());
    /**
     * @brief `ToolPDF.open_pdf` + el armado de las capas: los streams FlateDecode descomprimidos, `parse_pdf` y un
     * Gerber por capa de color (`<archivo>_<n>`) más un Excellon con los rellenos blancos (`<archivo>_0`).
     * @param filename Archivo. @return Los objetos creados (vacío si falla).
     */
    std::vector<FlatCAMObj*> openPdf(const QString& filename);
    /** @brief `on_open_pdf_click`: el diálogo y `openPdf` de cada archivo. */
    void onFileOpenPdf();
    /**
     * @brief `save_pdf` (Archivo -> Imprimir, Ctrl+P): los objetos elegidos en un PDF con la hoja del área de trabajo.
     * @param filename Archivo. @param objs Los objetos. @param svgOut Si no es nulo, recibe el SVG intermedio.
     * @return Si se escribió (un CNC Job hace fallar al original y no se escribe nada).
     */
    bool printPdf(const QString& filename, const std::vector<FlatCAMObj*>& objs, std::string* svgOut = nullptr);
    /** @brief `on_file_save_objects_pdf`: el diálogo y `printPdf` de lo elegido. */
    void onFilePrintPdf();
    /** @brief Archivo -> Importar -> SVG (`on_file_importsvg`). @param asGerber Como Gerber. */
    void onFileImportSvg(bool asGerber);
    /**
     * @brief Importa un DXF (`import_dxf`) como Geometría o como Gerber. @param filename Archivo.
     * @param asGerber Como Gerber. @param outname Nombre del objeto; vacío: el del archivo.
     * @return El objeto, o nulo si falló.
     */
    FlatCAMObj* importDxf(const QString& filename, bool asGerber, const QString& outname = QString());
    /** @brief Archivo -> Importar -> DXF (`on_file_importdxf`). @param asGerber Como Gerber. */
    void onFileImportDxf(bool asGerber);
    /** @brief Abre un HPGL2 como Geometría (`open_hpgl2`). @param filename Archivo. @return El objeto, o nulo. */
    FlatCAMObj* openHpgl2(const QString& filename);
    /** @brief Archivo -> Importar -> HPGL2 (`on_fileopenhpgl2`). */
    void onFileOpenHpgl2();
    /**
     * @brief Las palabras del autocompletado (`myKeywords`): los comandos Tcl de FlatCAM, `util_autocomplete_keywords`,
     * las palabras de Tcl y los nombres de los objetos. @return Las palabras.
     */
    QStringList keywords() const;
    /** @brief `on_filenewscript`: un Script `new_script` con el texto de bienvenida. @param silent Sin aviso. @return El objeto. */
    FlatCAMObj* onFileNewScript(bool silent = false);
    /** @brief `on_fileopenscript`: el diálogo (o el archivo dado) y `openScript`. @param name Archivo (vacío: el diálogo). */
    void onFileOpenScript(const QString& name = {});
    /** @brief `on_fileopenscript_example`: lo mismo, con el diálogo en la carpeta de ejemplos. */
    void onFileOpenScriptExample();
    /**
     * @brief `open_script`: un Script con el texto del archivo (si falla, lo busca en `global_tcl_path`).
     * @param filename Archivo. @param outname Nombre (vacío: el del archivo). @return El objeto, o nulo.
     */
    FlatCAMObj* openScript(const QString& filename, const QString& outname = {});
    /** @brief `on_filerunscript`: lee un script y lo ejecuta en la consola Tcl. @param name Archivo (vacío: el diálogo). */
    void onFileRunScript(const QString& name = {});
    /** @brief `handle_run_code` del Script: ejecuta el texto en la consola Tcl. @param code El texto. */
    void runScriptCode(const QString& code);
    /** @brief `new_document_object`: un Documento vacío `new_document`. @return El objeto. */
    FlatCAMObj* newDocumentObject();
    /** @brief `new_geometry_object`: Geometría vacía `new_geo` con una herramienta (Archivo -> Nuevo, tecla N). @return El objeto. */
    FlatCAMObj* newGeometryObject();
    /** @brief `new_gerber_object`: Gerber vacío `new_grb` (Archivo -> Nuevo, tecla B). @return El objeto. */
    FlatCAMObj* newGerberObject();
    /** @brief `new_excellon_object`: Excellon vacío `new_exc` (Archivo -> Nuevo, tecla L). @return El objeto. */
    FlatCAMObj* newExcellonObject();
    /**
     * @brief `save_source_file`: el texto guardado de un objeto, con la cabecera `G04` del original.
     * @param obj El objeto. @param filename Archivo. @return Si se escribió (falla con el texto vacío).
     */
    bool saveSourceFile(FlatCAMObj* obj, const QString& filename);
    /** @brief `on_file_savescript` ("Guardar" de un Script). @param filename Archivo (vacío: el diálogo). */
    void onFileSaveScript(const QString& filename = {});
    /** @brief `on_file_savedocument` ("Guardar" de un Documento). @param filename Archivo (vacío: el diálogo). */
    void onFileSaveDocument(const QString& filename = {});
    /**
     * @brief `open_config_file`: abre un `.FlatConfig` en el "Editor de código" (lo cierra y lo vuelve a abrir).
     * @param filename Archivo.
     */
    void openConfigFile(const QString& filename);
    /** @brief `on_toggle_code_editor` (Ver -> Editor de código, Shift+E): abre o cierra la pestaña "Editor de código". */
    void onToggleCodeEditor();
    /** @brief La pestaña "Editor de código" si está abierta. @return El editor, o nulo. */
    class AppTextEditor* codeEditorTab() const;
    /** @brief `goto_text_line` (Ctrl+G en un editor): pide la línea y lleva el cursor ahí. @param line Línea (vacío: el diálogo). */
    void gotoTextLine(std::optional<int> line = std::nullopt);
    /** @brief Arma y abre el menú del canvas (`popMenu`) donde está el cursor. */
    void popupCanvasMenu();
    /** @brief El menú del canvas (`popMenu`). @return El menú. */
    class QMenu* canvasMenu() const { return popMenu_; }
    ///@}

    /**
     * @brief Tecla T sin modificador (`on_tool_add_keypress`, y en `keyPressEvent` la base de herramientas): agrega una
     * herramienta, pidiendo el diámetro, en la tabla de lo que está a la vista: la Geometría de Propiedades (solo en el
     * nivel Avanzado), NCC, Paint, Pasta de soldar, Isolation o la pestaña de la base de herramientas.
     */
    void onToolAddKeypress();
    /**
     * @brief Tecla Supr sin modificador (`on_delete_keypress`): borra las herramientas elegidas de la tabla que está a
     * la vista (la base de herramientas, la Geometría de Propiedades, NCC, Paint, Pasta de soldar o Isolation) y, en
     * la pestaña Proyecto, los objetos elegidos.
     */
    void onDeleteKeypress();

protected:
    /** @brief Atajos de teclado de la ventana y arrastrar y soltar archivos. @param obj Objeto. @param ev Evento. @return Si se consumió. */
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    void connectSignals();
    void setupProjectMenu();
    bool handleKey(int key, Qt::KeyboardModifiers modifiers);
    /** @brief Conecta la escala, el desplazamiento y "Transformaciones" de un panel de Propiedades a su objeto. */
    template <typename Panel>
    void connectTransformations(Panel* p, FlatCAMObj* obj);
    /** @brief Conecta los botones del editor, de propiedades y de herramientas de un panel de Propiedades. */
    void connectPanelButtons(QWidget* panel, FlatCAMObj* obj);

    std::unique_ptr<MainGUI> ui_;
    QWidget* defaultProperties_{nullptr};  ///< Panel de Propiedades sin objeto (`setup_default_properties_tab`).
    ObjectCollection* collection_;
    QString lastFolder_;
    QPointer<class BookmarkManager> bookTab_;  ///< `book_dialog_tab`.
    class FCShell* shell_{nullptr};  ///< `shell` (dentro de `shell_dock`).
    void info(const QString& msg);
    QPointer<class AppTextEditor> codeEditor_;  ///< La pestaña "Editor de código" (`text_editor_tab`).
    QString projectFilename_;
    QString dataPath_;
    class CanvasPicker* picker_{nullptr};
    /** @brief `scale_defaults`: escala las opciones con dimensiones. @param factor 25,4 o 1/25,4. */
    void scaleDefaults(double factor);
    /** @brief `float(v)` de Python, o @p def. @param v Valor. @param def Si no es un número. @return El número. */
    static double toFloatOr(const JsonValue& v, double def = 0.0);
    bool toggleUnitsIgnore_{false};          ///< `toggle_units_ignore`.
    /** @brief Las herramientas abiertas pasan a las unidades nuevas (scaleUnits o setToolUi). @param factor Factor. */
    void scaleOpenToolUnits(double factor);
    bool unitsRadioMuted_{false};            ///< El radio de unidades desconectado (on_toggle_units_click).
    /** @brief Crea las preferencias y conecta la pestaña, el menú y el rótulo de la barra de estado. */
    void setupPreferences();
    /// Ver -> Tema de la interfaz: Moderno / Clásico / FlatCAM -> Claro / Oscuro -> Color / Escala de grises / Monocromático.
    void setupThemeMenu();
    class Preferences* prefs_{nullptr};  ///< Preferencias.
    ToolLibrary customTools_;            ///< Herramientas personalizadas.
    bool customToolsLoaded_{false};      ///< Si ya se leyó `custom_tools.json`.
    QPointer<class ManualWindow> manual_;  ///< La ventana del manual del usuario.
    std::optional<bool> unitsAutoAnswer_;   ///< Respuesta automática al aviso de unidades (tests).
    class ExclusionAreasManager* excAreas_{nullptr};  ///< Áreas de exclusión.  ///< Carpeta de datos elegida (vacía: la de la aplicación).
    class QMenu* menuProject_{nullptr};  ///< `menuproject`: menú contextual de la pestaña Proyecto.
    JsonValue projectOptions_;  ///< Opciones del proyecto abierto (`options`), para volver a guardarlas.
    QPointF lastClick_{0.0, 0.0};
    void selectObjects(bool multisel);
    void setupCanvasMenu();
    void setupHelpMenu();
    void setupBookmarks();
    bool shouldWeSave_{false};  ///< `should_we_save`: hay cambios sin guardar.
    QString callSource_{"app"};          ///< `call_source`.
    QPointer<FlatCAMObj> editedObject_;  ///< El objeto que está en el editor (el original usa el activo al salir).
    QColor oldTabTextColor_;             ///< `old_tab_text_color`.
    bool oldStateOfToolsToolbar_{false}; ///< `old_state_of_tools_toolbar`.
    bool pendingDelete_{false};
    QWidget* shortcutsTab_{nullptr};
    void populateGridMenu();
    class QMenu* popMenu_{nullptr};      ///< `popMenu`: menú contextual del canvas.
    /// Las partes del menú del canvas que cambian dentro de los editores.
    struct CanvasMenu {
        class QAction* disable{nullptr};
        class QAction* newMenu{nullptr};
        class QAction* edit{nullptr};
        class QAction* save{nullptr};
        class QAction* properties{nullptr};
        class QMenu* geo{nullptr};
        class QMenu* grb{nullptr};
        class QMenu* exc{nullptr};
        std::map<QString, class QAction*> grbActions;
        std::map<QString, class QAction*> excActions;
    };
    CanvasMenu canvasMenu_;
    class QMenu* gridMenu_{nullptr};     ///< `cmenu_gridmenu`.
    QStringList gridContextMenu_{"0.1", "0.2", "0.5", "1", "2.54"};  ///< `global_grid_context_menu['mm']`.
    QPointF mouse_{0, 0};                ///< `self.mouse`: la última posición del mouse sobre el canvas.
    QString jumpRef_{"abs"};             ///< `global_jump_ref`.
    QString locatePt_{"bl"};             ///< `global_locate_pt`.
    bool cursorBig_{false};              ///< El cursor grande (on_cursor_type).
    bool cursorColorEnabled_{true};      ///< Si el cursor usa global_cursor_color (`cursor_color_3D`).
    bool workspaceCbMuted_{false};       ///< La casilla del área de trabajo sin su aviso (on_workspace_toggle).
    QMetaObject::Connection setOriginConnection_;
    void selectionAreaHandler(const QPointF& start, const QPointF& end, bool enclosure);
    void selectedMessage(FlatCAMObj* obj);
    void redrawSelectionShapes();
    QTimer* autosaveTimer_{nullptr};      ///< `autosave_timer`.
    QSystemTrayIcon* trayIcon_{nullptr};  ///< `trayIcon` (global_systray_icon).
    QPointer<FlatCAMObj> hoverObj_;       ///< Objeto con el recuadro de hover.
    bool blockAutosave_{false};           ///< `block_autosave`.
    std::vector<PlotGroup> selShapes_;                ///< Recuadros de selección (y el rectángulo que se arrastra).
    std::optional<PlotGroup> movingSelection_;        ///< Rectángulo que se está arrastrando.
    std::optional<bool> selectionType_;               ///< `selection_type`: `true` encierra, `false` toca.
    bool doubleClick_{false};                         ///< `doubleclick`.
    bool clickNoProject_{false};                      ///< `click_noproject`.
    QStringList objectsUnderClick_;                   ///< `objects_under_the_click_list`.
    std::set<FlatCAMObj*> shapeDrawn_;                ///< Objetos con `selection_shape_drawn`.
    QString lastGerberFilter_;
    QString lastGcodeFilter_;
    QString lastExcellonFilter_;
};

}  // namespace flatcam::gui
