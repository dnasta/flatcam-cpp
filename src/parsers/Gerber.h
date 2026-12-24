/**
 * @file Gerber.h
 * @brief Lectura de archivos Gerber RS-274X (port de `Gerber` en `appParsers/ParseGerber.py`).
 *
 * ### Origen en el original
 * Clase `Gerber` de `reference/FlatCAM_2024_4/FlatCAM/appParsers/ParseGerber.py`: `parse_file`, `parse_lines`,
 * `aperture_parse`, `parse_gerber_number`, `create_flash_geometry` y las transformaciones `scale`, `offset`,
 * `mirror`, `rotate`, `skew`, `buffer` y `get_bounding_box` (esas últimas, de `camlib.py`).
 *
 * ### Unidades
 * La geometría queda en las unidades del archivo (`%MO`, `G70`/`G71`); la aplicación convierte a las suyas después
 * con `convertUnits` (el original lo hace en `new_object`).
 *
 * ### Errores del original corregidos (sección 14 de AGENTS.md; detrás de `reproduceOriginalBugs()`)
 * Con el interruptor apagado (la aplicación): `%FST` con coordenadas negativas (el signo no cuenta como dígito),
 * `%SR` (paso y repetición, que el original ignora), el agujero de las aperturas C, R, O y P, la rotación del
 * polígono P alrededor del destello, la polaridad de un trazo seguido de `%LPC*%` sin `D02`, los trazos R, el
 * `buffer` con factor, las líneas muy largas y el número de apertura nuevo. Con el interruptor encendido (los tests
 * contra el original) se reproduce a Python.
 */
#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/Geometry.h"
#include "parsers/ApertureMacro.h"

