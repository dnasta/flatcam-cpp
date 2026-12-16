/**
 * @file RulesCheck.h
 * @brief Verificación de reglas (port de las comprobaciones de `appTools/ToolRulesCheck.py`): tamaño de pistas y de
 * agujeros, separaciones entre figuras de uno o dos Gerber, entre agujeros y anillo mínimo, y el informe.
 *
 * ### Origen en el original
 * `ToolRulesCheck` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolRulesCheck.py`): los `check_traces_size`,
 * `check_inside_gerber_clearance`, `check_gerber_clearance`, `check_holes_size`, `check_holes_clearance` y
 * `check_gerber_annular_ring` devuelven `(título de la regla, violaciones)`, y `on_tool_finished` arma el informe HTML
 * que la GUI muestra en un Documento `Rules_check_results` (`gui/tools/RulesTool.*`, Alt+R).
 *
 * ### Unidades
 * mm (las de los objetos); los puntos del informe se escriben con `decimals` cifras.
 *
 * ### Verificación
 * `tests/tools/oracle_rules.py` ejecuta los `check_*` originales (con `ast`) sobre los archivos de las dos placas (12
 * casos): las mismas violaciones como conjunto (el punto representativo difiere ~22 nm; tolerancia 1e-4).
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()` (`GuiFixed.RulesCopperToCopperAndSilkToOutline`): cobre-cobre y
 * serigrafía-serigrafía hacen fallar todo (GUI: cada capa elegida con su separación interna); serigrafía-contorno usa
 * el valor de cobre-contorno (GUI); en el tamaño de pistas y de agujeros solo entra el primer objeto; el informe del
 * anillo mínimo falla con un `Point` de Shapely; y la separación interna con borrados solo mira los sólidos que
 * contienen uno y con un solo polígono falla. Los puntos se listan en el orden en que aparecen (el original usa un
 * `set`).
 */
#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "core/Shape.h"
#include "parsers/Gerber.h"

namespace flatcam {

/** @brief Un Gerber para las reglas: su nombre y sus aperturas. */
struct RulesGerber {
    std::string name;                           ///< Nombre del objeto.
    std::map<std::string, Aperture> apertures;  ///< Aperturas.
    std::vector<std::string> order;             ///< Orden de las aperturas (el del diccionario del original).
};

/** @brief Un Excellon para las reglas: su nombre y sus herramientas. */
struct RulesExcellon {
    std::string name;                              ///< Nombre del objeto.
    std::vector<std::pair<double, ShapeList>> tools;  ///< Diámetro y geometría de cada herramienta, en orden.
};

/** @brief Un punto del informe: una coordenada o, en el anillo mínimo, un `Point` de Shapely. */
struct RulesPoint {
    Point2D p;             ///< El punto.
    bool shapely{false};   ///< Es un `Point` (agujero que toca el borde del cobre): el informe del original falla.
};

/** @brief El resultado de una regla (`rule_title, violations` con un solo elemento). */
struct RulesResult {
    std::string title;               ///< Nombre de la regla.
    std::vector<std::string> names;  ///< Archivos.
    bool namesIsList{true};          ///< `name` es una lista (si no, es el único nombre).
    std::vector<RulesPoint> points;  ///< Violaciones (sin repetir).
    std::string failed;              ///< `points = ['Failed. ...']`.
    std::vector<double> dias;        ///< Para el tamaño de agujeros: los diámetros chicos.
    bool hasDias{false};             ///< El resultado lleva `dia` en vez de `points`.
    std::vector<double> sizes;       ///< Para el tamaño de pistas: los tamaños chicos.
};

/**
 * @brief `check_traces_size`: las aperturas con tamaño menor que @p size (y distinto de 0) son violaciones; el punto es
 * un punto representativo de cada figura de la apertura. Las aperturas sin `size` (macros, regiones) se ignoran.
 * @param list Los cobres. @param size Mínimo, en mm. @return Un resultado por cobre.
 */
std::vector<RulesResult> rulesTracesSize(const std::vector<RulesGerber>& list, double size);

/**
 * @brief `check_inside_gerber_clearance`: las figuras de un mismo Gerber que están a menos de @p size entre sí (punto
 * medio de los puntos más cercanos). Si hay una sola figura, el original falla con "Failed. Only one polygon.".
 * @param g El Gerber. @param size Mínimo, en mm. @param title Regla. @return El resultado.
 */
RulesResult rulesInsideClearance(const RulesGerber& g, double size, const std::string& title);

/**
 * @brief `check_gerber_clearance` (dos o tres Gerber: el último contra los demás).
 * @param list Gerber (con otra cantidad de 2 o 3 el resultado queda sin violaciones ni nombres).
 * @param size Mínimo, en mm. @param title Regla. @return El resultado.
 */
RulesResult rulesGerberClearance(const std::vector<RulesGerber>& list, double size, const std::string& title);

/**
 * @brief `check_holes_size`: las herramientas cuyo diámetro (redondeado a 4 decimales) es menor que @p size.
 * @param list Excellon. @param size Mínimo, en mm. @return Un resultado por Excellon.
 */
std::vector<RulesResult> rulesHolesSize(const std::vector<RulesExcellon>& list, double size);

/**
 * @brief `check_holes_clearance`: la distancia entre agujeros de todas las herramientas de todos los Excellon; se
 * marcan los pares a menos de @p size.
 * @param list Excellon. @param size Mínimo, en mm. @return El resultado.
 */
RulesResult rulesHolesClearance(const std::vector<RulesExcellon>& list, double size);

/**
 * @brief `check_gerber_annular_ring` (un cobre y un Excellon): la distancia del borde de cada polígono de cobre a cada
 * agujero; menor que @p size es una violación y 0 (el agujero toca el borde) se informa con un `Point` de Shapely
 * (`RulesPoint::shapely`).
 * @param g Cobre. @param e Excellon. @param size Mínimo, en mm. @param title Regla. @return El resultado.
 */
RulesResult rulesAnnularRing(const RulesGerber& g, const RulesExcellon& e, double size, const std::string& title);

/**
 * @brief `on_tool_finished`: el informe en HTML (el texto del Documento `Rules_check_results`).
 *
 * Por cada regla escribe el nombre en mayúsculas (como `str.upper()`, también con tildes), los archivos, el estado
 * (rojo `FAILED` o verde `PASSED`) y la lista de violaciones con @p decimals cifras.
 * @param results Los resultados, en el orden en que se pidieron.
 * @param decimals `app.decimals`. @param status "STATUS"/"FAILED"/"PASSED" y el texto de sin violaciones, traducidos
 * (cuatro cadenas, en ese orden).
 * @return El texto, o vacío si el original falla (un punto que es un `Point` de Shapely; con las correcciones activas
 *         no falla).
 */
std::optional<std::string> rulesReport(const std::vector<RulesResult>& results, int decimals,
                                       const std::vector<std::string>& status);

}  // namespace flatcam
