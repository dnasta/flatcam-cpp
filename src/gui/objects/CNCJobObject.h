/**
 * @file CNCJobObject.h
 * @brief Objeto CNC Job: el G-code generado, su dibujo y su exportación (port de `appObjects/FlatCAMCNCJob.py`).
 *
 * ### Origen en el original
 * `CNCJobObject` (`reference/FlatCAM_2024_4/FlatCAM/appObjects/FlatCAMCNCJob.py`) envuelve a `CNCjob` (`camlib.py`), que
 * en el port es `CncJob` (`src/cam/CncJob.*`, sin Qt). Este objeto aporta la tabla de herramientas de las Propiedades
 * (`CncToolRow`), el dibujo (`plot2` con `cncjob_plot_kind = all`: cortes azules, viajes amarillos translúcidos,
 * agujeros como círculos), `export_gcode` (`exportText`, `saveTo`), `source_file` para el editor de G-code y la
 * autonivelación (`CNCAutolevel`).
 *
 * ### Exportación (AGENTS.md 11.12 aa)
 * `exportText` arma la cabecera de la 2024.4 (o la guardada en el proyecto, `setStoredHeader`), los fragmentos
 * `cncjob_prepend` / `cncjob_append`, el `M02` de `cncjob_footer` y el fin de línea `\r\n` de `cncjob_line_ending`;
 * Roland_MDX_20 e ISEL_ICP_CNC se exportan sin cabecera y hpgl con coordenadas enteras en `PA`. Con las correcciones
 * del original activas se exporta lo guardado desde el editor de G-code (`editedSource`).
 *
 * ### Desvíos
 * Un CNC Job no se convierte de unidades, no se mueve ni se transforma (el original solo reescala o desplaza su
 * dibujo; 11.12 p). Al reabrir un proyecto el port reconstruye el código de inicio (`gc_start`; decisión del usuario).
 *
 * ### Verificación
 * `oracle_drill.py`, `oracle_geometry_modes.py`, `oracle_cnc_svg.py`, `oracle_gcode_editor.py` (`GuiGCodeEditor.*`) y
 * la comparación byte por byte con los `.nc` de "luz de noche" (`GuiProject.*`).
 */
#pragma once

#include <algorithm>
#include <memory>
#include <optional>
#include <vector>

#include "cam/CncJob.h"
#include "cam/HeightMap.h"
#include "gui/objects/FlatCAMObj.h"

namespace flatcam::gui {

/** @brief Datos de una herramienta del trabajo, para la tabla de Propiedades (`exc_cnc_tools`). */
struct CncToolRow {
    int tool{0};          ///< Número de herramienta.
    double dia{0.0};      ///< Diámetro.
    int drills{0};        ///< Cantidad de agujeros.
    int slots{0};         ///< Cantidad de ranuras.
    double cutZ{0.0};     ///< Z de corte (con el desplazamiento aplicado).
    QString offset{"Path"};    ///< Desplazamiento de la herramienta (trabajos de geometría).
    QString type{"Rough"};     ///< Tipo de trabajo (trabajos de geometría).
    QString toolType{"C1"};    ///< Forma de la herramienta (trabajos de geometría).
    JsonValue data;            ///< Parámetros con que se generó (`cnc_tools[..]['data']`), para guardar el proyecto.
};

/**
 * @brief Los avisos del generador de G-code, traducidos como los emite el original (`[nivel] texto...`).
 * @param msgs Los avisos.
 * @return Los textos para `inform`.
 */
QStringList cncMessagesText(const std::vector<CncMessage>& msgs);

/**
 * @brief Los avisos de `CNCjob.gcode_parse` sobre un G-code: la cantidad de líneas (`splitlines`) y la creación de la
 * geometría.
 * @param gcode El G-code que se analiza (`self.gcode`).
 * @return Los textos para `inform`.
 */
QStringList gcodeParseMessages(const std::string& gcode);

/**
 * @brief Objeto CNC Job (`CNCJobObject`).
 *
 * Guarda el trabajo generado y lo dibuja como el original con `cncjob_plot_kind = all`: los viajes en amarillo
 * translúcido y lo que corta en azul (los agujeros, como círculos del diámetro de su herramienta).
 */
class CNCJobObject : public FlatCAMObj {
    Q_OBJECT
public:
    /**
     * @brief Crea el objeto.
     * @param name Nombre (por ejemplo `<objeto>_cnc`).
     * @param job Trabajo ya generado.
     * @param header Datos de la cabecera del archivo (tipo de origen, unidades).
     * @param tools Herramientas usadas (tabla de Propiedades).
     */
    CNCJobObject(QString name, std::unique_ptr<CncJob> job, GcodeHeaderInfo header, std::vector<CncToolRow> tools);

