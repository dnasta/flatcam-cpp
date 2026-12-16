/**
 * @file QtCompat.h
 * @brief Compatibilidad con versiones de Qt 6 anteriores a la 6.7 (por ejemplo la 6.4 de Ubuntu 24.04).
 *
 * ### Origen
 * No tiene equivalente en el original (PyQt5): existe porque el CI de Linux usa los paquetes de apt (Qt 6.4) y
 * `QCheckBox::checkStateChanged` recién existe desde Qt 6.7 (AGENTS.md, sección 6, "CI"). Las APIs de Qt nuevas hay que
 * usarlas con su alternativa para Qt 6.4 (`QT_VERSION_CHECK`).
 *
 * ### Qué hace
 * Define `CheckStateArg` (el tipo del argumento de la señal: `Qt::CheckState` desde la 6.7, `int` antes) y el macro
 * `FC_CHECK_STATE_CHANGED`, que apunta a `checkStateChanged` o `stateChanged` según la versión, para conectar las casillas
 * sin `#if` en cada uso.
 *
 * ### Unidades, verificación, desvíos y errores del original
 * No aplican. Se verifica compilando en el CI (Linux con Qt 6.4, Windows con 6.8, macOS con 6.12).
 */
#ifndef FLATCAM_GUI_QTCOMPAT_H
#define FLATCAM_GUI_QTCOMPAT_H

#include <QCheckBox>
#include <QtGlobal>

namespace flatcam::gui {

#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
/** @brief Tipo del argumento de la señal de cambio de estado de una casilla (`Qt::CheckState`). */
using CheckStateArg = Qt::CheckState;
/** @brief La señal de cambio de estado de una casilla (`checkStateChanged`, desde Qt 6.7). */
#define FC_CHECK_STATE_CHANGED &QCheckBox::checkStateChanged
#else
/** @brief Tipo del argumento de la señal de cambio de estado de una casilla (`int` antes de Qt 6.7). */
using CheckStateArg = int;
/** @brief La señal de cambio de estado de una casilla (`stateChanged` antes de Qt 6.7). */
#define FC_CHECK_STATE_CHANGED &QCheckBox::stateChanged
#endif

}  // namespace flatcam::gui

#endif
