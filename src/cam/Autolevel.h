/**
 * @file Autolevel.h
 * @brief Autonivelación del CNC Job (port de la parte de `FlatCAMCNCJob.py` que la arma): los puntos de sondeo en
 * grilla, las celdas de Voronoi de cada punto, el G-code de sondeo para MACH3/MACH4/LinuxCNC, el mapa de alturas y los
 * comandos que se le mandan a GRBL.
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appObjects/FlatCAMCNCJob.py`: `on_add_al_probepoints` (grilla), `generate_voronoi_geometry`
 * (celdas), `probing_gcode`, `import_height_map` y `on_grbl_jog`. La interfaz (panel, tabla, GRBL por puerto serie) está en
 * `gui/objects/CNCAutolevel.*`; este encabezado es solo el cálculo, sin Qt.
 *
 * ### Qué NO hace (igual que el original)
 * Aplicar la nivelación al G-code **no está hecho**: en el original `autolevell_*` son `pass` y "aplicar" solo muestra
 * "Finished autolevelling.". El G-code exportado no cambia. Es una mejora planeada para una versión posterior (sección 15
 * de AGENTS.md, ítem 1).
 *
 * ### Unidades
 * Las del CNC Job (mm o pulgadas); `mm` / `units` / `inches` lo indican donde importa.
 *
 * ### Verificación
 * `tests/tools/oracle_autolevel.py` ejecuta los métodos originales (grillas 4x4 con MACH3, 3x2 en pulgadas con LinuxCNC,
 * 1x3 bilineal con MACH4, 2x2 con GRBL, puntos a mano y el mapa de alturas): mismos puntos, celdas (área y límites) y
 * G-code; los comandos de avance, idénticos.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()`: el aviso del sondeo de LinuxCNC se escribe como comentario (el original lo
 * dejaba sin paréntesis, como órdenes que LinuxCNC rechaza) y el paso del avance manual sale como número (`5.0`, no la tupla
 * `(5.0,)`). Otras correcciones de esta función están en la interfaz (modo manual `(xmin, ymin)`, respuestas de GRBL).
 */
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/Shape.h"

