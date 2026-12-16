/**
 * @file ApertureMacro.h
 * @brief Macros de apertura de Gerber (`%AM...%`), port de `camlib.ApertureMacro`.
 *
 * ### Origen en el original
 * Corresponde a la clase `ApertureMacro` de `reference/FlatCAM_2024_4/FlatCAM/camlib.py` (métodos `__init__`,
 * `append`, `parse_content`, `make_geometry` y los `make_*` de cada primitiva). Lo usa `Gerber` cuando una
 * definición `%ADD..` nombra una macro (apertura de tipo `"AM"`).
 *
 * ### Unidades
 * Las macros no conocen las unidades: todo valor numérico está en las unidades del archivo Gerber que la define
 * (mm o pulgadas); las dimensiones y las coordenadas de las primitivas se interpretan en esas mismas unidades.
 * Los ángulos están en grados.
 */
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "core/Shape.h"

namespace flatcam {

/**
 * @brief Macro de apertura de un archivo Gerber.
 *
 * Una macro es una lista de primitivas (círculos, líneas, polígonos...) con expresiones aritméticas que
 * dependen de los parámetros (`$1`, `$2`, ...) con los que se la instancia en una definición de apertura
 * (`%ADD`). @ref makeGeometry evalúa las expresiones y combina las primitivas: las de exposición 1 se suman
 * y las de exposición 0 se restan, como pide la especificación de Gerber.
 *
 * Sintaxis soportada (igual que en FlatCAM):
 * - comentarios: `0 texto`
 * - variables: `$4=$1x0.5`
 * - primitivas: 1 (círculo), 2 y 20 (línea por vector), 21 (línea por centro), 22 (línea por esquina),
 *   4 (contorno), 5 (polígono), 6 (moiré) y 7 (térmica).
 * - operadores: `+`, `-`, `x` o `X` (producto), `/` y paréntesis.
 *
 * ### Cómo se arma la figura
 * 1. El texto crudo (@ref raw, con las partes separadas por `*`) se limpia de saltos de línea, de espacios y de
 *    asteriscos de los extremos y se parte en `*` (`parseContent`).
 * 2. Cada parte que empieza con `0` es un comentario y se descarta; una que empieza con `$` y tiene `=` define una
 *    variable local (se evalúa en el momento, así que puede usar variables definidas antes); una que empieza con un
 *    dígito de 1 a 9 es una primitiva y cada uno de sus campos separados por coma es una expresión. Cualquier otra
 *    cosa no vacía se avisa por el `Logger` y se ignora.
 * 3. Las variables iniciales `$1`, `$2`, ... son los modificadores de la apertura (`modifiers`), convertidos a número
 *    (un texto que no es número vale 0).
 * 4. Se parte de un `POLYGON EMPTY` y se va uniendo (exposición 1) o restando (exposición 0) la figura de cada
 *    primitiva, en el orden del archivo. Un código de primitiva desconocido lanza `GeometryError`.
 * 5. Todos los círculos se aproximan con 16 segmentos por cuarto de círculo (el valor por defecto de Shapely, que
 *    es el que usaba el original).
 *
 * ### Diferencia respecto de Python
 * FlatCAM reemplaza las variables por su texto y evalúa con `eval()`. Acá las expresiones se evalúan con un
 * intérprete propio (descenso recursivo, con tope de 1.000 niveles de anidamiento, como el `RecursionError` de
 * Python) y las variables se resuelven por nombre exacto. Para macros con 10 o más parámetros el
 * resultado es el correcto de la especificación, mientras que el reemplazo de texto de Python podía
 * confundir `$1` con el comienzo de `$10`.
 *
 * ### Errores del original corregidos (sección 14 de AGENTS.md)
 * Detrás de `reproduceOriginalBugs()` (`core/OriginalBugs.h`): el círculo (quinto modificador) y la térmica
 * (sexto) ahora respetan su rotación, alrededor del origen de la macro, y el moiré toma el largo de la cruz como
 * largo total (el original lo usaba como medio largo) y gira con su parámetro de rotación. Con el interruptor
 * encendido (los tests contra el original) se comporta exactamente como Python.
 *
 * @code
 * flatcam::ApertureMacro m("RoundRect");
 * m.append("1,1,$1,0,0*");                 // un círculo de diámetro $1 en el origen
 * flatcam::Shape s = m.makeGeometry({"0.6"});
 * @endcode
 */
class ApertureMacro {
public:
    /**
     * @brief Resultado de una primitiva: su exposición y su figura.
     */
    struct Primitive {
        int exposure{1};  ///< 1 suma la figura, 0 la resta (cualquier otro valor se ignora al combinar).
        Shape geometry;   ///< Figura de la primitiva, en las unidades del archivo.
    };

