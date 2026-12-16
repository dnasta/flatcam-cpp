/**
 * @file Calibration.h
 * @brief Calibración (port de las cuentas de `appTools/ToolCalibration.py`): el G-code de verificación de los cuatro
 * puntos, los factores de escala e inclinación a partir de lo medido y los puntos escalados o inclinados.
 *
 * ### Origen en el original
 * `ToolCalibration` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolCalibration.py`): `gcode_header` y
 * `generate_verification_gcode` arman el G-code que lleva la fresa por cuatro puntos para medir el desvío de la máquina;
 * `calculate_factors` deduce la escala y la inclinación; `on_scale_button` y `on_skew_button` aplican esos factores a
 * los puntos; `check_points` valida los cuatro clics. La tabla, los clics y el objeto `<objeto>_calibrated` están en
 * `gui/tools/CalibrationTool.*` (sin atajo: el `install` del original dice Alt+E, pero `keyPressEvent` no lo usa).
 *
 * ### Unidades
 * Las de la aplicación (`units`: `MM` o `IN`); los desvíos medidos se escriben en esas unidades.
 *
 * ### Verificación
 * `tests/tools/oracle_calibration.py` ejecuta los métodos originales en 7 escenarios (los dos órdenes del segundo punto,
 * Z cero con X,Y de cambio en pulgadas, factores con y sin lo medido, escalar e inclinar encadenados, una división por
 * cero y 2 decimales): campos, puntos y G-code idénticos.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos (`CalibrationFixed.*`): calibrar un Excellon falla siempre; los factores comparan el desvío medido con la
 * coordenada del objetivo (ahora cada factor sale de un desvío escrito y distinto de 0); la inclinación en Y suma el
 * origen (ahora el desvío tal cual); un punto con la X o la Y del origen divide por cero y corta (ahora ese factor
 * queda sin calcular); un clic sobre dos figuras agrega dos puntos y el botón derecho con cuatro puntos no hace nada
 * (GUI); y el G-code de verificación no lleva ningún `F` en los `G01` (GRBL: `error:22`; ahora cada `G01 Z` lleva
 * `CalibrationGcodeParams::feedrateZ`).
 */
#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "core/Types.h"

namespace flatcam {

/** @brief Los cuatro puntos (`click_points`): abajo a la izquierda, abajo a la derecha, arriba a la izquierda y arriba
 *  a la derecha. */
using CalibrationPoints = std::array<Point2D, 4>;

/** @brief Los parámetros del G-code de verificación. */
struct CalibrationGcodeParams {
    std::string units{"MM"};           ///< `app.defaults['units']` en mayúsculas.
    double travelZ{2.0};               ///< Z de viaje.
    double toolchangeZ{15.0};          ///< Z de cambio de herramienta.
    double verificationZ{0.1};         ///< Z de verificación.
    std::vector<double> toolchangeXy;  ///< X,Y de cambio (vacío: no hay).
    bool zeroZ{false};                 ///< "Z cero" (`zeroz_cb`).
    std::string secondPoint{"tl"};     ///< `tl` o `br`.
    int decimals{4};                   ///< `app.decimals`.
    std::string version;               ///< Versión de FlatCAM.
    std::string versionDate;           ///< Su fecha.
    std::string timeStr;               ///< "Created on".
    std::string name;                  ///< "Verification GCode for FlatCAM Calibration Tool", traducido.
    double feedrateZ{60.0};            ///< Avance de las bajadas (corregido: el original no escribe ningún F).
};

/**
 * @brief `gcode_header` + `generate_verification_gcode`.
 *
 * Escribe la cabecera (comentarios, `G20`/`G21`, `G90`, `G17`, `G94`), con "Z cero" la secuencia de poner Z en cero
 * (`M5`, subida, X,Y de cambio, pausas `M0`) y después visita los puntos: el primero, luego (`tl`) el de arriba a la
 * izquierda y el de abajo a la derecha, o (`br`) al revés, y el cuarto; en cada uno baja a la Z de verificación y para
 * con `M0`. Termina en (0, 0), a la Z de cambio y con `M2`.
 * @param pts Los puntos. @param p Parámetros. @return El G-code (sin salto de línea final).
 */
std::string calibrationGcode(const CalibrationPoints& pts, const CalibrationGcodeParams& p);

/** @brief Lo que `calculate_factors` escribe en los campos (vacío: no los toca). */
struct CalibrationFactors {
    std::optional<double> scaleX;  ///< Escala en X.
    std::optional<double> scaleY;  ///< Escala en Y.
    std::optional<double> skewX;   ///< Inclinación en X (grados).
    std::optional<double> skewY;   ///< Inclinación en Y (grados).
    bool failed{false};            ///< Una división por cero cortó la cuenta (lo anterior queda escrito).
};

/**
 * @brief `calculate_factors`.
 *
 * Con las correcciones activas: `scaleX = brDx / (br.x - origen.x) + 1`, `scaleY = tlDy / (tl.y - origen.y) + 1`,
 * `skewX = atan(tlDx / (tl.y - origen.y))` y `skewY = atan(brDy / (br.x - origen.x))` (en grados), cada uno solo si su
 * desvío está escrito y es distinto de 0 y el divisor no es 0.
 * @param pts Los puntos.
 * @param topLeftDx Delta medido en X del punto de arriba a la izquierda (vacío: el campo no es un número).
 * @param topLeftDy Ídem en Y. @param botRightDx Delta en X del de abajo a la derecha. @param botRightDy Ídem en Y.
 * @param decimals `app.decimals` (para comparar contra la coordenada redondeada, como el original).
 * @return Los factores.
 */
CalibrationFactors calibrationFactors(const CalibrationPoints& pts, std::optional<double> topLeftDx,
                                      std::optional<double> topLeftDy, std::optional<double> botRightDx,
                                      std::optional<double> botRightDy, int decimals);

/** @brief `on_scale_button`: los puntos escalados desde el primero. @param pts Puntos. @param sx Factor en X.
 *  @param sy Factor en Y. @return Los puntos nuevos. */
CalibrationPoints calibrationScale(const CalibrationPoints& pts, double sx, double sy);

/** @brief `on_skew_button`: los puntos inclinados desde el primero. @param pts Puntos. @param ax Grados en X.
 *  @param ay Grados en Y. @return Los puntos nuevos. */
CalibrationPoints calibrationSkew(const CalibrationPoints& pts, double ax, double ay);

/** @brief El valor redondeado como el original (lo escribe con @p decimals cifras y lo vuelve a leer).
 *  @param v Valor. @param decimals Decimales. @return El valor redondeado. */
double calibrationRound(double v, int decimals);

}  // namespace flatcam
