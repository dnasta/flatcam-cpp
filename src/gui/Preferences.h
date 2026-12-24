/**
 * @file Preferences.h
 * @brief Preferencias de la aplicación: port de `FlatCAMDefaults` (`defaults.py`) y de `PreferencesUIManager`
 * (`appGUI/preferences/PreferencesUIManager.py`), con la pestaña Preferencias generada desde la interfaz original.
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/defaults.py` (`FlatCAMDefaults`, `LoudDict`: opciones de fábrica, `load`, `save`,
 * `propagate_defaults`), `appGUI/preferences/PreferencesUIManager.py` (`defaults_read_form`, `defaults_write_form`,
 * `on_save_button`, `on_apply_button`, `on_close_button`, `__init_color_pickers`, `show_preferences_gui`) y los grupos de
 * `appGUI/preferences/` (485 campos). Las unidades se cambian en `AppUnits.cpp` (`on_toggle_units`, `scale_defaults`).
 *
 * ### Qué hace
 * - `Preferences` es `app.defaults`: las opciones de fábrica (`factory_defaults.json`, versión "2024.4") pisadas por
 *   `current_defaults.FlatConfig` de la carpeta de datos. Cada valor conserva su tipo de Python (entero, real, texto,
 *   booleano, tupla o lista: la distinción importa porque `(0, 0) != [0.0, 0.0]`). Un archivo de otra versión se descarta.
 * - `PreferencesTab` arma la pestaña, lee y escribe cada campo con su `get_value` / `set_value` y maneja Guardar,
 *   Aplicar, Cerrar y Restaurar, el color "editado" en rojo y las señales de cada grupo (`PreferencesGroups.cpp`).
 * - Las funciones sueltas (`defNum`, `defInt`, `defBool`, `defStr`, `defPy`, `defCsv`, `defPair`, `defDias`) son las
 *   conversiones de Python (`float(v)`, `int(v)`, `bool(v)`, `str(v)`, `eval`) con las que las herramientas leen sus
 *   valores en los `set_tool_ui` / `run` del original.
 *
 * ### Unidades
 * Las opciones con dimensiones están en las unidades de la aplicación (`units`); `scale_defaults` escala las 150
 * opciones que las tienen al cambiar de unidades.
 *
 * ### Verificación
 * `tests/tools/oracle_preferences.py` ejecuta el `PreferencesUIManager` original con la interfaz PyQt5 real: el valor y
 * el tipo de Python de las 485 claves al arrancar, el texto de los campos, la vuelta por un archivo y el `eval` de
 * fórmulas y tuplas (`GuiPreferences.*`; tres combos de postprocesador que el oráculo no llena se ignoran). Las
 * unidades: `oracle_units.py` (551 opciones iguales, ida, vuelta y la tecla Q).
 *
 * ### Desvíos conscientes (AGENTS.md 11.12 x)
 * - Lo que el original guarda con `QSettings` (tema, estilo, HDPI, tamaños de letra, "machinist", pantalla de bienvenida)
 *   va a `settings.ini` de la carpeta de datos, para no pisar el FlatCAM en Python ni la configuración del usuario en los tests.
 * - El tema de fábrica es el claro, el único que dibuja el port.
 * - Registrar las asociaciones de archivos solo hace algo en Windows.
 * - La clave `global_project_compat` (486ª opción) es del port: ver `io/ProjectFile.h`.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()` (`GuiPreferencesFixed.*`): "Aplicar" no lee el formulario; "Cerrar"
 * deja las preferencias marcadas como editadas; editar el color de relleno de la selección deja solo su alfa; el alfa de
 * derecha a izquierda se carga de `global_sel_fill`; los alfa menores que 16 se escriben con un dígito. En unidades: la
 * grilla se escala dos veces, `geometry_cnctooldia` pasa a ser el texto `"[0.0945]"` y las herramientas de una Geometría
 * pierden su geometría. `fgBlue()` usa `is_theme_black` sin llamarla (siempre `#7777FF`).
 */
#pragma once

#include <functional>
#include <array>
#include <map>
#include <QPushButton>
#include <set>
#include <vector>
#include <QVariant>
#include <optional>
#include <string>

#include <QColor>
#include <QObject>
#include <QString>

