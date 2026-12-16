/**
 * @file GrbEditorModel.h
 * @brief El modelo del editor de Gerber (port de lo que no es interfaz de `appEditors/AppGerberEditor.py`): los
 * elementos (`solid`, `follow`, `clear`) de cada apertura, las figuras de las herramientas de dibujo, engrosar,
 * escalar, poligonizar, marcar áreas y el Gerber que sale al guardar.
 *
 * Origen en el original (`reference/FlatCAM_2024_4/FlatCAM/appEditors/AppGerberEditor.py`): `edit_fcgerber`,
 * `add_gerber_shape`, `delete_shape`, `SelectEditorGrb.selection_worker`, `draw_selection_area_handler`,
 * `PadEditorGrb.util_shape`, las variantes de `TrackEditorGrb` y `RegionEditorGrb` (modos de codo `bend_mode`),
 * `DiscSemiEditorGrb.make`, `on_buffer`, `on_scale`, `on_markarea`, `PoligonizeEditorGrb.make`,
 * `EraserEditorGrb.make` y `new_edited_gerber`. Los paneles, el mouse y las herramientas interactivas (pad, pista,
 * región, disco, arreglo de pads, mover, copiar) están en `src/gui/editors/GrbEditor.*`.
 *
 * Modelo de datos: cada apertura (`Ap`) lleva su código, su descripción (`Aperture`: tipo C, R, O, P, macro o `REG`
 * para la "0" de las regiones) y la lista de sus elementos. Cada elemento (`ApertureGeometry`) tiene hasta tres
 * partes: `solid` (el cobre), `follow` (la línea que se sigue, para dibujar y exportar) y `clear` (lo borrado con
 * polaridad clara, LPC). `ApertureGeometry::seq` conserva el orden en que el archivo dibujó cada elemento, de lo
 * que depende cuánto tapa lo borrado al exportar; los modelos conservan ese número al engrosar, escalar, mover y
 * guardar (si se perdiera, lo borrado quedaría tapado al exportar).
 *
 * Unidades: las del Gerber editado (mm de uso habitual). Los elementos se comparten por puntero
 * (`GrbShapePtr`): la elección y el borrado comparan identidad, no contenido.
 *
 * Desvíos conscientes y errores del original (sección 14 de `AGENTS.md`, "Editor de Gerber"), corregidos con
 * `reproduceOriginalBugs()` apagado: al terminar una pista su último tramo no se agrega dos veces; con la grilla
 * apagada la región no repite cada punto; engrosar no convierte las líneas de seguimiento en polígonos; al cargar,
 * a cada sólido solo se le resta lo borrado **después** de él (el original le resta también lo dibujado antes y el
 * pad quedaba con un agujero al guardar); el editor no modifica el objeto original al cargar (el original le resta
 * los borrados y le cambia las unidades aunque no se guarde). El panel de Transformaciones del editor de Gerber solo
 * usa el origen o el centro de lo elegido; marcar área no escribe las áreas en el canvas; la edición de una
 * apertura desde la tabla del editor no está.
 *
 * Verificado contra el original con `tests/tools/oracle_grb_editor.py` (la carga de `edit_fcgerber` con la resta
 * de los borrados, los pads C/R/O, los semidiscos y `new_edited_gerber` sobre los dos cobres del usuario) y por las
 * pruebas `GrbEditorFixed.*`.
 */
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/Shape.h"
#include "parsers/Gerber.h"