namespace flatcam {

/**
 * @brief Geometría que resultó de un trazo, un flash o una región, tal como la guarda FlatCAM en cada apertura.
 *
 * Equivale a los diccionarios `{'solid': ..., 'follow': ..., 'clear': ...}` de `apertures[id]['geometry']`.
 */
struct ApertureGeometry {
    std::optional<Shape> solid;   ///< Figura sólida (polaridad oscura), si el elemento tiene.
    std::optional<Shape> follow;  ///< Línea o punto central del trazo (`follow`), si tiene.
    std::optional<Shape> clear;   ///< Figura de borrado (polaridad clara), si el elemento es un borrado.
    /// Orden en el archivo leído, entre todas las aperturas (-1 si no viene de un archivo): al exportar se respeta, así
    /// lo borrado (polaridad clara) sigue después del cobre que borra y antes del que se agrega encima.
    long long seq{-1};
};

/**
 * @brief Una apertura definida con `%ADD`.
 *
 * Según @ref type solo se usan algunos de los campos:
 * `"C"` (círculo): `size`; `"R"` (rectángulo) y `"O"` (obround): `width`, `height`;
 * `"P"` (polígono regular): `diam`, `nVertices`, `rotation`; `"AM"`: `macro` y `modifiers`;
 * `"REG"`: apertura interna `0` que guarda las regiones.
 *
 * Los tamaños están en las unidades del archivo. El diccionario `apertures` del original usa como clave el
 * identificador como texto (`"10"`, `"11"`...); acá es la clave de `Gerber::apertures()`.
 */
struct Aperture {
    std::string type;                      ///< `"C"`, `"R"`, `"O"`, `"P"`, `"AM"` o `"REG"`.
    std::optional<double> size;            ///< Tamaño (diámetro de C; el parser original lo usa para el ancho de los trazos).
    double width{0.0};                     ///< Ancho (R, O).
    double height{0.0};                    ///< Alto (R, O).
    double diam{0.0};                      ///< Diámetro (P).
    int nVertices{0};                      ///< Cantidad de vértices (P).
    std::optional<double> rotation;        ///< Rotación en grados (P).
    /// Diámetro del agujero de C, R, O y P (último parámetro opcional de la norma; corregido: el original lo ignora y
    /// el destello salía macizo).
    std::optional<double> hole;
    std::shared_ptr<ApertureMacro> macro;  ///< Macro (AM), compartida con `Gerber::apertureMacros()`.
    std::vector<std::string> modifiers;    ///< Parámetros de la macro (AM), como texto.
    bool hasGeometry{false};               ///< `true` si ya se creó la lista `geometry` (`'geometry'` en el diccionario).
    std::vector<ApertureGeometry> geometry;///< Geometría producida con esta apertura.
};

/**
 * @brief Opciones que controlan cómo se construye la geometría de un Gerber.
 *
 * Los valores por defecto son los de FlatCAM 8.994 / 2024.4 (`gerber_*` en sus preferencias). La capa de la
 * aplicación las llena desde `app.defaults`.
 */
struct GerberOptions {
    int circleSteps{64};                 ///< `gerber_circle_steps`: segmentos por circunferencia completa.
    bool useBufferForUnion{true};        ///< `gerber_use_buffer_for_union`: unir con `buffer(0)` en lugar de `unary_union`.
    std::string buffering{"full"};       ///< `gerber_buffering`: `"full"` o `"none"`.
    bool extraBuffering{true};           ///< `gerber_extra_buffering`: reduce cada polígono 1e-7 al final.
    bool simplification{false};          ///< `gerber_simplification`: simplificar la geometría final.
    double simpTolerance{0.0005};        ///< `gerber_simp_tolerance`: tolerancia de la simplificación, en las unidades del archivo.
    bool cleanApertures{true};           ///< `gerber_clean_apertures`: descarta aperturas sin geometría.
    Units defaultUnits{Units::Millimeters};  ///< `gerber_def_units`.
    char defaultZeros{'T'};              ///< `gerber_def_zeros`: `'L'`, `'T'` o `'D'` (si el archivo no trae `%FS`).
};

/**
 * @brief Lector de archivos Gerber: construye la geometría de cobre a partir de las órdenes del archivo.
 *
 * Reproduce el parser de FlatCAM: cada trazo se engrosa con el tamaño de su apertura (`ancho / 1.999`), los
 * flashes colocan la forma de la apertura, las regiones (`G36`/`G37`) se rellenan y todo se une al final
 * respetando la polaridad. El resultado queda en @ref Geometry::solidGeometry (figuras sólidas) y
 * @ref Geometry::followGeometry (líneas centrales).
 *
 * Soporta las aperturas C, R, O, P y macros (`%AM`), arcos de un cuadrante (G74) y multicuadrante (G75),
 * regiones, polaridad clara/oscura (`%LP`), unidades (`%MO`, `G70`/`G71`) y los formatos `%FS` de KiCad,
 * Eagle y OrCAD. Los atributos X2 (`%TF`, `%TA`, `%TO`, `%TD`) se ignoran.
 *
 * ### Cómo se construye la geometría
 * 1. Cada sentencia (terminada en `*`; las de parámetros, en `%`) se interpreta en el orden del archivo, con las
 *    mismas comprobaciones y el mismo orden que `parse_lines`.
 * 2. Cada trazo (`D01`) se engrosa con el tamaño de su apertura (`ancho / 1.999`), cada destello (`D03`) coloca la
 *    figura de su apertura y cada región (`G36`/`G37`) se rellena. Todo se guarda también en la geometría de su
 *    apertura (@ref Aperture::geometry) con su orden de lectura (@ref ApertureGeometry::seq).
 * 3. Lo dibujado en polaridad clara se resta del cobre que ya estaba, en el orden del archivo, y el resultado se une
 *    (con `buffer(0)` o `unary_union`, según @ref GerberOptions::useBufferForUnion).
 * 4. Con `extraBuffering` cada polígono se achica 1e-7 al final.
 *
 * ### Rarezas del original que se reproducen
 * El orden de las comprobaciones de línea, el ancho `ancho / 1.999` de los trazos, y que `%LR`, `%LS` y `%LM` se
 * ignoran sin avisar (el cobre sale mal en silencio), igual que el original.
 *
 * ### Errores
 * Los errores de lectura no lanzan: los métodos de lectura devuelven `false` y @ref lastError trae el mensaje (una
 * línea de más de 4.096 caracteres que no sea comentario, macro o parámetro es un error de lectura; el original la lee).
 *
 * ### Diferencias respecto de Python
 * - El ajuste de `extra_buffering` se aplica polígono por polígono, como en Shapely 1.8 (la versión que usa
 *   FlatCAM).
 * - Las expresiones de las macros se evalúan con un intérprete propio, no con `eval()`.
 *
 * @code
 * flatcam::Gerber g;
 * if (g.parseFile("placa.gbl")) {
 *     double area = flatcam::Shape::unaryUnion(g.solidGeometry()).area();
 * }
 * @endcode
 */
class Gerber : public Geometry {
public:
    /**
     * @brief Crea un lector vacío.
     * @param options Opciones de construcción de la geometría.
     */
    explicit Gerber(const GerberOptions& options = GerberOptions());

