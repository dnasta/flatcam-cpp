/**
 * @file GeoEditorModel.h
 * @brief El modelo del editor de Geometría (port de lo que no es interfaz de `appEditors/AppGeoEditor.py`): las
 * figuras que arma cada herramienta de dibujo, el almacén con la elección y las operaciones (unir, intersecar,
 * restar, cortar, pintar, explotar, borrar con la goma, transformar), sin Qt.
 *
 * Origen en el original (`reference/FlatCAM_2024_4/FlatCAM/appEditors/AppGeoEditor.py`): `FCCircle.make`,
 * `FCArc.make`, `FCRectangle.make`, `edit_fcgeometry`, `update_fcgeometry`, `on_shape_complete`,
 * `FCSelect.click_release`, `draw_selection_area_handler`, `union`, `intersection`, `subtract`, `cutpath`,
 * `FCExplode.make`, `FCEraser.make`, `paint` (y `paint_polygon_worker`), `DrawToolShape.rotate/mirror/skew/scale/
 * offset/buffer` y `buffer`, `buffer_int`, `buffer_ext`. El ratón, los paneles y las herramientas de dibujo
 * interactivas (polígono, línea, texto, mover, copiar) están en `src/gui/editors/GeoEditor.*`; las figuras de
 * texto salen de `parsers/FontParser.*`.
 *
 * Índice de vértices: cada figura se indexa al insertarla en `EditorStorage` (ver ese encabezado); elegir con un
 * clic usa ese índice. Con `reproduceOriginalBugs()` apagado, las transformaciones y la goma lo actualizan.
 *
 * Unidades: las del objeto editado (mm de uso habitual); los ángulos de entrada están en grados. Las
 * tolerancias de engrosado son las del original (por ejemplo 1e-7 en restar y en la goma).
 *
 * Errores del original corregidos detrás de `reproduceOriginalBugs()` (sección 14 de `AGENTS.md`, "Editor de
 * Geometría"): la herramienta Buffer sí se puede abrir; Explotar no falla con lo que no es un polígono ni con
 * agujeros; transformar o borrar con la goma actualiza el índice de vértices; el clic elige las figuras a unos
 * píxeles del mouse y las recorre una por clic, y lejos de todo no elige nada; unir sin nada elegido no agrega una
 * figura vacía; con fresado por ascenso mover o copiar conserva el tipo de cada figura (el original convierte los
 * anillos en polígonos y pierde las figuras múltiples); el arco "12c" con los dos primeros puntos iguales no
 * produce un arco con NaN.
 *
 * Verificado contra el original con `tests/tools/oracle_geo_editor.py` (56 pasos encadenados sobre un
 * `FlatCAMRTreeStorage` real): exacto con GEOS 3.11; con 3.12 y 3.15 algunos anillos arrancan en otro vértice y el
 * método de líneas de pintar pierde una línea. Pruebas de las correcciones: `GeoEditorFixed.*`.
 */
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/Shape.h"
#include "core/Types.h"
#include "editors/EditorStorage.h"

