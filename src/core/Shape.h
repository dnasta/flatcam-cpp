/**
 * @file Shape.h
 * @brief Figura geométrica 2D inmutable (equivalente a los objetos de Shapely) construida sobre GEOS.
 *
 * Aquí viven `Shape` (la figura), `ShapeType` (su tipo), `ShapeList` (una lista de figuras) y `PreparedShape` (una
 * figura indexada para consultas repetidas). Es la capa que reemplaza a Shapely 1.8 en el port: casi todo el
 * trabajo geométrico de FlatCAM (unir, restar, engrosar, simplificar, comprobar contenciones) pasa por acá.
 */
#pragma once

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "AffineTransform.h"
#include "Types.h"

struct GEOSGeom_t;  // Tipo opaco de GEOS (se evita incluir geos_c.h en la API pública).

namespace flatcam {

namespace detail {
/** @brief Acceso privilegiado a los detalles internos de `Shape` (solo para `Shape.cpp`; no es API pública). */
struct ShapeAccess;
}

/**
 * @brief Tipo de una figura (mismos valores que `GEOSGeomTypes`).
 *
 * Corresponde a las clases de Shapely: `Point`, `LineString`, `LinearRing`, `Polygon`, `MultiPoint`,
 * `MultiLineString`, `MultiPolygon` y `GeometryCollection`. El orden numérico importa: los valores `>= MultiPoint`
 * son las figuras compuestas (las que se expanden con `Shape::parts`).
 */
enum class ShapeType {
    Point = 0,               ///< Punto.
    LineString = 1,          ///< Polilínea abierta.
    LinearRing = 2,          ///< Polilínea cerrada y simple.
    Polygon = 3,             ///< Polígono con agujeros opcionales.
    MultiPoint = 4,          ///< Conjunto de puntos.
    MultiLineString = 5,     ///< Conjunto de polilíneas.
    MultiPolygon = 6,        ///< Conjunto de polígonos.
    GeometryCollection = 7   ///< Colección heterogénea (también el tipo de la figura vacía).
};

/**
 * @brief Figura 2D: punto, línea, anillo, polígono o colecciones de ellos.
 *
 * Es el reemplazo de los objetos `shapely.geometry.*` que FlatCAM usa en todo su código. Internamente
 * guarda una geometría GEOS con propiedad compartida (`std::shared_ptr`), por lo que copiar una @ref Shape es barato
 * (no copia la geometría) y las figuras nunca se modifican: toda operación devuelve una figura nueva.
 *
 * ### Invariantes y convenciones
 * - Una figura siempre contiene una geometría GEOS válida como objeto (aunque pueda ser topológicamente inválida o
 *   vacía). La figura por defecto es una `GEOMETRYCOLLECTION EMPTY`.
 * - Las coordenadas son 2D (no hay Z) y están en las unidades del objeto que la usa (mm por defecto); los ángulos
 *   de las funciones públicas están en grados.
 * - Los anillos exigen **al menos 4 coordenadas** (como Shapely) y se cierran solos si el último vértice no repite
 *   el primero.
 * - Los errores de GEOS (por ejemplo, geometrías inválidas en una unión) se informan lanzando
 *   @ref GeometryError.
 * - Cada hilo tiene su propio contexto GEOS: una `Shape` se puede leer desde varios hilos, pero el resultado
 *   depende del contexto del hilo que opera.
 *
 * ### Desvíos respecto de Shapely 1.8 (el del original)
 * - `unite` y `difference` devuelven directamente el otro operando si uno está vacío (evita miembros vacíos que con
 *   GEOS 3.12 aparecían en el resultado y que el original no tiene).
 * - `buffer` aplana antes las colecciones con figuras múltiples anidadas (regresión de GEOS 3.15.0).
 * - `centroid` y `representativePoint` lanzan @ref GeometryError con figuras vacías (en Shapely devuelven un punto
 *   vacío).
 * - Las funciones de GEOS pueden dar resultados distintos entre versiones (vértice inicial de los anillos, cantidad
 *   de vértices de un buffer): el port se verifica con GEOS 3.12 y 3.15 (ver `AGENTS.md`, sección 6).
 *
 * @code
 * using namespace flatcam;
 * Shape disk = Shape::circle({0, 0}, 1.0, 32);
 * Shape ring = disk.buffer(0.5).difference(disk);
 * double area = ring.area();
 * @endcode
 */
class Shape {
public:
    /** @brief Construye una figura vacía (`GEOMETRYCOLLECTION EMPTY`). */
    Shape();

