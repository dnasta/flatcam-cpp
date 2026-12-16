/**
 * @file CopperThieving.h
 * @brief Robo de cobre: relleno de las zonas libres, barra de robo y máscara para el galvanizado (port de
 * `ToolCopperThieving.copper_thieving`, `on_add_robber_bar_click` y `on_new_pattern_plating_object`,
 * `appTools/ToolCopperThieving.py`).
 *
 * ### Origen en el original
 * `ToolCopperThieving` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolCopperThieving.py`): `copper_thieving` rellena
 * de cobre (sólido, puntos, cuadrados o líneas) las zonas libres a una separación del cobre existente;
 * `on_add_robber_bar_click` agrega una barra alrededor de la placa para el galvanizado; `on_new_pattern_plating_object`
 * arma la máscara de soldadura con aberturas sobre lo agregado. La herramienta, la elección del área con el mouse y la
 * creación de los objetos están en `gui/tools/ThievingTool.*` (Alt+J).
 *
 * ### Unidades
 * mm (las del Gerber).
 *
 * ### Verificación
 * `tests/tools/oracle_thieving.py` ejecuta `on_add_copper_thieving_click`, `copper_thieving`, `on_mouse_release`,
 * `on_add_robber_bar_click`, `on_new_pattern_plating_object` y `flatten` originales **encadenados** sobre una misma
 * herramienta (24 operaciones: el relleno, la barra y la lista aplanada pasan de una a otra) sobre el cobre y el logo
 * de "luz de noche" y la máscara del dosificador. Con GEOS 3.11 todo coincide exacto; con 3.12 y 3.15 cambian hasta 2 %
 * de los vértices de los engrosados y, en el relleno con líneas, cuántos polígonos superpuestos une el engrosado de un
 * `MultiPolygon` inválido.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()` (`CopperThievingFixed.*`): Escape no cancela la elección del área
 * (GUI); `flat_geometry` no se vacía nunca; con un solo polígono la caja "mínima" es el polígono; la geometría sólida
 * sale de engrosar un `MultiPolygon` con figuras superpuestas (ahora la unión); en la máscara, el área galvanizada suma
 * el relleno y la barra sin agrandar, la barra que va a una apertura existente entra sin agrandar, la apertura nueva
 * usa `max()` como texto, un relleno que se parte al achicarse hace fallar todo y una máscara sin aperturas falla.
 * En los dos modos (colgaba): tamaño y espaciado 0, o un paso tan chico que daría más de un millón de celdas, son un
 * error con mensaje. Desvío consciente: los demás atajos del teclado siguen activos mientras se elige el área.
 */
#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/Shape.h"
#include "parsers/Gerber.h"

