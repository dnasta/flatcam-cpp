/**
 * @file Preprocessor.h
 * @brief Postprocesadores de G-code (port de `appPreProcessor.py` y de `preprocessors/` de FlatCAM).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appPreProcessor.py` (la clase base `PreProc` y la carga de los módulos) y
 * los módulos de `reference/FlatCAM_2024_4/FlatCAM/preprocessors` (uno por postprocesador). El original los descubre al arrancar; el
 * port tiene los **20** de FlatCAM 2024.4 compilados (`makePreprocessor`). Los dos principales viven en `Preprocessor.cpp`,
 * los otros 17 y `Paste_1` en `MorePreprocessors.cpp`; las plantillas multilínea originales (con sus espacios finales) están
 * en `cam/generated/PreprocessorTemplates.h`, **generado** por `tools/gen_pp_templates.py` con `ast` (no se copian a mano).
 *
 * ### Qué es un postprocesador
 * El generador de G-code (`CncJob`) arma el trabajo con movimientos genéricos (subir, bajar, moverse, cambiar de
 * herramienta, apagar) y le pide a un postprocesador el **texto** de cada uno para un controlador concreto: Mach3, GRBL,
 * Marlin, un plotter HPGL, etc. Cada método recibe un `PreprocessorParams` y devuelve una línea (o un bloque
 * multilínea, sin salto final) que `CncJob` escribe tal cual.
 *
 * ### Los 20 postprocesadores (nombre con el que se eligen)
 * | Nombre | Controlador / característica |
 * |---|---|
 * | `default` | Mach3 y compatibles; la base de las variantes. |
 * | `Default_no_M6` | Como `default` sin `M6` en el cambio de herramienta. |
 * | `GRBL_laser` | GRBL con un láser en el conector del husillo; sin movimientos en Z (`M5` / `M03 S..`). |
 * | `grbl_11`, `GRBL_11_no_M6` | GRBL 1.1; avance en cada `G01`, `G17`; la segunda sin `M6`. |
 * | `Toolchange_Manual`, `Toolchange_Custom`, `Toolchange_Probe_MACH3` | Variantes de `default` con otro cambio de herramienta (pausas manuales, solo `M6`, medición con sonda). |
 * | `Berta_CNC`, `ISEL_CNC`, `ISEL_ICP_CNC` | Routers BERTA e ISEL (la última es el lenguaje ISEL ICP, que no es G-code). |
 * | `line_xyz` | Cada movimiento lleva X, Y y Z. |
 * | `Marlin`, `Repetier`, `Marlin_laser_FAN_pin`, `Marlin_laser_Spindle_pin` | Firmware Marlin / Repetier, y láser en el pin del ventilador o del husillo. |
 * | `Z_laser` | GRBL con láser; en el cambio de herramienta sube a la Z de enfoque. |
 * | `Roland_MDX_20` | Lenguaje RML-1 de Roland (unidades de 0,025 mm). |
 * | `hpgl` | Plotter HPGL (unidades de 0,025 mm). |
 * | `Paste_1` | Pasta de soldar: interfaz propia (`AppPreProcTools`), la usa la herramienta de pasta. |
 *
 * ### Unidades y formato
 * Las del trabajo (`PreprocessorParams::units`, `"MM"` o `"IN"`); los números se escriben con `'%.*f'` y los decimales de
 * las coordenadas (`coordsDecimals`) o de los avances (`frDecimals`), y los valores que el original imprime con `str()` se
 * llevan como `PyNumber` para conservar si eran enteros o decimales.
 *
 * ### Verificación
 * `tests/tools/oracle_preprocessors.py` ejecuta los 20 originales con 8 juegos de parámetros y compara el texto de cada
 * método (2.251 casos); `oracle_geometry_modes.py` (39 escenarios más) y `oracle_drill.py` (17 postprocesadores) lo
 * comprueban de punta a punta con geometrías y con el taladro del usuario: idénticos. Los oráculos le dan al original un
 * `log`, porque `doformat` atrapa los errores de un postprocesador y deja una línea vacía.
 *
 * ### Rarezas del original y errores corregidos (11.14 y 14 de AGENTS.md)
 * Detrás de `reproduceOriginalBugs()` (apagado en la aplicación; los tests lo encienden y `--original-bugs` lo vuelve a
 * encender) se corrigen, entre otros: `line_xyz` leía `p['end_xy']` que `CNCjob` no define (la cabecera quedaba **vacía**; el
 * port la escribe), Berta_CNC decidía "X,Y End" según el X,Y de cambio, las plantillas de `line_xyz` ponían `x_toolchange`
 * también en la Y, Marlin / Repetier / ISEL_ICP dejaban un paréntesis de más en `;Spindle Speed: ... RPM)`,
 * `Toolchange_Custom` solo emitía `M6` con X,Y de cambio, `Marlin_laser_*` con Z inicial iban a la Z de viaje, y
 * `linear_code` recibía la Z solo en algunos tramos (Roland y `line_xyz` cortaban a la profundidad final en todas las
 * pasadas). Se **reproducen** siempre (no son errores): el combo de la interfaz muestra `default` primero y el resto en el
 * orden de Windows, Perforación no ofrece `hpgl`, y en una Geometría `hpgl` apaga la profundidad múltiple y fuerza el
 * cambio de herramienta.
 */