    // ---------------------------------------------------------------- fábricas

    /**
     * @brief Crea un punto (`shapely.geometry.Point`).
     * @param p Coordenadas.
     * @return Figura de tipo Point.
     */
    static Shape point(const Point2D& p);

    /**
     * @brief Crea una polilínea abierta (`shapely.geometry.LineString`).
     * @param points Vértices (al menos 2).
     * @return Figura de tipo LineString.
     * @throws GeometryError si hay menos de 2 vértices.
     */
    static Shape lineString(const std::vector<Point2D>& points);

    /**
     * @brief Crea un anillo lineal (`shapely.geometry.LinearRing`); se cierra automáticamente si el último vértice
     *        no repite al primero.
     * @param points Vértices (al menos 3 distintos, es decir 4 coordenadas con la de cierre).
     * @return Figura de tipo LinearRing.
     * @throws GeometryError si el anillo no es válido (por ejemplo, menos de 4 coordenadas una vez cerrado).
     */
    static Shape linearRing(const std::vector<Point2D>& points);

    /**
     * @brief Crea un polígono (`shapely.geometry.Polygon`); los anillos se cierran automáticamente.
     *
     * No se comprueba la validez topológica (un polígono con autointersecciones se crea igual; usar @ref isValid y
     * @ref makeValid).
     * @param exterior Vértices del contorno exterior.
     * @param holes Anillos interiores (agujeros), vacío por defecto.
     * @return Figura de tipo Polygon.
     * @throws GeometryError si los anillos no son válidos (menos de 4 coordenadas).
     */
    static Shape polygon(const std::vector<Point2D>& exterior,
                         const std::vector<std::vector<Point2D>>& holes = {});

    /**
     * @brief Crea un rectángulo alineado con los ejes, como `shapely.geometry.box(..., ccw=True)`.
     *
     * Los vértices salen en el mismo orden que en Shapely: `(xmax, ymin)`, `(xmax, ymax)`, `(xmin, ymax)`,
     * `(xmin, ymin)` (antihorario). El orden importa porque determina el vértice inicial del contorno y, con él,
     * el orden del G-code.
     * @param xmin Límite izquierdo.
     * @param ymin Límite inferior.
     * @param xmax Límite derecho.
     * @param ymax Límite superior.
     * @return Polígono rectangular.
     */
    static Shape box(double xmin, double ymin, double xmax, double ymax);

    /**
     * @brief Crea un disco aproximado por un polígono, como `Point(c).buffer(r, resolution)` en Shapely.
     * @param center Centro.
     * @param radius Radio, en las unidades del objeto.
     * @param resolution Segmentos por cuarto de círculo (el polígono tiene `4 * resolution` lados).
     * @return Polígono que aproxima el disco.
     */
    static Shape circle(const Point2D& center, double radius, int resolution);

    /**
     * @brief Crea una figura a partir de texto WKT (`shapely.wkt.loads`).
     * @param wkt Texto en formato Well-Known Text.
     * @return Figura correspondiente.
     * @throws GeometryError si el texto no es válido.
     */
    static Shape fromWkt(const std::string& wkt);