namespace flatcam {

/**
 * @brief Un punto de sondeo (`al_voronoi_geo_storage[id]`).
 *
 * La altura es la que mide la sonda (o la que importa el mapa de alturas) y la celda de Voronoi es la zona de la placa
 * cuya Z se corrige con ella.
 */
struct ProbePoint {
    Point2D point;                ///< `point`: X,Y de la sonda, en las unidades del CNC Job.
    std::optional<Shape> cell;    ///< `geo`: la celda de Voronoi (vacío: `None`).
    double height{0.0};           ///< `height`: altura medida en ese punto (0 hasta que se importa el mapa).
};

/**
 * @brief `dec_format`: el valor escrito con @p dec decimales y vuelto a leer (redondeo de `printf`, no de `round`).
 * @param v Valor.
 * @param dec Decimales (`app.decimals`).
 * @return El valor redondeado.
 */
double decFormat(double v, int dec);

/**
 * @brief Los puntos de la grilla de `on_add_al_probepoints`, fila por fila desde abajo a la izquierda.
 *
 * El paso es `ancho / (cols - 1)` y `alto / (rows - 1)` (0 con una sola columna o fila); cada coordenada se redondea con
 * `decFormat()`.
 * @param b Límites de lo que corta (en las unidades del CNC Job).
 * @param rows Filas (de abajo hacia arriba).
 * @param cols Columnas (de izquierda a derecha).
 * @param decimals `app.decimals`.
 * @return Los puntos, redondeados, de a una fila por vez.
 */
std::vector<Point2D> autolevelGrid(const BoundingBox& b, int rows, int cols, int decimals);

/**
 * @brief `generate_voronoi_geometry`: la celda de cada punto (recortada a la caja de lo que corta agrandada 1 mm o
 * 0,039 pulgadas). Los puntos que no caen dentro de ninguna celda quedan sin celda.
 *
 * Si un punto cae en más de una celda (en el borde común) se queda con la última, como el original.
 * @param points Los puntos (se les completa `cell`).
 * @param b Límites de lo que corta.
 * @param mm Unidades en mm (`true`) o pulgadas.
 * @return `false` si GEOS no pudo armar el diagrama (el original corre los puntos al azar 1e-9 y lo vuelve a intentar; el
 *         port avisa).
 */
bool autolevelVoronoi(std::vector<ProbePoint>& points, const BoundingBox& b, bool mm);

/** @brief Los parámetros del G-code de sondeo (`probing_gcode`). */
struct ProbingGcodeParams {
    std::string controller{"MACH3"};  ///< `MACH3`, `MACH4`, `LinuxCNC` o `GRBL` (GRBL no genera G-code: se sondea directo).
    std::string units{"MM"};          ///< Unidades del CNC Job.
    std::string name;                 ///< Nombre del objeto.
    std::string version;              ///< Versión de FlatCAM que se declara en la cabecera.
    std::string versionDate;          ///< Fecha de esa versión.
    std::string timeStr;              ///< Texto de "Created on" (fecha ya formateada).
    double travelZ{2.0};              ///< `ptravelz_entry`: Z de viaje entre puntos.
    double probeDepth{-1.0};          ///< `pdepth_entry`: Z hasta la que baja la sonda (negativa).
    double probeFeedrate{120};        ///< `feedrate_probe_entry`: avance de la sonda.
    int decimals{4};                  ///< `app.decimals` (redondeo de X,Y antes de escribirlos).
    int coordsDecimals{4};            ///< `coords_decimals` (de las coordenadas).
    int frDecimals{2};                ///< `fr_decimals` (de los avances).
};

/**
 * @brief `probing_gcode`: el G-code que sondea cada punto y guarda las alturas en un archivo del controlador.
 *
 * Estructura: cabecera de comentarios (`(G-CODE GENERATED BY FLATCAM v... )`, "Name", "Type: Autolevelling Probing GCode",
 * "Units", "Created on"), `G21`/`G20`, `G90`, la orden de abrir el archivo (`M40` en MACH3 y MACH4, `(PROBEOPEN
 * a_probing_points_file.txt)` en LinuxCNC), `G0 Z{viaje}` y, por cada punto, `G0 X.. Y..`, la orden de sondeo (`G31` en MACH
 * o `G38.2` en LinuxCNC con `Z{profundidad} F{avance}`) y `G0 Z{viaje}`; cierra con `M41` o `(PROBECLOSE)` y `M2`.
 * @param points Los puntos (en las unidades del CNC Job).
 * @param p Parámetros.
 * @return El G-code (vacío con GRBL o un controlador desconocido).
 */
std::string autolevelProbingGcode(const std::vector<Point2D>& points, const ProbingGcodeParams& p);

/**
 * @brief `import_height_map`: cada línea `x y z` (o con comas) da la altura del punto con su número; los que faltan se
 * agregan con su X,Y.
 *
 * Las alturas se asignan **por orden** a los puntos de la grilla de FlatCAM (la línea 1 al punto 1, etc.), no por
 * coordenadas. Las líneas vacías se saltean.
 * @param lines Las líneas del archivo.
 * @param points Los puntos (por número, desde 1); se completan y se les pone la altura.
 * @return `false` si una línea no se pudo leer (el original falla ahí; lo anterior queda).
 */
bool autolevelImportHeightMap(const std::vector<std::string>& lines, std::vector<ProbePoint>& points);

/**
 * @brief `on_grbl_jog`: el comando de avance manual (`$J=G91 G21 X5.0 F100.0`).
 *
 * Con `reproduceOriginalBugs()` activo, como el original, `step` es una tupla (la coma al final de la línea) y el número
 * sale como `(5.0,)`; con las correcciones sale `5.0`. Con `origin` va primero a la Z de viaje y después a X0 Y0, ambos en
 * modo absoluto (`G90`).
 * @param direction `xplus`, `xminus`, `yplus`, `yminus`, `zplus`, `zminus` u `origin`.
 * @param step Paso.
 * @param feedrate Avance.
 * @param units `MM` o `IN` (elige `G21` o `G20`).
 * @param travelZ `cncjob_al_grbl_travelz`.
 * @return Los comandos (dos con `origin`; ninguno con una dirección desconocida).
 */
std::vector<std::string> grblJogCommands(const std::string& direction, double step, double feedrate,
                                         const std::string& units, double travelZ);

}  // namespace flatcam
