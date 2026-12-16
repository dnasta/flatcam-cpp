/**
 * @file FCCheckBox.h
 * @brief Casilla de verificación de FlatCAM (port de `FCCheckBox` de `appGUI/GUIElements.py`).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appGUI/GUIElements.py`, clase `FCCheckBox` (`QtWidgets.QCheckBox` con `get_value`, `set_value` y `toggle`).
 *
 * ### Qué hace
 * Es un `QCheckBox` con la interfaz común de los widgets de FlatCAM: `value` / `setValue` (el estado tildado) y
 * `toggleValue`. Preferencias lee y escribe con ella los campos booleanos (`defaults_read_form` / `defaults_write_form`).
 *
 * ### Unidades
 * No aplica.
 *
 * ### Verificación
 * `GuiPreferences.*` (las casillas de Preferencias se leen y escriben con ella) en `tests/gui/test_preferences.cpp`.
 *
 * ### Desvíos conscientes
 * Ninguno.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Ninguno propio de este widget.
 */
#pragma once

#include <QCheckBox>

namespace flatcam::gui {

/** @brief `QCheckBox` con la interfaz `get_value` / `set_value` de FlatCAM. */
class FCCheckBox : public QCheckBox {
    Q_OBJECT
public:
    /**
     * @brief Crea la casilla.
     * @param parent Widget padre.
     * @param label Texto de la casilla.
     */
    explicit FCCheckBox(QWidget* parent = nullptr, const QString& label = QString()) : QCheckBox(label, parent) {}

    /** @brief Si está tildada (`get_value`). @return El estado. */
    bool value() const { return isChecked(); }

    /** @brief Tilda o destilda (`set_value`). @param val Estado nuevo. */
    void setValue(bool val) { setChecked(val); }

    /** @brief Invierte el estado (`toggle`). */
    void toggleValue() { setValue(!value()); }
};

}  // namespace flatcam::gui