    /** @brief Destructor. */
    ~Gerber() override;

    /**
     * @brief Lee un archivo Gerber (`parse_file`).
     *
     * Cada línea se divide en sentencias terminadas en `*`, salvo las que terminan en `%`. Guarda el texto leído
     * en @ref sourceFile y, con @ref GerberOptions::cleanApertures, descarta al final las aperturas sin geometría.
     * @param path Ruta del archivo.
     * @param follow Parámetro heredado de FlatCAM (`follow=False`); no tiene efecto, igual que en el original.
     * @return `true` si se generó geometría; `false` si el archivo no se pudo abrir, no produjo figuras o el
     *         análisis falló (ver @ref lastError).
     */
    bool parseFile(const std::string& path, bool follow = false);

    /**
     * @brief Interpreta un Gerber ya dividido en sentencias (`parse_lines`).
     *
     * Si el análisis falla, se devuelve `false` y el motivo queda en @ref lastError.
     * @param lines Sentencias del archivo, una por elemento.
     * @return `true` si se generó geometría; `false` en caso contrario (ver @ref lastError).
     */
    bool parseLines(const std::vector<std::string>& lines);

    /**
     * @brief Los datos de los avisos de progreso de `parse_lines` del último análisis (la consola Tcl los muestra
     * como lo hace `open_gerber` del original).
     */
    struct ParseReport {
        int lines{0};             ///< Sentencias analizadas ("Gerber processing. Parsing N lines.").
        int joined{-1};           ///< Polígonos que se unen ("Joining polygons: N."); -1 si no se llegó a la unión.
        bool darkPolarity{false}; ///< Si se aplicó la polaridad oscura al final ("Applying Gerber polarity.").
    };
    /** @brief Los datos de los avisos del último análisis. @return Los datos. */
    const ParseReport& parseReport() const { return report_; }

    /**
     * @brief Interpreta un número de coordenada Gerber (`parse_gerber_number`).
     * @param number Texto del número, con signo opcional y sin punto decimal.
     * @param intDigits Cantidad de dígitos enteros del formato.
     * @param fracDigits Cantidad de dígitos decimales del formato.
     * @param zeros `'L'` o `'D'` (ceros iniciales omitidos o sin supresión) o `'T'` (ceros finales omitidos).
     * @return Valor en las unidades del archivo.
     * @note Con las correcciones activas el signo no cuenta como dígito (`%FST` con coordenadas negativas).
     */
    static double parseGerberNumber(const std::string& number, int intDigits, int fracDigits, char zeros);

    /**
     * @brief Crea la figura de un flash (`create_flash_geometry`).
     * @param location Posición del centro.
     * @param aperture Apertura que se coloca.
     * @param stepsPerCircle Segmentos por circunferencia completa.
     * @return Figura del flash, con el agujero de la apertura restado si lo tiene (solo con las correcciones; el
     *         original lo ignora, ver @ref createFlashGeometryNoHole).
     * @throws GeometryError si el tipo de apertura no se puede dibujar.
     */
    static Shape createFlashGeometry(const Point2D& location, const Aperture& aperture, int stepsPerCircle);

    /**
     * @brief La figura del destello sin el agujero de la apertura (lo que arma `create_flash_geometry` del original).
     *
     * El polígono P con rotación gira alrededor del origen en el original; con las correcciones, alrededor del destello.
     * @param location Centro del destello.
     * @param aperture Apertura.
     * @param stepsPerCircle Pasos por círculo.
     * @return La figura.
     */
    static Shape createFlashGeometryNoHole(const Point2D& location, const Aperture& aperture, int stepsPerCircle);

