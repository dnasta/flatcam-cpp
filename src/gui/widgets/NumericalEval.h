/**
 * @file NumericalEval.h
 * @brief Campos que aceptan fórmulas numéricas (port de `NumericalEvalEntry` y `NumericalEvalTupleEntry` de `appGUI/GUIElements.py`).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appGUI/GUIElements.py`, clases `NumericalEvalEntry` y `NumericalEvalTupleEntry` (validan con una expresión regular y evalúan con `eval` de Python).
 *
 * ### Qué hace
 * `NumericExpression` es un evaluador propio de fórmulas (números, `+ - * / %`, signos, paréntesis y listas separadas por
 * comas) que reemplaza al `eval` de Python sin ejecutar código; los dos campos lo usan para devolver el valor de lo escrito
 * (`(0, 0)`, `2*3`, `1,5`).
 *
 * ### Unidades
 * No aplica.
 *
 * ### Verificación
 * `GuiWidgets.NumericExpressionsLikePythonEval` (`tests/gui/test_gui.cpp`); `oracle_preferences.py` comprueba el `eval` de fórmulas y tuplas escritas a mano en Preferencias.
 *
 * ### Desvíos conscientes
 * Solo acepta lo que permiten los validadores del original (dígitos, operadores, punto, coma, espacios, corchetes y paréntesis), así que da el mismo resultado sin ejecutar código arbitrario. `1e1` se acepta como en Python (AGENTS.md 14, ronda 4).
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Ninguno propio de este widget.
 */
#pragma once

#include <optional>
#include <vector>

#include "gui/widgets/FCEntry.h"

namespace flatcam::gui {

/**
 * @brief Evalúa fórmulas numéricas: números, `+ - * / %`, signos y paréntesis.
 *
 * Reemplaza al `eval` de Python que usa el original. Solo acepta lo mismo que permiten los validadores de los campos
 * (dígitos, operadores, punto, coma, espacios, corchetes y paréntesis), así que da el mismo resultado sin ejecutar código.
 * `%` es el resto de la división, como en Python (con el signo del divisor).
 */
class NumericExpression {
public:
    /** @brief Evalúa una expresión. @param text Expresión. @return El valor, o vacío si no es válida. */
    static std::optional<double> evaluate(const QString& text);

    /**
     * @brief Evalúa una lista de expresiones separadas por comas, con o sin paréntesis o corchetes (por ejemplo
     * `(0, 0)` o `1.5, 2*3`).
     * @param text Texto.
     * @return Los valores, o vacío si alguno no es válido.
     */
    static std::optional<std::vector<double>> evaluateTuple(const QString& text);
};

/** @brief Campo que acepta una fórmula y devuelve su valor; la coma decimal vale como punto (`NumericalEvalEntry`). */
class NumericalEvalEntry : public FCEntry {
    Q_OBJECT
public:
    /** @brief Crea el campo con su validador. @param parent Widget padre. */
    explicit NumericalEvalEntry(QWidget* parent = nullptr);

    /** @brief Valor de la fórmula escrita (`get_value`). @return El valor, o vacío. */
    std::optional<double> evaluated() const;
};

/** @brief Campo que acepta una tupla de fórmulas, como `(0, 0)` (`NumericalEvalTupleEntry`). */
class NumericalEvalTupleEntry : public FCEntry {
    Q_OBJECT
public:
    /** @brief Crea el campo con su validador. @param parent Widget padre. */
    explicit NumericalEvalTupleEntry(QWidget* parent = nullptr);

    /** @brief Valores de la tupla escrita (`get_value`). @return Los valores, o vacío. */
    std::optional<std::vector<double>> evaluated() const;
};

}  // namespace flatcam::gui
