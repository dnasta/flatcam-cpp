/**
 * @file Fiducials.h
 * @brief Fiduciales: marcas de referencia en el cobre y sus aberturas en la máscara (port de
 * `ToolFiducials.add_fiducials` y `add_fiducials_geo`, `appTools/ToolFiducials.py`).
 *
 * ### Origen en el original
 * `ToolFiducials` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolFiducials.py`): `add_fiducials` calcula los puntos
 * (modo automático desde la caja del Gerber, o clics del usuario), `add_fiducials_geo` agrega las figuras a la
 * geometría sólida, de seguimiento y a una apertura del Gerber, y `add_soldermask_opening` arma la apertura
 * correspondiente en la máscara. Este núcleo cubre los puntos automáticos y `add_fiducials_geo`; la máscara y los clics
 * están en `gui/tools/FiducialsTool.*`.
 *
 * ### Unidades
 * mm (las del Gerber).
 *
 * ### Verificación
 * `tests/tools/oracle_fiducials.py` ejecuta `add_fiducials`, `add_fiducials_geo` y `add_soldermask_opening` originales
 * sobre el cobre de "luz de noche" (11 casos: las tres formas, los tres segundos puntos, márgenes 0 y negativo,
 * aperturas que ya existen, cruces superpuestas que fallan, la máscara): los mismos puntos, textos, polígonos, aperturas
 * (con los elementos agregados vértice por vértice) y geometría de seguimiento.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()` (`FiducialsFixed.*`): el número de la apertura nueva sale de `max()`
 * de los números como texto (ahora el máximo numérico, `Gerber::newApertureId`); si las cruces se unen en un solo
 * polígono el original falla (ahora se conservan); "Agregar abertura de máscara" sin fiduciales crea una apertura vacía
 * (ahora avisa); el seguimiento de los elementos de la cruz es el centroide del engrosado (ahora la línea); y la
 * apertura del tablero mide `size x size` aunque cada cuadrado mide `size / 2` (ahora la del cuadrado).
 */
#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/Shape.h"
#include "core/Types.h"
#include "parsers/Gerber.h"

namespace flatcam {

/** @brief Forma del fiducial (`fid_type_radio`). */
enum class FiducialType {
    Circular,  ///< `circular`: un círculo del tamaño.
    Cross,     ///< `cross`: una cruz de líneas del grosor dado.
    Chess      ///< `chess`: dos cuadrados en diagonal (tablero de ajedrez).
};

/**
 * @brief Los puntos del modo automático: las esquinas abajo a la izquierda y arriba a la derecha de la caja agrandada
 * el margen y, según @p second, arriba a la izquierda (`up`), abajo a la derecha (`down`) o ninguna (`no`), redondeadas
 * a @p decimals.
 *
 * La caja se agranda con esquinas en inglete (`buffer(margin)` con `JoinStyle::Mitre`); un margen negativo la achica.
 * @param b Límites del Gerber. @param margin Margen, en mm. @param second Segundo punto: `"up"`, `"down"` u otro valor
 * (sin segundo punto). @param decimals `app.decimals`. @param steps `gerber_circle_steps`.
 * @return Los puntos: abajo-izquierda, arriba-derecha y, si corresponde, el tercero.
 */
std::vector<Point2D> fiducialAutoPoints(const BoundingBox& b, double margin, const std::string& second,
                                        int decimals = 4, int steps = 64);

/** @brief El Gerber con los fiduciales. */
struct FiducialsGerber {
    ShapeList solid;                            ///< `unary_union` del cobre y los fiduciales.
    ShapeList follow;                           ///< Seguimiento: el del Gerber más las figuras de los fiduciales.
    std::map<std::string, Aperture> apertures;  ///< Aperturas, con los fiduciales en la que corresponde.
};

/**
 * @brief `add_fiducials_geo`: agrega un fiducial en cada punto, en la apertura del mismo tamaño si existe (C de @p size,
 * C de @p lineThickness para la cruz, R con la misma diagonal redondeada para el tablero) o en una nueva con el número
 * siguiente al mayor (el máximo numérico, desde 10; el original comparaba los números como texto).
 *
 * El círculo es `Point.buffer(size / 2)`; la cruz son dos líneas por punto engrosadas medio grosor (el largo de cada
 * línea se acorta medio grosor en cada extremo para que la cruz mida @p size); el tablero son dos cuadrados de lado
 * `size / 2` en diagonal.
 * @param g El Gerber (no se modifica). @param points Puntos. @param size Tamaño total, en mm. @param type Forma.
 * @param lineThickness Grosor de las líneas de la cruz, en mm. @param steps `gerber_circle_steps`.
 * @param decimals `app.decimals` (para comparar la diagonal de la apertura R).
 * @return El Gerber nuevo, o vacío si el original falla: con la cruz, si todas se unen en un solo polígono (`TypeError`
 * al recorrerlo); con las correcciones activas no falla.
 * @throws GeometryError Si GEOS falla.
 */
std::optional<FiducialsGerber> addFiducials(const Gerber& g, const std::vector<Point2D>& points, double size,
                                            FiducialType type, double lineThickness, int steps = 64, int decimals = 4);

}  // namespace flatcam
