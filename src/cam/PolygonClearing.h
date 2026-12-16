/**
 * @file PolygonClearing.h
 * @brief Limpieza de polígonos con trayectorias en espiral (port de `Geometry.clear_polygon` y `paint_connect`).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/camlib.py`: `Geometry.clear_polygon` (estándar), `clear_polygon2` (semilla),
 * `clear_polygon3` (líneas) y `paint_connect`; la elección del método está en `ToolNCC.clear_polygon_worker` y
 * `ToolPaint.paint_polygon_worker` (`appTools/`). Lo usan `Paint` y `Ncc` (`src/tools/`).
 *
 * ### Unidades
 * Las de la geometría (mm de forma habitual). `tooldia` es el diámetro de la herramienta; `overlap` es una fracción de 0 a
 * 1 (0,8 = 80 %); el paso entre pasadas es `tooldia * (1 - overlap)`.
 *
 * ### Validez del paso (corrección de la auditoría)
 * Con un diámetro 0 o un solape del 100 % el original repite la misma pasada para siempre (y con un paso de micras tarda
 * horas): los tres métodos devuelven nada si el paso es menor que 1e-6 (`validStep`). Vale en los dos modos.
 *
 * ### Verificación
 * `oracle_paint.py`, `oracle_ncc.py`, `oracle_clearing_methods.py` y `oracle_rest_machining.py` ejecutan los métodos
 * originales (con el `rtree` real): trayectorias iguales vértice por vértice (< 1e-9) con GEOS 3.11 y 3.12; con 3.15 la
 * semilla parte los círculos en otros puntos y algunos anillos empiezan en otro vértice (misma geometría). Contra el
 * `Logo.nc` real: 38 trazados contra 38, a 3,5 micras. Ver la sección 7 de AGENTS.md.
 *
 * ### Errores del original
 * Ninguno de esta clase está en la lista de la sección 14; el `contour` de `clear_polygon` no se usa en el original y por eso
 * no existe aquí, y el último trazo vertical de `clear_polygon3` queda fuera del polígono (se reproduce).
 */
#pragma once

#include <optional>

#include "cam/EndpointStorage.h"
#include "core/Shape.h"

namespace flatcam {

/**
 * @brief Genera las trayectorias con las que una herramienta cubre todo el interior de un polígono.
 *
 * Tres métodos, como FlatCAM para NCC y Paint: **estándar** (`method = 0`, se achica el polígono hacia adentro paso a
 * paso y cada contorno es una pasada), **semilla** (`1`, círculos crecientes desde un punto interior) y **líneas** (`2`,
 * líneas paralelas al lado más largo).
 *
 * Todos los métodos devuelven las pasadas como @ref EndpointStorage::Line (puntos más si es un anillo) o nada
 * (`std::nullopt`) si el polígono no se puede limpiar con esa herramienta; no lanzan excepciones propias, pero las
 * operaciones de GEOS pueden lanzar `GeometryError`.
 *
 * @code
 * auto lines = flatcam::PolygonClearing::clear(polygon, 0.1, 64, 0.8, true, true,
 *                                              flatcam::PolygonClearing::Method::Standard);
 * if (lines) for (const auto& l : *lines) gcodePath(PolygonClearing::toShape(l));
 * @endcode
 */
class PolygonClearing {
public:
    /**
     * @brief Trayectorias que cubren el interior de un polígono (`Geometry.clear_polygon`).
     *
     * Achica el polígono la mitad de la herramienta y después, repetidamente, `tooldia * (1 - overlap)`, hasta que
     * no queda área. Cada contorno (exterior y agujeros) es una pasada. Con @p connect las pasadas vecinas se unen
     * cuando el tramo de unión cabe dentro del polígono (@ref paintConnect). El parámetro `contour` del original no
     * se usa en ese algoritmo y por eso no existe aquí.
     *
     * El primer achicado usa `tooldia / 1.999999` (así en el original, para que la pasada no quede justo sobre el borde).
     * Cada anillo se inserta en un @ref EndpointStorage (el exterior de cada polígono y sus agujeros, en ese orden).
     * @param polygon Polígono o multipolígono a cubrir.
     * @param tooldia Diámetro de la herramienta.
     * @param stepsPerCircle Segmentos por circunferencia al achicar.
     * @param overlap Solape entre pasadas, de 0 a 1 (0,8 = 80 %).
     * @param connect Unir pasadas vecinas para levantar menos la herramienta.
     * @return Las líneas, o nada si el polígono es demasiado chico para la herramienta o el paso no es válido.
     */
    static std::optional<std::vector<EndpointStorage::Line>> clearPolygon(const Shape& polygon, double tooldia,
                                                                           int stepsPerCircle, double overlap,
                                                                           bool connect);