    /**
     * @brief Agrupa figuras en una colección (MultiPolygon, MultiLineString, MultiPoint o
     *        GeometryCollection según su contenido), sin fusionarlas.
     *
     * Si todas las figuras son del mismo tipo simple (Polygon, LineString o Point) se crea la colección
     * homogénea correspondiente; en cualquier otro caso (tipos mezclados, múltiples, lista vacía) una
     * GeometryCollection. Las figuras se clonan, no se comparten.
     * @param shapes Figuras a agrupar.
     * @return Colección.
     */
    static Shape collection(const std::vector<Shape>& shapes);

    /**
     * @brief Unión de muchas figuras en una sola (equivale a `shapely.ops.unary_union`).
     *
     * Es la forma eficiente de unir muchas figuras (mucho más rápida que unirlas de a pares).
     * @param shapes Figuras a unir.
     * @return Figura resultante (vacía si la lista está vacía).
     * @throws GeometryError si GEOS falla.
     */
    static Shape unaryUnion(const std::vector<Shape>& shapes);

    /**
     * @brief Versión de la biblioteca GEOS con la que corre el programa (`GEOSversion`).
     * @return Por ejemplo `"3.12.1-CAPI-1.18.1"`. Sirve para que los tests relajen tolerancias según la versión.
     */
    static std::string geosVersion();

    // ------------------------------------------------------------- propiedades

    /** @brief Tipo de la figura (`geom_type`). @return El tipo. */
    ShapeType type() const;
    /** @brief Indica si la figura no contiene puntos (`is_empty`). @return `true` si está vacía. */
    bool isEmpty() const;
    /** @brief Indica si la figura es válida según las reglas OGC (`is_valid`). @return `true` si es válida. */
    bool isValid() const;
    /**
     * @brief Une las líneas que comparten extremos (`shapely.ops.linemerge`).
     * @param shapes Líneas a unir (se ignoran las figuras que no sean líneas).
     * @return Una línea o una colección de líneas; vacía si la lista está vacía.
     * @throws GeometryError si GEOS falla.
     */
    static Shape lineMerge(const std::vector<Shape>& shapes);

    /** @brief Indica si la figura es una línea cerrada y simple (`is_ring` de Shapely). @return `true` si es un anillo. */
    bool isRing() const;

    /**
     * @brief Punto a una distancia dada desde el inicio de una línea (`interpolate` de Shapely).
     *
     * La distancia se mide sobre la línea, recorriendo sus vértices en orden.
     * @param distance Distancia medida sobre la línea, en las unidades del objeto (se acota entre 0 y el largo).
     * @return El punto.
     */
    Shape interpolate(double distance) const;

    /**
     * @brief Tramo de una línea entre dos distancias medidas desde su inicio (`shapely.ops.substring`).
     *
     * Las distancias se acotan a `[0, largo]`. Los vértices intermedios de la línea que caen estrictamente entre
     * ambas distancias se conservan.
     * @param startDistance Distancia inicial.
     * @param endDistance Distancia final; si es menor que la inicial el tramo sale invertido.
     * @return Línea con el tramo pedido (un punto si ambas distancias coinciden).
     */
    Shape substring(double startDistance, double endDistance) const;

    /** @brief Área de la figura (`area`; 0 para puntos y líneas). @return El área, en unidades al cuadrado. */
    double area() const;
    /** @brief Longitud de la figura (`length`; perímetro en polígonos). @return La longitud, en las unidades del objeto. */
    double length() const;

    /**
     * @brief Caja delimitadora (`bounds`).
     * @return La caja, o `std::nullopt` si la figura está vacía (en Shapely 1.8 serían infinitos).
     */
    std::optional<BoundingBox> bounds() const;

    /**
     * @brief Centroide de la figura (`centroid`).
     * @return El centroide.
     * @throws GeometryError si la figura está vacía.
     */
    Point2D centroid() const;

    /**
     * @brief Un punto que seguro está dentro de la figura (`representative_point`, GEOS PointOnSurface).
     * @return El punto.
     * @throws GeometryError si la figura está vacía.
     */
    Point2D representativePoint() const;

    /** @brief Cantidad de componentes de una figura múltiple (1 para figuras simples). @return Número de componentes. */
    std::size_t numParts() const;

