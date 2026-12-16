/**
 * @file EndpointStorage.h
 * @brief Almacén de líneas indexado por sus dos extremos (port de `FlatCAMRTreeStorage`).
 *
 * ### Origen en el original
 * `FlatCAMRTreeStorage` (`reference/FlatCAM_2024_4/FlatCAM/camlib.py`, clase de ~8538): indexa en un R-tree de
 * `rtree` el primer y el último punto de cada línea; lo usan `Geometry.clear_polygon` y sus variantes, `paint_connect` y
 * el orden `'R'` del G-code de geometrías (`CNCjob`). Ver `PolygonClearing` y `CncJob`.
 *
 * ### Desvío consciente (sección 7 y 11.8 de AGENTS.md)
 * En lugar del R-tree se usa una grilla uniforme. Da el mismo resultado salvo ante extremos **exactamente
 * equidistantes** (empates de `rtree.nearest`); reproducirlos exigiría portar el R*-tree de libspatialindex y no se hace.
 *
 * ### Unidades
 * Las de los puntos insertados (mm de forma habitual).
 */
#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "core/Types.h"

namespace flatcam {

/**
 * @brief Conjunto de líneas con búsqueda del extremo más cercano a un punto y borrado.
 *
 * ### Implementación
 * La grilla se reconstruye de forma perezosa en la primera consulta después de insertar (con unas dos entradas por celda
 * y un tope de 2.048 celdas por lado); la búsqueda recorre anillos de celdas alrededor del punto de consulta y se corta
 * cuando el candidato queda más cerca que el anillo siguiente. El borrado es perezoso: las entradas de las líneas
 * quitadas se descartan al encontrarlas. Las posiciones devueltas por @ref insert no cambian al borrar.
 *
 * @code
 * flatcam::EndpointStorage st;
 * st.insert({{0, 0}, {1, 0}});
 * st.insert({{5, 0}, {6, 0}});
 * auto n = st.nearest({4.9, 0});   // n->index == 1, n->point == (5, 0)
 * st.remove(n->index);
 * @endcode
 *
 * Reproduce `FlatCAMRTreeStorage` de FlatCAM, que indexa el primer y el último punto de cada línea en un R-tree
 * (`rtree.Index.nearest`). Aquí se usa una grilla uniforme, mucho más simple, con el mismo resultado salvo ante
 * extremos **exactamente equidistantes**: el original los devuelve en un orden interno de libspatialindex que depende de la
 * estructura de su árbol (medido en el NCC de `B_Cu`: unos 15 empates en 5.509 consultas; elige a veces la línea insertada
 * antes y a veces la insertada después, sin una regla simple) y este almacén elige siempre el que se insertó primero (cada línea
 * aporta primero su inicio y luego su final). Efecto: en `B_Cu` cambian 1 o 2 uniones de unos 670 trazados.
 */
class EndpointStorage {
public:
    /** @brief Una línea guardada. */
    struct Line {
        std::vector<Point2D> points;  ///< Vértices de la línea (el primero y el último son los extremos indexados).
        bool linearRing{false};       ///< `true` si es un anillo (`LinearRing`) y no una `LineString`.
    };

    /** @brief Resultado de @ref nearest. */
    struct Nearest {
        Point2D point;        ///< Extremo más cercano (el primer o el último punto de la línea).
        std::size_t index;    ///< Posición de la línea a la que pertenece (la que devolvió @ref insert).
    };

    /**
     * @brief Agrega una línea.
     * @param points Vértices (al menos uno).
     * @param linearRing Si la línea es un anillo cerrado.
     * @return La posición de la línea (crece de a uno desde 0).
     */
    std::size_t insert(std::vector<Point2D> points, bool linearRing = false);

    /**
     * @brief Línea más cercana a un punto, medida desde sus extremos (`rtree.nearest(..., 1)`).
     *
     * En un empate exacto gana el extremo insertado primero (cada línea aporta primero su inicio y luego su final).
     * @param p Punto de consulta.
     * @return El extremo y la línea, o nada si no queda ninguna.
     */
    std::optional<Nearest> nearest(const Point2D& p) const;

    /**
     * @brief Quita una línea del almacén (sigue ocupando su posición; las demás no se renumeran).
     * @param index Posición de la línea; una posición inválida o ya quitada no hace nada.
     */
    void remove(std::size_t index);

    /**
     * @brief Línea guardada (también las ya quitadas siguen accesibles).
     * @param index Posición devuelta por @ref insert; debe ser válida.
     * @return La línea.
     */
    const Line& line(std::size_t index) const { return lines_[index]; }

    /** @brief Cantidad de líneas que siguen en el almacén. @return La cantidad. */
    std::size_t size() const { return alive_; }

    /** @brief Líneas que quedan, en el orden en que se insertaron (`get_objects`). @return Las líneas. */
    std::vector<Line> objects() const;

private:
    void rebuildGrid() const;

    std::vector<Line> lines_;
    std::vector<bool> removed_;
    std::size_t alive_{0};

    // Grilla de extremos: cada entrada es 2 * línea (inicio) o 2 * línea + 1 (final). Se reconstruye cuando se inserta.
    mutable bool gridDirty_{true};
    mutable double originX_{0}, originY_{0}, cell_{1};
    mutable int nx_{1}, ny_{1};
    mutable std::vector<std::vector<std::size_t>> cells_;
};

}  // namespace flatcam