#pragma once

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "cam/PyNumber.h"

namespace flatcam {

/**
 * @brief Herramienta en uso de un trabajo de taladrado: `[tool, diámetro, cantidad de agujeros, cantidad de ranuras]`.
 *
 * Es un elemento de `Tools_in_use` del original; la cabecera la lista como un comentario.
 */
struct ToolInUse {
    int tool{0};              ///< Número de herramienta.
    PyNumber tooldia;         ///< Diámetro.
    int drills{0};            ///< Cantidad de agujeros.
    int slots{0};             ///< Cantidad de ranuras.
};

/**
 * @brief Parámetros de una herramienta de taladrado que se imprimen en la cabecera (`exc_tools[n]`).
 *
 * Los valores son los de `tools_drill_*` de la herramienta, tal como estaban guardados (entero o decimal).
 */
struct ExcToolInfo {
    int tool{0};              ///< Número de herramienta.
    PyNumber tooldia;         ///< Diámetro (`tooldia`).
    PyNumber feedrateZ;       ///< Avance Z (`tools_drill_feedrate_z`).
    PyNumber feedrateRapid;   ///< Avance de rápidos (`tools_drill_feedrate_rapid`).
    PyNumber cutZ;            ///< Z de corte (`tools_drill_cutz`).
    PyNumber offsetZ;         ///< Offset Z (`tools_drill_offset`).
    PyNumber depthPerPass;    ///< Profundidad por pasada (`tools_drill_depthperpass`).
    PyNumber travelZ;         ///< Z de viaje (`tools_drill_travelz`).
};

/**
 * @brief Opciones del objeto CNC que usan los postprocesadores (`p['options']`).
 *
 * Los límites (`xmin`...`ymax`) son los de la geometría de origen, no los del recorrido desplazado, y se imprimen en la
 * cabecera como `(X range: ... )` / `(Y range: ... )`.
 */
struct PreprocessorOptions {
    PyNumber xmin;                          ///< Límite izquierdo de la geometría.
    PyNumber ymin;                          ///< Límite inferior de la geometría.
    PyNumber xmax;                          ///< Límite derecho de la geometría.
    PyNumber ymax;                          ///< Límite superior de la geometría.
    std::string type{"Geometry"};           ///< `"Geometry"`, `"Excellon"` o `"Excellon Geometry"` (elige "Preprocessor Excellon" o "Geometry").
    PyNumber toolDia;                       ///< Diámetro de herramienta (`tool_dia`).
    std::vector<ToolInUse> toolsInUse;      ///< Herramientas en uso (`Tools_in_use`).
};

/**
 * @brief Todo lo que un postprocesador puede necesitar (el diccionario `p` del original).
 *
 * Reúne los atributos del trabajo CNC (`CNCjob.postdata`) más los argumentos puntuales de cada llamada
 * (`x`, `y`, `toolchangexy`). Los números que se imprimen con `str()` son @ref PyNumber para conservar si eran
 * enteros o decimales.
 *
 * Los campos se dividen en: formato (`units`, decimales), movimiento y avances, Z de trabajo (corte, viaje, inicio, cambio,
 * final), husillo, datos de la herramienta actual y de la posición (`x`, `y`, `oldX`, `oldY`, `z`), las listas de
 * herramientas de taladrado y los campos de Pasta de soldar (`Paste_1`). Un postprocesador solo lee lo que le interesa.
 * Las longitudes están en las unidades indicadas por @ref units.
 */
struct PreprocessorParams {
    std::string units{"MM"};                ///< `"MM"` o `"IN"`; elige `G21` / `G20` y el texto de las unidades.
    int coordsDecimals{4};                  ///< Decimales de las coordenadas (`cncjob_coords_decimals`).
    int decimals{4};                        ///< Decimales generales de la aplicación.
    int frDecimals{2};                      ///< Decimales de los avances (`cncjob_fr_decimals`).

