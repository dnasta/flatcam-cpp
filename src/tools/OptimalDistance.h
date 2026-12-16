/**
 * @file OptimalDistance.h
 * @brief Óptimo: la distancia mínima entre las figuras de cobre de un Gerber (port de `ToolOptimal.find_minimum_distance`,
 * `appTools/ToolOptimal.py`), para elegir la fresa de aislamiento.
 *
 * ### Origen en el original
 * `ToolOptimal.find_minimum_distance` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolOptimal.py`): une todas las
 * figuras sólidas del Gerber, recorre cada par de polígonos con `distance` y `nearest_points` de Shapely y agrupa los
 * pares por distancia redondeada. La menor distancia es el diámetro máximo de fresa que entra entre dos figuras.
 *
 * ### Unidades
 * Distancias y puntos en las unidades del Gerber (mm de forma habitual), redondeados a `decimals` cifras.
 *
 * ### Verificación
 * `tests/tools/oracle_optimal.py` ejecuta el original sobre el cobre de "luz de noche" (con 4 y 2 decimales), el logo
 * del dosificador y un contorno de un solo polígono: la misma mínima, la misma cantidad, los mismos puntos y la misma
 * lista de las demás distancias.
 *
 * ### Errores del original
 * No hay ninguno que se corrija acá.
 */
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "core/Types.h"
#include "parsers/Gerber.h"

namespace flatcam {

/**
 * @brief Las distancias entre las figuras.
 *
 * El mapa está ordenado por distancia creciente: `distances.begin()` es la mínima.
 */
struct OptimalResult {
    bool onePolygon{false};  ///< El cobre es un solo polígono: no hay distancias ("The Gerber object has one Polygon").
    /** @brief Cada distancia (redondeada) con los pares de puntos más cercanos (redondeados) donde aparece. */
    std::map<double, std::vector<std::pair<Point2D, Point2D>>> distances;
};

/**
 * @brief Une las figuras sólidas válidas de todas las aperturas (`MultiPolygon(...).buffer(0)`) y mide la distancia
 * entre cada par de polígonos, con @p decimals cifras (las distancias y los puntos).
 *
 * Las aperturas se recorren en `Gerber::apertureOrder()`; las figuras inválidas se descartan. Si la unión no se
 * parte en polígonos (un solo polígono, o nada), se marca `onePolygon` y no se mide ninguna distancia, como el original
 * (que no puede recorrer un `Polygon`).
 *
 * @param g El Gerber. @param decimals "Precisión": cifras decimales para redondear las distancias y los puntos.
 * @return Las distancias, agrupadas por valor redondeado; los pares sin puntos más cercanos se saltean.
 * @throws GeometryError Si GEOS falla al unir o medir.
 * @note Es cuadrático en la cantidad de polígonos (todos los pares), como el original.
 */
OptimalResult findMinimumDistances(const Gerber& g, int decimals);

/**
 * @brief Un par de puntos como lo escribe el original: `str(p1) + ", " + str(p2)`, por ejemplo
 * `(1.2345, -3.0), (1.4, -3.0)`.
 * @param pair Los puntos (cada coordenada se escribe como `repr()` de un `float` de Python). @return El texto.
 */
std::string pyPointPair(const std::pair<Point2D, Point2D>& pair);

}  // namespace flatcam