namespace flatcam {

/**
 * @brief Un elemento del editor (`DrawToolShape` con un diccionario `solid`/`follow`/`clear`), compartido por
 * puntero.
 *
 * Los tres campos de `ApertureGeometry` son opcionales: un pad tiene `solid` y `follow` (un punto); un borrado solo
 * `clear`; una pista, su `solid` engrosado y su `follow` lineal.
 */
using GrbShapePtr = std::shared_ptr<ApertureGeometry>;

/**
 * @brief Las figuras de las herramientas de dibujo del editor de Gerber.
 *
 * Funciones puras: reciben los puntos ya ajustados a la grilla y devuelven el elemento a agregar. Las medidas están
 * en las unidades del Gerber.
 */
namespace grbdraw {

/**
 * @brief `PadEditorGrb.util_shape`: el pad de la apertura en @p p (C: círculo de 16 segmentos por cuarto; R:
 * rectángulo; O: óvalo).
 *
 * El elemento lleva el pad como `solid` y el punto @p p como `follow`. El óvalo es una cápsula con los semicírculos
 * en el lado más corto (`steps` segmentos por vuelta).
 * @param ap La apertura (su `size`, `width` y `height` definen el pad).
 * @param p Centro.
 * @param steps `geometry_circle_steps`.
 * @return El elemento, o nada si la apertura no es C, R ni O.
 */
std::optional<ApertureGeometry> pad(const Aperture& ap, const Point2D& p, int steps);

/**
 * @brief El punto intermedio de una pista o región con codo (`bend_mode` 1 a 4; 5 es ángulo libre).
 *
 * Reproduce las tres variantes del original: la pista (`TrackEditorGrb`) y el primer tramo de la región usan
 * `old_y - gridy * (mx - my)` cuando el punto está más arriba; los tramos siguientes de la región,
 * `old_y + gridy * (my - mx)`, que es lo mismo (el codo sale para arriba en los dos casos).
 *
 * Modos 1 y 2: el codo combina un tramo recto y uno a 45 grados según cuál distancia en pasos de grilla (`mx`,
 * `my`, redondeadas al par como `round` de Python) sea mayor; el modo 1 empieza por el tramo recto y el 2 por el
 * diagonal. Modo 3: el codo en `(x, old_y)` (horizontal y después vertical). Modo 4: en `(old_x, y)` (vertical y
 * después horizontal).
 * @param mode Modo.
 * @param old El último punto.
 * @param cur El mouse.
 * @param gx Grilla X.
 * @param gy Grilla Y.
 * @param later Tramo de la región después del primero.
 * @param prev El punto anterior (queda si no hay uno nuevo).
 * @return El punto, si hay.
 */
std::optional<Point2D> bend(int mode, const Point2D& old, const Point2D& cur, double gx, double gy, bool later,
                            std::optional<Point2D> prev);

/**
 * @brief `DiscSemiEditorGrb.make`: el semidisco (el polígono del arco) agrandado la mitad de @p buf.
 *
 * El `solid` es el polígono del arco y el `follow`, su contorno exterior.
 * @param mode 0 `c12`, 1 `132`, 2 `12c`.
 * @param a Primero.
 * @param b Segundo.
 * @param c Tercero.
 * @param cw Sentido (en `132` sale de los puntos).
 * @param buf `buf_val`.
 * @param steps Segmentos por vuelta.
 * @return El elemento, o nada si los puntos están alineados o no hay centro finito (por ejemplo `12c` con los dos
 * primeros puntos iguales: antes daba un centro NaN y la excepción de GEOS cerraba el programa).
 */
std::optional<ApertureGeometry> semiDisc(int mode, const Point2D& a, const Point2D& b, const Point2D& c, bool cw,
                                         double buf, int steps);

}  // namespace grbdraw

/**
 * @brief Las aperturas del editor de Gerber (`storage_dict`) y lo que se hace con ellas.
 *
 * Invariantes: los códigos de `apertures` son únicos y siguen el orden del Gerber (más la "0" si se agrega después);
 * toda figura de `selected` pertenece a alguna apertura; las operaciones que reemplazan un elemento
 * (`buffer`, `scale`, `move`) lo hacen con un puntero nuevo y sacan el viejo de la elección donde corresponde.
 */
class GrbEditorModel {
public:
    /// Una apertura con sus elementos.
    struct Ap {
        std::string code;                  ///< Código (`10`, ...).
        Aperture ap;                       ///< Tipo, tamaño, ancho, alto...
        std::vector<GrbShapePtr> geometry; ///< Sus elementos, en orden de dibujo.
    };
    std::vector<Ap> apertures;            ///< `storage_dict`, en el orden del Gerber.
    std::vector<GrbShapePtr> selected;    ///< `selected`: los elementos elegidos.

    /**
     * @brief Busca una apertura.
     * @param code Código.
     * @return La apertura, o nula si no existe.
     */
    Ap* aperture(const std::string& code);

    /**
     * @brief `on_aperture_add(apcode='0')`: la apertura de las regiones, si no está.
     * @return La apertura "0" (tipo `REG`, tamaño 0), nueva o la que ya existía.
     */
    Ap& ensureZero();

    /**
     * @brief La apertura de un elemento.
     * @param s El elemento.
     * @return El código, o nada si ninguna apertura lo tiene.
     */
    std::optional<std::string> codeOf(const GrbShapePtr& s) const;

    /**
     * @brief `edit_fcgerber`: copia las aperturas con sus elementos; a cada sólido se le restan los borrados que
     * quedan adentro (`within`), como el original.
     *
     * Reemplaza todo el estado anterior. No modifica el Gerber recibido. Con las correcciones activas solo se
     * restan los borrados posteriores al elemento (por `seq`); el original resta todos los que caen adentro, también
     * los anteriores.
     * @param g El Gerber.
     */
    void load(const Gerber& g);

    /**
     * @brief `add_gerber_shape`: agrega un elemento a una apertura.
     * @param code Apertura.
     * @param e El elemento.
     * @return Lo agregado, o nulo si la apertura no existe.
     */
    GrbShapePtr add(const std::string& code, const ApertureGeometry& e);