    PyNumber feedrate;                      ///< Avance de trabajo.
    PyNumber zFeedrate;                     ///< Avance en Z.
    PyNumber feedrateRapid;                 ///< Avance de rápidos.
    PyNumber zCut;                          ///< Z de corte.
    bool multidepth{false};                 ///< Profundidad múltiple.
    PyNumber zDepthPerCut;                  ///< Profundidad por pasada.
    PyNumber zMove;                         ///< Z de viaje.
    bool useUi{false};                      ///< `true` si los datos vienen de la interfaz (taladro por herramienta).
    bool toolchange{false};                 ///< Hay cambio de herramienta.
    PyNumber zToolchange;                   ///< Z de cambio de herramienta.
    std::optional<std::array<PyNumber, 2>> xyToolchange;  ///< X,Y de cambio de herramienta.
    std::optional<PyNumber> startZ;         ///< Z inicial (`None` si no hay).
    PyNumber zEnd;                          ///< Z final (la sube `end_code`).
    std::optional<std::array<PyNumber, 2>> xyEnd;         ///< X,Y final.
    int stepsPerCircle{64};                 ///< Pasos por circunferencia.
    std::string ppExcellonName{"default"};  ///< Nombre del postprocesador de Excellon.
    std::string ppGeometryName{"default"};  ///< Nombre del postprocesador de geometría.
    std::optional<PyNumber> spindleSpeed;   ///< Velocidad del husillo (`None` si no hay).
    std::string spindleDir{"CW"};           ///< `"CW"` o `"CCW"`.
    PyNumber dwellTime;                     ///< Tiempo de espera.
    int tool{0};                            ///< Herramienta actual.
    PyNumber toolC;                         ///< Diámetro de la herramienta actual.
    bool fPlunge{false};                    ///< Plunge rápido tras el cambio de herramienta.
    double x{0.0};                          ///< X de la posición actual.
    double y{0.0};                          ///< Y de la posición actual.