    /**
     * @brief Componentes de una figura múltiple o colección.
     *
     * Reproduce la iteración sobre `MultiPolygon`/`MultiLineString`/`GeometryCollection` que hace
     * `camlib.py` (`for g in geom`). Una figura simple devuelve una lista con ella misma. Los componentes se
     * clonan (no se comparten con la figura original).
     * @return Lista de componentes.
     */
    std::vector<Shape> parts() const;

    /**
     * @brief Contorno exterior de un polígono (`exterior`).
     * @return Figura LinearRing.
     * @throws GeometryError si la figura no es un polígono.
     */
    Shape exterior() const;

    /**
     * @brief Anillos interiores (agujeros) de un polígono (`interiors`).
     * @return Lista de LinearRing; vacía si la figura no es un polígono.
     */
    std::vector<Shape> interiors() const;

    /**
     * @brief Vértices de un punto, polilínea o anillo (del contorno exterior en un polígono) (`coords`).
     *
     * Para un anillo o un polígono el último vértice repite al primero. No admite colecciones.
     * @return Lista de vértices en orden.
     * @throws GeometryError si la figura no tiene secuencia de coordenadas (por ejemplo, una colección o una
     *         figura vacía de ese tipo).
     */
    std::vector<Point2D> coordinates() const;

    // ------------------------------------------------------ operaciones booleanas

    /**
     * @brief Unión con otra figura (`union`).
     * @param o Otra figura.
     * @return Resultado. Si una de las dos está vacía se devuelve directamente la otra (sin llamar a GEOS).
     * @throws GeometryError si GEOS falla.
     */
    Shape unite(const Shape& o) const;
    /**
     * @brief Diferencia (esta menos @p o) (`difference`).
     * @param o Figura a restar.
     * @return Resultado. Si alguna de las dos está vacía se devuelve esta figura sin cambios.
     * @throws GeometryError si GEOS falla (por ejemplo, figuras inválidas).
     */
    Shape difference(const Shape& o) const;
    /**
     * @brief Intersección (`intersection`).
     * @param o Otra figura.
     * @return Resultado.
     * @throws GeometryError si GEOS falla.
     */
    Shape intersection(const Shape& o) const;
    /**
     * @brief Diferencia simétrica (`symmetric_difference`): lo que está en una figura o en la otra, pero no en ambas.
     * @param o Otra figura.
     * @return Resultado.
     * @throws GeometryError si GEOS falla.
     */
    Shape symmetricDifference(const Shape& o) const;

    // --------------------------------------------------------------- predicados

    /**
     * @brief Indica si @p o está completamente dentro de esta figura (`contains`).
     * @param o Otra figura.
     * @return `true` si la contiene (el borde no cuenta como interior: un punto sobre el borde no está contenido).
     * @throws GeometryError si GEOS falla.
     */
    bool contains(const Shape& o) const;
    /**
     * @brief Indica si esta figura está completamente dentro de @p o (`within`).
     * @param o Otra figura.
     * @return `true` si está contenida.
     * @throws GeometryError si GEOS falla.
     */
    bool within(const Shape& o) const;
    /**
     * @brief Indica si comparten al menos un punto (`intersects`).
     * @param o Otra figura.
     * @return `true` si se intersectan (tocarse en el borde cuenta).
     * @throws GeometryError si GEOS falla.
     */
    bool intersects(const Shape& o) const;
    /**
     * @brief Predicado `crosses` (se cruzan: comparten algo del interior sin que uno contenga al otro).
     * @param o Otra figura.
     * @return Si se cruzan.
     * @throws GeometryError si GEOS falla.
     */
    bool crosses(const Shape& o) const;
    /**
     * @brief Indica si no comparten ningún punto (`disjoint`).
     * @param o Otra figura.
     * @return `true` si son disjuntas.
     * @throws GeometryError si GEOS falla.
     */
    bool disjoint(const Shape& o) const;
    /**
     * @brief Distancia mínima a otra figura (`distance`).
     * @param o Otra figura.
     * @return La distancia, en las unidades del objeto (0 si se tocan o se solapan).
     * @throws GeometryError si GEOS falla.
     */
    double distance(const Shape& o) const;
    /**
     * @brief Los dos puntos más cercanos entre esta figura y otra (`shapely.ops.nearest_points`).
     * @param o Otra figura.
     * @return El punto de esta figura y el de @p o; vacío si alguna de las dos está vacía.
     * @throws GeometryError si GEOS falla.
     */
    std::optional<std::pair<Point2D, Point2D>> nearestPoints(const Shape& o) const;
    /**
     * @brief Igualdad topológica, mismo conjunto de puntos (`equals`).
     * @param o Otra figura.
     * @return `true` si son equivalentes aunque difiera el orden o el vértice inicial.
     * @throws GeometryError si GEOS falla.
     */
    bool equals(const Shape& o) const;