namespace flatcam {

/** @brief Tipo de relleno (`fill_type_radio`). */
enum class ThievingFill {
    Solid,   ///< `solid`: todo el espacio libre.
    Dot,     ///< `dot`: una grilla de círculos.
    Square,  ///< `square`: una grilla de cuadrados.
    Line     ///< `line`: una grilla de líneas, con un contorno alrededor del cobre y de la caja.
};

/** @brief Zona que se rellena (`reference_radio`). */
enum class ThievingReference {
    Itself,  ///< `itself`: la caja del propio Gerber.
    Area,    ///< `area`: rectángulos elegidos con el mouse.
    Box      ///< `box`: otro objeto.
};

/** @brief Parámetros del relleno (los campos del panel). */
struct ThievingParams {
    double clearance{0.25};                       ///< `clearance_entry`: separación del cobre, en mm.
    double margin{1.0};                           ///< `margin_entry`: margen alrededor de la zona, en mm.
    double minArea{0.1};                          ///< `area_entry`: las zonas más chicas no se rellenan (mm2).
    ThievingReference reference{ThievingReference::Itself};  ///< Zona.
    bool minimalBox{false};                       ///< `bbox_type_radio` = `min` (envolvente convexa) o `rect`.
    ThievingFill fill{ThievingFill::Solid};       ///< Tipo de relleno.
    double dotDia{1.0};                           ///< `dot_dia_entry`: diámetro de los puntos, en mm.
    double dotSpacing{2.0};                       ///< `dot_spacing_entry`: separación entre puntos, en mm.
    double squareSize{1.0};                       ///< `square_size_entry`: lado de los cuadrados, en mm.
    double squareSpacing{2.0};                    ///< `squares_spacing_entry`: separación entre cuadrados, en mm.
    double lineSize{0.25};                        ///< `line_size_entry`: grosor de las líneas, en mm.
    double lineSpacing{2.0};                      ///< `lines_spacing_entry`: separación entre líneas, en mm.
    int circleSteps{64};                          ///< `tools_copper_thieving_circle_steps`.
};

/** @brief El objeto de referencia del modo `box`. */
struct ThievingBoxReference {
    std::string kind;  ///< `gerber`, `geometry` o `excellon` (este no se admite, como en el original).
    ShapeList solid;   ///< Su geometría sólida.
};

/** @brief Resultado de @ref copperThieving. */
struct ThievingResult {
    bool ok{false};                             ///< `false` si el original falla o no crea nada.
    std::string error;                          ///< Mensaje que muestra el original al fallar (vacío si no muestra).
    /// `thief_solid_geometry`: lo agregado (la usa la máscara); vacío si el original no llegó a asignarlo (sí lo
    /// asigna aunque falle después, por ejemplo con una grilla en la que no entra ningún punto).
    std::optional<ShapeList> thieving;
    ShapeList solid;                            ///< Geometría sólida del Gerber nuevo.
    std::map<std::string, Aperture> apertures;  ///< Aperturas: lo agregado va a la `0`.
};

/**
 * @brief `copper_thieving`: el Gerber con el cobre agregado en los espacios libres.
 *
 * Primero se calcula la zona (`bbox`: la caja del Gerber, la envolvente convexa, los rectángulos elegidos o la de otro
 * objeto, agrandada @c margin con esquinas en inglete), se le resta el cobre engrosado @c clearance y se descartan las
 * partes menores que @c minArea. Con puntos, cuadrados o líneas, ese relleno sólido se reemplaza por una grilla
 * recortada a lo que cabe dentro de él. Lo agregado va como elementos de la apertura `0` (tipo `REG`).
 *
 * Rarezas del original que se reproducen: en el modo de líneas la lista donde se aplanan las figuras
 * (`flat_geometry`) no se vacía nunca, así que cada relleno con líneas agrega también los de antes (@p flatGeometry);
 * la grilla de puntos, cuadrados o líneas se arma siempre sobre la caja del Gerber más el margen, sea cual sea la
 * referencia; con un solo polígono, la caja "mínima" es el propio polígono.
 *
 * Errores que devuelve sin lanzar (con @c ok falso y @c error): "No object available." (sin geometría en el modo
 * `Itself`), "The reference object type is not supported." (un Excellon de referencia), "The fill size and spacing
 * can't both be zero." y "The fill is too fine: it would have more than a million cells.". Un error de GEOS durante el
 * cálculo se traduce en `ok == false` sin mensaje.
 * @param g El Gerber (no se modifica). @param p Parámetros. @param area Rectángulos elegidos (modo `area`).
 * @param box Objeto de referencia (modo `box`). @param flatGeometry `flat_geometry` de la herramienta (se acumula).
 * @return El resultado.
 */
ThievingResult copperThieving(const Gerber& g, const ThievingParams& p, const ShapeList& area,
                              const ThievingBoxReference& box, ShapeList& flatGeometry);

/** @brief Resultado de @ref robberBar. */
struct RobberBarResult {
    Shape line;                                 ///< `robber_line`: el contorno exterior de la barra.
    Shape bar;                                  ///< `robber_geo`: la barra.
    ShapeList solid;                            ///< Geometría sólida del Gerber nuevo (`unary_union`).
    ShapeList follow;                           ///< Seguimiento: el del Gerber más la línea.
    std::map<std::string, Aperture> apertures;  ///< Aperturas con la barra.
    std::string newAperture;                    ///< La apertura creada (vacío si se usó una C del mismo grosor).
};

/**
 * @brief `on_add_robber_bar_click`: una barra alrededor de la caja del Gerber, a @p margin del cobre.
 *
 * La línea es el contorno de la caja engrosada `margin + thickness / 2`; la barra, esa línea engrosada
 * `thickness / 2`. Se agrega a la apertura circular del mismo grosor si existe, o a una nueva.
 * @param g El Gerber (no se modifica). @param margin Margen, en mm. @param thickness Grosor, en mm.
 * @return El resultado.
 * @throws GeometryError Si GEOS falla.
 */
RobberBarResult robberBar(const Gerber& g, double margin, double thickness);

/** @brief Resultado de @ref platingMask. */
struct PlatingMaskResult {
    bool ok{false};                             ///< `false` si el original falla.
    ShapeList solid;                            ///< Geometría sólida de la máscara.
    ShapeList follow;                           ///< Seguimiento: el de la máscara (y la línea de la barra).
    std::map<std::string, Aperture> apertures;  ///< Aperturas.
    std::vector<std::string> added;             ///< Aperturas que no estaban en la máscara, en orden.
    double platedArea{0.0};                     ///< El área galvanizada que se muestra en el panel.
};

/**
 * @brief `on_new_pattern_plating_object`: la máscara de soldadura con aberturas sobre el relleno y la barra.
 *
 * Con una separación negativa se achica también lo que ya tiene la máscara. El relleno y la barra se engrosan
 * @p clearance y se agregan a la apertura `0` y a una apertura circular nueva (o a una existente del mismo tamaño).
 *
 * Rarezas del original que se reproducen (con `reproduceOriginalBugs()` activo): el área galvanizada suma el relleno y
 * la barra sin agrandar; si la barra va a una apertura que ya existe, entra sin agrandar; el número de la apertura
 * nueva sale del mayor de los números como texto; una máscara sin aperturas falla (`ok == false`). Con las
 * correcciones, se usa el máximo numérico (`Gerber::newApertureId`) y un relleno que se parte al achicarse entra por
 * partes.
 * @param sm La máscara (no se modifica). @param clearance `clearance_ppm_entry` (negativo achica también la máscara).
 * @param choice `ppm_choice_radio`: `b` (los dos), `t` (relleno) o `r` (barra).
 * @param thieving El último relleno. @param robber La última barra (`robber_geo`), si hay.
 * @param robberLine `robber_line`, si hay. @param rbThickness El grosor de la última barra.
 * @return El resultado (`ok == false` si el original falla o GEOS lanza).
 */
PlatingMaskResult platingMask(const Gerber& sm, double clearance, char choice, const ShapeList& thieving,
                              const std::optional<Shape>& robber, const std::optional<Shape>& robberLine,
                              double rbThickness);

}  // namespace flatcam