    /** @brief Aperturas definidas en el archivo (`apertures`), por identificador. @return El mapa de aperturas. */
    const std::map<std::string, Aperture>& apertures() const { return apertures_; }
    /**
     * @brief Identificadores de las aperturas en el orden del diccionario del original (el de aparición en el archivo; en
     * un objeto leído de un proyecto, el orden alfabético con que lo guarda `json.dumps`).
     * @return Los identificadores.
     */
    std::vector<std::string> apertureOrder() const;

    /**
     * @brief El número de una apertura nueva: `str(int(max(ap_keys)) + 1)` de las herramientas del original, o "10" sin
     * aperturas. El original toma el máximo de los números **como texto** ("9" > "10", así que con 9 y 10 da "10", que
     * ya existe); con los errores del original corregidos (`reproduceOriginalBugs()` falso) se usa el máximo numérico y
     * nunca menos de 10.
     * @param apertures Las aperturas que ya hay.
     * @return El número nuevo.
     */
    static std::string newApertureId(const std::map<std::string, Aperture>& apertures);

    /**
     * @brief Si se avisa de cada línea de atributos X2 (`%TF`, `%TA`, `%TO`, `%TD`) que el lector ignora.
     *
     * Los atributos X2 (KiCad los escribe en cada pad: red, función, fecha) no sirven para generar el G-code. El
     * original avisa "Line ignored" por cada uno (un Gerber real trae cientos); el port los calla de fábrica y los avisa
     * con la opción `--log-x2-attributes` de la línea de comandos. Con los errores del original encendidos
     * (`reproduceOriginalBugs()`, `--original-bugs`) se avisan siempre, como el original. Las demás líneas ignoradas se
     * avisan siempre.
     * @param on `true` para avisar de los atributos X2 ignorados.
     */
    static void setLogX2Attributes(bool on);
    /** @brief Ver @ref setLogX2Attributes. @return `true` si se avisa de los atributos X2 ignorados. */
    static bool logX2Attributes();

    /** @brief Macros de apertura definidas en el archivo (`aperture_macros`), por nombre. @return El mapa de macros. */
    const std::map<std::string, std::shared_ptr<ApertureMacro>>& apertureMacros() const { return macros_; }

    /** @brief Dígitos enteros del formato de coordenadas (`int_digits`). @return Cantidad de dígitos. */
    int intDigits() const { return intDigits_; }
    /** @brief Dígitos decimales del formato de coordenadas (`frac_digits`). @return Cantidad de dígitos. */
    int fracDigits() const { return fracDigits_; }
    /** @brief Supresión de ceros del archivo (`zeros`: `'L'`, `'T'` o `'D'`). @return El carácter. */
    char zeros() const { return zeros_; }
    /** @brief `true` si la última polaridad leída fue clara (`is_lpc`). @return El estado. */
    bool isLpc() const { return isLpc_; }
    /** @brief Texto fuente leído, una sentencia por línea (`source_file`). @return El texto. */
    const std::string& sourceFile() const { return sourceFile_; }
    /** @brief Reemplaza el texto fuente (`source_file`, por ejemplo después de moverlo). @param text El texto. */
    void setSourceFile(std::string text) { sourceFile_ = std::move(text); }
    /** @brief Opciones con las que se construyó el lector. @return Las opciones. */
    const GerberOptions& options() const { return options_; }
    /** @brief Mensaje del último error de lectura, vacío si no hubo. @return El mensaje. */
    const std::string& lastError() const { return lastError_; }

    // ---- métodos propios de Gerber: mueven la geometría sólida, la de seguimiento y la de cada apertura

    /**
     * @brief Escala la geometría (`scale`).
     *
     * También escala el tamaño de las aperturas: `size`, `width` y `height` (R, O) o `diam` (P). La cantidad de
     * vértices de las aperturas P no se escala (el original la multiplicaba, lo que dejaba un valor inválido).
     * @param xfactor Factor en X (se usa también para el tamaño de las aperturas).
     * @param yfactor Factor en Y.
     * @param point Punto fijo; por defecto el origen.
     */
    void scale(double xfactor, double yfactor, const std::optional<Point2D>& point = std::nullopt) override;

    /** @brief Desplaza la geometría (`offset`). @param vect Vector de desplazamiento. */
    void offset(const Point2D& vect) override;

    /** @brief Refleja la geometría alrededor de un eje (`mirror`). @param axis Eje. @param point Punto por el que pasa el eje. */
    void mirror(Axis axis, const Point2D& point) override;

