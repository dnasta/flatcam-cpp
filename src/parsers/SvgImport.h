/**
 * @file SvgImport.h
 * @brief Importar SVG (port de `appParsers/ParseSVG.py`, de `Geometry.import_svg` y `Gerber.import_svg`, y del
 * intérprete de trayectos de la biblioteca `svg.path` 7.1 que usa el original).
 *
 * ### Origen en el original
 * `appParsers/ParseSVG.py` (`svgparse_*`, `getsvggeo`, `getsvgtext`, `parse_svg_transform`, `parse_svg_point_list`) y los
 * métodos `import_svg` de `Geometry` y `Gerber` en `camlib.py` / `ParseGerber.py`. El original lee el XML con `lxml`;
 * acá hay un lector XML mínimo (`parseXml`) y un intérprete propio de trayectos (`parseSvgPath`).
 *
 * ### Unidades
 * En el original, un SVG se interpreta en unidades de usuario (1 px = 1 unidad) y el factor del `viewBox` escala el
 * ancho y el alto. Con las correcciones activas, las unidades físicas de `width`/`height`/atributos (`mm`, `cm`, `in`,
 * `pt`...) se pasan a unidades de usuario como dice SVG y, si el alto o el ancho las tienen, el resultado queda en mm
 * (`SvgImportResult::millimeters`).
 *
 * ### Rarezas del original (AGENTS.md 11.12 u) y correcciones (sección 14; `SvgImportFixed.*`)
 * Con `reproduceOriginalBugs()` encendido se reproducen: el inicio de cada `Line` no se multiplica por el factor del
 * `viewBox`; un trayecto abierto igual se convierte en polígono; `matrix(a,b,c,d,e,f)` se pasa traspuesta a Shapely;
 * un `rect` con `rx`/`ry` falla; el ancho y el alto del `rect` no llevan el factor; `parse_svg_point_list` corta el
 * texto equivocado y multiplica la X dos veces; los `defs` también se importan; como Gerber, los agujeros pasan a
 * ser polígonos aparte, cualquier línea falla y al final queda el `Polygon()` vacío inicial; los textos no se importan nunca.
 * Con el interruptor apagado (la aplicación) todo eso está corregido. Además, en los dos modos hay protecciones
 * propias: anidamiento de grupos o `use` circular acotado a 1.000 niveles (el original da `RecursionError`), pasos de
 * arcos y curvas acotados y un arco de radio ínfimo es un tramo recto.
 */
#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/Shape.h"

namespace flatcam {
class FontParser;
}