    /**
     * @brief Crea una macro vacía.
     * @param name Nombre de la macro (el que sigue a `%AM`).
     */
    explicit ApertureMacro(std::string name = "") : name_(std::move(name)) {}

    /** @brief Nombre de la macro (`name`). @return El nombre. */
    const std::string& name() const { return name_; }

    /** @brief Texto crudo acumulado de la macro (`raw`), con las partes separadas por `*`. @return El texto. */
    const std::string& raw() const { return raw_; }

    /**
     * @brief Agrega un fragmento de texto a la macro (`append`).
     *
     * El parser de Gerber lo llama una vez por cada línea de la definición `%AM` (una macro puede ocupar varias).
     * El texto se concatena tal cual; recién @ref makeGeometry lo interpreta.
     * @param data Texto a agregar.
     */
    void append(const std::string& data) { raw_ += data; }

    /**
     * @brief Instancia la macro con los parámetros dados y devuelve su figura (`make_geometry`).
     *
     * Los @p modifiers se numeran desde 1 (`$1` es el primero). No se modifica la macro: se puede llamar
     * muchas veces con parámetros distintos.
     * @param modifiers Parámetros de la definición de apertura, como texto (`$1`, `$2`, ...).
     * @return Figura resultante (vacía si la macro no dibuja nada).
     * @throws GeometryError si una primitiva no está soportada o una expresión es inválida.
     * @throws std::runtime_error si un polígono tiene más de 1.000 vértices (archivo dañado; el original no terminaba).
     */
    Shape makeGeometry(const std::vector<std::string>& modifiers) const;

    /**
     * @brief Evalúa una expresión aritmética de Gerber.
     *
     * Gramática: suma y resta; producto (`x`, `X` o `*`) y división; signos unarios; paréntesis; números con punto
     * y exponente; y variables `$` seguido de dígitos. Los espacios se ignoran.
     * @param text Expresión, por ejemplo `$1x0.5+2`.
     * @param variables Valores de las variables, indexados por su nombre sin el `$`.
     * @return Valor de la expresión. Las variables no definidas valen 0.
     * @throws GeometryError si la expresión no es válida (sobra texto, falta un operando o un paréntesis, o el
     *         anidamiento pasa de 1.000 niveles).
     */
    static double evaluate(const std::string& text, const std::map<std::string, double>& variables);

