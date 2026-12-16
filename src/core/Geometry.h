/**
 * @file Geometry.h
 * @brief Contenedor de geometría base de FlatCAM (port de la clase `Geometry` de `camlib.py`).
 */
#pragma once

#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "Shape.h"
#include "Types.h"

namespace flatcam {

/**
 * @brief Geometría asociada a una herramienta (equivale a `tools[n]['solid_geometry']` en Python).
 *
 * En FlatCAM cada entrada de `Geometry.tools` es un diccionario con muchos campos (datos, diámetro, desplazamiento,
 * etc.); en el núcleo solo interesa la geometría. Los datos de cada herramienta de las capas superiores (GUI,
 * `CncJob`) viven en sus propias estructuras.
 */
struct ToolEntry {
    ShapeList solidGeometry;  ///< Figuras sólidas de esta herramienta (en las unidades del objeto, mm por defecto).
};

/**
 * @brief Clase base de todos los objetos con geometría (Gerber, Excellon, Geometry, CNCJob).
 *
 * Es el port de `camlib.Geometry` (`camlib.py`). Guarda la geometría sólida como una lista de @ref Shape y ofrece
 * las operaciones comunes: agregar figuras, calcular límites, aplanar, reflejar, rotar, inclinar,
 * aplicar buffer y convertir unidades.
 *
 * ### Estado que guarda
 * - La geometría sólida (@ref solidGeometry): lo que se dibuja y se usa para generar G-code.
 * - La geometría de seguimiento (@ref followGeometry, `follow_geometry`): las líneas centrales de los trazos, que
 *   usa la opción "Seguir" de Isolation y de Paint.
 * - La geometría aplanada (@ref flatGeometry, `flat_geometry`), resultado de la última llamada a @ref flatten.
 * - La geometría por herramienta (@ref tools): cuando @ref multigeo está activo, las transformaciones operan sobre
 *   cada herramienta y no sobre la lista sólida.
 * - Las unidades y los pasos por círculo (`geo_steps_per_circle`) con que se aproximan los círculos y los buffers.
 *
 * Todas las coordenadas y distancias están en las @ref units del objeto (milímetros por defecto).
 *
 * ### Diferencias respecto de Python
 * - Las listas anidadas de objetos Shapely se representan con una @ref ShapeList plana; las figuras
 *   múltiples (por ejemplo un MultiPolygon) se siguen tratando como un solo elemento y se expanden
 *   al aplanar.
 * - `solid_geometry = None` y `solid_geometry = []` son equivalentes (lista vacía).
 * - `bounds()` devuelve `(0, 0, 0, 0)` cuando no hay geometría, en lugar de `(inf, inf, -inf, -inf)`.
 * - `union()` se llama @ref unionAll porque `union` es una palabra reservada de C++.
 * - Los métodos que en Python dependen de la aplicación (barra de progreso, opciones, mensajes) no
 *   forman parte de esta clase; esa responsabilidad pasa a las capas superiores.
 *
 * Las subclases deben reimplementar @ref scale y @ref offset, que en la base no hacen nada (igual que
 * en `camlib.py`). Los demás métodos de transformación también son virtuales: `Gerber` y `Excellon`
 * los redefinen para mover además sus datos propios (aperturas, taladros).
 *
 * @note La clase no es segura entre hilos: los métodos que modifican la geometría (incluidos @ref bounds con
 *       `flatten = true` y @ref flatten) no se pueden llamar a la vez desde dos hilos sobre el mismo objeto.
 *
 * @code
 * using namespace flatcam;
 * Geometry g;                                   // mm, 128 pasos por cuarto de círculo
 * g.addCircle({0, 0}, 1.0);                     // disco de 2 mm de diámetro
 * g.addPolygon({{5, 0}, {6, 0}, {6, 1}, {5, 1}});
 * BoundingBox box = g.bounds();                 // (-1, -1, 6, 1)
 * g.mirror(Axis::Y, {0, 0});                    // espeja en X respecto de x = 0
 * @endcode
 */
class Geometry {
public:
    /**
     * @brief Crea un contenedor vacío.
     * @param stepsPerCircle Segmentos por cuarto de círculo usados en los buffers y en los círculos agregados
     *        (`geo_steps_per_circle`, 128 por defecto como en FlatCAM). Pese al nombre, se pasa tal cual como
     *        `resolution` (segmentos por cuarto) a `Shape::buffer` / `Shape::circle`.
     * @param units Unidades de la geometría.
     */
    explicit Geometry(int stepsPerCircle = 128, Units units = Units::Millimeters);

