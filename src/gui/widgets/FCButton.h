/**
 * @file FCButton.h
 * @brief Botón de FlatCAM (port de `FCButton` de `appGUI/GUIElements.py`).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appGUI/GUIElements.py`, clase `FCButton` (`QtWidgets.QPushButton` con `get_value` y `set_value`).
 *
 * ### Qué hace
 * Es un `QPushButton` con la misma interfaz de lectura y escritura que el resto de los widgets de FlatCAM (`value`: si está
 * presionado; `setValue`: cambia el texto). Los paneles generados (las clases `*UIBase` de `src/gui/generated`) y las herramientas lo usan
 * donde el original usa `FCButton`.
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

#include <QPushButton>

namespace flatcam::gui {

/** @brief `QPushButton` con la interfaz `get_value` (si está presionado) / `set_value` (texto) de FlatCAM. */
class FCButton : public QPushButton {
    Q_OBJECT
public:
    /** @brief Crea el botón. @param parent Widget padre. @param text Texto. */
    explicit FCButton(QWidget* parent = nullptr, const QString& text = QString()) : QPushButton(text, parent) {}

    /** @brief Si está presionado (`get_value`). @return El estado. */
    bool value() const { return isChecked(); }

    /** @brief Cambia el texto (`set_value`). @param val Texto. */
    void setValue(const QString& val) { setText(val); }
};

}  // namespace flatcam::gui