    /** @brief Rota la geometría (`rotate`). @param angle Ángulo en grados. @param point Centro de giro. */
    void rotate(double angle, const Point2D& point) override;

    /** @brief Inclina la geometría (`skew`). @param angleX Ángulo en X. @param angleY Ángulo en Y. @param point Punto fijo. */
    void skew(double angleX, double angleY, const Point2D& point) override;

    /**
     * @brief Engrosa o escala la geometría (`buffer`).
     *
     * Con @p factor `false` aplica un buffer de @p distance a cada figura y agranda las aperturas en
     * `2 * distance`. Con @p factor `true`, @p distance es un factor: se escalan las aperturas y se rehace la
     * geometría a partir de las líneas centrales, como hace el original (las regiones se pierden, igual que en
     * FlatCAM).
     * @param distance Distancia del buffer, o factor si @p factor es `true`.
     * @param join Tipo de unión de esquinas (solo sin factor).
     * @param factor Si es `true`, @p distance se interpreta como factor.
     */
    void buffer(double distance, JoinStyle join, bool factor) override;

    /**
     * @brief Rectángulo que rodea la geometría sólida (`get_bounding_box`).
     * @param margin Distancia que se agranda el rectángulo en todas las direcciones.
     * @param rounded Si es `true` las esquinas quedan redondeadas con radio @p margin.
     * @return Polígono del rectángulo, o una figura vacía si no hay geometría. Los lados son paralelos a los ejes; si
     *         @p rounded las esquinas son arcos de radio @p margin.
     */
    Shape getBoundingBox(double margin = 0.0, bool rounded = false) const;

    /**
     * @brief Restaura un Gerber guardado en un proyecto (`from_dict` con los `ser_attrs`), sin volver a leer el archivo:
     * así conserva las transformaciones que se le hicieron (por ejemplo, el reflejo).
     * @param solid Geometría sólida.
     * @param follow Geometría de seguimiento.
     * @param apertures Aperturas con su geometría.
     * @param intDigits Dígitos enteros del formato.
     * @param fracDigits Dígitos decimales del formato.
     * @param source Texto original del archivo (`source_file`).
     */
    void restore(ShapeList solid, ShapeList follow, std::map<std::string, Aperture> apertures, int intDigits,
                 int fracDigits, std::string source);

    /**
     * @brief Reemplaza la geometría sólida y las aperturas del mismo objeto (una herramienta que lo modifica, como el
     * código QR): las aperturas conservan su orden y las nuevas se agregan al final, en el orden de @p added.
     * @param solid Geometría sólida. @param apertures Aperturas. @param added Números de las aperturas nuevas.
     */
    void replaceGeometry(ShapeList solid, std::map<std::string, Aperture> apertures,
                         const std::vector<std::string>& added);

private:
    /// Gerber::buffer con los errores del original corregidos (ver el .cpp).
    void bufferFixed(double distance, JoinStyle join, bool factor);
    /**
     * @brief Solo con las correcciones: a los elementos agregados después de leer el archivo (seq -1: fiduciales,
     * marcas, robo de cobre, código QR...) les da un ApertureGeometry::seq creciente desde el mayor que haya, en el
     * orden de las aperturas por número. Así, al exportar, lo que agrega una herramienta queda después de lo que había
     * (la máscara de un código QR tapa un fiducial agregado antes).
     */
    void stampAddedElements();

    /** @brief Aplica @p fn a la geometría sólida, la de seguimiento y la de cada apertura. */
    template <typename Fn>
    void transformAll(Fn fn);

    /** @brief Interpreta una definición de apertura (`aperture_parse`). */
    std::optional<std::string> apertureParse(const std::string& id, const std::string& type,
                                             const std::optional<std::string>& params);

    GerberOptions options_;
    std::map<std::string, Aperture> apertures_;
    std::vector<std::string> apertureOrder_;  ///< Orden de inserción de las aperturas.
    std::map<std::string, std::shared_ptr<ApertureMacro>> macros_;
    int intDigits_{3};
    int fracDigits_{4};
    char zeros_{'T'};
    bool isLpc_{false};
    bool conversionDone_{false};
    std::string sourceFile_;
    std::string lastError_;
    ParseReport report_;
};

}  // namespace flatcam