#include "cam/PyNumber.h"
#include "core/Types.h"
#include "gui/generated/PreferencesTabUIBase.h"
#include "gui/widgets/FCSpinners.h"
#include "io/JsonValue.h"

namespace flatcam::gui {

class MainGUI;

/**
 * @name Las opciones de la aplicación en curso (`self.app.defaults`)
 * Las herramientas y los objetos leen de acá sus valores (los `set_tool_ui` del original). Sin aplicación, las de
 * fábrica. Las conversiones son las de Python: `float(v)`, `int(v)`, `bool(v)`, `str(v)`.
 */
///@{
/** @brief Las opciones. @return Las de la última aplicación creada, o las de fábrica. */
const JsonValue& appDefaults();
/** @brief `float(defaults[key])`. @param key Clave. @param def Si no es un número. @return El valor. */
double defNum(const std::string& key, double def = 0.0);
/** @brief `int(defaults[key])`. @param key Clave. @param def Si no es un número. @return El valor. */
int defInt(const std::string& key, int def = 0);
/** @brief `bool(defaults[key])`. @param key Clave. @return El valor. */
bool defBool(const std::string& key);
/**
 * @brief El azul de los rótulos (`appGUI/Color.get_fg_blue`): `#0000FF` en el tema claro. El original usa
 * `is_theme_black` sin llamarla y da siempre el del oscuro, `#7777FF` (así con reproduceOriginalBugs()).
 * @return El color como texto.
 */
QString fgBlue();

/** @brief `str(defaults[key])`. @param key Clave. @return El texto. */
QString defStr(const std::string& key);
/**
 * @brief Una opción con varios números como texto separado por comas (`"1.0, 0.3"`), esté guardada como texto o como
 * lista (así la deja `readForm` con los `NumericalEvalTupleEntry`, después de Aplicar, Guardar o la tecla Q).
 * @param key Clave. @return El texto, como `defStr` si no es una lista.
 */
QString defCsv(const std::string& key);
/** @brief El valor para un `RadioSet` (texto, número o booleano). @param key Clave. @return El valor. */
QVariant defVariant(const std::string& key);
/**
 * @brief Un par X,Y (`"0.0, 0.0"` en un texto o `[0.0, 0.0]` en una lista, como queda después de guardar).
 * @param key Clave. @return El par, o vacío (None, texto vacío o inválido).
 */
std::optional<std::array<double, 2>> defPair(const std::string& key);
/**
 * @brief Una lista de diámetros como la leen las herramientas (`tools_ncc_tools`...): un número, un texto con comas
 * (cada parte con `eval`) o una lista.
 * @param key Clave. @return Los diámetros (vacío si no se puede leer).
 */
std::vector<double> defDias(const std::string& key);
/**
 * @brief Un número con su tipo de Python (entero o real), para el G-code que lo imprime con `str()`.
 * @param key Clave. @return El número, o vacío si es None o no es un número.
 */
std::optional<PyNumber> defPy(const std::string& key);
/** @brief Las unidades de la aplicación (`defaults["units"]`). @return `"MM"` o `"IN"`. */
QString appUnits();
/** @brief Las unidades de la aplicación. @return Milímetros o pulgadas. */
Units appUnitsKind();
/** @brief `app.decimals`: `decimals_metric` o `decimals_inch` según las unidades. @return Los decimales. */
int appDecimals();
/** @brief `global_app_level == 'b'`: el nivel Básico (si no, Avanzado). @return `true` en Básico. */
bool appLevelBasic();
/**
 * @brief Cambia una opción de la aplicación (`app.defaults[key] = v`) desde donde no se tiene la aplicación.
 * @param key Clave. @param v Valor.
 */
void setAppDefault(const std::string& key, JsonValue v);
/**
 * @brief El rótulo `level` de los paneles: "Básico" en verde o "Avanzado" en rojo, como cada `set_ui` del original.
 * @return El HTML.
 */
QString appLevelLabel();
/** @brief `eval()` de Python para números, tuplas y listas (los `NumericalEval*Entry`). @param text Texto. @return El valor, o nulo. */
JsonValue pyEvalLiteral(const QString& text);
///@}

/** @brief La pestaña Preferencias (`ui.preferences_tab` con su `pref_tab_area`), generada desde el original. */
class PreferencesTab : public PreferencesTabUIBase {
public:
    /** @brief Crea y arma la pestaña. @param parent Widget padre. */
    explicit PreferencesTab(QWidget* parent = nullptr);