    /**
     * @brief Método de semilla (`Geometry.clear_polygon2`): círculos concéntricos alrededor de un punto interior,
     * recortados al polígono achicado la mitad de la herramienta, y al final (con @p contour) el contorno interior.
     * @param polygon Polígono a cubrir.
     * @param tooldia Diámetro de la herramienta.
     * @param stepsPerCircle Segmentos por cuarto de círculo de los círculos y del achicado.
     * @param overlap Solape, de 0 a 1.
     * @param connect Unir pasadas vecinas (@ref paintConnect).
     * @param contour Recorrer el contorno interior.
     * @param seed Punto de partida; si falta, uno representativo del polígono achicado (`representative_point`).
     * @return Las líneas, o nada si el polígono es demasiado chico para la herramienta o el paso no es válido.
     * @note Con `connect` y sin pasadas que unir, devuelve las pasadas sin unir.
     */
    static std::optional<std::vector<EndpointStorage::Line>> clearPolygonSeed(const Shape& polygon, double tooldia,
                                                                               int stepsPerCircle, double overlap,
                                                                               bool connect, bool contour,
                                                                               std::optional<Point2D> seed = std::nullopt);

    /**
     * @brief Método de líneas (`Geometry.clear_polygon3`): líneas paralelas al lado más largo de la caja del polígono,
     * recortadas al polígono achicado, y con @p contour el contorno interior.
     *
     * Reproduce un detalle del original: en el caso vertical la última línea se toma en `right + tooldia / 2` (fuera del
     * polígono), así que no aporta nada.
     * Las líneas se recortan al polígono achicado `tooldia / 1.99999999` y se unen con `unary_union`; con el método vertical
     * (caja más alta que ancha) se avanza de izquierda a derecha.
     * @param polygon Polígono a cubrir (solo un `Polygon`; otra cosa devuelve nada, como el original).
     * @param tooldia Diámetro de la herramienta.
     * @param stepsPerCircle Segmentos por cuarto de círculo del achicado.
     * @param overlap Solape, de 0 a 1.
     * @param connect Unir pasadas vecinas (@ref paintConnect).
     * @param contour Recorrer el contorno interior.
     * @return Las líneas, o nada si no se pudo.
     * @note Con `connect` y sin pasadas que unir, devuelve las pasadas sin unir.
     */
    static std::optional<std::vector<EndpointStorage::Line>> clearPolygonLines(const Shape& polygon, double tooldia,
                                                                                int stepsPerCircle, double overlap,
                                                                                bool connect, bool contour);

    /** @brief Método de limpieza (`tools_ncc_method` / `tools_paint_method`): elige entre las tres funciones anteriores. */
    enum class Method {
        Standard,  ///< Estándar (`clear_polygon`).
        Seed,      ///< Semilla (`clear_polygon2`).
        Lines,     ///< Líneas (`clear_polygon3`).
        Combo,     ///< Combinado: líneas; si no da nada, semilla; si tampoco, estándar.
        LaserLines ///< "Líneas láser" de Paint: necesita las aperturas del Gerber (Paint::laserLines); aquí no da nada.
    };

    /**
     * @brief Limpia un polígono con el método elegido (`clear_polygon_worker` de NCC y `paint_polygon_worker` de Paint).
     * @param polygon Polígono.
     * @param tooldia Diámetro de la herramienta.
     * @param stepsPerCircle Segmentos por cuarto de círculo.
     * @param overlap Solape, de 0 a 1.
     * @param connect Unir pasadas vecinas.
     * @param contour Recorrer el contorno (semilla y líneas; el estándar no lo usa).
     * @param method Método. Con @ref Method::Combo se prueba líneas, luego semilla y luego estándar hasta que uno dé pasadas.
     * @return Las líneas, o nada si el polígono no se pudo limpiar ("Polygon could not be cleared") o el resultado no tiene
     *         ninguna pasada (`cp and cp.objects` del original).
     */
    static std::optional<std::vector<EndpointStorage::Line>> clear(const Shape& polygon, double tooldia,
                                                                   int stepsPerCircle, double overlap, bool connect,
                                                                   bool contour, Method method);

    /**
     * @brief Une pasadas cuyo tramo de unión queda dentro del polígono (`Geometry.paint_connect`).
     *
     * Parte del punto (0, 0), toma siempre la pasada de extremo más cercano y la une a la anterior si el segmento
     * que las separa, engrosado la mitad de la herramienta, cabe dentro de @p boundary y mide menos de
     * `10 * tooldia`; si no, termina la línea y empieza otra. Una línea que se une deja de ser un anillo (`LineString`).
     * Si el extremo más cercano es el último, la línea se invierte antes de unirla.
     * @param storage Pasadas a unir (se vacía: se van quitando).
     * @param boundary Polígono dentro del que debe quedar la unión.
     * @param tooldia Diámetro de la herramienta.
     * @param stepsPerCircle Segmentos por circunferencia al engrosar el tramo de unión.
     * @return Las líneas resultantes, o nada si no había pasadas.
     */
    static std::optional<std::vector<EndpointStorage::Line>> paintConnect(EndpointStorage& storage,
                                                                          const Shape& boundary, double tooldia,
                                                                          int stepsPerCircle);

    /**
     * @brief Convierte una línea del almacén en una figura (`LineString` o `LinearRing`).
     * @param line Línea.
     * @return La figura.
     */
    static Shape toShape(const EndpointStorage::Line& line);
};

}  // namespace flatcam