namespace flatcam {

/** @brief Un elemento de un documento XML (lo mínimo que hace falta para leer un SVG). */
struct XmlElement {
    std::string tag;                                         ///< Nombre local (sin prefijo ni espacio de nombres).
    std::vector<std::pair<std::string, std::string>> attrs;  ///< Atributos, con su nombre tal como están.
    std::vector<XmlElement> children;                        ///< Elementos hijos (sin textos ni comentarios).
    std::string text;                                        ///< Texto antes del primer hijo.
    /**
     * @brief Valor de un atributo.
     * @param name Nombre del atributo, tal como está escrito (con su prefijo, si lo tiene).
     * @return El valor, o vacío (`std::nullopt`) si no está.
     */
    std::optional<std::string> get(const std::string& name) const;
};

/**
 * @brief Lee un documento XML: elementos, atributos (con entidades), texto; saltea la declaración, `DOCTYPE`,
 * comentarios e instrucciones.
 * Los comentarios XML se saltean (lxml los cuenta como hijos y el original falla en ese caso).
 * @param text El documento. @param error Mensaje si falla (se escribe solo cuando falla).
 * @return El elemento raíz, o vacío si el XML está mal formado.
 * @note El anidamiento está acotado a 1.000 niveles.
 */
std::optional<XmlElement> parseXml(const std::string& text, std::string& error);

/**
 * @brief Un tramo de un trayecto SVG (`svg.path.Move`, `Line`, `Close`, `CubicBezier`, `QuadraticBezier`, `Arc`).
 *
 * Según @ref kind solo se usan algunos campos: `Line` y `Close` usan `start` y `end`; `Quadratic` agrega `c1`;
 * `Cubic` agrega `c1` y `c2`; `Arc` usa `radius`, `rotation`, `large`, `sweep` y la parametrización de centro.
 */
struct SvgSegment {
    /** @brief Tipo de tramo. */
    enum class Kind { Move, Line, Close, Cubic, Quadratic, Arc };
    Kind kind{Kind::Line};  ///< Tipo.
    Point2D start;          ///< Inicio.
    Point2D end;            ///< Fin.
    Point2D c1;             ///< Primer punto de control (o el único de la cuadrática).
    Point2D c2;             ///< Segundo punto de control.
    Point2D radius;         ///< Radios del arco.
    double rotation{0};     ///< Rotación del arco en grados.
    bool large{false};      ///< Bandera de arco grande.
    bool sweep{false};      ///< Bandera de sentido.
    // Parametrización del arco (`_parameterize`).
    bool parameterized{false};  ///< Si se calculó el centro (no lo hace si empieza y termina igual o un radio es 0).
    Point2D center;             ///< Centro.
    double theta{0};            ///< Ángulo inicial en grados.
    double delta{0};            ///< Barrido en grados.
    double radiusScale{1};      ///< Escala de los radios (si no alcanzaban).
    /** @brief Punto en la posición @p t (0 a 1), como `point()`. @param t Posición. @return El punto. */
    Point2D point(double t) const;
    /**
     * @brief Largo aproximado, como `length(error)` de `svg.path`.
     * @param error Error admitido (se subdivide hasta que la diferencia sea menor).
     * @return El largo en unidades de usuario.
     */
    double length(double error) const;
};

/**
 * @brief Interpreta el atributo `d` de un trayecto, como `svg.path.parse_path`.
 *
 * Entiende `M m L l H h V v C c S s Q q T t A a Z z` con coordenadas relativas y absolutas y las repeticiones
 * implícitas de comandos.
 * @param d El texto. @param error Mensaje si no es válido (`InvalidPathError`).
 * @return Los tramos, o vacío si falla.
 */
std::optional<std::vector<SvgSegment>> parseSvgPath(const std::string& d, std::string& error);

/** @brief Resultado de leer un SVG: las figuras y los avisos de lo que no se pudo importar. */
struct SvgImportResult {
    bool ok{false};        ///< Si se pudo leer.
    std::string error;     ///< El error, si no.
    ShapeList geometry;    ///< Las figuras (ya invertidas en Y y corridas el alto, como `flip=True`), en unidades de usuario o mm.
    /**
     * @brief Si algún `tspan` sin hijos tiene un padre sin `style`: `getsvgtext` lee `style` fuera de su `try`, así que
     * la importación como Geometría falla con `KeyError: 'style'`.
     */
    bool textWithoutStyle{false};
    int textsSkipped{0};  ///< Textos que no se pudieron escribir (la fuente no está o no hay FreeType).
    /** @brief Si el ancho o el alto del SVG tienen unidades físicas: las figuras están en mm (corregido, sección 14). */
    bool millimeters{false};
};

/**
 * @brief `Geometry.import_svg`: las figuras de un SVG para un objeto Geometría (los polígonos y después las líneas
 * unidas con `linemerge`).
 *
 * Interpreta `path`, `rect`, `circle`, `ellipse`, `line`, `polyline`, `polygon`, `use`, grupos y `transform`. Los
 * trayectos cerrados dan polígonos y los abiertos, líneas (con los errores del original, todo trayecto se cierra).
 * @param svgText El archivo. @param circleSteps `geometry_circle_steps` (64).
 * @param fonts Las fuentes para los textos. El original nunca importa los textos (`getsvgtext` falla); con los errores
 *        del original corregidos y con fuentes, cada `text` / `tspan` se escribe con su fuente (`font-family`,
 *        `font-size`, `font-weight`, `font-style`) en su posición.
 * @return El resultado; si el XML o un elemento están mal, `ok` es falso y `error` lo explica.
 */
SvgImportResult importSvgAsGeometry(const std::string& svgText, int circleSteps = 64, const FontParser* fonts = nullptr);

/**
 * @brief `Gerber.import_svg`: las figuras de un SVG para un objeto Gerber (todas en la apertura "0"; con una sola
 * figura, sus agujeros pasan a ser polígonos aparte, como el original). Falla si hay figuras que no son polígonos. Al final va
 * un polígono vacío: el `solid_geometry` inicial de un Gerber (`Polygon()`), como en el original.
 * @param svgText El archivo. @param circleSteps `gerber_circle_steps` (64).
 * @param fonts Las fuentes para los textos (ver `importSvgAsGeometry`).
 * @return El resultado (los polígonos de la apertura "0").
 * @note Con las correcciones activas los polígonos conservan sus agujeros, las líneas cerradas son polígonos y las
 *       abiertas se saltean; no se agrega el `Polygon()` vacío final.
 */
SvgImportResult importSvgAsGerber(const std::string& svgText, int circleSteps = 64, const FontParser* fonts = nullptr);

/**
 * @brief Las figuras de un SVG tal cual (invertidas en Y y corridas el alto), sin pasar por un objeto: lo que hace
 * `convert_svg_to_geo` de la herramienta de códigos QR.
 * @param svgText El archivo. @param circleSteps `geometry_circle_steps` (64).
 * @param fonts Las fuentes para los textos (ver `importSvgAsGeometry`).
 * @return El resultado.
 */
SvgImportResult importSvgShapes(const std::string& svgText, int circleSteps = 64, const FontParser* fonts = nullptr);

}  // namespace flatcam