    /** @brief Destructor virtual (la clase se hereda). */
    virtual ~Geometry() = default;

    // ---------------------------------------------------------------- atributos

    /** @brief Unidades actuales de la geometría (`units`). @return Las unidades. */
    Units units() const { return units_; }
    /**
     * @brief Cambia las unidades **sin escalar** la geometría.
     *
     * Solo cambia la etiqueta; para convertir también las coordenadas se usa @ref convertUnits.
     * @param u Nuevas unidades.
     */
    void setUnits(Units u) { units_ = u; }

    /** @brief Segmentos por cuarto de círculo usados en los buffers (`geo_steps_per_circle`). @return Cantidad de segmentos. */
    int stepsPerCircle() const { return stepsPerCircle_; }
    /** @brief Cambia los segmentos por cuarto de círculo. @param n Cantidad (>= 1; no se valida). */
    void setStepsPerCircle(int n) { stepsPerCircle_ = n; }

    /**
     * @brief Tolerancia de dibujo (`drawing_tolerance`), en las unidades del objeto.
     * @return La tolerancia (0 de fábrica). La guarda la base pero la usan las subclases y la GUI.
     */
    double drawingTolerance() const { return drawingTolerance_; }
    /** @brief Cambia la tolerancia de dibujo. @param t Nueva tolerancia, en las unidades del objeto. */
    void setDrawingTolerance(double t) { drawingTolerance_ = t; }

    /**
     * @brief Indica si la geometría se guarda por herramienta (`multigeo`).
     * @return `true` si está activo el modo multigeo: las transformaciones recorren @ref tools en vez de
     *         @ref solidGeometry.
     */
    bool multigeo() const { return multigeo_; }
    /** @brief Activa o desactiva el modo multigeo. @param on Nuevo valor. */
    void setMultigeo(bool on) { multigeo_ = on; }

    /**
     * @brief Factor de conversión aplicado en el último cambio de unidades (`file_units_factor`).
     * @return El factor (1.0 si nunca se convirtió; 25.4 tras pasar de pulgadas a mm; 1/25.4 al revés).
     */
    double fileUnitsFactor() const { return fileUnitsFactor_; }

    /** @brief Figuras sólidas (acceso de lectura y escritura, `solid_geometry`). @return Referencia a la lista. */
    ShapeList& solidGeometry() { return solid_; }
    /** @brief Figuras sólidas (solo lectura, `solid_geometry`). @return Referencia constante a la lista. */
    const ShapeList& solidGeometry() const { return solid_; }

    /** @brief Figuras de seguimiento (`follow_geometry`), acceso de lectura y escritura. @return Referencia a la lista. */
    ShapeList& followGeometry() { return follow_; }
    /** @brief Figuras de seguimiento (`follow_geometry`), solo lectura. @return Referencia constante a la lista. */
    const ShapeList& followGeometry() const { return follow_; }

    /**
     * @brief Resultado del último aplanado (`flat_geometry`).
     * @return Referencia constante a la lista; está vacía hasta que se llame a @ref flatten (o a @ref bounds con
     *         `flatten = true`). La referencia se invalida con el siguiente aplanado.
     */
    const ShapeList& flatGeometry() const { return flat_; }

    /**
     * @brief Geometría por herramienta (`tools`), acceso de lectura y escritura.
     * @return Referencia al mapa número de herramienta -> entrada, ordenado por número.
     */
    std::map<int, ToolEntry>& tools() { return tools_; }
    /** @brief Geometría por herramienta (`tools`), solo lectura. @return Referencia constante al mapa de herramientas. */
    const std::map<int, ToolEntry>& tools() const { return tools_; }

    // ------------------------------------------------------------- agregar figuras

    /**
     * @brief Agrega un círculo a la geometría (`add_circle`).
     *
     * El círculo se aproxima con @ref stepsPerCircle segmentos por cuarto. Se agrega a la lista sólida y a la
     * herramienta indicada.
     * @param origin Centro.
     * @param radius Radio, en las unidades del objeto.
     * @param tool Número de herramienta; si no existe en @ref tools se usa la 1 (que se crea si hace falta).
     * @return `true` si se agregó; `false` si el círculo resultó inválido (`"fail"` en Python).
     */
    bool addCircle(const Point2D& origin, double radius, std::optional<int> tool = std::nullopt);

    /**
     * @brief Agrega un polígono (`add_polygon`).
     * @param points Vértices del contorno (el anillo se cierra solo; hacen falta al menos 3 distintos).
     * @param tool Número de herramienta; si no existe se usa la 1.
     * @return `true` si se agregó; `false` si el polígono es inválido (incluye los vértices insuficientes, que en
     *         Shapely lanzan una excepción que el original atrapa).
     */
    bool addPolygon(const std::vector<Point2D>& points, std::optional<int> tool = std::nullopt);