    /** @brief El trabajo. @return Referencia. */
    const CncJob& job() const { return *job_; }
    /** @brief Datos de la cabecera del archivo (nombre, tipo, unidades...). @return Los datos. */
    const GcodeHeaderInfo& header() const { return header_; }

    /**
     * @brief La autonivelación del trabajo (`CNCAutolevel`): se crea la primera vez que se pide y queda como hijo de
     * este objeto.
     * @param app La aplicación. @return El controlador.
     */
    class CNCAutolevel* autolevel(class App* app);
    /** @brief La autonivelación, si ya se creó. @return El controlador o nulo. */
    class CNCAutolevel* autolevelIfAny() const { return autolevel_; }

    /** @brief Herramientas usadas. @return Las filas. */
    const std::vector<CncToolRow>& tools() const { return tools_; }

    /**
     * @brief Texto completo del archivo, con la cabecera de FlatCAM y la fecha actual (`export_gcode`).
     *
     * Como el original: un fragmento vacío se reemplaza por el de las Preferencias (`cncjob_prepend` /
     * `cncjob_append`); con `cncjob_footer` termina en `M02`; los postprocesadores sin cabecera (`include_header =
     * False`: Roland_MDX_20 e ISEL_ICP_CNC) dan solo los fragmentos y el cuerpo, y con hpgl las órdenes `PA` pasan a
     * coordenadas enteras.
     * @param preamble Fragmento del principio (`preamble`).
     * @param postamble Fragmento del final (`postamble`).
     * @return El G-code.
     */
    std::string exportText(std::string preamble = {}, std::string postamble = {}) const;

    /**
     * @brief Guarda el G-code en un archivo (`export_gcode` con `filename`): con los fines de línea del sistema, o
     * `\r\n` si `cncjob_line_ending` está activo.
     * @param filename Ruta.
     * @param preamble Fragmento del principio.
     * @param postamble Fragmento del final.
     * @return `true` si se pudo escribir.
     */
    bool saveTo(const QString& filename, const std::string& preamble = {}, const std::string& postamble = {}) const;

    /** @brief El postprocesador de la primera herramienta (`ppname_g` / `tools_drill_ppname_e`). @return El nombre. */
    std::string preprocessorName() const;

    /**
     * @brief `set_ui`: toma los fragmentos de las Preferencias y arma `source_file` con `export_gcode` (lo que carga el
     * editor de G-code). Lo llama la aplicación al agregar el objeto.
     */
    void initSourceFile();
    /** @brief `source_file`: el G-code que carga el editor de G-code (y que este reemplaza al guardar). @return Texto. */
    const QString& sourceFile() const { return sourceFile_; }
    /** @brief Cambia `source_file`. @param s Texto. */
    void setSourceFile(const QString& s) { sourceFile_ = s; }
    /**
     * @brief Lo guardado desde el editor de G-code, que (con los errores del original corregidos) es lo que se exporta y
     * se guarda en el proyecto. @return El texto, o vacío si no se editó.
     */
    const std::optional<QString>& editedSource() const { return editedSource_; }
    /** @brief Sin ningún fragmento al componer (la casilla "Usar fragmentos" apagada). @param on Verdadero: sin. */
    void setNoSnippets(bool on) const { noSnippets_ = on; }

