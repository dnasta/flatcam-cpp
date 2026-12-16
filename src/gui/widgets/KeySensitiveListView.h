/**
 * @file KeySensitiveListView.h
 * @brief Vista del árbol de objetos del proyecto (port de `KeySensitiveListView` de `appObjects/ObjectCollection.py`).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appObjects/ObjectCollection.py`, clase `KeySensitiveListView` (`QTreeView` con la señal `keyPressed`).
 *
 * ### Qué hace
 * La vista de la pestaña Proyecto: sin cabecera, sin edición directa y con arrastrar y soltar. Cada tecla presionada sale como
 * `keyPressed` y la ventana la reenvía a sus atajos (`view.keyPressed -> ui.keyPressEvent`); Supr borra los objetos, y los
 * archivos soltados sobre ella los abre la ventana principal. El arrastre dentro de un grupo reordena los objetos (agregado
 * del usuario, `ObjectCollection::moveObject`).
 *
 * ### Unidades
 * No aplica.
 *
 * ### Verificación
 * `GuiApp.ReorderingTheProjectTreeChangesTheDrawOrder` (incluye un soltado con eventos de mouse sobre la vista) y `GuiToolKeys.*` (Supr y las teclas).
 *
 * ### Desvíos conscientes
 * El reordenamiento por arrastre no existe en el original (está comentado): lo pidió el usuario y el orden del árbol es el de dibujo (AGENTS.md 11.12 h).
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Ninguno propio de este widget.
 */
#pragma once

#include <QTreeView>

namespace flatcam::gui {

/**
 * @brief `QTreeView` de la pestaña Proyecto: sin cabecera, sin edición y que avisa de cada tecla presionada.
 *
 * Acepta archivos arrastrados (la ventana principal los abre).
 */
class KeySensitiveListView : public QTreeView {
    Q_OBJECT
public:
    /** @brief Crea la vista. @param parent Widget padre. */
    explicit KeySensitiveListView(QWidget* parent = nullptr);

Q_SIGNALS:
    /** @brief Se presionó una tecla. @param key Código de la tecla (`Qt::Key`). */
    void keyPressed(int key);

protected:
    /** @brief Emite @ref keyPressed en vez de procesar la tecla. @param event Evento. */
    void keyPressEvent(QKeyEvent* event) override;
};

}  // namespace flatcam::gui
