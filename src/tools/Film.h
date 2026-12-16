/**
 * @file Film.h
 * @brief Film (port de `appTools/ToolFilm.py`): el SVG de la película positiva o negativa de un objeto dentro de la
 * caja de otro (`export_positive`, `export_negative` y `Geometry.export_svg`), con escala, inclinación y espejo, y el
 * perforado de los pads (`generate_positive_punched_film`).
 *
 * ### Origen en el original
 * `ToolFilm.on_film_creation` y los `generate_positive_film`, `generate_negative_film`, `export_negative`,
 * `export_positive` y `generate_positive_punched_film` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolFilm.py`), más
 * `Geometry.export_svg` (`camlib.py`). Acá solo está la parte de geometría y texto del SVG; el PNG y el PDF se dibujan
 * con QtSvg a partir de ese mismo SVG en `gui/tools/FilmTool.*` (desvío consciente: el original usa svglib y
 * reportlab; mismo tamaño en puntos, 72 dpi, fondo blanco, misma hoja y mismo desplazamiento).
 *
 * ### Unidades
 * Las del objeto (`uom`, `mm` o `in`); el borde de la positiva es 1 mm o 0,0393701 pulgadas.
 *
 * ### Verificación
 * `tests/tools/oracle_film.py` ejecuta `on_film_creation` original completo sobre "luz de noche" y
 * `tests/data/film/pads.gbr` (14 casos: negativa y positiva, escala, inclinación con cada referencia, espejo, PNG con
 * otra densidad, PDF, una Geometría como caja, sin caja, perforado con Excellon y con pads, y sus fallas). Con GEOS 3.11
 * los SVG grandes salen idénticos byte por byte y los chicos a menos de 1e-12; con 3.12 y 3.15 cambia el vértice
 * inicial de algunos anillos (se compara sin los trayectos).
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()` (`FilmFixed.*`): el SVG lleva `b'` y `'` (el `str()` de un `bytes`);
 * un objeto de un solo polígono no se recolorea y la negativa mete el rectángulo dentro del `<path>`; en `export_svg`
 * cada transformación parte de la geometría original (ahora se acumulan, como en la caja); la caja se escala desde su
 * esquina y la geometría desde su centro (la película quedaba corrida respecto del `viewBox`); en PNG la relación de
 * densidades se suma al factor (ahora lo multiplica); el perforado con pads falla con regiones, macros y P; el
 * perforado con Excellon usaba `MultiPolygon` de figuras superpuestas (GEOS falla); y el Gerber `_punched` salía 25,4
 * veces más grande (GUI).
 */
#pragma once

#include <optional>
#include <string>

#include "core/Shape.h"
#include "parsers/Gerber.h"

namespace flatcam {

/** @brief Los parámetros de la película (los de `generate_*_film` y `export_*`). */
struct FilmOptions {
    bool negative{true};                ///< Negativa (`neg`) o positiva.
    double strokeFactor{0.0};           ///< `scale_stroke_factor` (0 o menos: 0,01).
    double scaleX{1.0};                 ///< Escala en X (1: sin escalar).
    double scaleY{1.0};                 ///< Escala en Y.
    std::optional<double> skewX;        ///< Inclinación en X en grados (vacío: `None`).
    std::optional<double> skewY;        ///< Inclinación en Y.
    std::string skewReference{"center"};  ///< `center`, `topleft`, `bottomleft`, `topright` o `bottomright`.
    std::string mirror;                 ///< `x`, `y`, `both` o vacío.
    std::string fileType{"svg"};        ///< `svg`, `png` o `pdf`.
    double pngDpi{96};                  ///< `png_dpi_spinner`.
    double screenDpi{96};               ///< `logicalDotsPerInch` de la primera pantalla.
    double boundary{1.0};               ///< Borde negro de la negativa, en las unidades del objeto.
    std::string color{"#000000"};       ///< Color de la positiva (`tools_film_color`).
    std::string opacity{"1.0"};         ///< `str(opacity_val)`.
};

/** @brief El resultado: el SVG y lo que se usa para el PDF. */
struct FilmResult {
    std::string svg;           ///< El documento (`doc.toprettyxml()`).
    BoundingBox bounds;        ///< Límites de la caja transformada (`my_canvas.translate(bounds[0], bounds[1])`).
    double width{0};           ///< Ancho del SVG con el borde, en las unidades del objeto.
    double height{0};          ///< Alto.
};

/**
 * @brief `make_negative_film` / `make_positive_film` hasta el texto del SVG.
 *
 * Transforma la caja (escala desde su esquina inferior izquierda, inclinación con la referencia elegida, espejo) y la
 * geometría del objeto igual, arma el `<svg>` con el `viewBox` de la caja y pinta las figuras (blanco sobre un
 * rectángulo negro en la negativa; el color y la opacidad dados en la positiva).
 * @param obj Las figuras del objeto (`flatten()`, o la geometría de las herramientas de una Geometría).
 * @param box Las figuras de la caja.
 * @param boxBounds `box.bounds()`.
 * @param uom `obj.units.lower()`.
 * @param o Los parámetros.
 * @return El SVG.
 * @throws GeometryError Si GEOS falla en alguna transformación.
 */
FilmResult filmSvg(const ShapeList& obj, const ShapeList& box, const BoundingBox& boxBounds, const std::string& uom,
                   const FilmOptions& o);

/**
 * @brief `MultiPolygon(film.solid_geometry).difference(MultiPolygon(exc.solid_geometry))`: la película perforada con los
 * agujeros de un Excellon. Con las correcciones activas se unen antes las dos listas.
 * @param film El cobre. @param drills Los agujeros. @return Lo perforado.
 * @throws GeometryError Si GEOS falla.
 */
Shape filmPunchExcellon(const ShapeList& film, const ShapeList& drills);

/**
 * @brief El perforado con el centro de los pads: discos de `punchSize` en el punto de cada pad.
 *
 * Falla (con `error` = `size`) si el agujero no es menor que alguna apertura (C: su tamaño; R y O: ancho o alto; P y
 * macros con las correcciones: la medida menor de su figura) y con `same` si el resultado no difiere del cobre. Con el
 * comportamiento del original, P, macros y regiones hacen fallar con `keyerror`.
 * @param g El Gerber. @param punchSize El diámetro del agujero, en las unidades del objeto.
 * @param error Si falla: `size` (el agujero no entra en una apertura), `same` (no cambió nada) o `keyerror`.
 * @return Lo perforado (vacío si falla).
 */
std::optional<Shape> filmPunchPads(const Gerber& g, double punchSize, std::string& error);

}  // namespace flatcam
