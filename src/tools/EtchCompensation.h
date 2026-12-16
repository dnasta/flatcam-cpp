/**
 * @file EtchCompensation.h
 * @brief Compensación de grabado: agranda el cobre de un Gerber lo que se come el grabado lateral (port de
 * `ToolEtchCompensation.on_compensate`, `appTools/ToolEtchCompensation.py`).
 *
 * ### Origen en el original
 * `ToolEtchCompensation.on_compensate` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolEtchCompensation.py`): calcula
 * un desplazamiento (por factor de grabado, por la tabla de grabadores o a mano), engrosa cada polígono de la
 * geometría sólida y de las aperturas, y crea un Gerber nuevo con la unión y las aperturas con sus medidas cambiadas.
 *
 * ### Unidades
 * El espesor y el desplazamiento manual se escriben en micras; el desplazamiento que sale de `etchOffset` está en mm.
 *
 * ### Verificación
 * `tests/tools/oracle_etch.py` ejecuta `on_compensate` (tomado con `ast`) sobre los cobres de "luz de noche" y del
 * dosificador con los tres tipos: mismos polígonos tras la unión, mismas áreas y mismas aperturas (tamaño, ancho, alto,
 * área), con GEOS 3.12 y 3.15.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()` (`EtchCompensationFixed.*`): con el factor 0 el original avisa y falla
 * con `NameError` (el port avisa y no crea nada: `etchOffset` devuelve vacío); engrosa las regiones y el tamaño de P
 * pero no su diámetro; les suma `offset` a las medidas en vez de `2 * offset`; no copia la geometría de seguimiento; no
 * achica lo borrado (LPC) ni los destellos de borrado (agujeros de Perforar Gerber); y con un desplazamiento negativo
 * dejaba medidas negativas.
 */
#pragma once

#include <map>
#include <optional>
#include <string>

#include "core/Shape.h"
#include "parsers/Gerber.h"

namespace flatcam {

/** @brief Cómo se calcula el desplazamiento (el `ratio_radio` del original). */
enum class EtchRatio {
    Factor,    ///< `"factor"`: espesor por el factor de grabado.
    EtchList,  ///< `"etch_list"`: espesor dividido 0,33 (CuCl2) o 0,25 (los demás grabadores).
    Manual     ///< `"manual"`: el desplazamiento escrito, en micras.
};

/**
 * @brief El desplazamiento en mm, como `on_compensate`.
 *
 * `Factor`: `espesor / (1 / factor)`; `EtchList`: `espesor / 0,33` con `"CuCl2"` y `espesor / 0,25` con cualquier otro;
 * `Manual`: `offsetUm / 1000`. El espesor se pasa de micras a mm (`/ 1000`).
 * @param ratio Tipo. @param thicknessUm Espesor del cobre en micras. @param factor Factor de grabado (solo
 * `EtchRatio::Factor`). @param etchant Grabador (solo `EtchRatio::EtchList`: `"CuCl2"` u otro).
 * @param offsetUm Desplazamiento en micras (solo `EtchRatio::Manual`).
 * @return El desplazamiento en mm, o vacío si el factor es 0 (el original avisa y después falla con `NameError`).
 */
std::optional<double> etchOffset(EtchRatio ratio, double thicknessUm, double factor, const std::string& etchant,
                                 double offsetUm);

/** @brief El Gerber compensado. */
struct EtchResult {
    ShapeList solid;                            ///< Partes de la unión de los polígonos engrosados.
    std::map<std::string, Aperture> apertures;  ///< Aperturas con sus tamaños y sus figuras sólidas engrosadas.
    ShapeList follow;  ///< Geometría de seguimiento (el original no la copia: vacía; corregido: la del Gerber).
};

/**
 * @brief Engrosa @p offset cada polígono de la geometría sólida y cada figura sólida de las aperturas, con @p steps
 * segmentos por cuarto de círculo, y une los polígonos (`unary_union`). En R y O suma @p offset al ancho y al alto y
 * el tamaño pasa a ser la diagonal; en los demás tipos lo suma al tamaño (si lo tienen), como el original.
 *
 * Con las correcciones activas (la aplicación) las medidas crecen `2 * offset`, las regiones y macros no cambian, P
 * cambia también su diámetro, lo borrado (LPC) se achica lo que crece el cobre, y la geometría de seguimiento se copia.
 * @param g El Gerber (no se modifica). @param offset Desplazamiento en mm (puede ser negativo). @param steps
 * `gerber_circle_steps`.
 * @return La geometría y las aperturas nuevas (sin geometría de seguimiento si se reproducen los errores del original).
 * @throws GeometryError Si GEOS falla al engrosar o unir.
 */
EtchResult etchCompensate(const Gerber& g, double offset, int steps = 64);

}  // namespace flatcam
