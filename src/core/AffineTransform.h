/**
 * @file AffineTransform.h
 * @brief Transformaciones afines 2D (traslación, escala, rotación, inclinación, reflexión).
 *
 * Port de las funciones de `shapely.affinity` que FlatCAM usa en `camlib.py` (`Geometry.scale`, `rotate`, `skew`,
 * `mirror`, `offset`). `Shape::transform` aplica una de estas matrices a todos los vértices de una figura.
 */
#pragma once

#include "Types.h"

namespace flatcam {

/**
 * @brief Transformación afín 2D representada por una matriz de 3x3 (coeficientes a, b, d, e y
 * desplazamientos xoff, yoff).
 *
 * @code
 *   | a  b  xoff |       x' = a*x + b*y + xoff
 *   | d  e  yoff |       y' = d*x + e*y + yoff
 *   | 0  0   1   |
 * @endcode
 *
 * Reproduce las funciones `shapely.affinity.scale/rotate/skew/translate` que FlatCAM usa en
 * `camlib.py`, incluido el detalle de anular los valores de seno/coseno menores a 2.5e-16 para que las
 * rotaciones de múltiplos de 90° den resultados exactos (esto afecta al G-code: sin ese redondeo una rotación de
 * 90° dejaría coordenadas como 6.1e-17 en lugar de 0).
 *
 * Las transformaciones se pueden componer con el operador `*`: `(A * B).apply(p)` equivale a
 * `A.apply(B.apply(p))`. El objeto es un tipo de valor inmutable (no hay setters): cada operación devuelve una
 * transformación nueva.
 *
 * Los puntos fijos (`origin`) y los desplazamientos están en las mismas unidades que las coordenadas a transformar
 * (mm por defecto); los ángulos se dan en **grados**.
 *
 * @code
 * using namespace flatcam;
 * // Gira 90 grados alrededor de (10, 10) y después traslada 5 mm en X.
 * AffineTransform t = AffineTransform::translation(5, 0) * AffineTransform::rotation(90, {10, 10});
 * Point2D p = t.apply({20, 10});   // (15, 20)
 * @endcode
 */
class AffineTransform {
public:
    /** @brief Construye la transformación identidad (`a = e = 1`, el resto 0). */
    AffineTransform() = default;

    /**
     * @brief Construye la transformación a partir de los seis coeficientes.
     *
     * El orden `(a, b, d, e, xoff, yoff)` es el de `shapely.affinity.affine_transform` para 2D
     * (`[a, b, d, e, xoff, yoff]`).
     * @param a Coeficiente de x en la nueva x.
     * @param b Coeficiente de y en la nueva x.
     * @param d Coeficiente de x en la nueva y.
     * @param e Coeficiente de y en la nueva y.
     * @param xoff Desplazamiento en X.
     * @param yoff Desplazamiento en Y.
     */
    AffineTransform(double a, double b, double d, double e, double xoff, double yoff)
        : a_(a), b_(b), d_(d), e_(e), xoff_(xoff), yoff_(yoff) {}

    /** @brief Transformación identidad (no cambia ningún punto). @return La identidad. */
    static AffineTransform identity() { return {}; }

    /**
     * @brief Traslación (`shapely.affinity.translate`).
     * @param dx Desplazamiento en X.
     * @param dy Desplazamiento en Y.
     * @return Transformación que traslada por `(dx, dy)`.
     */
    static AffineTransform translation(double dx, double dy);

    /**
     * @brief Escala respecto de un punto fijo (`shapely.affinity.scale`).
     *
     * Un factor negativo refleja además la figura (así se implementa @ref mirror). Los desplazamientos salen de
     * `origin - origin * factor` para que @p origin quede fijo.
     * @param sx Factor en X.
     * @param sy Factor en Y.
     * @param origin Punto que permanece fijo (por defecto el origen de coordenadas).
     * @return Transformación de escala.
     */
    static AffineTransform scaling(double sx, double sy, const Point2D& origin = {});

    /**
     * @brief Rotación antihoraria alrededor de un punto (`shapely.affinity.rotate`, con `use_radians=False`).
     *
     * Si el valor absoluto del seno o del coseno es menor que 2.5e-16 se anula (igual que Shapely), así los giros
     * de múltiplos de 90° son exactos.
     * @param angleDegrees Ángulo en grados; positivo es antihorario.
     * @param origin Centro de giro (por defecto el origen de coordenadas).
     * @return Transformación de rotación.
     */
    static AffineTransform rotation(double angleDegrees, const Point2D& origin = {});

    /**
     * @brief Inclinación (cizalla) respecto de un punto fijo (`shapely.affinity.skew`).
     *
     * Usa la tangente de cada ángulo, así que 90° (o cercanos) da valores enormes: no se controla.
     * @param xAngleDegrees Ángulo de cizalla a lo largo de X, en grados.
     * @param yAngleDegrees Ángulo de cizalla a lo largo de Y, en grados.
     * @param origin Punto que permanece fijo (por defecto el origen de coordenadas).
     * @return Transformación de inclinación.
     */
    static AffineTransform skew(double xAngleDegrees, double yAngleDegrees, const Point2D& origin = {});

    /**
     * @brief Reflexión alrededor de un eje que pasa por un punto.
     *
     * Equivale a la escala `(1, -1)` o `(-1, 1)` alrededor de @p point que usa `Geometry.mirror` en `camlib.py`.
     * @param axis Eje de reflexión: X invierte Y, Y invierte X.
     * @param point Punto por el que pasa el eje.
     * @return Transformación de reflexión.
     */
    static AffineTransform mirror(Axis axis, const Point2D& point);

    /**
     * @brief Aplica la transformación a un punto.
     * @param p Punto de entrada.
     * @return Punto transformado: `(a*x + b*y + xoff, d*x + e*y + yoff)`.
     */
    Point2D apply(const Point2D& p) const {
        return {a_ * p.x + b_ * p.y + xoff_, d_ * p.x + e_ * p.y + yoff_};
    }

    /**
     * @brief Compone dos transformaciones (producto de matrices).
     * @param rhs Transformación que se aplica primero.
     * @return Transformación equivalente a aplicar @p rhs y luego esta.
     * @note La composición no es conmutativa: `A * B` y `B * A` difieren en general.
     */
    AffineTransform operator*(const AffineTransform& rhs) const;

    /** @brief Coeficiente `a` (de x en la nueva x). @return Valor de `a`. */
    double a() const { return a_; }
    /** @brief Coeficiente `b` (de y en la nueva x). @return Valor de `b`. */
    double b() const { return b_; }
    /** @brief Coeficiente `d` (de x en la nueva y). @return Valor de `d`. */
    double d() const { return d_; }
    /** @brief Coeficiente `e` (de y en la nueva y). @return Valor de `e`. */
    double e() const { return e_; }
    /** @brief Desplazamiento en X. @return Valor de `xoff`. */
    double xoff() const { return xoff_; }
    /** @brief Desplazamiento en Y. @return Valor de `yoff`. */
    double yoff() const { return yoff_; }

private:
    double a_{1.0}, b_{0.0}, d_{0.0}, e_{1.0}, xoff_{0.0}, yoff_{0.0};
};

}  // namespace flatcam
