/**
 * @file FlatCAMActivityView.h
 * @brief Indicador de actividad de la barra de estado (port de `FlatCAMActivityView` de `appGUI/GUIElements.py`).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appGUI/GUIElements.py`, clase `FlatCAMActivityView` (`set_idle`, `set_busy`).
 *
 * ### Qué hace
 * Ícono animado y texto a la derecha de la barra de estado: "Ocioso." o la tarea en curso. Usa el ícono "Ball green"
 * (`global_activity_icon`, el valor de fábrica). Un clic en el ícono pide redibujar (`on_toolbar_replot`). Como los archivos y
 * las herramientas se calculan en el hilo de la interfaz, `BusyScope` (`tools/ClearingTools.h`) lo enciende mientras dura el cálculo.
 *
 * ### Unidades
 * No aplica.
 *
 * ### Verificación
 * Cubierto de forma indirecta por los tests de la GUI que usan los paneles generados (`tests/gui/`); no tiene un oráculo propio.
 *
 * ### Desvíos conscientes
 * El original lee y calcula en hilos de trabajo; acá el indicador se enciende en el hilo de la interfaz (AGENTS.md 11.12 f).
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Ninguno propio de este widget.
 */
#pragma once

#include <QLabel>
#include <QMovie>
#include <QWidget>

#include "gui/widgets/FCLabel.h"

namespace flatcam::gui {

/**
 * @brief Ícono animado y texto ("Ocioso." o la tarea en curso) a la derecha de la barra de estado.
 *
 * Usa el ícono "Ball green" (`global_activity_icon`, el valor por defecto de FlatCAM). Un clic en el ícono pide
 * redibujar (`on_toolbar_replot`), a través de la señal `clicked` del ícono.
 */
class FlatCAMActivityView : public QWidget {
    Q_OBJECT
public:
    /** @brief Crea el indicador en reposo. @param parent Widget padre. */
    explicit FlatCAMActivityView(QWidget* parent = nullptr);

    /** @brief Detiene la animación y muestra "Ocioso." (`set_idle`). */
    void setIdle();

    /**
     * @brief Muestra una tarea en curso (`set_busy`).
     * @param msg Texto de la tarea.
     * @param noMovie Si es `true`, no anima el ícono.
     */
    void setBusy(const QString& msg, bool noMovie = false);

    FCLabel* icon;  ///< Ícono (`icon`).
    QLabel* text;   ///< Texto (`text`).

private:
    QMovie* movie_;
};

}  // namespace flatcam::gui
