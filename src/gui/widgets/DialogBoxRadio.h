/**
 * @file DialogBoxRadio.h
 * @brief Diálogos de "Saltar a" y "Ubicar" (port de `DialogBoxRadio` de `appGUI/GUIElements.py` y de
 * `DialogBoxChoice` de `App.on_locate`).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appGUI/GUIElements.py` (`DialogBoxRadio`, `FCInputDoubleSpinner`,
 * `FCInputDialogSpinnerButton` y `FCButtonWithDoubleSpinner`) y `app_Main.py` (`App.on_locate` define `DialogBoxChoice`).
 *
 * ### Qué hace
 * - `DialogBoxRadio`: pide una posición `x, y` y si es absoluta o relativa al mouse (Editar -> Saltar a).
 * - `DialogBoxChoice`: elige una esquina o el centro de la caja de los objetos (Editar -> Ubicar).
 * - `FCInputDoubleSpinner`: pide un número con decimales (girar, inclinar, agregar una grilla).
 * - `FCInputDialogSpinnerButton`: un número con un botón al lado, el diámetro de una herramienta nueva de NCC e Isolation
 *   (tecla T) con el botón del diámetro óptimo.
 *
 * ### Unidades
 * Las de la aplicación; los diálogos no convierten nada.
 *
 * ### Verificación
 * `GuiEditViewMenus.*` (`tests/gui/test_gui.cpp`) y `GuiToolKeys.*` (`tests/gui/test_tool_keys.cpp`: la tecla T).
 *
 * ### Desvíos conscientes
 * A diferencia del original, los constructores no muestran el diálogo: hay que llamar a `exec()`; así se pueden probar
 * (AGENTS.md 11.12 r).
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Ninguno propio de estos diálogos.
 */
#pragma once

#include <QDialog>
#include <QIcon>
#include <QLineEdit>
#include <QToolButton>
#include <functional>

#include "gui/widgets/RadioSet.h"

namespace flatcam::gui {

/**
 * @brief Pide una posición `x, y` y si es absoluta o relativa al mouse (`DialogBoxRadio`). A diferencia del
 * original, el constructor no lo muestra: se llama a `exec()` (así se puede probar).
 */
class DialogBoxRadio : public QDialog {
    Q_OBJECT
public:
    /**
     * @brief Arma el diálogo.
     * @param title Título. @param label Mensaje (en negrita). @param icon Ícono. @param initialText Texto inicial (sin
     * paréntesis); vacío: `0, 0`. @param reference `"abs"` o `"rel"`. @param parent Padre.
     */
    DialogBoxRadio(const QString& title, const QString& label, const QIcon& icon, const QString& initialText,
                   const QString& reference, QWidget* parent = nullptr);
    RadioSet* ref_radio;   ///< `ref_radio`: Abs / Relativo.
    QLineEdit* lineEdit;   ///< `lineEdit`: la posición.
};

/** @brief Elige una esquina o el centro (`DialogBoxChoice` de `on_locate`). Se muestra con `exec()`. */
class DialogBoxChoice : public QDialog {
    Q_OBJECT
public:
    /** @brief Arma el diálogo. @param title Título. @param icon Ícono. @param choice `bl`, `tl`, `br`, `tr` o `c`. @param parent Padre. */
    DialogBoxChoice(const QString& title, const QIcon& icon, const QString& choice, QWidget* parent = nullptr);
    RadioSet* ref_radio;  ///< `ref_radio`.
};

class FCDoubleSpinner;

/**
 * @brief Pide un número con un campo de decimales (`FCInputDoubleSpinner`): girar, inclinar, agregar una grilla.
 * Se muestra con `exec()`; el valor queda en @ref wdg.
 */
class FCInputDoubleSpinner : public QDialog {
    Q_OBJECT
public:
    /**
     * @brief Arma el diálogo. @param parent Padre. @param title Título. @param text Mensaje. @param min Mínimo.
     * @param max Máximo. @param step Paso. @param decimals Decimales. @param initVal Valor inicial.
     */
    FCInputDoubleSpinner(QWidget* parent, const QString& title, const QString& text, double min, double max, double step,
                         int decimals, double initVal);
    FCDoubleSpinner* wdg;  ///< `wdg`: el campo.
};

/**
 * @brief Pide un número con un campo de decimales y un botón al lado (`FCInputDialogSpinnerButton` con
 * `FCButtonWithDoubleSpinner`): el diámetro de una herramienta nueva de NCC e Isolation, con el botón del diámetro
 * óptimo. Se muestra con `exec()`; el valor queda en @ref spinner.
 */
class FCInputDialogSpinnerButton : public QDialog {
    Q_OBJECT
public:
    /**
     * @brief Arma el diálogo. @param parent Padre. @param title Título. @param text Mensaje. @param min Mínimo.
     * @param max Máximo. @param decimals Decimales. @param buttonIcon Ícono del botón. @param callback Lo que hace el
     * botón.
     */
    FCInputDialogSpinnerButton(QWidget* parent, const QString& title, const QString& text, double min, double max,
                               int decimals, const QIcon& buttonIcon, std::function<void()> callback);
    FCDoubleSpinner* spinner;  ///< `wdg.spinner`: el campo.
    QToolButton* button;       ///< `wdg.button`: el botón.
};

}  // namespace flatcam::gui
