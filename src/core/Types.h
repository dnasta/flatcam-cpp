/**
 * @file Types.h
 * @brief Tipos básicos compartidos por todo el núcleo: puntos, cajas, unidades y enumeraciones.
 *
 * Reúne los pequeños tipos de valor que el resto del núcleo (`Shape`, `Geometry`, los parsers y las herramientas) usa
 * como vocabulario común. En FlatCAM (Python) casi todo esto no existe como clase: los puntos son tuplas `(x, y)`, las
 * cajas son tuplas `(minx, miny, maxx, maxy)` (lo que devuelve `bounds` de Shapely) y las unidades y los estilos de
 * esquina son cadenas de texto o enteros sueltos. Acá se les da un tipo para que el compilador detecte confusiones.
 *
 * Convenciones del núcleo:
 * - Todas las longitudes están en las unidades del objeto que las usa (milímetros por defecto, ver `Units`).
 * - Los ángulos que reciben las funciones públicas están en **grados**, salvo que se indique lo contrario
 *   (las funciones de `ArcMath.h` trabajan en radianes, como `camlib.py`).
 *
 * @copyright Copyright (c) 2026 dnasta. Licencia MIT (ver LICENSE y NOTICE).
 *            Port de FlatCAM, Copyright (c) 2014-2016 Juan Pablo Caram y colaboradores.
 */
#pragma once

#include <cmath>
#include <stdexcept>
#include <string>

namespace flatcam {

/**
 * @brief Punto (o vector) 2D con coordenadas de doble precisión.
 *
 * Equivale a las tuplas `(x, y)` que FlatCAM usa en Python para puntos y vectores. Se usa indistintamente como
 * posición y como desplazamiento; por eso hay operadores aritméticos de vectores. Es un tipo de valor trivial: se
 * copia por valor y no tiene invariantes (admite cualquier número, incluidos infinitos y NaN; la validación es
 * responsabilidad de quien lo usa).
 *
 * Las coordenadas están en las unidades del objeto que las contiene (mm de forma predeterminada).
 *
 * @code
 * using namespace flatcam;
 * Point2D a{1.0, 2.0};
 * Point2D b = a + Point2D{0.5, 0.5};   // (1.5, 2.5)
 * double largo = (b - a).norm();       // 0.7071...
 * @endcode
 */
struct Point2D {
    double x{0.0};  ///< Coordenada X, en las unidades del objeto (mm por defecto).
    double y{0.0};  ///< Coordenada Y, en las unidades del objeto (mm por defecto).

    /** @brief Construye el punto (0, 0). */
    constexpr Point2D() = default;

    /**
     * @brief Construye un punto con las coordenadas dadas.
     * @param x_ Coordenada X.
     * @param y_ Coordenada Y.
     */
    constexpr Point2D(double x_, double y_) : x(x_), y(y_) {}

    /**
     * @brief Igualdad exacta componente a componente (sin tolerancia).
     * @param o Punto a comparar.
     * @return `true` si ambas coordenadas coinciden bit a bit (con la semántica de `==` de `double`).
     * @note No hay tolerancia: dos puntos "casi" iguales dan `false`. Para comparar con tolerancia usar
     *       `Shape::equalsExact`.
     */
    constexpr bool operator==(const Point2D& o) const { return x == o.x && y == o.y; }
    /** @brief Desigualdad exacta componente a componente. @param o Punto a comparar. @return `true` si alguna coordenada difiere. */
    constexpr bool operator!=(const Point2D& o) const { return !(*this == o); }
    /** @brief Suma vectorial. @param o Sumando. @return Suma de ambos vectores. */
    constexpr Point2D operator+(const Point2D& o) const { return {x + o.x, y + o.y}; }
    /** @brief Resta vectorial. @param o Sustraendo. @return Diferencia entre ambos vectores. */
    constexpr Point2D operator-(const Point2D& o) const { return {x - o.x, y - o.y}; }
    /** @brief Producto por un escalar. @param k Escalar. @return Vector escalado. */
    constexpr Point2D operator*(double k) const { return {x * k, y * k}; }
    /**
     * @brief División por un escalar.
     * @param k Divisor.
     * @return Vector dividido.
     * @note No se controla la división por cero: sigue la aritmética de `double` (infinitos o NaN).
     */
    constexpr Point2D operator/(double k) const { return {x / k, y / k}; }

    /**
     * @brief Longitud euclídea del vector (distancia al origen).
     * @return Longitud, calculada con `std::hypot` (evita desbordes intermedios).
     */
    double norm() const { return std::hypot(x, y); }
};

/**
 * @brief Caja delimitadora alineada con los ejes `(xmin, ymin, xmax, ymax)`.
 *
 * Equivale a la tupla que devuelve `.bounds` de Shapely y a las `(minx, miny, maxx, maxy)` de `camlib.py`. No se
 * impone `xmin <= xmax`: una caja construida a mano puede tener límites invertidos y entonces `width()` o `height()`
 * dan valores negativos. Las cajas que salen de `Shape::bounds` siempre cumplen la condición.
 *
 * Una caja por defecto es `(0, 0, 0, 0)`, que es también lo que devuelve `Geometry::bounds` cuando no hay geometría
 * (desvío consciente respecto de Python, que devuelve infinitos).
 */
struct BoundingBox {
    double xmin{0.0};  ///< Límite izquierdo (menor X).
    double ymin{0.0};  ///< Límite inferior (menor Y).
    double xmax{0.0};  ///< Límite derecho (mayor X).
    double ymax{0.0};  ///< Límite superior (mayor Y).

