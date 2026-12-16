/**
 * @file ArcMath.h
 * @brief Funciones matemáticas de arcos y círculos portadas de `camlib.py`.
 *
 * Son las funciones sueltas `arc`, `arc2`, `arc_angle`, `three_point_circle`, `distance` y `distance_euclidian` del
 * módulo `camlib.py`. Las usan el parser de Gerber (arcos G02/G03 de los trazos y regiones), el de Excellon, HPGL2 y
 * las herramientas que dibujan arcos (CutOut, editores).
 *
 * A diferencia del resto de la API pública (que usa grados), **los ángulos de este módulo están en radianes**, igual
 * que en `camlib.py`.
 */
#pragma once

#include <optional>
#include <vector>

#include "Types.h"

namespace flatcam {

/**
 * @brief Círculo calculado a partir de tres puntos de su circunferencia.
 *
 * Es el resultado de @ref threePointCircle (en Python: la tupla `(center, radius, T[0])`).
 */
struct Circle3P {
    Point2D center;    ///< Centro del círculo, en las unidades de los puntos de entrada.
    double radius{0};  ///< Radio (siempre positivo salvo error numérico), en las mismas unidades.
    double t{0};       ///< Parámetro `T[0]` de la solución: posición del centro sobre la mediatriz de p1-p2 (se conserva por compatibilidad con camlib).
};

/**
 * @brief Genera los puntos de un arco (port de `camlib.arc`).
 *
 * El arco se aproxima con segmentos rectos; la cantidad de segmentos es proporcional al ángulo
 * barrido (`ceil(angulo / 2*pi * stepsPerCircle)`), con un mínimo de 2. Los puntos quedan equiespaciados en ángulo.
 *
 * Si el arco es antihorario y `stop <= start`, a `stop` se le suma una vuelta (2*pi); si es horario y
 * `stop >= start`, se le resta una vuelta. Por eso un arco con `start == stop` da una **circunferencia completa**
 * (como en el original), no un arco vacío.
 *
 * @param center Centro del arco.
 * @param radius Radio, en las unidades del centro.
 * @param start Ángulo inicial, en radianes (medido desde el eje X, antihorario positivo).
 * @param stop Ángulo final, en radianes.
 * @param direction Sentido de giro.
 * @param stepsPerCircle Segmentos para representar una circunferencia completa (en FlatCAM, `steps_per_circle`;
 *        el valor habitual de las opciones es 64).
 * @return Puntos del arco, desde el inicial hasta el final (ambos incluidos); al menos 3 puntos.
 * @note Desvío consciente: un ángulo enorme o no finito (que en Python daría una lista gigantesca o un error) se
 *       limita a 1000 vueltas para evitar un comportamiento indefinido al convertir a `int`.
 */
std::vector<Point2D> arc(const Point2D& center, double radius, double start, double stop,
                         ArcDirection direction, int stepsPerCircle);

/**
 * @brief Arco definido por sus extremos y su centro (port de `camlib.arc2`).
 *
 * El radio se toma como la distancia del centro a @p p1; no se comprueba que @p p2 esté a esa misma distancia (si no
 * lo está, el arco termina en el ángulo de @p p2 pero con el radio de @p p1). Los ángulos salen de `atan2`.
 * @param p1 Punto inicial.
 * @param p2 Punto final (solo se usa su ángulo respecto del centro).
 * @param center Centro.
 * @param direction Sentido de giro.
 * @param stepsPerCircle Segmentos por circunferencia completa (ver `arc`).
 * @return Puntos del arco (los de `arc`).
 */
std::vector<Point2D> arc2(const Point2D& p1, const Point2D& p2, const Point2D& center,
                          ArcDirection direction, int stepsPerCircle);

/**
 * @brief Ángulo barrido por un arco (port de `camlib.arc_angle`).
 *
 * Aplica la misma normalización de vueltas que `arc`, de modo que `start == stop` da 2*pi.
 * @param start Ángulo inicial, en radianes.
 * @param stop Ángulo final, en radianes.
 * @param direction Sentido de giro.
 * @return Ángulo positivo barrido, en radianes (entre 0 exclusivo y 2*pi inclusive para ángulos de entrada normales).
 */
double arcAngle(double start, double stop, ArcDirection direction);

/**
 * @brief Círculo que pasa por tres puntos (port de `camlib.three_point_circle`).
 *
 * Resuelve la intersección de las mediatrices de p1-p2 y p2-p3 con la regla de Cramer, con las mismas matrices que el
 * original (para reproducir sus redondeos). La usa HPGL2 (`AT`) y el editor de Geometría (arco por tres puntos).
 * @param p1 Primer punto.
 * @param p2 Segundo punto.
 * @param p3 Tercer punto.
 * @return El círculo, o `std::nullopt` si los puntos son colineales (determinante exactamente cero). Con puntos casi
 *         colineales el determinante no es cero y el radio sale enorme.
 */
std::optional<Circle3P> threePointCircle(const Point2D& p1, const Point2D& p2, const Point2D& p3);

/**
 * @brief Distancia entre dos puntos (port de `camlib.distance`).
 * @param a Primer punto.
 * @param b Segundo punto.
 * @return Distancia euclídea, en las unidades de los puntos.
 */
double distance(const Point2D& a, const Point2D& b);

/**
 * @brief Distancia euclídea entre `(x1, y1)` y `(x2, y2)` (port de `camlib.distance_euclidian`).
 *
 * Es la misma cuenta que `distance` pero con las coordenadas sueltas, como la recibe el original.
 * @param x1 X del primer punto.
 * @param y1 Y del primer punto.
 * @param x2 X del segundo punto.
 * @param y2 Y del segundo punto.
 * @return Distancia euclídea.
 */
double distanceEuclidian(double x1, double y1, double x2, double y2);

}  // namespace flatcam
