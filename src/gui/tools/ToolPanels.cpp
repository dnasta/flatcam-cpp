#include "gui/tools/ToolPanels.h"

#include "gui/Translation.h"

namespace flatcam::gui {

QStringList preprocessorNames(bool includeHpgl) {
    QStringList names = {"default",           "Berta_CNC",         "Default_no_M6",         "grbl_11",
                         "GRBL_11_no_M6",     "GRBL_laser",        "hpgl",                  "ISEL_CNC",
                         "ISEL_ICP_CNC",      "line_xyz",          "Marlin",                "Marlin_laser_FAN_pin",
                         "Marlin_laser_Spindle_pin", "Paste_1",    "Repetier",              "Roland_MDX_20",
                         "Toolchange_Custom", "Toolchange_Manual", "Toolchange_Probe_MACH3", "Z_laser"};
    // Agregado del port (AGENTS.md 15.5): el de las herramientas personalizadas; no sirve para taladrar.
    if (includeHpgl) names << "Generic_Custom";
    if (!includeHpgl) names.removeAll("hpgl");
    return names;
}

}  // namespace flatcam::gui