    /** @brief Ancho de la caja (`xmax - xmin`). @return Ancho, en las unidades del objeto. */
    double width() const { return xmax - xmin; }
    /** @brief Alto de la caja (`ymax - ymin`). @return Alto, en las unidades del objeto. */
    double height() const { return ymax - ymin; }
    /** @brief Centro de la caja (punto medio de cada eje). @return Punto central. */
    Point2D center() const { return {(xmin + xmax) / 2.0, (ymin + ymax) / 2.0}; }

    /**
     * @brief Devuelve la caja más chica que contiene a esta y a @p o.
     *
     * Usa `std::fmin` / `std::fmax`, de modo que un NaN en una de las cajas se ignora a favor del otro valor.
     * Es la operación que usa `Geometry::bounds` para acumular los límites de muchas figuras.
     * @param o Otra caja.
     * @return Caja unión.
     */
    BoundingBox merged(const BoundingBox& o) const {
        return {std::fmin(xmin, o.xmin), std::fmin(ymin, o.ymin),
                std::fmax(xmax, o.xmax), std::fmax(ymax, o.ymax)};
    }
};

/**
 * @brief Unidades de longitud soportadas (equivalen a "MM" e "IN" de FlatCAM).
 *
 * FlatCAM guarda las unidades como el texto `'MM'` o `'IN'` (opción `units`, atributo `units` de cada objeto). Acá se
 * usa una enumeración y se convierte con @ref flatcam::unitsFromString y @ref flatcam::toString. El factor de conversión entre ambas es
 * 25,4 mm por pulgada (ver `Geometry::convertUnits`).
 */
enum class Units {
    Millimeters,  ///< Milímetros (`'MM'`), la unidad de trabajo predeterminada.
    Inches        ///< Pulgadas (`'IN'`).
};

/**
 * @brief Convierte un texto ("MM", "mm", "IN", "in") en un valor de `Units`.
 *
 * Es el inverso de @ref flatcam::toString. La comparación ignora mayúsculas y minúsculas (solo ASCII). No recorta espacios:
 * `" MM"` es un error.
 * @param text Texto a interpretar, sin distinguir mayúsculas.
 * @return Unidad correspondiente.
 * @throws std::invalid_argument si el texto no es una unidad conocida.
 */
Units unitsFromString(const std::string& text);

/**
 * @brief Convierte una unidad en su texto estándar de FlatCAM.
 * @param units Unidad.
 * @return `"MM"` o `"IN"` (siempre en mayúsculas, como las guarda FlatCAM en sus proyectos y archivos).
 */
std::string toString(Units units);

/**
 * @brief Tipo de unión de esquinas al hacer un buffer (valores idénticos a los de GEOS/Shapely).
 *
 * Los valores numéricos coinciden con `join_style` de Shapely (1 redondeado, 2 inglete, 3 bisel) y con las constantes
 * `GEOSBUF_JOIN_*` de GEOS, por lo que se pasan tal cual a la biblioteca. FlatCAM los usa, por ejemplo, para elegir
 * cómo se redondean las esquinas del aislamiento (`join_style` de `Geometry.buffer`).
 */
enum class JoinStyle {
    Round = 1,  ///< Esquinas redondeadas (arco de círculo).
    Mitre = 2,  ///< Esquinas en ingletes (puntiagudas, con límite de inglete).
    Bevel = 3   ///< Esquinas biseladas (cortadas en diagonal).
};

/**
 * @brief Tipo de extremo al hacer un buffer de una línea (valores idénticos a los de GEOS/Shapely).
 *
 * Coincide con `cap_style` de Shapely (1 redondo, 2 plano, 3 cuadrado) y con `GEOSBUF_CAP_*` de GEOS. Solo afecta a
 * los buffers de líneas; en polígonos no tiene efecto.
 */
enum class CapStyle {
    Round = 1,   ///< Extremo redondeado (semicírculo).
    Flat = 2,    ///< Extremo plano, sin extensión.
    Square = 3   ///< Extremo cuadrado, extendido medio ancho más allá del final.
};

/**
 * @brief Sentido de giro de un arco.
 *
 * Corresponde a las cadenas `'cw'` y `'ccw'` de `camlib.py` y a los códigos G-code `G02` (horario) y `G03`
 * (antihorario) de Gerber y de los postprocesadores.
 */
enum class ArcDirection {
    Clockwise,         ///< Horario (`'cw'` en FlatCAM, `G02`).
    CounterClockwise   ///< Antihorario (`'ccw'` en FlatCAM, `G03`).
};

/**
 * @brief Eje alrededor del cual se refleja una geometría.
 *
 * Ojo con la convención: el eje nombra la **línea** que hace de espejo, no la coordenada que se invierte. Es la
 * misma de `Geometry.mirror(axis, point)` de FlatCAM (`'X'` / `'Y'`).
 */
enum class Axis {
    X,  ///< Eje X: el espejo es horizontal, se invierten las coordenadas Y.
    Y   ///< Eje Y: el espejo es vertical, se invierten las coordenadas X.
};

}  // namespace flatcam