    PreprocessorOptions options;            ///< Opciones del objeto CNC.
    std::vector<ExcToolInfo> excTools;      ///< Herramientas de taladrado (`exc_tools`), en orden.
    std::vector<ExcToolInfo> excCncTools;   ///< Herramientas del trabajo (`exc_cnc_tools`), en orden.
    // ---- Usados por otros postprocesadores
    PyNumber zPdepth;                       ///< Profundidad de la sonda (`z_pdepth`, Toolchange_Probe_MACH3).
    PyNumber feedrateProbe;                 ///< Avance de la sonda (`feedrate_probe`).
    double oldX{0.0};                       ///< X anterior (`oldx`, line_xyz).
    double oldY{0.0};                       ///< Y anterior (`oldy`, line_xyz).
    /// Z del punto (`z`, solo la usa Roland_MDX_20). Como en el original, solo existe en las llamadas de `linear_code`
    /// que la pasan (los tramos de `linear2gcode` y el primero de `linear2gcode_extra`).
    std::optional<PyNumber> z;
    PyNumber zStart;                        ///< Pasta de soldar: Z de inicio (`z_start`).
    PyNumber zDispense;                     ///< Pasta de soldar: Z de dispensado (`z_dispense`).
    PyNumber zStop;                         ///< Pasta de soldar: Z de parada (`z_stop`).
    PyNumber zTravel;                       ///< Pasta de soldar: Z de viaje (`z_travel`).
    PyNumber speedFwd;                      ///< Pasta de soldar: velocidad hacia adelante (`speedfwd`).
    PyNumber speedRev;                      ///< Pasta de soldar: velocidad hacia atrás (`speedrev`).
    PyNumber dwellFwd;                      ///< Pasta de soldar: espera hacia adelante (`dwellfwd`).
    PyNumber dwellRev;                      ///< Pasta de soldar: espera hacia atrás (`dwellrev`).
    PyNumber frXY;                          ///< Pasta de soldar: avance X-Y (`frxy`).
    PyNumber frZ;                           ///< Pasta de soldar: avance Z (`frz`).
    PyNumber frZDispense;                   ///< Pasta de soldar: avance Z al dispensar (`frz_dispense`).
    // ---- Herramienta personalizada (agregado del port, AGENTS.md 15.5): las usa `Generic_Custom`.
    std::string toolOnCode;                 ///< Código que enciende la herramienta (`tool_on_code`).
    std::string toolOffCode;                ///< Código que la apaga (`tool_off_code`).
    PyNumber pierceHeight;                  ///< Altura de perforación (`pierce_height`); 0 no perfora.
    PyNumber pierceDelay;                   ///< Espera tras encender, en segundos (`pierce_delay`).
    std::string ppSolderpasteName{"Paste_1"};  ///< Nombre del postprocesador de pasta (`pp_solderpaste_name`).
};

/**
 * @brief Versión de FlatCAM cuyo G-code se reproduce.
 *
 * Casi todo coincide byte por byte entre versiones; solo cambian, en un trabajo de geometría sin cambio de herramienta,
 * la cabecera y el cierre del postprocesador `GRBL_laser` y el orden de dos líneas del comienzo:
 *
 * | Variante | `G00 Z0` en la cabecera | Línea vacía (Z inicial) respecto de `M5` | `G00 Z..` al cerrar |
 * |---|---|---|---|
 * | FlatCAM2024_4 (código fuente) | no | después | sí |
 * | FlatCAM2024_4Release (ejecutable) | no | antes | sí |
 * | FlatCAM8_994 | sí | antes | no |
 *
 * El `default` es idéntico en las tres. Las diferencias de orden de la línea del Z inicial las resuelve el generador
 * (`CncJob`), que conoce la variante; este postprocesador solo cambia la cabecera y el cierre de `GRBL_laser`.
 *
 * El ejecutable 2024.4 que usa el usuario no se comporta exactamente como el fuente de referencia (medido con sus archivos
 * de la placa "luz de noche"). La variante 8.994 coincide además con lo que el usuario agrega a mano a sus archivos de
 * láser de la 2024.4 (`G00 Z0` al empezar y sin subir Z al terminar).
 */
enum class GcodeFlavor {
    FlatCAM2024_4,        ///< Igual que el código fuente de FlatCAM 2024.4 (el que ejecutan los oráculos).
    FlatCAM2024_4Release, ///< Igual que el ejecutable de FlatCAM 2024.4 del usuario.
    FlatCAM8_994          ///< Igual que FlatCAM 8.994 (**predeterminada**, por decisión del usuario).
};

/**
 * @brief Interfaz de un postprocesador: genera cada tipo de línea de G-code para un controlador concreto.
 *
 * Cada método recibe los parámetros y devuelve el texto de la línea (sin el salto de línea final), igual que los
 * de `PreProc` en Python. Los métodos son **puros**: no guardan estado entre llamadas y no lanzan excepciones; si un
 * postprocesador no genera un tipo de línea (por ejemplo `GRBL_laser` no tiene cambio de herramienta) devuelve un texto
 * vacío. Los bloques multilínea (cabecera, cambio de herramienta) llevan sus propios saltos internos.
 *
 * @code
 * auto pp = flatcam::makePreprocessor("default");
 * flatcam::PreprocessorParams p;
 * p.coordsDecimals = 4;
 * p.x = 10; p.y = 5;
 * std::string line = pp->rapidCode(p);   // "G00 X10.0000 Y5.0000"
 * @endcode
 */
class Preprocessor {
public:
    virtual ~Preprocessor() = default;

    /** @brief Nombre con el que se elige el postprocesador. @return El nombre. */
    virtual std::string name() const = 0;

