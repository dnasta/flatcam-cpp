/**
 * @file PathOptimizer.h
 * @brief Orden de visita de los agujeros para reducir el recorrido de la máquina.
 *
 * ### Origen en el original
 * FlatCAM ordena los agujeros del taladrado con el solver de rutas de OR-Tools (`excellon_optimization_type = 'B'` o
 * `'M'`, en `camlib.py`: `CNCjob.excellon_tool_gcode_gen` y `generate_from_excellon_by_tool`) o con el vecino más cercano
 * propio del original (`'T'`, `optimized_travelling_salesman`). Este port no depende de OR-Tools.
 *
 * ### Desvío consciente
 * Decidido por el usuario: el optimizador es propio (`PathOptimizer`), así que el **orden** de los agujeros difiere del
 * `.nc` real del original (que usó OR-Tools); los agujeros, sus profundidades y las líneas fijas son los mismos y el
 * recorrido no supera en más de 10 % al de OR-Tools (con el taladro de "luz de noche": 828,6 mm contra 1.323,1 mm).
 * Los tests comparan el G-code como conjunto de líneas. Ver las secciones 7 y 11.5 de AGENTS.md.
 *
 * ### Unidades
 * Las de los puntos recibidos (mm de forma habitual); la clase solo calcula distancias euclídeas.
 */
#pragma once

#include <vector>

#include "core/Types.h"

namespace flatcam {

/**
 * @brief Optimizador de recorrido propio (reemplaza a OR-Tools en el taladrado).
 *
 * FlatCAM ordena los agujeros con el solver de rutas de OR-Tools. Este port usa un algoritmo propio y
 * determinista, sin dependencias: se parte de dos recorridos (vecino más cercano y orden del archivo), se mejora
 * cada uno con **2-opt** hasta que no se pueda acortar más y se elige el más corto. Por construcción nunca es más
 * largo que el orden del archivo. El resultado visita los mismos agujeros que el original, solo en otro orden.
 *
 * ### Algoritmo
 * 1. Candidato 1: vecino más cercano partiendo de `start`; en un empate gana el índice menor, así el resultado es
 *    determinista. Con coordenadas NaN ninguna distancia es menor que infinito y se toma el primer punto que queda.
 * 2. Candidato 2: el orden del archivo (`0, 1, 2, ...`), porque los CAD suelen exportarlo ya ordenado en barridos.
 * 3. Cada candidato se mejora con 2-opt sobre un camino **abierto** que parte de `start`: se invierte el tramo `[i, j]`
 *    mientras eso acorte el recorrido en más de 1e-12 (como máximo 200 barridos).
 * 4. Gana el de menor longitud (en un empate, el del vecino más cercano).
 *
 * @note El costo es cuadrático por barrido: con 20.000 agujeros el 2-opt tarda unos 29 s (mejora pendiente, sección 14
 *       de AGENTS.md).
 *
 * @code
 * std::vector<flatcam::Point2D> holes = {{10, 0}, {0, 0}, {5, 0}};
 * auto order = flatcam::PathOptimizer::order(holes, {0, 0});   // índices de holes, p. ej. {1, 2, 0}
 * double mm = flatcam::PathOptimizer::pathLength(holes, order, {0, 0});
 * @endcode
 */
class PathOptimizer {
public:
    /**
     * @brief Calcula un orden de visita corto para los puntos dados.
     *
     * No lanza excepciones; con una lista vacía devuelve una lista vacía.
     * @param points Puntos a visitar (por ejemplo, los agujeros de una herramienta), en las unidades del trabajo.
     * @param start Posición de la que parte la máquina (no forma parte de los puntos a visitar): el X,Y de cambio de
     *        herramienta, o (0, 0).
     * @return Índices de @p points en el orden en que conviene visitarlos; es una permutación de `0..n-1`.
     */
    static std::vector<std::size_t> order(const std::vector<Point2D>& points, const Point2D& start);

    /**
     * @brief Longitud del recorrido que parte de @p start y visita los puntos en el orden indicado.
     *
     * El camino es abierto: no suma la vuelta al punto de partida.
     * @param points Puntos.
     * @param order Orden de visita (índices de @p points; todos deben ser válidos).
     * @param start Punto de partida.
     * @return Distancia total recorrida, en las unidades de los puntos.
     */
    static double pathLength(const std::vector<Point2D>& points, const std::vector<std::size_t>& order,
                             const Point2D& start);
};

}  // namespace flatcam