    /**
     * @brief Casilla "Guardar compatible con el FlatCAM original" (`global_project_compat`), propia del port.
     *
     * Se agrega a mano debajo de "Guardar proyecto comprimido" (la pestaña generada es la del original). Apagada
     * (de fábrica) el proyecto se guarda en el formato compacto, más chico pero que el original no abre.
     */
    FCCheckBox* general_app_group_project_compat_cb{nullptr};

    /**
     * @name Grupo "Simulador" (propio del port, columna nueva de la pestaña General)
     * Las claves `sim_*`: vista y proyección iniciales, material, velocidad de los rápidos (0: la del G-code), aceleración,
     * tiempo de cambio de herramienta y la cámara 3D guardada (ángulos y zoom respecto del encuadre).
     * @{
     */
    FCCheckBox* sim_group_view3d_cb{nullptr};            ///< `sim_view_3d`: se abre en la vista 3D.
    FCCheckBox* sim_group_ortho_cb{nullptr};             ///< `sim_ortho`: proyección ortográfica.
    FCCheckBox* sim_group_material_cb{nullptr};          ///< `sim_show_material`: se ve el material que se corta.
    FCDoubleSpinner* sim_group_thickness_entry{nullptr};  ///< `sim_material_thickness`: espesor de la plaqueta (mm).
    FCDoubleSpinner* sim_group_rapid_entry{nullptr};      ///< `sim_rapid_speed`: rápidos en mm/min (0: la del G-code).
    FCDoubleSpinner* sim_group_accel_entry{nullptr};      ///< `sim_acceleration`: mm/s2 (0: sin aceleración).
    FCDoubleSpinner* sim_group_toolchange_entry{nullptr};  ///< `sim_toolchange_time`: segundos por cambio de herramienta.
    FCDoubleSpinner* sim_group_azimuth_entry{nullptr};    ///< `sim_cam_azimuth`: acimut de la cámara 3D (grados).
    FCDoubleSpinner* sim_group_elevation_entry{nullptr};  ///< `sim_cam_elevation`: elevación de la cámara 3D (grados).
    FCDoubleSpinner* sim_group_zoom_entry{nullptr};       ///< `sim_cam_zoom`: distancia respecto de la del encuadre.
    QPushButton* sim_group_reset_camera_button{nullptr};  ///< "Restablecer cámara": isométrica y encuadre de fábrica.
    /// @}

    /** @brief Los widgets con nombre de la pestaña generada más los propios del port. @return Nombre -> widget. */
    std::map<std::string, QObject*> allMembersByName() const;

private:
    /** @brief Arma el grupo "Simulador" (una columna más de la pestaña General). */
    void buildSimulatorGroup();
};

/**
 * @brief Las opciones de la aplicación (`app.defaults`) y la pestaña Preferencias.
 *
 * Como el original: las opciones de fábrica (con `version` = "2024.4") se pisan con las de
 * `current_defaults.FlatConfig` de la carpeta de datos; un archivo de otra versión se descarta (la 2024.4 es beta y
 * vuelve a las de fábrica). Cada opción con un campo en la pestaña se lee y se escribe con el `get_value` /
 * `set_value` de su widget, conservando el tipo de Python del valor (entero, real, texto, booleano, tupla).
 *
 * Desvíos: lo que el original guarda con `QSettings` (tamaños de letra, tema, "machinist") va a `settings.ini` de la
 * carpeta de datos (así el port no pisa la configuración del FlatCAM en Python y los tests no tocan la del usuario);
 * el tema de fábrica del port es el claro ("white"), el único que dibuja.
 */
class Preferences : public QObject {
    Q_OBJECT
public:
    /** @brief Crea el gestor (sin la pestaña, que se arma al abrirla). @param ui Ventana principal. @param parent Padre. */
    explicit Preferences(MainGUI* ui, QObject* parent = nullptr);
    /** @brief Deja de ser la fuente de @ref appDefaults. */
    ~Preferences() override;