    /** @brief Cabecera del programa. @param p Parámetros. @return El texto. */
    virtual std::string startCode(const PreprocessorParams& p) const = 0;
    /** @brief Subida a la Z inicial. @param p Parámetros. @return El texto. */
    virtual std::string startzCode(const PreprocessorParams& p) const = 0;
    /** @brief Subida a la Z de viaje. @param p Parámetros. @return El texto. */
    virtual std::string liftCode(const PreprocessorParams& p) const = 0;
    /** @brief Bajada a la Z de corte. @param p Parámetros. @return El texto. */
    virtual std::string downCode(const PreprocessorParams& p) const = 0;
    /** @brief Cambio de herramienta. @param p Parámetros. @return El texto. */
    virtual std::string toolchangeCode(const PreprocessorParams& p) const = 0;
    /** @brief Subida hasta Z = 0. @param p Parámetros. @return El texto. */
    virtual std::string upToZeroCode(const PreprocessorParams& p) const = 0;
    /** @brief Coordenadas X e Y de la posición actual. @param p Parámetros. @return El texto. */
    virtual std::string positionCode(const PreprocessorParams& p) const = 0;
    /** @brief Movimiento rápido. @param p Parámetros. @return El texto. */
    virtual std::string rapidCode(const PreprocessorParams& p) const = 0;
    /** @brief Movimiento lineal. @param p Parámetros. @return El texto. */
    virtual std::string linearCode(const PreprocessorParams& p) const = 0;
    /** @brief Final del programa. @param p Parámetros. @return El texto. */
    virtual std::string endCode(const PreprocessorParams& p) const = 0;
    /** @brief Avance de trabajo. @param p Parámetros. @return El texto. */
    virtual std::string feedrateCode(const PreprocessorParams& p) const = 0;
    /** @brief Avance en Z. @param p Parámetros. @return El texto. */
    virtual std::string zFeedrateCode(const PreprocessorParams& p) const = 0;
    /** @brief Encendido del husillo. @param p Parámetros. @return El texto. */
    virtual std::string spindleCode(const PreprocessorParams& p) const = 0;
    /** @brief Espera. @param p Parámetros. @return El texto. */
    virtual std::string dwellCode(const PreprocessorParams& p) const = 0;
    /** @brief Apagado del husillo. @param p Parámetros. @return El texto. */
    virtual std::string spindleStopCode(const PreprocessorParams& p) const = 0;
};

/**
 * @brief Postprocesador `default`: Mach3 y compatibles (`preprocessors/default.py`).
 *
 * Texto que genera cada método (con `n` = decimales de las coordenadas y `m` = decimales de los avances):
 * - `startCode`: presentación del postprocesador, avances, Z, pasos por circunferencia, X e Y de cambio y final, rangos,
 *   velocidad del husillo y `G21` o `G20`, `G90`, `G94`.
 * - `startzCode`: `G00 Z{inicial}` si hay Z inicial; si no, vacío. `liftCode`: `G00 Z{viaje}`. `downCode`: `G01 Z{corte}`.
 *   `upToZeroCode`: `G01 Z0`.
 * - `positionCode`: `X{x} Y{y}`; `rapidCode` es `G00 ` + eso y `linearCode` es `G01 ` + eso.
 * - `toolchangeCode`: bloque con `M5`, `G00 Z{cambio}`, `T{n}`, el viaje a X,Y de cambio (si hay), `M6`, el mensaje
 *   `(MSG, Change to Tool Dia = ...)`, `M0` y de nuevo `G00 Z{cambio}` (cuatro plantillas originales: Excellon y
 *   geometría, con y sin X,Y de cambio).
 * - `endCode`: `G00 Z{final}` y, si hay X,Y final, `G00 X.. Y..`. `feedrateCode` y `zFeedrateCode`: `G01 F{avance}`.
 * - `spindleCode`: `M03` (o `M04` con sentido CCW) y ` S{velocidad}` si hay. `dwellCode`: `G4 P{espera}` si hay.
 *   `spindleStopCode`: `M05`.
 *
 * Es la base de casi todos los demás (`Default_no_M6`, `grbl_11`, `Toolchange_*`, `Berta_CNC`, `ISEL_CNC`, `line_xyz`,
 * `Marlin`...).
 */
class DefaultPreprocessor : public Preprocessor {
public:
    std::string name() const override { return "default"; }
    std::string startCode(const PreprocessorParams& p) const override;
    std::string startzCode(const PreprocessorParams& p) const override;
    std::string liftCode(const PreprocessorParams& p) const override;
    std::string downCode(const PreprocessorParams& p) const override;
    std::string toolchangeCode(const PreprocessorParams& p) const override;
    std::string upToZeroCode(const PreprocessorParams& p) const override;
    std::string positionCode(const PreprocessorParams& p) const override;
    std::string rapidCode(const PreprocessorParams& p) const override;
    std::string linearCode(const PreprocessorParams& p) const override;
    std::string endCode(const PreprocessorParams& p) const override;
    std::string feedrateCode(const PreprocessorParams& p) const override;
    std::string zFeedrateCode(const PreprocessorParams& p) const override;
    std::string spindleCode(const PreprocessorParams& p) const override;
    std::string dwellCode(const PreprocessorParams& p) const override;
    std::string spindleStopCode(const PreprocessorParams& p) const override;
};

/**
 * @brief Postprocesador `GRBL_laser`: GRBL con un láser en el conector del husillo (`preprocessors/GRBL_laser.py`).
 *
 * No genera movimientos en Z: subir y bajar equivale a apagar y encender el láser (`M5` / `M03 S..`).
 *
 * Es el que usa el usuario para NCC y Paint con láser. Texto que genera: `liftCode` y `upToZeroCode` y `spindleStopCode`
 * `M5`; `downCode` y `spindleCode` el encendido (`M03 S{potencia}`); `linearCode` `G01 X.. Y.. F{avance}`; `rapidCode`
 * `G00 X.. Y..`; sin Z inicial, sin cambio de herramienta y sin espera. La cabecera lleva "Laser Power - Spindle Speed",
 * `G21`/`G20`, `G90`, `G17`, `G94`.
 *
 * Según la variante (@ref GcodeFlavor), con `FlatCAM8_994` la cabecera lleva `G00 Z0` y el cierre no sube Z (solo vuelve al X,Y final); con
 * las dos de 2024.4 el cierre es `G00 Z{final}` (y X,Y final).
 */
class GrblLaserPreprocessor : public Preprocessor {
public:
    /**
     * @brief Crea el postprocesador.
     * @param flavor Con @ref GcodeFlavor::FlatCAM8_994 la cabecera lleva `G00 Z0` y el cierre no lleva `G00 Z..`; las
     *        otras dos variantes generan lo mismo en este postprocesador (el orden de la línea del Z inicial lo decide el
     *        generador, no este postprocesador).
     */
    explicit GrblLaserPreprocessor(GcodeFlavor flavor = GcodeFlavor::FlatCAM8_994) : flavor_(flavor) {}