    /**
     * @brief `delete_shape`: quita un elemento de su apertura y de la elección.
     * @param s El elemento.
     */
    void remove(const GrbShapePtr& s);

    /// `delete_selected`: quita los elegidos y vacía la elección.
    void deleteSelected();

    /**
     * @brief `SelectEditorGrb.selection_worker`: en cada apertura, el primer sólido de cada tramo de 77 que toca el
     * punto cambia de estado (elegido o no).
     *
     * El tramo de 77 elementos es el tamaño de lote del original: en una apertura con más de 77 elementos, cada
     * lote aporta a lo sumo uno, así que con muchos elementos bajo el clic se pueden elegir varios.
     * @param p El punto.
     */
    void clickSelect(const Point2D& p);

    /**
     * @brief `draw_selection_area_handler`: elige con un rectángulo.
     * @param a Esquina.
     * @param b Esquina opuesta.
     * @param contains Contenidas (de izquierda a derecha) o que toca.
     * @param toggle Elección múltiple (agrega o quita; sin ella, reemplaza la elección).
     */
    void areaSelect(const Point2D& a, const Point2D& b, bool contains, bool toggle);

    /**
     * @brief `on_buffer`: engrosa los elegidos de esas aperturas (sólido, seguimiento y borrado).
     *
     * Cada elemento se reemplaza por uno nuevo que conserva `seq`. Con las correcciones activas el seguimiento
     * queda como estaba. El engrosado usa 16 segmentos por cuarto de círculo.
     * @param codes Aperturas elegidas en la tabla.
     * @param dist Distancia (mm; negativa achica).
     * @param join 1 redondo, 2 inglete, 3 bisel.
     */
    void buffer(const std::vector<std::string>& codes, double dist, int join);

    /**
     * @brief `on_scale`: escala los elegidos de esas aperturas desde su centro.
     * @param codes Aperturas.
     * @param factor Factor (se aplica igual en X y en Y).
     */
    void scale(const std::vector<std::string>& codes, double factor);

    /**
     * @brief `on_markarea`: los elementos con un área entre los límites.
     *
     * La comparación es estricta en los dos extremos (`lower < área < upper`). Solo mira el `solid`.
     * @param lower Menor (mm cuadrados).
     * @param upper Mayor (mm cuadrados).
     * @return Los elementos.
     */
    std::vector<GrbShapePtr> markArea(double lower, double upper) const;

    /**
     * @brief `PoligonizeEditorGrb.make`: une los exteriores de los elegidos (de una sola apertura).
     *
     * Reemplaza los elegidos por uno o varios polígonos nuevos (la unión de los exteriores, engrosada 1e-7). Los
     * que no tienen agujeros pasan a la apertura "0" de las regiones.
     * @param lastAperture La apertura elegida (`last_aperture_selected`).
     * @return Falso si hay de varias aperturas o ninguno.
     */
    bool poligonize(const std::string& lastAperture);

    /**
     * @brief Mueve (o copia) los elegidos de esas aperturas.
     *
     * Un movimiento conserva `seq`; una copia es nueva y va encima de lo que había.
     * @param codes Aperturas.
     * @param dx Desplazamiento en X (mm).
     * @param dy Desplazamiento en Y (mm).
     * @param copy Copiar en vez de mover.
     */
    void move(const std::vector<std::string>& codes, double dx, double dy, bool copy);

    /**
     * @brief `EraserEditorGrb.make`: los elegidos, movidos, borran lo que tocan.
     *
     * El borrador es la unión de los exteriores de los sólidos elegidos desplazados (engrosados 1e-7); a cada sólido
     * que toca se le resta.
     * @param dx Desplazamiento en X (mm).
     * @param dy Desplazamiento en Y (mm).
     * @throws GeometryError Si el engrosado de un elegido no es un polígono simple, como la falla del original al
     * pedir su exterior.
     */
    void erase(double dx, double dy);

    /// El Gerber que sale al guardar (`new_edited_gerber`).
    struct Out {
        ShapeList solid;                            ///< Geometría sólida (unión de todos los sólidos).
        ShapeList follow;                           ///< Seguimiento.
        std::map<std::string, Aperture> apertures;  ///< Aperturas (las vacías no van).
        std::vector<std::string> order;             ///< Orden de las aperturas.
    };

    /**
     * @brief `new_edited_gerber`: arma el Gerber que vuelve al objeto.
     *
     * La geometría sólida es la unión de todos los sólidos (engrosada y achicada 1e-8 para cerrar las costuras);
     * el seguimiento de un sólido sin línea propia es su contorno exterior. Cada elemento conserva `seq`.
     * @return El Gerber.
     */
    Out result() const;
};

}  // namespace flatcam