    /** @brief La versión que se guarda en las preferencias (`App.version`). @return "2024.4". */
    static const char* version();
    /** @brief Las opciones de fábrica (`FlatCAMDefaults.factory_defaults`, con su versión). @return Las opciones. */
    static const JsonValue& factoryDefaults();

    /** @brief Las opciones vigentes (`app.defaults`). @return Las opciones. */
    const JsonValue& defaults() const { return defaults_; }
    /** @brief La copia para deshacer los cambios (`current_defaults`). @return Las opciones. */
    const JsonValue& currentDefaults() const { return currentDefaults_; }
    /** @brief Una opción. @param key Clave. @return El valor, o nulo. */
    const JsonValue& value(const std::string& key) const { return defaults_[key]; }
    /**
     * @brief Cambia una opción y, como el `LoudDict` del original (`on_defaults_dict_change`), su campo en la pestaña.
     * @param key Clave. @param v Valor. @param tuple Si es una tupla de Python (sale de un campo de fórmulas); una
     * tupla nunca es igual a una lista, como en Python.
     */
    void set(const std::string& key, JsonValue v, bool tuple = false);

    /**
     * @brief Prepara la carpeta de datos y carga las preferencias (lo del arranque de `App.__init__`): crea
     * `current_defaults.FlatConfig` vacío si no está, escribe `factory_defaults.FlatConfig` (de solo lectura) si falta
     * o es de otra versión, y carga el primero. También fija `global_theme` con el tema guardado.
     * @param dataPath La carpeta de datos.
     */
    void setup(const QString& dataPath);
    /** @brief Carpeta de datos. @return La ruta. */
    const QString& dataPath() const { return dataPath_; }
    /**
     * @brief `FlatCAMDefaults.load`: carga un archivo de preferencias.
     * @param filename Archivo. @return `true` si se pudo leer.
     */
    bool load(const QString& filename);
    /** @brief `FlatCAMDefaults.write`: guarda las opciones (JSON con sangría 2 y claves ordenadas). @param filename Archivo. @return Si se pudo. */
    bool write(const QString& filename) const;
    /** @brief `reset_to_factory_defaults`. */
    void resetToFactoryDefaults();
    /** @brief Si al cargar se encontraron preferencias de otra versión (`old_defaults_found`). @return `true` si sí. */
    bool oldDefaultsFound() const { return oldDefaultsFound_; }
    /**
     * @brief `save_factory_defaults`: escribe las de fábrica si el archivo falta, está vacío o es de otra versión.
     * @param filename Archivo.
     */
    static void saveFactoryDefaults(const QString& filename);
    /** @brief `theme()`: el tema guardado ("white" de fábrica en el port). @return El tema. */
    QString theme() const;
    /** @brief Los ajustes que el original guarda con `QSettings`. @return Ruta del `settings.ini`. */
    QString settingsFile() const;

    /** @brief La pestaña (se arma la primera vez, con los campos escritos desde las opciones). @return La pestaña. */
    PreferencesTab* tab();
    /** @brief Si la pestaña ya está armada. @return `true` si sí. */
    bool hasTab() const { return tab_ != nullptr; }
    /** @brief Las claves con campo en la pestaña (`defaults_form_fields`). @return Clave → nombre del miembro. */
    static const std::map<std::string, std::pair<std::string, std::string>>& fields();

    /** @brief `defaults_read_form`: lee todos los campos a las opciones. */
    void readForm();
    /** @brief `defaults_write_form`: escribe los campos desde las opciones. @param source Otra fuente, o `nullptr`. */
    void writeForm(const JsonValue* source = nullptr);
    /** @brief `defaults_write_form_field`. @param key Clave. @param source Otra fuente, o `nullptr`. */
    void writeFormField(const std::string& key, const JsonValue* source = nullptr);
    /**
     * @brief El valor de un campo (`get_value`), con el tipo de Python.
     * @param key Clave. @param tuple Si no es nulo, si el valor es una tupla. @return El valor, o vacío.
     */
    std::optional<JsonValue> formValue(const std::string& key, bool* tuple = nullptr);