    std::string name() const override { return "GRBL_laser"; }
    std::string startCode(const PreprocessorParams& p) const override;
    std::string startzCode(const PreprocessorParams& p) const override;
    std::string liftCode(const PreprocessorParams& p) const override;
    std::string downCode(const PreprocessorParams& p) const override;
    std::string toolchangeCode(const PreprocessorParams& p) const override;
    std::string upToZeroCode(const PreprocessorParams& p) const override;
    std::string positionCode(const PreprocessorParams& p) const override;
    std::string rapidCode(const PreprocessorParams& p) const override;
    std::string linearCode(const PreprocessorParams& p) const override;
    std::string endCode(const PreprocessorParams& p) const override;
    std::string feedrateCode(const PreprocessorParams& p) const override;
    std::string zFeedrateCode(const PreprocessorParams& p) const override;
    std::string spindleCode(const PreprocessorParams& p) const override;
    std::string dwellCode(const PreprocessorParams& p) const override;
    std::string spindleStopCode(const PreprocessorParams& p) const override;

private:
    GcodeFlavor flavor_;
};

/**
 * @brief Postprocesador `Paste_1` de la herramienta de pasta de soldar (`preprocessors/Paste_1.py`, interfaz
 * `AppPreProcTools`).
 *
 * Tiene métodos propios del dosificado (bajar a la Z de inicio, subir a la de dispensado, avances y giros hacia adelante
 * y atrás). Los de la interfaz común que no existen en el original se responden con su equivalente: `downCode` es
 * `downZStartCode`, `feedrateCode` es `feedrateXYCode`, `spindleCode` es `spindleFwdCode`, `dwellCode` es `dwellFwdCode`,
 * `spindleStopCode` es `spindleOffCode`, y `startzCode` y `upToZeroCode` no generan nada. El original recibe el X,Y de
 * cambio de herramienta y el final como texto `"x,y"`; acá vienen en `xyToolchange` y `xyEnd`.
 *
 * Desvío: el original lee el X,Y de cambio como texto (sin él falla); la cabecera del port escribe `None`. La usa
 * `gui/tools/SolderPasteTool.*` y el postprocesador se elige por nombre (`Paste_1`; el combo de las Preferencias solo
 * ofrece los que contienen "Paste").
 */
class SolderPastePreprocessor : public Preprocessor {
public:
    std::string name() const override { return "Paste_1"; }
    std::string startCode(const PreprocessorParams& p) const override;
    std::string startzCode(const PreprocessorParams&) const override { return ""; }
    std::string liftCode(const PreprocessorParams& p) const override;
    std::string downCode(const PreprocessorParams& p) const override { return downZStartCode(p); }
    std::string toolchangeCode(const PreprocessorParams& p) const override;
    std::string upToZeroCode(const PreprocessorParams&) const override { return ""; }
    std::string positionCode(const PreprocessorParams& p) const override;
    std::string rapidCode(const PreprocessorParams& p) const override;
    std::string linearCode(const PreprocessorParams& p) const override;
    std::string endCode(const PreprocessorParams& p) const override;
    std::string feedrateCode(const PreprocessorParams& p) const override { return feedrateXYCode(p); }
    std::string zFeedrateCode(const PreprocessorParams& p) const override;
    std::string spindleCode(const PreprocessorParams& p) const override { return spindleFwdCode(p); }
    std::string dwellCode(const PreprocessorParams& p) const override { return dwellFwdCode(p); }
    std::string spindleStopCode(const PreprocessorParams& p) const override { return spindleOffCode(p); }