namespace flatcam {

/**
 * @brief Las figuras que crean las herramientas de dibujo del editor (`FCCircle.make`, `FCArc.make`, ...).
 *
 * Funciones puras: reciben los clics ya ajustados a la grilla y devuelven la figura. Sirven tanto para la figura
 * final como para la vista previa que sigue al mouse.
 */
namespace geodraw {

/**
 * @brief `FCCircle`: el círculo de centro @p p1 que pasa por @p p2.
 *
 * Es `Point(p1).buffer(distancia, steps / 4)`: un polígono de `steps` segmentos por vuelta.
 * @param p1 Centro.
 * @param p2 Un punto del borde (define el radio).
 * @param steps `geometry_circle_steps` (segmentos por vuelta).
 * @return El polígono.
 */
Shape circle(const Point2D& p1, const Point2D& p2, int steps);

/// Modo de `FCArc` (tecla M).
enum class ArcMode {
    C12,  ///< `c12`: centro, inicio, fin.
    P132, ///< `132`: punto 1, punto 3, punto 2 (por tres puntos).
    P12C  ///< `12c`: inicio, fin, centro.
};

/**
 * @brief `FCArc.make` (y la vista previa con el tercer punto en el mouse).
 *
 * El arco es una línea con `steps` segmentos por vuelta desde el ángulo del primer extremo al del segundo, en el
 * sentido pedido. En el modo `P132` el sentido sale de los tres puntos (el signo del determinante del círculo) y se
 * ignora @p direction.
 * @param mode Modo.
 * @param a Primer clic.
 * @param b Segundo clic.
 * @param c Tercer clic (o el mouse).
 * @param direction Sentido (tecla D; en el modo de tres puntos sale de los puntos).
 * @param steps Segmentos por vuelta.
 * @return La línea del arco, o nada si los tres puntos están alineados en el modo de tres puntos (o si, en `12c`, los
 * dos primeros puntos coinciden y no hay centro).
 */
std::optional<Shape> arc(ArcMode mode, const Point2D& a, const Point2D& b, const Point2D& c,
                         ArcDirection direction, int steps);

/**
 * @brief El centro del arco (lo muestra la vista previa).
 *
 * `C12`: el primer clic. `P132`: el centro del círculo por los tres puntos. `12c`: sobre la mediatriz del segmento
 * `a`-`b`, del lado de `c` y a la distancia de `c` al punto medio.
 * @param mode Modo.
 * @param a Primero.
 * @param b Segundo.
 * @param c Tercero.
 * @return El centro, o nada si no hay (puntos alineados en `P132`; `a` igual a `b` en `12c` con las correcciones
 * activas: el original dividiría por 0 y daría NaN).
 */
std::optional<Point2D> arcCenter(ArcMode mode, const Point2D& a, const Point2D& b, const Point2D& c);

/**
 * @brief `FCRectangle`: el rectángulo de esquinas opuestas @p p1 y @p p2.
 * @param p1 Primera esquina.
 * @param p2 Esquina opuesta.
 * @return El polígono (sin cerrar el último punto a mano: la figura lo cierra sola).
 */
Shape rectangle(const Point2D& p1, const Point2D& p2);

}  // namespace geodraw

/**
 * @brief Las figuras del editor de Geometría y lo que se hace con ellas.
 *
 * Las operaciones siguen al original al pie de la letra, también en sus fallas (ver `core/OriginalBugs.h`).
 *
 * Invariantes: toda figura de `selected` está en `storage`; las operaciones que borran figuras las sacan también
 * de la elección; `storage` conserva el orden de inserción (que es el de dibujo).
 *
 * Ejemplo:
 * @code
 * GeoEditorModel m;
 * m.add(geodraw::rectangle({0, 0}, {10, 5}));
 * m.add(geodraw::circle({5, 2.5}, {5, 4}, 64));
 * m.areaSelect({-1, -1}, {11, 6}, true, false);   // elige las dos
 * m.unite();                                      // una sola figura: la unión
 * ShapeList out = m.result();                     // lo que vuelve al objeto
 * @endcode
 */
class GeoEditorModel {
public:
    EditorStorage storage;                ///< `storage`: las figuras y su índice de vértices.
    std::vector<EditorShapePtr> selected; ///< `selected`, en el orden en que se eligió.

    /**
     * @brief `add_shape`: agrega una figura.
     * @param g La figura.
     * @return La figura agregada (su puntero es la identidad para elegirla o borrarla).
     */
    EditorShapePtr add(const Shape& g);

    /**
     * @brief `delete_shape`: quita una figura del almacén y de la elección.
     * @param s La figura.
     */
    void remove(const EditorShapePtr& s);

    /// `delete_selected`: quita las elegidas y vacía la elección.
    void deleteSelected();

    /**
     * @brief `edit_fcgeometry`: carga la geometría (los polígonos orientados con @p orient y partidos en su exterior y
     * sus agujeros, como anillos).
     *
     * Las listas y figuras múltiples se aplanan; lo que no es polígono se agrega tal cual.
     * @param geometry La geometría del objeto.
     * @param orient 1 (exterior antihorario) o -1.
     */
    void load(const ShapeList& geometry, int orient);

    /**
     * @brief `update_fcgeometry`: la geometría que vuelve al objeto (las multilíneas, unidas con `linemerge`).
     * @return La lista, una figura por cada una del almacén y en su orden.
     */
    ShapeList result() const;

