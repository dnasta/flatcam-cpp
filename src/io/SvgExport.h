/**
 * @file SvgExport.h
 * @brief Exportar a SVG (port de `App.export_svg` y `Geometry.export_svg`): el `svg()` de Shapely 1.8 de la unión de
 * la geometría, dentro de la cabecera de FlatCAM y con el formato de `xml.dom.minidom.toprettyxml()`.
 *
 * ### Origen en el original
 * - `reference/FlatCAM_2024_4/FlatCAM/camlib.py`: `Geometry.export_svg` (unión de la geometría, `svg()` de Shapely con el
 *   `scale_stroke_factor`, `lxml` para recolorear y `minidom` para formatear).
 * - `reference/FlatCAM_2024_4/FlatCAM/app_Main.py`: `App.export_svg` (cabecera `<svg ... viewBox ...>`, la escala
 *   `scale(1,-1)` y los grupos de un CNC Job) y `save_pdf` (Archivo -> Imprimir).
 * - `reference/FlatCAM_2024_4/FlatCAM/appObjects/FlatCAMCNCJob.py`: `CNCjob.export_svg` (viajes y cortes).
 * - los módulos de `shapely/geometry` (Shapely 1.8): `svg()` de cada tipo de figura.
 *
 * ### Qué incluye
 * Un **mini XML** (`XmlNode`, `parseMiniXml`, `prettyMiniXml`, `lxmlToString`) que imita lo que el original usa de
 * `lxml` y de `minidom`: atributos entre comillas dobles, sin entidades ni comentarios, las declaraciones `xmlns` primero,
 * sangría de tabulaciones y la declaración `<?xml version="1.0" ?>`.
 *
 * ### Unidades
 * Las del objeto (`"mm"` o `"in"`, en minúscula); `width`, `height` y `viewBox` salen en esas unidades. El trazo es el
 * `scale_stroke_factor` (por defecto 0,01).
 *
 * ### Verificación
 * `tests/tools/oracle_svg.py` (Geometría, Gerber y Excellon), `oracle_cnc_svg.py` (CNC Job sobre cuatro `.nc` reales) y
 * `oracle_print_pdf.py` (Imprimir): idénticos con GEOS 3.11; con GEOS 3.12 / 3.15 cambian el vértice inicial de los
 * anillos y las últimas cifras de los buffers, que dependen de la versión de GEOS. Tests: `SvgExport.*`,
 * `GuiFixed.CncSvgOfADrillingJobWithEveryTool`, `GuiFixed.PrintPdfRecolorsOpacityAndCncJobs`.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()`:
 * - **viewBox:** el original usa `ymin - h` como mínimo Y del `viewBox`, que solo coincide con `-ymax` (el dibujo con
 *   `scale(1,-1)`) si `ymin` es 0; con otro `ymin` el dibujo queda fuera de la vista. El port usa `-ymax`.
 * - **SVG de un CNC Job con polígonos:** el original falla (`stroke_color` solo existe para líneas) y solo usa la última
 *   herramienta; el port dibuja los polígonos de un taladrado y cada herramienta con su diámetro.
 * - **Imprimir:** el SVG lleva la letra b y comillas simples (el `str()` de bytes de Python), un objeto de un solo polígono no se recolorea,
 *   la opacidad es el alfa en hexadecimal tal cual y una Geometría usa la opacidad del objeto anterior; el port los
 *   corrige.
 */
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "core/Shape.h"

