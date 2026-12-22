#pragma once

#include <QString>
#include <QStringList>
#include <functional>
#include <optional>

namespace flatcam::gui {

/** @brief Estado de un control o de una opción, tal como lo ve el manual. */
struct HelpValue {
    QString display;       ///< Lo que se escribe en la página (ya traducido).
    QStringList matches;   ///< Con qué se puede comparar en `{{if w:miembro=valor}}` (índice, texto, "on"/"off"...).
};

/**
 * @brief Resuelve las marcas de una página del manual con el estado actual de la aplicación.
 *
 * Marcas (se resuelven cada vez que se muestra la página, para que el manual siga lo que el usuario cambia):
 *  - `{{w:miembro}}` / `{{p:clave}}`: el estado del control del panel de la página, o el valor de la opción de Preferencias.
 *    Con `{{w:panel.miembro}}` se nombra el panel (por ejemplo `tool_ncc.ncc_method_combo`).
 *  - `{{if w:miembro=valor}}...{{else}}...{{endif}}` y `{{ifnot ...}}`: el bloque se ve solo si el valor coincide.
 *    Para botones de opción y combos el valor es el índice (0, 1, 2...) o el texto; para casillas, `on` / `off`.
 *  - Si el control no se conoce, la condición es falsa y `{{w:...}}` se escribe como un guion.
 *
 * @param html Página.
 * @param resolve Devuelve el estado de (`w` o `p`, nombre), o nada si no se conoce.
 * @return La página con las marcas resueltas.
 */
QString renderManualTemplate(const QString& html,
                             const std::function<std::optional<HelpValue>(QChar kind, const QString& name)>& resolve);

}  // namespace flatcam::gui