    /**
     * @brief `on_shape_complete`: agrega lo que creó una herramienta. Con fresado por ascenso (`cl`, el de fábrica) da
     * vuelta las coordenadas: un polígono o un anillo sale como polígono invertido y una línea, invertida; en una lista
     * (mover, copiar, explotar) todo se junta en un `MultiPolygon`, salvo que haya una línea (entonces queda igual) y
     * las figuras múltiples se pierden, como en el original.
     *
     * Con las correcciones activas cada figura se invierte conservando su tipo (los anillos siguen siendo anillos y
     * las múltiples siguen siendo múltiples).
     * @param geometry Lo creado.
     * @param isList Si la herramienta dejó una lista (`self.geometry = [...]`).
     * @param climb `geometry_editor_milling_type` == `cl`.
     * @return Las figuras agregadas.
     */
    std::vector<EditorShapePtr> complete(const ShapeList& geometry, bool isList, bool climb);

    /**
     * @brief `FCSelect.click_release`: elige la figura con el vértice más cercano a @p p.
     * @param p El punto.
     * @param toggle La tecla de elección múltiple está apretada (agrega o quita).
     * @param tolerance Con los errores del original corregidos: las figuras a esta distancia del clic son las que están
     * bajo el mouse (cada clic pasa a la siguiente) y, si no hay ninguna, se borra la elección (el original elige
     * siempre la más cercana, aunque esté lejos).
     */
    void clickSelect(const Point2D& p, bool toggle, double tolerance = 0.0);

    /**
     * @brief `draw_selection_area_handler`: elige con un rectángulo.
     * @param a Una esquina.
     * @param b La opuesta.
     * @param contains De izquierda a derecha: las figuras contenidas; si no, las que toca.
     * @param toggle Elección múltiple (agrega o quita).
     */
    void areaSelect(const Point2D& a, const Point2D& b, bool contains, bool toggle);

    /**
     * @brief `union`: une las elegidas en una figura nueva.
     *
     * Borra las elegidas y agrega la unión. Con las correcciones activas, sin nada elegido no hace nada (el original
     * agrega una figura vacía).
     */
    void unite();

    /**
     * @brief `intersection`: interseca la primera con cada una de las demás.
     *
     * Las que no se tocan con la primera quedan intactas; si hay resultados, las que intervinieron se reemplazan por
     * sus intersecciones. La elección queda vacía.
     * @return Falso si no hay nada elegido.
     */
    bool intersection();

    /// `subtract`: la primera menos las demás (todo engrosado 1e-7). Sin nada elegido no hace nada.
    void subtract();

    /**
     * @brief `cutpath`: corta los contornos de la primera con las demás.
     *
     * Un polígono se corta como anillo exterior y anillos interiores; una línea o anillo, tal cual; una multilínea,
     * línea por línea. La figura original se borra.
     * @return Falso si el tipo no se admite (o no hay nada elegido).
     * @note La resta se hace parte por parte, porque GEOS no resta colecciones mixtas (polígonos con líneas y puntos).
     */
    bool cutpath();

    /**
     * @brief `FCExplode.make`: parte los polígonos elegidos en sus segmentos.
     *
     * Cada segmento de cada anillo es una línea de dos puntos. Borra las elegidas.
     * @return Los segmentos, o nada si el original falla (cualquier figura que no sea polígono, o un polígono con
     * agujeros: el recorrido de los agujeros se pasa del final). Con las correcciones activas funciona con líneas,
     * anillos, figuras múltiples y agujeros, y nunca devuelve nada.
     */
    std::optional<ShapeList> explode();

    /**
     * @brief `FCEraser.make`: las elegidas, movidas de @p origin a @p destination, borran lo que tocan (también a sí
     * mismas).
     *
     * El borrador es la unión de los exteriores de las elegidas desplazadas (engrosadas 1e-7); a cada figura que
     * toca se le resta.
     * @param origin Origen.
     * @param destination Destino.
     * @throws GeometryError Si el engrosado de una elegida no es un polígono simple (figura múltiple), como la falla
     * del original al pedir su exterior.
     */
    void erase(const Point2D& origin, const Point2D& destination);