    /**
     * @brief Primitiva 1: círculo `(exposición, diámetro, x, y)` (+ rotación opcional).
     * @param mods Parámetros, sin el código de primitiva; los que faltan valen 0.
     * @return Primitiva (círculo de 16 segmentos por cuarto).
     * @note Con las correcciones activas, el quinto parámetro (rotación en grados) gira el círculo alrededor del
     *       origen de la macro; el original la ignoraba.
     */
    static Primitive makeCircle(const std::vector<double>& mods);
    /**
     * @brief Primitivas 2 y 20: línea por vector `(exposición, ancho, x0, y0, x1, y1, ángulo)`.
     *
     * Es un trazo de extremos planos (`CapStyle::Flat`) de @c ancho de grosor, girado alrededor del origen.
     * @param mods Parámetros, sin el código; los que faltan valen 0.
     * @return Primitiva.
     */
    static Primitive makeVectorLine(const std::vector<double>& mods);
    /**
     * @brief Primitiva 21: línea por centro `(exposición, ancho, alto, x, y, ángulo)`.
     *
     * Un rectángulo de @c ancho por @c alto centrado en `(x, y)`, girado alrededor del origen de la macro.
     * @param mods Parámetros, sin el código; los que faltan valen 0.
     * @return Primitiva.
     */
    static Primitive makeCenterLine(const std::vector<double>& mods);
    /**
     * @brief Primitiva 22: línea por esquina `(exposición, ancho, alto, x, y, ángulo)`.
     *
     * Un rectángulo cuya esquina inferior izquierda está en `(x, y)`, girado alrededor del origen de la macro.
     * @param mods Parámetros, sin el código; los que faltan valen 0.
     * @return Primitiva.
     */
    static Primitive makeLowerLeftLine(const std::vector<double>& mods);
    /**
     * @brief Primitiva 4: contorno `(exposición, n, x0, y0, ..., xn, yn, ángulo)`.
     *
     * Tiene `n + 1` puntos (el último repite al primero según la norma) y se cierra solo si hace falta.
     * @param mods Parámetros, sin el código.
     * @return Primitiva.
     * @throws std::out_of_range si faltan coordenadas respecto de `n` (usa `at`).
     */
    static Primitive makeOutline(const std::vector<double>& mods);
    /**
     * @brief Primitiva 5: polígono regular `(exposición, n, x, y, diámetro, ángulo)`.
     *
     * Los vértices están sobre la circunferencia de ese diámetro, empezando en el eje X; después se gira alrededor
     * del origen de la macro.
     * @param mods Parámetros, sin el código; los que faltan valen 0.
     * @return Primitiva.
     * @throws std::runtime_error si `n` no está entre 0 y 1.000.
     */
    static Primitive makePolygon(const std::vector<double>& mods);
    /**
     * @brief Primitiva 6: moiré `(x, y, diámetro, grosor, separación, anillos, grosor de cruz, largo de cruz, ángulo)`.
     *
     * No lleva exposición: siempre suma (devuelve exposición 1). Los anillos se generan hacia adentro hasta
     * agotar la cantidad pedida, hasta que el radio se anule o hasta 1.000 anillos (archivo dañado).
     * @param mods Parámetros, sin código; los que faltan valen 0.
     * @return Primitiva.
     * @note Corregido: el largo de la cruz es el total y el conjunto gira con el último parámetro (ver el
     *       resumen de la clase).
     */
    static Primitive makeMoire(const std::vector<double>& mods);
    /**
     * @brief Primitiva 7: térmica `(x, y, diámetro exterior, diámetro interior, separación, ángulo)`.
     *
     * Un anillo al que se le quitan dos franjas en cruz del grosor de la separación. No lleva exposición: siempre suma.
     * @param mods Parámetros, sin código; los que faltan valen 0.
     * @return Primitiva.
     * @note Corregido: la rotación (sexto parámetro) se aplica; el original la ignoraba.
     */
    static Primitive makeThermal(const std::vector<double>& mods);

private:
    /**
     * @brief Convierte el texto crudo en listas numéricas de primitivas (`parse_content`).
     * @param locvars Variables locales; se completan con las definiciones del macro.
     * @return Lista de primitivas; cada una es `[código, parámetros...]`.
     * @throws GeometryError si una expresión es inválida.
     */
    std::vector<std::vector<double>> parseContent(std::map<std::string, double>& locvars) const;

    std::string name_;  ///< Nombre de la macro.
    std::string raw_;   ///< Texto crudo, con las partes separadas por `*`.
};

}  // namespace flatcam