    /**
     * @brief Agrega una polilínea (`add_polyline`).
     * @param points Vértices de la polilínea (al menos 2).
     * @param tool Número de herramienta; si no existe se usa la 1.
     * @return `true` si se agregó; `false` si la polilínea es inválida.
     */
    bool addPolyline(const std::vector<Point2D>& points, std::optional<int> tool = std::nullopt);

    /**
     * @brief Resta un polígono de los trazos de la geometría (`subtract_polygon`).
     *
     * Solo opera sobre los trazos: la geometría se aplana con `pathOnly = true` (los polígonos pasan a ser sus
     * contornos) y a cada línea se le resta @p points. Las figuras que no son líneas se ignoran con el aviso
     * "Not implemented." del registro (igual que el original). El resultado reemplaza a la geometría sólida con una
     * sola figura (la unión de las diferencias). Efecto colateral: deja el aplanado en @ref flatGeometry.
     * @param points Vértices del polígono a restar.
     * @throws GeometryError si @p points no forma un polígono válido.
     */
    void subtractPolygon(const std::vector<Point2D>& points);

    // ------------------------------------------------------------------ consultas

    /** @brief Indica si no hay figuras sólidas (`is_empty`). @return `true` si la lista sólida está vacía. */
    bool isEmpty() const { return solid_.empty(); }

    /**
     * @brief Límites rectangulares de la geometría (`bounds`).
     *
     * En modo @ref multigeo acumula los límites de todas las herramientas; si no, los de la lista sólida. Las
     * figuras vacías se ignoran.
     * @param flatten Si es `true`, primero aplana la geometría y reemplaza la lista sólida por el
     *        resultado (igual que en Python). En multigeo solo se aplana una copia de cada herramienta.
     * @return Caja delimitadora, o `(0, 0, 0, 0)` si no hay geometría (desvío: Python devuelve infinitos).
     */
    BoundingBox bounds(bool flatten = false);

    /**
     * @brief Ancho y alto de los límites (`size`).
     * @return Par `(ancho, alto)`; `(0, 0)` con el aviso "Solid_geometry not computed yet." si la lista sólida está
     *         vacía (aunque haya herramientas en modo multigeo, como en el original).
     */
    std::pair<double, double> size();

    /**
     * @brief Busca la figura que contiene un punto (`find_polygon`).
     *
     * Recorre las figuras en orden (expandiendo las múltiples) y devuelve la primera que contiene al punto. Un
     * anillo lineal se trata como el polígono que encierra.
     * @param point Punto a ubicar.
     * @param geoset Conjunto donde buscar; si es nulo se usa la geometría sólida.
     * @return La primera figura que contiene al punto, o `std::nullopt` si ninguna.
     */
    std::optional<Shape> findPolygon(const Point2D& point, const ShapeList* geoset = nullptr) const;

    /**
     * @brief Todos los anillos interiores (agujeros) de los polígonos (`get_interiors`).
     * @param geometry Conjunto a recorrer; si es nulo se usa la geometría sólida.
     * @return Lista de anillos interiores (LinearRing), en el orden de recorrido; las figuras que no son polígonos
     *         no aportan nada.
     */
    ShapeList getInteriors(const ShapeList* geometry = nullptr) const;

    /**
     * @brief Todos los contornos exteriores de los polígonos (`get_exteriors`).
     * @param geometry Conjunto a recorrer; si es nulo se usa la geometría sólida.
     * @return Lista de contornos exteriores (LinearRing); las figuras que no son polígonos no aportan nada.
     */
    ShapeList getExteriors(const ShapeList* geometry = nullptr) const;

    /**
     * @brief Expande figuras múltiples en una lista de figuras simples (`flatten`).
     *
     * Recorre recursivamente MultiPolygon, MultiLineString, MultiPoint y GeometryCollection hasta dejar figuras
     * simples. El resultado queda en @ref flatGeometry. La entrada se copia primero, así que @p geometry puede ser la
     * propia lista sólida o la de aplanado.
     * @param geometry Conjunto a aplanar; si es nulo se usa la geometría sólida.
     * @param reset Si es `true` vacía @ref flatGeometry antes de empezar; si es `false` acumula sobre lo anterior.
     * @param pathOnly Si es `true`, los polígonos se expanden en su contorno exterior y sus anillos
     *        interiores (queda solo "el camino", sin relleno).
     * @return Referencia a @ref flatGeometry.
     */
    const ShapeList& flatten(const ShapeList* geometry = nullptr, bool reset = true, bool pathOnly = false);