    /// Método de `paint` (el texto del combo).
    enum class PaintMethod {
        Standard,  ///< Estándar (`clear_polygon`).
        Seed,      ///< Semilla (`clear_polygon2`).
        Lines      ///< Líneas (`clear_polygon3`).
    };

    /**
     * @brief `paint`: pinta las elegidas y agrega el resultado.
     *
     * Cada polígono se achica con el margen y se rellena con las pasadas de la fresa según el método (ver
     * `cam/PolygonClearing.h`). El resultado de cada figura se agrega como una figura nueva.
     * @param tooldia Diámetro de la herramienta (mm).
     * @param overlap Solape (0 a 1).
     * @param margin Margen (mm).
     * @param connect Unir las pasadas vecinas.
     * @param contour Agregar el contorno.
     * @param method Método.
     * @param steps `geometry_circle_steps`.
     * @return Vacío si salió bien, o el error del original (el texto de la excepción de geometría).
     */
    std::optional<std::string> paint(double tooldia, double overlap, double margin, bool connect, bool contour,
                                     PaintMethod method, int steps);

    /**
     * @brief `alt_bounds`: la caja de las elegidas.
     * @return La caja (con infinitos si no hay nada elegido).
     */
    BoundingBox selectionBounds() const;

    /**
     * @brief `DrawToolShape.rotate` de las elegidas.
     * @param angle Grados (antihorario).
     * @param p Centro del giro.
     */
    void rotate(double angle, const Point2D& p);

    /**
     * @brief `DrawToolShape.mirror` de las elegidas.
     * @param axis `X` o `Y`: el eje alrededor del cual se refleja.
     * @param p Punto del eje.
     */
    void mirror(char axis, const Point2D& p);

    /**
     * @brief `DrawToolShape.skew` de las elegidas.
     * @param ax Grados en X.
     * @param ay Grados en Y.
     * @param p Punto fijo.
     */
    void skew(double ax, double ay, const Point2D& p);

    /**
     * @brief `DrawToolShape.scale` de las elegidas.
     * @param fx Factor X.
     * @param fy Factor Y.
     * @param p Origen de la escala.
     */
    void scale(double fx, double fy, const Point2D& p);

    /**
     * @brief `DrawToolShape.offset` de las elegidas.
     * @param dx Desplazamiento en X (mm).
     * @param dy Desplazamiento en Y (mm).
     */
    void offset(double dx, double dy);

    /**
     * @brief `DrawToolShape.buffer` de las elegidas: engrosa (32 segmentos) o escala desde el centro de la caja.
     * @param value Distancia o factor.
     * @param join 1 redondo, 2 inglete.
     * @param factor Escalar en vez de engrosar.
     */
    void buffer(double value, int join, bool factor);

    /// Qué engrosado hace la herramienta Buffer del editor.
    enum class BufferKind {
        Full,      ///< Completo: el contorno de los polígonos (`buffer`).
        Interior,  ///< Interior: achica (`buffer_int`).
        Exterior   ///< Exterior: agranda (`buffer_ext`).
    };

    /**
     * @brief La herramienta Buffer (`AppGeoEditor.buffer`, `buffer_int`, `buffer_ext`): agrega el engrosado de las
     * elegidas (en el original la herramienta no se puede abrir).
     *
     * Con una distancia negativa avisa y borra la elección; sin nada elegido avisa; si el resultado queda vacío
     * avisa y borra la elección. Si no, agrega una figura por cada resultado.
     * @param kind Completo (el contorno de los polígonos), interior o exterior.
     * @param distance Distancia (no negativa, mm).
     * @param join 1 redondo, 2 inglete, 3 bisel.
     * @param steps `geometry_circle_steps`.
     * @return Vacío si salió bien, o el mensaje del original (en inglés, para traducirlo).
     */
    std::optional<std::string> bufferTool(BufferKind kind, double distance, int join, int steps);

private:
    int clickIndex_ = -1;  ///< `draw_shape_idx`: cuál de las figuras bajo el clic se eligió.

    /// Con los errores del original corregidos, vuelve a indexar las elegidas (cambiaron de forma o de lugar).
    void reindexSelected();
};

}  // namespace flatcam
