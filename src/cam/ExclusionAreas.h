/**
 * @file ExclusionAreas.h
 * @brief Áreas de exclusión: zonas que los viajes del G-code esquivan o pasan por encima (port de `ExclusionAreas` de
 * `appCommon/Common.py`).
 *
 * ### Origen en el original
 * `ExclusionAreas.travel_coordinates`, `nearest_point` y `farthest_point` (`reference/FlatCAM_2024_4/FlatCAM/appCommon/
 * Common.py`), que usan `CNCjob.excellon_tool_gcode_gen` y `geometry_tool_gcode_gen` (`camlib.py`) para los viajes
 * rápidos entre agujeros y entre trazados. La interfaz (agregar áreas con el mouse, tabla, borrar) está en
 * `gui/ExclusionAreasManager.*`; este encabezado es solo el cálculo, sin Qt.
 *
 * ### Unidades
 * Las del trabajo (mm de forma habitual). El agrandado de cada área es `tooldia / 2 + 0,1` mm, o
 * `tooldia / 2 + 0,00393701` pulgadas con `inches = true`.
 *
 * ### Verificación
 * `tests/tools/oracle_exclusion.py` toma de `Common.py` con `ast` los tres métodos originales; `oracle_geometry_modes.py`
 * suma 5 escenarios (por encima, alrededor, dos áreas, profundidad múltiple, sin cruce) y `oracle_drill.py` 3 corridas del
 * taladro del usuario con áreas: idénticos al original.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()` en `ExclusionAreas::travelCoordinates`: un viaje que empieza o termina
 * **dentro** del área agrandada (un agujero o un trazado a menos de `tooldia / 2 + 0,1` del área) cortaba su contorno una
 * sola vez, el original lo tomaba por un simple toque y pasaba en línea recta por el área; y un tramo que corre sobre el
 * contorno (áreas no convexas) hacía fallar al original al iterar un `LineString` (el port original lo ignora). Con las
 * correcciones ese inicio o final es la entrada o la salida y los tramos sobre el contorno aportan sus puntos.
 */
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/Shape.h"

namespace flatcam {

/**
 * @brief Un área de exclusión (`exclusion_areas_storage[i]`).
 *
 * El original guarda un diccionario con `shape`, `strategy`, `overz` y `obj_type`; esta estructura tiene los mismos campos.
 */
struct ExclusionArea {
    std::string objType{"excellon"};  ///< Objeto desde el que se agregó: `"excellon"` o `"geometry"` (solo el color).
    Shape shape;                      ///< Zona (rectángulo o polígono), en las unidades del trabajo.
    std::string strategy{"over"};     ///< `"over"` (pasar por encima, a @ref overZ) o `"around"` (rodearla).
    double overZ{1.0};                ///< Z con que se pasa por encima (`overz`); solo se usa con `"over"`.
};

/**
 * @brief Un tramo del viaje: el punto y, si hay que subir, la Z (`[overz o None, (x, y)]`).
 *
 * El generador de G-code emite, para cada elemento, un rápido hasta @ref point (a la Z de viaje normal si @ref z no tiene
 * valor, o a @ref z si lo tiene).
 */
struct ExclusionTravel {
    std::optional<double> z;  ///< Z a la que se sube en el punto (nada: la Z de viaje normal).
    Point2D point;            ///< Punto.
};

/**
 * @brief Cálculo de los viajes que respetan las áreas de exclusión.
 *
 * Clase sin estado: todo se pasa por parámetro.
 *
 * @code
 * flatcam::ExclusionArea a;
 * a.shape = flatcam::Shape::polygon({{0, 0}, {10, 0}, {10, 10}, {0, 10}});
 * a.strategy = "around";
 * auto path = flatcam::ExclusionAreas::travelCoordinates({a}, {-5, 5}, {15, 5}, 0.8);
 * // path: vértices del contorno agrandado por el camino más corto y, al final, (15, 5)
 * @endcode
 */
class ExclusionAreas {
public:
    /**
     * @brief Viaje de @p start a @p end que esquiva las áreas (`travel_coordinates`).
     *
     * Cada área se agranda medio diámetro de herramienta más 0,1 mm (o 0,00393701 pulgadas), con esquinas en inglete, y se
     * recorren de la más cercana a la más lejana al punto de partida (orden estable). Si el tramo cruza el contorno: con
     * "over" se sube a la Z del área al entrar y se baja al salir; con "around" se rodea el contorno por el camino más
     * corto entre los vértices alcanzables (los que se ven en línea recta desde el inicio y desde el final sin cruzar el
     * área). Después de cada área el tramo que sigue parte de su punto de salida. Sin áreas, el viaje es directo (un solo
     * punto).
     *
     * Rarezas del original que se mantienen: con empates de distancia gana el último punto (`dist <= old_dist` en
     * `nearest_point`, `dist >= old_dist` en `farthest_point`); si con "around" ningún vértice es alcanzable, el original
     * falla (`index(None)`) y el port saltea esa área.
     * @param areas Áreas.
     * @param start Punto de partida.
     * @param end Destino.
     * @param tooldia Diámetro de la herramienta (en las unidades del trabajo).
     * @param inches Si las unidades son pulgadas.
     * @return Los puntos del viaje, terminando en @p end.
     * @throws GeometryError Si GEOS falla en una operación (agrandado, intersección).
     */
    static std::vector<ExclusionTravel> travelCoordinates(const std::vector<ExclusionArea>& areas, const Point2D& start,
                                                          const Point2D& end, double tooldia, bool inches = false);
};

}  // namespace flatcam
