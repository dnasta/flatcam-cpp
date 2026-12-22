#pragma once

#include <map>
#include <string>

class QObject;

namespace flatcam::gui {

/**
 * @brief Interfaz común de los paneles generados (los `*UIBase` de `generated/`): los miembros por su nombre del original.
 *
 * La ayuda contextual la usa para leer el estado (casillas, combos, botones de opción) del panel que está a la vista.
 */
class PanelMembers {
public:
    virtual ~PanelMembers() = default;
    /** @brief Los miembros por su nombre (después de `setupUi`). @return Nombre -> objeto. */
    virtual std::map<std::string, QObject*> membersByName() const = 0;
};

}  // namespace flatcam::gui