    /**
     * @brief Igualdad exacta de coordenadas con tolerancia (`equals_exact`).
     * @param o Otra figura.
     * @param tolerance Diferencia máxima admitida por coordenada (0 = exacta).
     * @return `true` si tienen la misma estructura y coordenadas dentro de la tolerancia (el orden de los
     *         vértices importa).
     * @throws GeometryError si GEOS falla.
     */
    bool equalsExact(const Shape& o, double tolerance = 0.0) const;

    // ----------------------------------------------------------- construcciones

    /**
     * @brief Buffer (offset) de la figura, equivalente a `shape.buffer(...)` de Shapely.
     *
     * Es la operación más usada por las herramientas (aislamiento, NCC, Paint, CutOut). Una distancia negativa
     * contrae los polígonos; en una línea o un punto genera una figura vacía. Como en Shapely 1.8, el resultado del
     * buffer de un conjunto de polígonos puede ser un MultiPolygon.
     * @param distance Distancia en las unidades del objeto; negativa contrae los polígonos.
     * @param resolution Segmentos por cuarto de círculo (16 por defecto, como Shapely).
     * @param join Tipo de unión de esquinas.
     * @param cap Tipo de extremos (solo afecta a líneas).
     * @param mitreLimit Límite de ingletes cuando @p join es JoinStyle::Mitre (5.0 como Shapely).
     * @return Figura con el buffer aplicado.
     * @throws GeometryError si GEOS falla.
     * @note Desvío consciente: una GeometryCollection que contiene figuras múltiples se aplana antes de aplicar el
     *       buffer, porque GEOS 3.15.0 se quedaba solo con la primera parte de cada figura múltiple.
     */
    Shape buffer(double distance, int resolution = 16, JoinStyle join = JoinStyle::Round,
                 CapStyle cap = CapStyle::Round, double mitreLimit = 5.0) const;

    /**
     * @brief Línea paralela a una distancia, a la izquierda o a la derecha (`parallel_offset` de Shapely 1.8).
     *
     * Usa `GEOSOffsetCurve` como Shapely: a la derecha la distancia se pasa negativa.
     * @param distance Distancia, en las unidades del objeto.
     * @param rightSide `true` para el lado derecho (`side='right'`).
     * @param resolution Segmentos por cuarto de círculo en las esquinas redondeadas.
     * @param join Estilo de las esquinas (redondeado por defecto, como Shapely).
     * @param mitreLimit Límite de inglete.
     * @return La línea (o varias), o vacía.
     * @throws GeometryError si GEOS falla.
     */
    Shape parallelOffset(double distance, bool rightSide, int resolution = 16, JoinStyle join = JoinStyle::Round,
                         double mitreLimit = 5.0) const;
    /**
     * @brief Simplifica la figura (`simplify`, algoritmo de Douglas-Peucker).
     *
     * FlatCAM lo usa para reducir los vértices del G-code con la tolerancia `global_tolerance / 20`.
     * @param tolerance Distancia máxima de desvío, en las unidades del objeto.
     * @param preserveTopology Si es `true` evita generar figuras inválidas.
     * @return Figura simplificada.
     * @throws GeometryError si GEOS falla.
     */
    Shape simplify(double tolerance, bool preserveTopology = true) const;