    /**
     * @brief Mapa de alturas de la autonivelación (AGENTS.md 15.1, agregado del port): mientras haya uno, el G-code que se
     * exporta lleva a cada Z la altura del mapa en su X,Y y los tramos largos partidos (@ref applyHeightMap). No se guarda en el
     * proyecto y no cambia el G-code del objeto, solo lo exportado. No se aplica con hpgl, Roland_MDX_20 ni ISEL_ICP_CNC.
     * @param map El mapa; vacío o nulo lo quita.
     * @param maxSegment Largo máximo de un tramo, en las unidades del trabajo.
     */
    void setHeightMap(std::shared_ptr<const HeightMap> map, double maxSegment) {
        heightMap_ = (map && !map->empty()) ? std::move(map) : nullptr;
        heightMapSegment_ = maxSegment;
    }
    /** @brief @return `true` si hay un mapa de alturas que se aplica al exportar. */
    bool hasHeightMap() const { return heightMap_ != nullptr; }
    /** @brief Fija lo editado (también `source_file`). @param s Texto. */
    void setEditedSource(const QString& s) {
        editedSource_ = s;
        sourceFile_ = s;
    }
    /** @brief La cabecera con que se armó `source_file` (`gc_header`). @return Texto. */
    const std::string& sourceHeader() const { return sourceHeader_; }
    /** @brief `prepend_snippet`. @return Texto. */
    const QString& prependSnippet() const { return prependSnippet_; }
    /** @brief `append_snippet`. @return Texto. */
    const QString& appendSnippet() const { return appendSnippet_; }

    /**
     * @brief Cabecera del archivo (`gc_header`): la guardada en el proyecto o una nueva con la fecha actual.
     * @return El texto.
     */
    std::string headerText() const;

    /** @brief Si es un trabajo de taladrado (`origin_kind == 'excellon'`). @return `true` si lo es. */
    bool isDrilling() const { return !tools_.empty() && (tools_.front().drills > 0 || tools_.front().slots > 0); }

    /** @brief Viajes, cortes y agujeros. @return Datos. */
    PlotLayerData plotData() const override;

    /** @brief Límites del recorrido. @return Rectángulo. */
    QRectF bounds() const override;

    /** @brief Panel `CNCObjectUI` cargado. @return El panel. */
    QWidget* propertiesUi() override;

    /**
     * @brief Cabecera guardada en un proyecto (`gc_header`): al exportar se usa tal cual, como el original, en vez de
     * generar una con la fecha actual.
     * @param header Texto de la cabecera.
     */
    void setStoredHeader(std::string header) { storedHeader_ = std::move(header); }

    /** @brief Color de los viajes (`cncjob_travel_line`). @return El color. */
    static QColor travelColor();

    /** @brief Qué se dibuja (`cncplot_method_combo`): "all", "travel" o "cut". @return El tipo. */
    QString plotKind() const { return plotKind_; }
    /** @brief Cambia qué se dibuja. @param kind "all", "travel" o "cut". */
    void setPlotKind(const QString& kind) { plotKind_ = kind; }
    /** @brief Si se muestran las anotaciones (`annotation_cb`). @return El estado. */
    bool annotations() const { return annotations_; }
    /** @brief Muestra u oculta las anotaciones. @param on Mostrarlas. */
    void setAnnotations(bool on) { annotations_ = on; }

private:
    std::unique_ptr<CncJob> job_;
    GcodeHeaderInfo header_;
    class CNCAutolevel* autolevel_{nullptr};  ///< Hijo de este objeto (QObject).
    std::vector<CncToolRow> tools_;
    QString plotKind_{"all"};
    bool annotations_{true};
    std::optional<std::string> storedHeader_;
    QString sourceFile_;
    std::optional<QString> editedSource_;
    std::shared_ptr<const HeightMap> heightMap_;  ///< Mapa de alturas aplicado al exportar.
    double heightMapSegment_{1.0};                ///< Largo máximo de los tramos al aplicarlo.
    mutable bool noSnippets_{false};  ///< Exportar sin ningún fragmento (la casilla apagada, corregido).
    std::string sourceHeader_;
    QString prependSnippet_;
    QString appendSnippet_;
    /** Arma el archivo con una cabecera dada. */
    std::string compose(const std::string& header, std::string preamble, std::string postamble) const;
};

}  // namespace flatcam::gui
