/**
 * @file FCDock.h
 * @brief Panel acoplable (port de `FCDock` de `appGUI/GUIElements.py`).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appGUI/GUIElements.py`, clase `FCDock` (`QtWidgets.QDockWidget` con `close_callback` y `show` que lo vuelve a acoplar).
 *
 * ### Qué hace
 * Avisa con una función al cerrarse (`setCloseCallback`: la ventana principal la usa para ocultar el panel y actualizar su
 * botón) y `showDocked` lo muestra acoplándolo si estaba flotando. Lo usan el panel de la consola Tcl y el de la barra de
 * herramientas de scripts.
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

#include <QDockWidget>
#include <functional>
#include <utility>

namespace flatcam::gui {

/** @brief `QDockWidget` que avisa al cerrarse y que se vuelve a acoplar al mostrarse. */
class FCDock : public QDockWidget {
    Q_OBJECT
public:
    /** @brief Crea el panel. @param parent Widget padre. */
    explicit FCDock(QWidget* parent = nullptr) : QDockWidget(parent) {}

    /** @brief Función que se llama al cerrar el panel (`close_callback`). @param cb Función. */
    void setCloseCallback(std::function<void()> cb) { closeCallback_ = std::move(cb); }

    /** @brief Muestra el panel, acoplándolo si estaba flotando (`show`). */
    void showDocked() {
        if (isFloating()) setFloating(false);
        show();
    }

protected:
    /** @brief Llama al aviso de cierre. @param event Evento. */
    void closeEvent(QCloseEvent* event) override {
        if (closeCallback_) closeCallback_();
        QDockWidget::closeEvent(event);
    }

private:
    std::function<void()> closeCallback_;
};

}  // namespace flatcam::gui