    /**
     * @brief Envolvente convexa (`convex_hull`).
     * @return Figura convexa mínima que contiene a esta.
     * @throws GeometryError si GEOS falla.
     */
    Shape convexHull() const;

    /**
     * @brief Rectángulo que la contiene (`envelope` de Shapely), con los vértices en el orden de GEOS.
     * @return El rectángulo (un punto o una línea si la figura no tiene área en alguna dirección).
     * @throws GeometryError si GEOS falla.
     */
    Shape envelope() const;

    /**
     * @brief Diagrama de Voronoi de los puntos de la figura (`shapely.ops.voronoi_diagram`, GEOSVoronoiDiagram).
     *
     * Lo usa la autonivelación para asignar a cada punto de sondeo su celda.
     * @param envelope Recorte que se le pasa a GEOS (puede quedar más grande); si está vacío GEOS elige el suyo.
     * @param tolerance Tolerancia de GEOS.
     * @return Una colección con un polígono por punto.
     * @throws GeometryError si GEOS falla.
     */
    Shape voronoiDiagram(const Shape& envelope, double tolerance = 0.0) const;

    /**
     * @brief Triángulos que cubren exactamente la superficie de los polígonos (para rellenarlos al dibujar).
     *
     * Usa la triangulación de Delaunay restringida de GEOS, que respeta los bordes y los agujeros. Las líneas y los
     * puntos no tienen superficie y no aportan triángulos. No existe en Shapely: la usa el canvas OpenGL del port.
     * Los MultiPolygon y las colecciones se recorren componente por componente.
     * @return Vértices de a tres (cada terna es un triángulo); vacío si la figura está vacía o no tiene superficie.
     * @throws GeometryError si GEOS falla (por ejemplo, con un polígono inválido).
     */
    std::vector<Point2D> triangulate() const;

    /**
     * @brief Repara una figura inválida (`shapely.validation.make_valid`).
     * @return Figura válida equivalente (puede cambiar de tipo, por ejemplo a un MultiPolygon).
     * @throws GeometryError si GEOS falla.
     */
    Shape makeValid() const;

    /**
     * @brief Convierte un LinearRing en LineString (otros tipos se devuelven sin cambios).
     *
     * Útil porque algunas operaciones (por ejemplo las de líneas del CNC Job) esperan LineString y no aceptan un
     * LinearRing.
     * @return Figura resultante.
     */
    Shape asLineString() const;

    // ----------------------------------------------------------- transformaciones

    /**
     * @brief Aplica una transformación afín a todos los vértices.
     * @param t Transformación.
     * @return Figura transformada.
     * @throws GeometryError si GEOS falla.
     */
    Shape transform(const AffineTransform& t) const;

    /**
     * @brief Escala la figura (`shapely.affinity.scale`).
     * @param sx Factor en X.
     * @param sy Factor en Y.
     * @param origin Punto fijo; si no se indica se usa el centro de la caja delimitadora (`origin='center'`,
     *        el valor por defecto de Shapely).
     * @return Figura escalada.
     */
    Shape scale(double sx, double sy, const std::optional<Point2D>& origin = std::nullopt) const;

    /**
     * @brief Traslada la figura (`shapely.affinity.translate`).
     * @param dx Desplazamiento en X, en las unidades del objeto.
     * @param dy Desplazamiento en Y, en las unidades del objeto.
     * @return Figura trasladada.
     */
    Shape translate(double dx, double dy) const;

    /**
     * @brief Acerca los vértices de esta figura a los de otra (`shapely.ops.snap`).
     * @param reference Figura de referencia.
     * @param tolerance Distancia máxima, en las unidades del objeto.
     * @return La figura ajustada.
     * @throws GeometryError si GEOS falla.
     */
    Shape snap(const Shape& reference, double tolerance) const;

