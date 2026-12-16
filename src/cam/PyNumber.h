/**
 * @file PyNumber.h
 * @brief Número que recuerda si era entero o decimal, para imprimirlo como lo hace `str()` de Python.
 *
 * ### Por qué existe
 * Los postprocesadores y la cabecera del G-code de FlatCAM escriben muchos valores con `str(x)` (comentarios como
 * `(Feedrate: 1500)` o `(Z Cut: -1.8)`). En Python el resultado depende del tipo: `str(100)` es `100` y `str(100.0)` es
 * `100.0`, y el tipo depende de cómo se guardó el valor (un proyecto, un campo de la interfaz, un argumento de Tcl). Para
 * que el G-code salga byte por byte igual al original, los parámetros que se imprimen así se llevan como `PyNumber`.
 * Los oráculos comparan 2.251 casos de postprocesadores contra el original con este mecanismo.
 *
 * ### Unidades
 * Ninguna: el número es el que recibió el generador (mm o pulgadas según el trabajo).
 */
#pragma once

#include <string>

namespace flatcam {

/**
 * @brief Texto de un número decimal igual al de `repr(float)` de Python (la forma más corta que lo representa).
 *
 * Usa la representación científica más corta de `std::to_chars` y la acomoda como Python: notación posicional si el
 * exponente decimal está entre -4 y 15 (inclusive) y científica (`1e-05`, `1.5e+16`, con al menos dos dígitos de
 * exponente) fuera de ese rango. Los enteros llevan siempre `.0`. Casos especiales: `nan`, `inf`, `-inf`, `0.0`,
 * `-0.0`.
 *
 * Ejemplos: `100.0`, `0.8`, `1e-05`, `1.5e+16`, `-3.5`.
 * @param value Número a imprimir.
 * @return El texto.
 */
std::string pyFloatRepr(double value);

/**
 * @brief Número que conserva su tipo (entero o decimal) de Python.
 *
 * FlatCAM imprime en los comentarios del G-code valores con `str()`, y el resultado depende del tipo: un
 * avance puede ser `1500` (entero) o `100.0` (decimal) según cómo se haya guardado en el proyecto. Esta clase
 * reproduce ese comportamiento.
 *
 * Se construye implícitamente desde `int` (entero) y desde `double` (decimal). Por defecto es el entero 0.
 *
 * @code
 * flatcam::PyNumber a(1500);     // a.str() == "1500"
 * flatcam::PyNumber b(100.0);    // b.str() == "100.0"
 * flatcam::PyNumber c(0.00001);  // c.str() == "1e-05"
 * @endcode
 */
class PyNumber {
public:
    /** @brief Entero 0. */
    PyNumber() = default;

    /** @brief Crea un entero. @param v Valor. */
    PyNumber(int v) : value_(v), isInt_(true) {}

    /** @brief Crea un decimal. @param v Valor. */
    PyNumber(double v) : value_(v), isInt_(false) {}

    /** @brief Valor numérico. @return El valor como `double`. */
    double value() const { return value_; }

    /** @brief Indica el tipo. @return `true` si era un entero. */
    bool isInt() const { return isInt_; }

    /**
     * @brief Equivale a `str(x)` de Python.
     * @return El número sin decimales si era entero (`std::to_string` del valor truncado) o, si era decimal, el texto de
     *         @ref pyFloatRepr.
     */
    std::string str() const;

    /** @brief Equivale a `bool(x)` de Python. @return `false` si vale cero (también `0.0` y `-0.0`). */
    bool truthy() const { return value_ != 0.0; }

private:
    double value_{0.0};
    bool isInt_{true};
};

}  // namespace flatcam