    // ------------------------------------------------------------ transformaciones

    /**
     * @brief Reemplaza la geometría sólida por la unión de todas sus figuras (`union`).
     *
     * Tras la llamada la lista sólida tiene un solo elemento (la unión, que puede ser un MultiPolygon). Con la lista
     * vacía deja una figura vacía.
     * @throws GeometryError si GEOS falla (por ejemplo, figuras inválidas).
     */
    void unionAll();

    /**
     * @brief Escala la geometría. En la base no hace nada; las subclases lo reimplementan.
     *
     * (En `camlib.py` la base define `scale` con `pass`.) Lo usa @ref convertUnits, por lo que en una `Geometry`
     * pura convertir las unidades solo cambia la etiqueta.
     * @param xfactor Factor en X.
     * @param yfactor Factor en Y.
     * @param point Punto de referencia, si corresponde.
     */
    virtual void scale(double xfactor, double yfactor, const std::optional<Point2D>& point = std::nullopt);

    /**
     * @brief Desplaza la geometría. En la base no hace nada; las subclases lo reimplementan.
     * @param vect Vector de desplazamiento, en las unidades del objeto.
     */
    virtual void offset(const Point2D& vect);

    /**
     * @brief Convierte la geometría a otras unidades (`convert_units`).
     *
     * Escala por 25.4 (de pulgadas a mm) o por 1/25.4 (de mm a pulgadas) llamando a @ref scale (que las subclases
     * redefinen) y actualiza @ref units y @ref fileUnitsFactor.
     * @param objUnits Unidades de destino.
     * @return Factor de escala aplicado (1.0 si las unidades ya coinciden, sin tocar nada).
     */
    virtual double convertUnits(Units objUnits);

    /**
     * @brief Refleja la geometría alrededor de un eje (`mirror`).
     *
     * Implementado como una escala de -1 en la coordenada invertida respecto de @p point. Opera sobre las
     * herramientas en modo @ref multigeo y sobre la lista sólida si no.
     * @param axis Eje de reflexión (X invierte las Y, Y invierte las X).
     * @param point Punto por el que pasa el eje.
     */
    virtual void mirror(Axis axis, const Point2D& point);

    /**
     * @brief Rota la geometría (`rotate`).
     * @param angle Ángulo en grados (antihorario positivo).
     * @param point Centro de giro.
     */
    virtual void rotate(double angle, const Point2D& point);

    /**
     * @brief Inclina la geometría (`skew`).
     * @param angleX Ángulo de cizalla en X, en grados.
     * @param angleY Ángulo de cizalla en Y, en grados.
     * @param point Punto fijo.
     */
    virtual void skew(double angleX, double angleY, const Point2D& point);

    /**
     * @brief Aplica un buffer a cada figura (`buffer`).
     *
     * Con @p distance igual a 0 no hace nada. En modo @ref multigeo se procesan las herramientas y, además, siempre la
     * lista sólida (como en `camlib.py`). La resolución del buffer es @ref stepsPerCircle.
     * @param distance Distancia de offset en las unidades del objeto (negativa contrae); si @p factor es `true` es
     *        el factor de escala.
     * @param join Tipo de unión de esquinas.
     * @param factor Si es `true`, en lugar de un buffer escala cada figura respecto de su centro.
     * @throws GeometryError si GEOS falla.
     */
    virtual void buffer(double distance, JoinStyle join, bool factor);

private:
    /** @brief Aplica @p fn a cada figura de la geometría sólida (o de las herramientas en multigeo). */
    template <typename Fn>
    void applyToAll(Fn fn);

    /** @brief Agrega una figura a la herramienta indicada (o a la 1 si no existe). */
    void addToTool(const Shape& shape, std::optional<int> tool);

    Units units_;                       ///< Unidades de la geometría.
    int stepsPerCircle_;                ///< Segmentos por cuarto de círculo en buffers y círculos.
    double drawingTolerance_{0.0};      ///< Tolerancia de dibujo.
    bool multigeo_{false};              ///< Si la geometría se guarda por herramienta.
    double fileUnitsFactor_{1.0};       ///< Último factor de conversión de unidades.
    ShapeList solid_;                   ///< Geometría sólida.
    ShapeList follow_;                  ///< Geometría de seguimiento.
    ShapeList flat_;                    ///< Resultado del último aplanado.
    std::map<int, ToolEntry> tools_;    ///< Geometría por herramienta.
};

}  // namespace flatcam
