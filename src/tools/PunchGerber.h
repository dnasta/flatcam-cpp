/**
 * @file PunchGerber.h
 * @brief Perforar un Gerber: agujeros en los pads (port de `ToolPunchGerber.on_generate_object` y sus métodos
 * `on_excellon_method`, `on_fixed_method`, `on_ring_method` y `on_proportional_method`, `appTools/ToolPunchGerber.py`).
 *
 * ### Origen en el original
 * `ToolPunchGerber` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolPunchGerber.py`): según el método elegido se
 * perforan los pads (los destellos o `flash`) de las aperturas seleccionadas con los agujeros de un Excellon, con un
 * diámetro fijo, dejando un anillo o con una proporción del pad. Cada perforación se registra como un elemento
 * `clear` de una apertura circular nueva del diámetro del agujero (para que el Gerber exportado lo reproduzca). El
 * objeto nuevo y la tabla de aperturas están en `gui/tools/PunchTool.*` (Alt+H).
 *
 * ### Unidades
 * mm (las del Gerber).
 *
 * ### Verificación
 * `tests/tools/oracle_punch.py` ejecuta `on_generate_object` y los cuatro métodos originales sobre los cobres del
 * usuario y el taladro del dosificador, también los errores: mismos polígonos (cantidad y áreas) y las mismas
 * aperturas nuevas con sus agujeros `clear`.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()` (`PunchGerberFixed.*`): con el diámetro fijo una macro hace fallar
 * todo (ahora se compara con la medida menor de su figura); en anillo y proporcional un C, R u O con su filtro apagado
 * se perfora por "otros" (ahora los "otros" son los demás tipos); el diámetro de la apertura anterior no se reinicia;
 * con el diámetro fijo los agujeros `clear` se buscan en todas las aperturas (ahora solo en las elegidas); y con el
 * método Excellon el cobre se rearmaba con los sólidos de los elementos y lo borrado (LPC) volvía a ser cobre.
 */
#pragma once

#include <map>
#include <set>
#include <string>

#include "parsers/Excellon.h"
#include "parsers/Gerber.h"

namespace flatcam {

/** @brief Parámetros de Perforar Gerber (`tools_punch_*`). */
struct PunchSettings {
    /** @brief Cómo se hacen los agujeros. */
    enum class Method {
        Excellon,     ///< Con los agujeros de un Excellon (`exc`).
        Fixed,        ///< Un diámetro fijo (`fixed`).
        Ring,         ///< Dejando un anillo (`ring`).
        Proportional  ///< Una proporción del pad (`prop`).
    };
    Method method{Method::Excellon};  ///< Método.
    double fixedDia{0.5};             ///< Diámetro fijo, en mm.
    double ringCircular{0.2};         ///< Anillo de los pads circulares, en mm.
    double ringOblong{0.2};           ///< Anillo de los oblongos, en mm.
    double ringSquare{0.2};           ///< Anillo de los cuadrados, en mm.
    double ringRectangular{0.2};      ///< Anillo de los rectangulares, en mm.
    double ringOther{0.2};            ///< Anillo de los demás, en mm.
    double factor{50.0};              ///< Proporción, en %.
    bool circular{true};              ///< Pads circulares (C).
    bool oblong{true};                ///< Oblongos (O).
    bool square{true};                ///< Cuadrados (R con lados iguales).
    bool rectangular{true};           ///< Rectangulares.
    bool other{true};                 ///< Los demás.
    int decimals{4};                  ///< `app.decimals`.
};

/** @brief El Gerber perforado. */
struct PunchResult {
    /** @brief Por qué no se creó. */
    enum class Error {
        None,           ///< Se creó.
        ZeroDiameter,   ///< El diámetro fijo es 0 ("The value of the fixed diameter is 0.0").
        HoleTooBig,     ///< El agujero fijo es más grande que algún pad elegido.
        SameGeometry,   ///< No se perforó nada ("The new object geometry is the same...").
        OriginalFails   ///< El original falla con una excepción (no crea nada; en la GUI solo queda en el registro).
    };
    Error error{Error::None};                    ///< El error.
    ShapeList solid;                             ///< Geometría sólida perforada.
    std::map<std::string, Aperture> apertures;   ///< Las aperturas del Gerber más las nuevas con los agujeros (`clear`).
    std::vector<std::string> newApertures;       ///< Los números de las aperturas nuevas, en orden.
    /** @brief Si se creó. @return `true` si sí. */
    bool ok() const { return error == Error::None; }
};

/**
 * @brief Perfora los pads (flashes) de las aperturas elegidas. Las aperturas nuevas (circulares, con un agujero `clear`
 * por perforación que cae dentro de un pad) se numeran desde la mayor, una por diámetro, como el original.
 *
 * Errores del original que se reproducen (con `reproduceOriginalBugs()` activo): con el diámetro fijo, una macro
 * elegida con "otros" activo hace fallar todo (`KeyError: 'size'`, `Error::OriginalFails`); en anillo y proporcional,
 * una apertura de un tipo con su filtro apagado igual se perfora por "otros" si ese filtro está activo.
 *
 * Los agujeros se agrupan por diámetro (un diámetro, una apertura nueva) en el orden en que aparecen; solo cuentan los
 * que caen dentro (`within`) de un pad con destello de las aperturas elegidas.
 * @param g El Gerber (no se modifica). @param selected Las aperturas elegidas en la tabla (sus números).
 * @param s Parámetros. @param exc El Excellon (solo para el método `Method::Excellon`; con nulo no hay agujeros).
 * @return El resultado.
 * @throws GeometryError Si GEOS falla.
 */
PunchResult punchGerber(const Gerber& g, const std::set<std::string>& selected, const PunchSettings& s,
                        const Excellon* exc = nullptr);

}  // namespace flatcam
