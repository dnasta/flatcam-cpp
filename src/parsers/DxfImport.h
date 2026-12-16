/**
 * @file DxfImport.h
 * @brief Importar DXF (port de `appParsers/ParseDXF.py`, `ParseDXF_Spline.py`, `Geometry.import_dxf_as_geo` y
 * `Gerber.import_dxf_as_gerber`), con un lector propio de DXF ASCII en lugar de `ezdxf`.
 *
 * ### Origen en el original
 * El original lee el DXF con `ezdxf` (0.14.2) y convierte cada entidad del espacio modelo a una figura de Shapely
 * (`dxfpoint2shapely`, `dxfline2shapely`, `dxfcircle2shapely`, `dxfarc2shapely`, `dxfellipse2shapely`,
 * `dxflwpolyline2shapely`, `dxfpolyline2shapely`, `dxfsolid2shapely`, `dxfspline2shapely`, `dxfinsert2shapely`...).
 * Acá el lector de DXF y esas conversiones están en `DxfImport.cpp`.
 *
 * ### Desvíos conscientes
 * - Solo DXF **ASCII** (`ezdxf` también lee DXF binario).
 * - Las correcciones de los errores del original (sección 14 de AGENTS.md) están detrás de
 *   `reproduceOriginalBugs()` (`core/OriginalBugs.h`): con el interruptor apagado (la aplicación) se conserva lo
 *   que el original perdía o rompía (una sola línea unida, `SOLID`/`TRACE`, arcos de `bulge`, nudos y pesos de los
 *   splines, splines por puntos de ajuste, inserciones con filas y columnas, polígonos importados como Gerber).
 *   Con el interruptor encendido (los tests contra el original) se reproduce a Python, fallas incluidas.
 * - Protecciones propias en los dos modos (el original se colgaba): un `ARC` con ángulos infinitos o enormes, un
 *   `INSERT` de más de 10.000 copias, un bloque que se inserta a sí mismo y un parámetro de spline enorme terminan
 *   con un error o con un tope en lugar de colgar la aplicación.
 */
#pragma once

#include <string>

#include "core/Shape.h"

namespace flatcam {

/** @brief Resultado de leer un DXF. */
struct DxfImportResult {
    bool ok{false};      ///< Si se pudo leer; si es falso, mirar @ref error.
    std::string error;   ///< El mensaje del error (lectura del archivo o de una entidad), si @ref ok es falso.
    ShapeList geometry;  ///< Las figuras, en las unidades del archivo.
};

/**
 * @brief `Geometry.import_dxf_as_geo`: puntos, líneas, círculos, arcos, elipses, polilíneas (LW y 2D), splines e
 * inserciones de bloques del espacio modelo; primero los polígonos y después las líneas unidas con `linemerge`.
 *
 * Rarezas del original que se reproducen: si todas las líneas se unen en una sola, falla (una `LineString` no es
 * iterable en Shapely 1.8); `SOLID` y `TRACE` no aportan nada; las curvas (`bulge`) de las polilíneas se ignoran; los
 * nudos de los splines se reemplazan por uniformes; en las inserciones, las filas y columnas se copian antes de escalar
 * y la escala es alrededor del centro de cada figura.
 *
 * Con las correcciones activas (modo de la aplicación): una sola línea unida se conserva, `SOLID`/`TRACE` dan su
 * cuadrilátero relleno, los arcos de `bulge` se dibujan, los splines usan sus nudos y pesos y los de puntos de ajuste
 * pasan por esos puntos, y las inserciones copian el bloque desde su punto base, escalado y girado.
 * @param dxfText El archivo (DXF ASCII). @return El resultado; si falla, `ok` es falso y `error` lo explica.
 */
DxfImportResult importDxfAsGeometry(const std::string& dxfText);

/**
 * @brief `Gerber.import_dxf_as_gerber`: lo mismo pasado por `linemerge` (falla si hay polígonos, como el original),
 * con el `Polygon()` vacío inicial del Gerber al principio de la lista.
 *
 * Con las correcciones activas los polígonos se conservan (las polilíneas cerradas pasan como regiones) y no se agrega
 * el `Polygon()` vacío inicial.
 * @param dxfText El archivo. @return El resultado: las figuras de la apertura "0".
 */
DxfImportResult importDxfAsGerber(const std::string& dxfText);

}  // namespace flatcam
