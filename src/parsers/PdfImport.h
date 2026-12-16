/**
 * @file PdfImport.h
 * @brief Importar PDF (port de `appParsers/ParsePDF.py` y de las capas de `appTools/ToolPDF.py`): interpreta los
 * operadores del contenido de las páginas (colores, `cm`, `q`/`Q`, `m`, `l`, `c`, `v`, `y`, `re`, `h`, `w`, `S`, `f`,
 * `B`, `W n`, `n`) y arma una capa por color de trazo, más la capa 0 con los rellenos blancos (agujeros).
 *
 * ### Origen en el original
 * `PdfParser.parse_pdf` (`appParsers/ParsePDF.py`) y `layer_rendering_as_gerber` / `layer_rendering_as_excellon` de
 * `appTools/ToolPDF.py`. El descomprimido de los streams `FlateDecode` no está acá: lo hace la capa de la
 * aplicación (`App::openPdf`, con `qUncompress`) y este módulo recibe el texto de los contenidos ya descomprimidos.
 *
 * ### Unidades
 * Un punto de PDF mide 1/72 pulgada: los factores son `25,4 / 72` (mm) o `1 / 72` (pulgadas).
 *
 * ### Errores del original corregidos (sección 14 de AGENTS.md; `PdfImportFixed.*`)
 * Con `reproduceOriginalBugs()` apagado: `cm` usa la matriz completa de PDF (`CTM' = M x CTM`, con giros) y el grosor
 * se escala con la raíz del determinante; `q` y `Q` guardan y restauran el estado como operadores (también dentro de
 * una línea, `Q q`); las cuatro esquinas de `re` pasan por la matriz; `y` marca el trazado como curva; los números
 * sin cero inicial (`.5`) se leen; el número de apertura nuevo es el primero libre; `B` sobre un trazado de un solo
 * punto no corta el archivo; un stream que no es texto (fuentes, imágenes) se saltea.
 * Con el interruptor encendido se reproduce al original.
 *
 * @note Un trazo de grosor 0 hace caer al original (Shapely 1.8); acá da un elemento vacío, sin cobre.
 */
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "parsers/Excellon.h"
#include "parsers/Gerber.h"

namespace flatcam {

/**
 * @brief Las aperturas de una capa, en el orden de inserción del diccionario del original (clave = número de
 * apertura como texto; "0" es la apertura de los borrados).
 */
using PdfApertures = std::vector<std::pair<std::string, Aperture>>;

/**
 * @brief `PdfParser.parse_pdf`: las capas (1, 2... por color de trazo; 0, los rellenos blancos con curvas).
 * @param content El texto de los streams ya descomprimidos (cada uno seguido de `\r\n`).
 * @param units `MM` o `IN` (el factor de los puntos del PDF).
 * @param circleSteps `gerber_circle_steps` (el original lo usa como segmentos por cuarto de círculo del engrosado y
 * como pasos de las curvas de Bézier).
 * @return Las capas no vacías, por número de capa.
 * @note Las líneas de más de 4.096 caracteres no pasan por expresiones regulares (la pila de `std::regex` de libstdc++
 *       es recursiva por carácter); un operador mal formado se ignora como en el original.
 */
std::map<int, PdfApertures> parsePdf(const std::string& content, const std::string& units, int circleSteps = 64);

/**
 * @brief `bezier_to_points`: los puntos de una curva de Bézier cúbica.
 * @param start Inicio. @param c1 Control 1. @param c2 Control 2. @param stop Fin.
 * @param steps Cantidad de pasos en que se parte la curva.
 * @return Los puntos desde el inicio, sin incluir el final.
 */
std::vector<Point2D> pdfBezierToPoints(const Point2D& start, const Point2D& c1, const Point2D& c2, const Point2D& stop,
                                       int steps);

/** @brief Lo que `layer_rendering_as_gerber` deja en el objeto Gerber (las listas ya aplanadas). */
struct PdfGerberLayer {
    ShapeList solid;   ///< `solid_geometry` (aplanada).
    ShapeList follow;  ///< `follow_geometry` (aplanada).
};

/**
 * @brief `layer_rendering_as_gerber`: la unión de los sólidos (menos los borrados de la apertura 0) engrosada y
 * achicada 1e-7.
 * @param aps Las aperturas de una capa.
 * @return La geometría sólida y la de seguimiento.
 */
PdfGerberLayer pdfLayerAsGerber(const PdfApertures& aps);

/**
 * @brief `layer_rendering_as_excellon`: un agujero por cada borrado de la capa 0, con el diámetro del ancho de su caja
 * por 0,974 (3 decimales).
 * @param aps Las aperturas de la capa 0.
 * @return Una entrada por herramienta (numeradas desde 1): su diámetro y los centros de sus agujeros.
 */
std::vector<std::pair<double, std::vector<Point2D>>> pdfLayerAsExcellon(const PdfApertures& aps);

}  // namespace flatcam