    /**
     * @brief Rota la figura (`shapely.affinity.rotate`).
     * @param angleDegrees Ángulo en grados (antihorario positivo).
     * @param origin Centro de giro; si no se indica se usa el centro de la caja delimitadora.
     * @return Figura rotada.
     */
    Shape rotate(double angleDegrees, const std::optional<Point2D>& origin = std::nullopt) const;

    /**
     * @brief Inclina la figura (`shapely.affinity.skew`).
     * @param xAngleDegrees Ángulo de cizalla en X, en grados.
     * @param yAngleDegrees Ángulo de cizalla en Y, en grados.
     * @param origin Punto fijo; si no se indica se usa el centro de la caja delimitadora.
     * @return Figura inclinada.
     */
    Shape skew(double xAngleDegrees, double yAngleDegrees,
               const std::optional<Point2D>& origin = std::nullopt) const;

    // ------------------------------------------------------------------ salida

    /**
     * @brief Texto WKT de la figura (`wkt`).
     *
     * Sin ceros sobrantes (`trim`). Los proyectos `.FlatPrj` guardan las geometrías en este formato.
     * @param precision Decimales a conservar; un valor negativo usa la precisión completa.
     * @return Texto WKT.
     * @throws GeometryError si GEOS falla.
     */
    std::string toWkt(int precision = -1) const;

private:
    friend struct detail::ShapeAccess;

    /** @brief Construye tomando posesión de una geometría GEOS. @param g Geometría GEOS. */
    explicit Shape(std::shared_ptr<GEOSGeom_t> g) : geom_(std::move(g)) {}

    std::shared_ptr<GEOSGeom_t> geom_;  ///< Geometría GEOS con propiedad compartida.
};

/** @brief Lista de figuras: reemplaza a las listas (anidadas) de objetos Shapely de FlatCAM (`solid_geometry`, etc.). */
using ShapeList = std::vector<Shape>;

/**
 * @brief Una figura preparada para consultarla muchas veces (`shapely.prepared.prep`).
 *
 * GEOS indexa la figura una sola vez y después cada consulta es mucho más rápida. Se usa cuando la misma figura grande
 * (por ejemplo el polígono que se está limpiando) se compara con miles de figuras chicas. Los resultados son los mismos
 * que los de los predicados de @ref Shape. Guarda una copia (compartida) de la figura original para mantenerla viva
 * mientras GEOS la referencia. No se puede copiar; se mueve por referencia o por puntero inteligente.
 *
 * @code
 * PreparedShape area(bigPolygon);
 * for (const Shape& piece : pieces)
 *     if (area.contains(piece)) { ... }
 * @endcode
 */
class PreparedShape {
public:
    /**
     * @brief Prepara una figura.
     * @param shape Figura a consultar (se conserva una copia).
     * @throws GeometryError si GEOS no puede prepararla.
     */
    explicit PreparedShape(const Shape& shape);
    /** @brief Libera la geometría preparada de GEOS. */
    ~PreparedShape();
    PreparedShape(const PreparedShape&) = delete;             ///< No se copia.
    PreparedShape& operator=(const PreparedShape&) = delete;  ///< No se copia.

    /**
     * @brief Si la figura preparada contiene a otra (igual que `other.within(shape)`).
     * @param other Figura a comprobar.
     * @return `true` si @p other queda dentro.
     * @throws GeometryError si GEOS falla.
     */
    bool contains(const Shape& other) const;

    /**
     * @brief Si la figura preparada toca a otra (igual que `shape.intersects(other)`).
     * @param other Figura a comprobar.
     * @return `true` si tienen algún punto en común.
     * @throws GeometryError si GEOS falla.
     */
    bool intersects(const Shape& other) const;

private:
    struct Impl;                  ///< Detalles ocultos (figura y geometría preparada de GEOS).
    std::unique_ptr<Impl> impl_;  ///< Implementación (idioma pimpl, para no exponer GEOS).
};

}  // namespace flatcam