namespace flatcam {

/**
 * @brief El elemento SVG de una figura como `geom.svg(scale_factor)` de Shapely 1.8 (polígonos `path`, líneas
 * `polyline`, puntos `circle`, figuras múltiples en `g`; verde `#66cc99` si es válida, rojo `#ff3333` si no).
 *
 * Los polígonos llevan `fill-rule="evenodd"`, trazo `#555555` de ancho `2 * scaleFactor` y opacidad 0,6; las líneas,
 * trazo de ancho `2 * scaleFactor` y opacidad 0,8; los puntos, un círculo de radio `3 * scaleFactor`. Una figura vacía
 * da `<g />`; una figura múltiple, un `<g>` con cada parte (con el color de la validez del conjunto).
 * @param geom Figura.
 * @param scaleFactor Factor del ancho de trazo.
 * @param color Color forzado (vacío: según la validez).
 * @return El texto del elemento (sin la cabecera del documento).
 */
std::string shapelySvg(const Shape& geom, double scaleFactor, const std::string& color = std::string());

/**
 * @brief El documento SVG completo de `export_svg`: la unión de las figuras, con `width`, `height` y `viewBox` en las
 * unidades del objeto y la escala `(1,-1)`, formateado como `toprettyxml()` (tabulaciones y la declaración XML).
 *
 * @code
 * std::string svg = flatcam::exportSvg(geometry.flatten(), "mm", 0.0);   // trazo de 0,01
 * @endcode
 * @param shapes Figuras del objeto (se unen con `unary_union`).
 * @param units Unidades en minúscula (`"mm"`).
 * @param scaleStrokeFactor `scale_stroke_factor` (0 o negativo: se usa 0,01).
 * @return El texto, o vacío si no hay figuras o su unión no tiene límites.
 * @note Con las correcciones (la aplicación) el `viewBox` usa `-ymax` como mínimo Y (ver el encabezado).
 */
std::string exportSvg(const ShapeList& shapes, const std::string& units, double scaleStrokeFactor = 0.0);

/**
 * @brief El SVG de un CNC Job (`CNCjob.export_svg` + `App.export_svg`): los viajes en `#F0E24D` debajo y los cortes en
 * `#5E6CFF`, cada grupo unido.
 * @param travels Trazados de viaje (`kind[0] == 'T'`).
 * @param cuts Trazados de corte (`'C'`).
 * @param bounds `obj.bounds()`.
 * @param units `obj.units.lower()`.
 * @param scaleStrokeFactor Factor del trazo (`tooldia / 2`; 0 pasa a 0,01).
 * @return El documento, o vacío si falla como el original (una unión con polígonos no acepta `stroke_color`; solo con
 * los errores del original activos: con las correcciones los polígonos se dibujan).
 */
std::string exportCncSvg(const ShapeList& travels, const ShapeList& cuts, const BoundingBox& bounds,
                         const std::string& units, double scaleStrokeFactor);

/**
 * @brief Viajes y cortes de una herramienta de un CNC Job, con su trazo (`tooldia / 2`).
 *
 * Es la entrada de la versión corregida de `exportCncSvg`, que dibuja cada herramienta con su propio diámetro.
 */
struct CncSvgTool {
    ShapeList travels;   ///< Viajes (`'T'`).
    ShapeList cuts;      ///< Cortes (`'C'`).
    double stroke{0.0};  ///< Factor del trazo (0 pasa a 0,01).
};

/**
 * @brief Como el otro `exportCncSvg`, pero con un grupo por herramienta y cada uno con su trazo (corregido, sección
 * 14: el original usa el diámetro de la última herramienta para todas). Primero todos los viajes y después los cortes.
 * @param tools Las herramientas, en orden.
 * @param bounds Los límites (de todas las herramientas).
 * @param units `"mm"` o `"in"`.
 * @return El documento, o vacío si no hay figuras.
 */
std::string exportCncSvg(const std::vector<CncSvgTool>& tools, const BoundingBox& bounds, const std::string& units);

/**
 * @brief Un objeto para imprimir (`save_pdf`): sus figuras y el color y la opacidad que le pone el original.
 *
 * `color` y `opacity` se escriben tal cual como atributos `fill`, `stroke` y `opacity` de cada elemento del objeto.
 */
struct PrintSvgItem {
    ShapeList shapes;      ///< `flatten()` del objeto.
    std::string color;     ///< `fill_color[:-2]` (Gerber, Excellon) o `global_draw_color` (Geometría).
    std::string opacity;   ///< `fill_color[-2:]` (el alfa en hexadecimal, tal cual) o el del objeto anterior.
};

/**
 * @brief El SVG de `save_pdf` (Archivo -> Imprimir): cada objeto como `export_svg` con sus hijos recoloreados, pegados
 * con `str()` de los bytes (`b'...'`), dentro de la caja de todos agrandada 1 mm (o 0,0393701 pulgadas).
 * @param items Los objetos, en orden de impresión (el primero queda abajo).
 * @param bounds La caja de todos.
 * @param uom `units.lower()` del primero.
 * @return El documento (`toprettyxml`).
 * @note Con los errores del original activos el SVG de cada objeto va entre comillas simples precedidas de la letra b (como `str()` de bytes); con las correcciones, sin
 * ellos y recoloreando también un objeto de un solo polígono.
 */
std::string exportPrintSvg(const std::vector<PrintSvgItem>& items, const BoundingBox& bounds, const std::string& uom);

/**
 * @brief Un nodo del XML mínimo de este módulo (elemento, o texto si `tag` está vacío).
 *
 * Alcanza para el SVG que arman estas funciones (elementos con atributos entre comillas dobles, sin entidades ni
 * comentarios); no es un analizador de XML general.
 */
struct XmlNode {
    std::string tag;                                          ///< Nombre del elemento; vacío: es un texto.
    std::vector<std::pair<std::string, std::string>> attrs;   ///< Atributos, en orden.
    std::vector<XmlNode> children;                            ///< Hijos.
    std::string text;                                         ///< El texto (solo en los nodos de texto).
    /**
     * @brief `element.set(name, value)` de lxml: reemplaza en su lugar o agrega al final.
     * @param name Nombre del atributo.
     * @param value Valor.
     */
    void set(const std::string& name, const std::string& value);
};

/**
 * @brief Lee el XML que arman estas funciones (sin entidades ni comentarios).
 * @param s El texto (el primer elemento es la raíz; lo anterior al primer `<` se ignora).
 * @return El elemento raíz.
 * @warning Con un texto mal formado el resultado no está definido (no valida): solo se usa con SVG propio.
 */
XmlNode parseMiniXml(const std::string& s);

/**
 * @brief `parseString(doc).toprettyxml()` de minidom: sangría de tabulaciones, la declaración XML con version 1.0, un elemento
 * sin hijos en una sola etiqueta que se cierra a sí misma, un único hijo de texto en la misma línea y las declaraciones `xmlns` antes que los demás
 * atributos.
 * @param root La raíz.
 * @return El texto, con su declaración.
 */
std::string prettyMiniXml(const XmlNode& root);

/**
 * @brief `etree.tostring(element)` de lxml (sin espacio antes de "/>", sin sangría ni declaración).
 * @param n El elemento (o nodo de texto).
 * @return El texto.
 */
std::string lxmlToString(const XmlNode& n);

}  // namespace flatcam