    /** @brief `on_preferences`: abre la pestaña Preferencias. */
    void open();
    /** @brief `on_toggle_preferences` (el rótulo de la barra de estado). */
    void toggle();
    /** @brief Si la pestaña está abierta en el área de dibujo. @return `true` si sí. */
    bool isOpen() const;
    /**
     * @brief `on_save_button`: "Guardar" (con @p saveToFile) o "Aplicar".
     *
     * Como el original, "Aplicar" no lee el formulario: solo copia las opciones a `current_defaults`.
     * @param saveToFile Guardar en el archivo y cerrar la pestaña.
     */
    void onSave(bool saveToFile);
    /** @brief `on_pref_close_button`: "Cerrar" sin guardar (vuelve a `current_defaults`). */
    void onCloseButton();
    /** @brief `on_restore_defaults_preferences`: "Restaurar valores predeterminados". */
    void onRestoreDefaults();
    /**
     * @brief `on_language_apply_click(restart=True)`: "Aplicar idioma". Si el idioma del combo no es el actual,
     * pregunta, lo guarda en `settings.ini` (`language`, desvío: su código, no su nombre) y reinicia la aplicación.
     * @return Verdadero si se guardó el idioma nuevo.
     */
    bool onLanguageApply();
    /** @brief `on_preferences_open_folder`: "Abrir carpeta de preferencias". */
    void openFolder();
    /** @brief `on_gui_clear`: borrar los ajustes de la interfaz. @param forced Sin preguntar. */
    void clearGuiSettings(bool forced = false);
    /** @brief `save_defaults`: guarda `current_defaults.FlatConfig`. @param silent Sin mensaje. @return Si se pudo. */
    bool saveDefaults(bool silent = false);
    /** @brief Si hay cambios sin guardar (`preferences_changed_flag`). @return `true` si sí. */
    bool changed() const { return changedFlag_; }

    /** @brief En los tests: respuesta a las preguntas en vez de mostrar el cuadro. @param answer `true` = Sí. */
    void setAutoAnswer(std::optional<bool> answer) { autoAnswer_ = answer; }

public Q_SLOTS:
    /** @brief `on_preferences_edited`: marca la pestaña en rojo y avisa (una vez). */
    void onPreferencesEdited();

public:
    /** @brief Si hay un editor abierto (la aplicación lo fija): entonces no se restauran las opciones. */
    std::function<bool()> editorBusy;

Q_SIGNALS:
    /** @brief Se guardaron o se cargaron opciones (para que la aplicación copie las del proyecto). */
    void saved();
    /** @brief Antes de guardar desde "Guardar": `on_options_app2project` (leer el formulario y copiar al proyecto). */
    void optionsToProject();
    /**
     * @brief Se restauraron las opciones de fábrica: las unidades pueden haber cambiado.
     * @param oldUnits Las unidades de antes ("MM" o "IN").
     */
    void unitsReplaced(const QString& oldUnits);

private:
    int tabIndex() const;
    void connectGroups();       ///< Las señales de cada grupo (`*PrefGroupUI`), sus colores y las asociaciones.
    void initColorPickers();    ///< `__init_color_pickers`.
    void resetAlphaControls();  ///< Los controles de alfa en 0, como al construirlos en el original.
    void connectEdited(bool on);
    void onTabClosed();
    bool ask(const QString& title, const QString& text, const QString& icon, const QString& yes, const QString& no,
             bool defaultYes);
    void saveToolbarView();

    MainGUI* ui_;
    PreferencesTab* tab_{nullptr};
    std::map<std::string, QObject*> members_;
    std::set<std::string> tupleKeys_;  ///< Las opciones cuyo valor es una tupla de Python (no una lista).  ///< Los campos de la pestaña por nombre.
    QString dataPath_;
    JsonValue defaults_;
    JsonValue currentDefaults_;
    bool oldDefaultsFound_{false};
    bool changedFlag_{false};
    bool ignoreTabCloseEvent_{false};
    bool closingTab_{false};  ///< Guardando desde el aviso al cerrar la pestaña.
    bool edConnected_{false};
    QColor oldColor_;
    std::optional<bool> autoAnswer_;

public:
    /** @brief Lo que hace `on_app_restart` (la aplicación lo fija; los tests pueden reemplazarlo). */
    std::function<void()> onRestart;
};

}  // namespace flatcam::gui
