/**
 * @file EditorStorage.h
 * @brief Almacén de las figuras de un editor (port de `FlatCAMRTreeStorage` con `DrawToolShape.get_pts`): guarda las
 * figuras en orden y encuentra la que tiene el vértice más cercano a un punto.
 *
 * Origen en el original: `FlatCAMRTreeStorage` (`camlib.py`) y `DrawToolShape` (`appEditors/AppGeoEditor.py`),
 * que usan también los editores de Excellon (`AppExcEditor.py`, un almacén por diámetro) y de Geometría
 * (`AppGeoEditor.py`, un solo almacén). El editor de Gerber no lo usa: guarda sus elementos por apertura
 * (ver `GrbEditorModel.h`).
 *
 * Desvíos conscientes respecto del original:
 *  - No hay `rtree` real: la búsqueda del vértice más cercano es lineal sobre una lista de vértices. Con dos
 *    vértices exactamente a la misma distancia gana el de la figura insertada primero; el `rtree` real devuelve los
 *    empates en un orden interno de libspatialindex (los oráculos de los editores no dependen de ese orden).
 *  - `reindex` no existe en el original: lo usan las correcciones de la sección 14 de `AGENTS.md` (ver
 *    `core/OriginalBugs.h`) para que el índice siga a la figura después de transformarla o de borrar con la goma.
 *
 * Verificado contra el original con `tests/tools/oracle_geo_editor.py` y `oracle_exc_editor.py` (elegir con un clic
 * usa este almacén).
 *
 * Las unidades son las del objeto que se edita (mm en el uso habitual); este encabezado no hace conversiones.
 */
#pragma once

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "core/Shape.h"

namespace flatcam {

/**
 * @brief Una figura del editor (`DrawToolShape`): se comparte por puntero, porque la elección guarda la identidad.
 *
 * Dos figuras con la misma geometría son distintas para el editor: la elección, el borrado y el índice de vértices
 * comparan el puntero y no el contenido. Por eso se crea siempre con `makeEditorShape` y se pasa como
 * `EditorShapePtr`.
 */
struct EditorShape {
    Shape geo;  ///< `geo`: la figura (puede ser múltiple: colección de líneas, de polígonos, etc.).
};

/// Puntero compartido a una figura del editor (la identidad de la figura es la del puntero).
using EditorShapePtr = std::shared_ptr<EditorShape>;

/**
 * @brief Crea una figura del editor.
 * @param s La geometría (se mueve adentro de la figura).
 * @return El puntero a la figura nueva.
 */
inline EditorShapePtr makeEditorShape(Shape s) { return std::make_shared<EditorShape>(EditorShape{std::move(s)}); }

/**
 * @brief `FlatCAMRTreeStorage` del editor: indexa los vértices de cada figura **al insertarla**.
 *
 * Como el original, si después se cambia la figura (transformarla, borrar con la goma) el índice sigue con los
 * vértices viejos, así que elegirla con un clic o ajustarse a sus esquinas usa los de antes. Ante dos vértices a la
 * misma distancia gana el de la figura insertada primero (el `rtree` real usa un orden interno).
 *
 * Invariantes:
 *  - `objects()` devuelve las figuras en el orden en que se insertaron (el original las lleva en un diccionario
 *    con ids crecientes).
 *  - Cada figura aparece una sola vez si se la inserta una sola vez; este almacén no impide insertarla dos veces.
 *  - El índice de vértices de una figura es el de `points(geo, tolerance)` en el momento de `insert` o de `reindex`.
 *
 * @note No es seguro entre hilos: los editores trabajan en el hilo de la interfaz.
 *
 * Ejemplo:
 * @code
 * EditorStorage st;
 * auto a = makeEditorShape(Shape::lineString({{0, 0}, {1, 0}}));
 * st.insert(a);
 * auto n = st.nearest({0.9, 0.1});   // n->first == (1, 0), n->second == a
 * st.remove(a);
 * @endcode
 */
class EditorStorage {
public:
    /**
     * @brief Inserta una figura (`insert`) e indexa sus vértices con la tolerancia que tenga `tolerance` en ese
     * momento.
     * @param s La figura.
     */
    void insert(const EditorShapePtr& s);

    /**
     * @brief Quita una figura (`remove`). Si no está, no hace nada.
     * @param s La figura (se la busca por identidad del puntero).
     */
    void remove(const EditorShapePtr& s);

    /**
     * @brief Las figuras que quedan, en el orden en que se insertaron (`get_objects`).
     * @return La lista (una copia de los punteros).
     */
    std::vector<EditorShapePtr> objects() const;

    /**
     * @brief Cuántas figuras quedan.
     * @return La cantidad.
     */
    std::size_t size() const;

    /**
     * @brief El vértice más cercano a @p p y su figura (`nearest`).
     *
     * Compara con el índice guardado (los vértices del momento de insertar o de reindexar), no con la geometría
     * actual de la figura. Con distancias iguales gana la figura insertada primero.
     * @param p El punto.
     * @return El vértice y la figura, o nada si el almacén está vacío (el original lanza `StopIteration` y los
     * editores lo atrapan).
     */
    std::optional<std::pair<Point2D, EditorShapePtr>> nearest(const Point2D& p) const;

    /**
     * @brief Vuelve a indexar los vértices de una figura que cambió (corregido: el original conserva los viejos).
     *
     * Solo lo llaman los caminos corregidos (detrás de `reproduceOriginalBugs()`, sección 14 de `AGENTS.md`); en el
     * modo original no se usa para que la elección se comporte igual que en FlatCAM.
     * @param s La figura (si no está en el almacén, no hace nada).
     */
    void reindex(const EditorShapePtr& s);

    /// Vacía el almacén (`make_storage`). Quita todas las figuras y sus vértices; no cambia `tolerance`.
    void clear() { entries_.clear(); }

    /**
     * @brief `DrawToolShape.get_pts`: los vértices de una figura (exterior y agujeros de los polígonos, cada línea de
     * las múltiples), simplificados con @p tolerance si la hay.
     *
     * Las figuras múltiples se recorren parte por parte; un polígono aporta su anillo exterior y después los
     * interiores; una línea o anillo aporta sus coordenadas. Una figura vacía no aporta nada.
     * @param g La figura.
     * @param tolerance `DrawToolShape.tolerance`: si tiene valor, cada línea o anillo se simplifica con esa
     * tolerancia (Douglas-Peucker) antes de tomar los vértices.
     * @return Los vértices, en el orden del recorrido.
     */
    static std::vector<Point2D> points(const Shape& g, std::optional<double> tolerance);

    /**
     * @brief `DrawToolShape.tolerance` (la de dibujo del objeto por 10), con la que se simplifican los vértices.
     *
     * Se aplica solo a las figuras que se insertan o reindexan después de fijarla; las ya insertadas conservan su
     * índice.
     */
    std::optional<double> tolerance;

private:
    /// Una figura con los vértices que se tomaron al insertarla (el índice del `rtree` del original).
    struct Entry {
        EditorShapePtr shape;            ///< La figura.
        std::vector<Point2D> points;     ///< Sus vértices indexados.
    };
    std::vector<Entry> entries_;  ///< Las figuras en orden de inserción.
};

}  // namespace flatcam
