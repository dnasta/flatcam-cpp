/**
 * @file DxfExport.h
 * @brief Exportar una Geometría a DXF (port de `GeometryObject.export_dxf`): el documento R2010 vacío de
 * `ezdxf.new('R2010')` (plantilla generada) con una `LWPOLYLINE` por contorno, agujero o línea.
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appObjects/FlatCAMGeometry.py` (`GeometryObject.export_dxf`: arma un documento con
 * `ezdxf.new('R2010')`, recorre la geometría con `g2dxf` y lo guarda con `saveas`). El original usa ezdxf 0.14; el port
 * no depende de ezdxf: `src/io/generated/DxfR2010Template.h` (generado por `tools/gen_dxf_template.py`) trae el texto
 * de un documento R2010 vacío partido en trozos con marcas (`HANDSEED`, fechas, `APPID`, GUID, `ENTITIES`), y esta
 * función rellena las marcas y agrega las entidades.
 *
 * ### Qué se exporta
 * - Un polígono da una `LWPOLYLINE` por su contorno exterior y otra por cada agujero.
 * - Una línea (`LineString`, `LinearRing`) da una `LWPOLYLINE` con sus puntos.
 * - Las figuras múltiples (`MultiPolygon`, `MultiLineString`) se recorren parte por parte.
 * - Los puntos y las `GeometryCollection` **no** se exportan (como el original).
 *
 * ### Unidades
 * Las coordenadas se escriben tal cual están en la figura (las unidades del objeto, normalmente mm), con `repr` de
 * Python (`pyFloatRepr`).
 *
 * ### Verificación
 * `tests/tools/oracle_dxf_export.py` (con `tests/test_dxf_export.cpp`): el documento es idéntico al de ezdxf salvo lo que cambia
 * en cada corrida (los GUID del encabezado y las fechas `$TDCREATE` / `$TDUPDATE`).
 *
 * ### Desvíos conscientes
 * - El documento es el de `ezdxf.new('R2010')` con el espacio modelo ya pedido (eso cambia el orden de dos objetos
 *   respecto de uno sin pedirlo), con identificadores (`handles`) en la numeración de ezdxf 0.14.
 * - Los GUID se generan al azar con el formato de `uuid1()` en mayúsculas y las fechas salen de la hora local, como en
 *   el original; por eso dos exportaciones iguales no son idénticas byte a byte.
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Ninguno corregido en esta función: reproduce lo que hace el original (puntos y colecciones de figuras ignorados).
 */
#pragma once

#include <string>

#include "core/Shape.h"

namespace flatcam {

/**
 * @brief El texto DXF de `export_dxf` + `saveas`: cada polígono da su contorno y sus agujeros; cada línea, su
 * polilínea; los puntos no se exportan. Los identificadores siguen la numeración de ezdxf 0.14 y los GUID del
 * encabezado son nuevos en cada llamada y `$TDCREATE` / `$TDUPDATE` llevan la hora (como en el original).
 *
 * Cada entidad es una `LWPOLYLINE` en la capa `"0"`, no cerrada (`70 = 0`), con una pareja (`10`, `20`) por vértice. El
 * `HANDSEED` del encabezado queda uno después del último identificador usado, y el registro `APPID` que ezdxf crea al
 * guardar toma el identificador siguiente al de la última entidad.
 *
 * @code
 * ShapeList g{Shape::box(0, 0, 10, 5)};
 * std::string dxf = flatcam::exportDxf(g);   // un contorno: una LWPOLYLINE de 5 vértices
 * @endcode
 * @param shapes Figuras, en orden (la geometría sólida aplanada del objeto).
 * @return El documento completo, listo para escribir en un archivo `.dxf` (ASCII).
 * @note Con una lista vacía devuelve igual un documento válido, sin entidades.
 */
std::string exportDxf(const ShapeList& shapes);

}  // namespace flatcam