    /** @brief Bajada a la Z de inicio del dosificado (`down_z_start_code`). @param p Parámetros. @return El texto. */
    std::string downZStartCode(const PreprocessorParams& p) const;
    /** @brief Subida a la Z de dispensado (`lift_z_dispense_code`). @param p Parámetros. @return El texto. */
    std::string liftZDispenseCode(const PreprocessorParams& p) const;
    /** @brief Bajada a la Z de parada (`down_z_stop_code`). @param p Parámetros. @return El texto. */
    std::string downZStopCode(const PreprocessorParams& p) const;
    /** @brief Avance X-Y (`feedrate_xy_code`). @param p Parámetros. @return El texto. */
    std::string feedrateXYCode(const PreprocessorParams& p) const;
    /** @brief Avance Z al dispensar (`feedrate_z_dispense_code`). @param p Parámetros. @return El texto. */
    std::string feedrateZDispenseCode(const PreprocessorParams& p) const;
    /** @brief Giro hacia adelante (`spindle_fwd_code`). @param p Parámetros. @return El texto. */
    std::string spindleFwdCode(const PreprocessorParams& p) const;
    /** @brief Giro hacia atrás (`spindle_rev_code`). @param p Parámetros. @return El texto. */
    std::string spindleRevCode(const PreprocessorParams& p) const;
    /** @brief Apagado del motor (`spindle_off_code`). @return El texto. */
    std::string spindleOffCode(const PreprocessorParams&) const { return "M05"; }
    /** @brief Espera tras el giro hacia adelante (`dwell_fwd_code`). @param p Parámetros. @return El texto. */
    std::string dwellFwdCode(const PreprocessorParams& p) const;
    /** @brief Espera tras el giro hacia atrás (`dwell_rev_code`). @param p Parámetros. @return El texto. */
    std::string dwellRevCode(const PreprocessorParams& p) const;
};

/**
 * @brief Busca un postprocesador por nombre (distingue mayúsculas, como el original).
 *
 * Los nombres son los de la tabla de este encabezado; si el nombre no existe devuelve `nullptr` y el generador avisa del
 * error (o, con el comando Tcl `drillcncjob`, falla como el `KeyError` del original).
 * @param name Nombre del postprocesador (los 20 de FlatCAM 2024.4: `default`, `GRBL_laser`, `grbl_11`, `Marlin`, ...).
 * @param flavor Versión de FlatCAM cuyo G-code se reproduce (`default` es igual en todas; solo cambia `GRBL_laser`).
 * @return El postprocesador, o `nullptr` si no existe.
 */
std::unique_ptr<Preprocessor> makePreprocessor(const std::string& name,
                                               GcodeFlavor flavor = GcodeFlavor::FlatCAM8_994);

}  // namespace flatcam
