/**
 * @file FCLabel.h
 * @brief Etiqueta que avisa de los clics (port de `FCLabel` de `appGUI/GUIElements.py`).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appGUI/GUIElements.py`, clase `FCLabel` (`QtWidgets.QLabel` con las señales `clicked`, `rightClicked` y `middleClicked`).
 *
 * ### Qué hace
 * Una etiqueta que emite una señal por botón del mouse. `clicked` lleva un estado que se alterna en cada clic izquierdo; los
 * clics derecho y del medio llevan siempre `true`, como el original. FlatCAM la usa como botón liviano: el ícono de actividad
 * (`FlatCAMActivityView`) y los rótulos de la barra de estado (HUD, ejes, grilla).
 *
 * ### Unidades
 * No aplica.
 *
 * ### Verificación
 * Cubierto de forma indirecta por los tests de la GUI que usan los paneles generados (`tests/gui/`); no tiene un oráculo propio.
 *
 * ### Desvíos conscientes
 * Ninguno.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Ninguno propio de este widget.
 */
#pragma once

#include <QLabel>

namespace flatcam::gui {

/**
 * @brief `QLabel` que emite una señal por cada botón del ratón y recuerda un estado alternado por clic.
 *
 * FlatCAM la usa como botón liviano (por ejemplo el ícono de actividad o el rótulo del área de trabajo).
 */
class FCLabel : public QLabel {
    Q_OBJECT
public:
    /** @brief Crea la etiqueta. @param parent Widget padre. */
    explicit FCLabel(QWidget* parent = nullptr);

    /** @brief Texto de la etiqueta (`get_value`). @return El texto. */
    QString value() const { return text(); }

    /** @brief Cambia el texto (`set_value`). @param val Texto nuevo. */
    void setValue(const QString& val) { setText(val); }

Q_SIGNALS:
    /** @brief Clic izquierdo. @param state Estado alternado después del clic. */
    void clicked(bool state);
    /** @brief Clic derecho. @param state Siempre `true`, como en el original. */
    void rightClicked(bool state);
    /** @brief Clic del medio. @param state Siempre `true`, como en el original. */
    void middleClicked(bool state);

protected:
    /** @brief Emite la señal del botón presionado. @param event Evento del ratón. */
    void mousePressEvent(QMouseEvent* event) override;

private:
    bool clickedState_{false};
    bool middleClickedState_{false};
    bool rightClickedState_{false};
};

}  // namespace flatcam::gui
