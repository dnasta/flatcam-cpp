/**
 * @file TclCommands.h
 * @brief Las tandas de comandos de la consola Tcl (cada una en su archivo) que arma `createTclCommands` (TclCommand.h).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/tclCommands/TclCommand*.py`: un archivo por comando. El port los agrupa en tres
 * `.cpp` por tema para no tener 65 archivos; cada comando es una clase derivada de `TclCommand` con el mismo nombre
 * que la del original.
 *
 * ### Qué hace
 * Cada función agrega a la lista los comandos de su tanda:
 * - `shell/TclCommandsApp.cpp`: la aplicación (15 comandos).
 * - `shell/TclCommandsObjects.cpp`: archivos y objetos (33 comandos).
 * - `shell/TclCommandsCam.cpp`: CAM (17 comandos, incluidos cncjob, drillcncjob, cutout, isolate, panelize, ncc_clear y paint).
 *
 * ### Unidades
 * Las de la aplicación.
 *
 * ### Verificación
 * `GuiTclShell.*` y `GuiTclObjects.*` (`tests/gui/test_tcl_shell.cpp`, `test_tcl_objects.cpp`) contra `oracle_tcl_shell.py` y
 * `oracle_tcl_objects.py`; los `.nc` que escribe `write_gcode` salen idénticos byte por byte salvo la fecha.
 *
 * ### Desvíos y errores del original
 * Ver `TclCommand.h` y AGENTS.md 11.12 ae y la sección 14.
 */
#pragma once

#include <algorithm>
#include <memory>
#include <vector>

namespace flatcam::gui {

class App;
class TclCommand;

/**
 * @brief help, version, get_sys, set_sys, list_sys, save_sys, get_names, set_active, clear, new, quit_flatcam,
 * get_path, set_path, plot_all y plot_objects.
 * @param app La aplicación. @param out Donde se agregan.
 */
void addAppTclCommands(App* app, std::vector<std::unique_ptr<TclCommand>>& out);

/**
 * @brief Archivos y objetos: open_gerber, open_excellon, open_gcode, open_project, save_project, open_svg,
 * open_dxf, export_gerber, export_excellon, export_svg, export_dxf, export_gcode, delete, new_geometry, new_gerber,
 * new_excellon, offset, scale, skew, mirror, set_origin, bounds, join_geometries, join_excellons, add_circle,
 * add_rectangle, add_polygon, add_polyline, geo_union, exteriors, interiors, subtract_poly y subtract_rectangle.
 * @param app La aplicación. @param out Donde se agregan.
 */
void addObjectTclCommands(App* app, std::vector<std::unique_ptr<TclCommand>>& out);

/**
 * @brief CAM: options, follow, bounding_box, non_copper_regions, cncjob, write_gcode, drillcncjob, milldrills, millslots,
 * cutout, isolate, geocutout, panelize, aligndrill, aligndrillgrid, ncc_clear y paint.
 * @param app La aplicación. @param out Donde se agregan.
 */
void addCamTclCommands(App* app, std::vector<std::unique_ptr<TclCommand>>& out);

}  // namespace flatcam::gui
