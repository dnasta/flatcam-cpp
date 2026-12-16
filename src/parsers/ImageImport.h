/**
 * @file ImageImport.h
 * @brief Importar una imagen (port de `Geometry.import_image` de `camlib.py`, que usa `rasterio.features.shapes`): los
 * píxeles que pasan el umbral, como polígonos en mm o pulgadas, reflejados en Y y unidos.
 *
 * ### Origen en el original
 * `Geometry.import_image` (`camlib.py`) y la herramienta `appTools/ToolImage.py`. El original convierte la imagen
 * en polígonos con `rasterio.features.shapes` y los une con `unary_union`; acá no hay rasterio: el núcleo recibe las
 * bandas ya leídas (la capa de la GUI las obtiene con `QImage`, igual que rasterio: el índice en las imágenes con
 * paleta y una banda en las grises) y arma la unión de los píxeles con un rectángulo por cada tramo de fila.
 *
 * ### Unidades
 * Cada píxel mide `25,4 / dpi` mm (o `1 / dpi` pulgadas); la columna `c` queda en `x = c * lado` y la fila `r` en
 * `y = -(r * lado)`.
 */
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/Shape.h"

namespace flatcam {

/**
 * @brief Las bandas de la imagen como las lee rasterio (`src.read(1..3)`), fila por fila desde arriba.
 *
 * Cada vector tiene `width * height` elementos (índice `fila * width + columna`), salvo `green` y `blue`, que
 * pueden estar vacíos.
 */
struct ImageBands {
    int width{0};                     ///< Ancho en píxeles.
    int height{0};                    ///< Alto en píxeles.
    std::vector<double> red;          ///< Banda 1 (en una imagen con paleta, el índice).
    std::vector<double> green;        ///< Banda 2 (vacía si no hay: se usa la 1).
    std::vector<double> blue;         ///< Banda 3 (vacía si no hay: se usa la 1).
};

/**
 * @brief `import_image` (`Geometry.import_image`): con `mode == "black"` entran los píxeles con la banda 1 <= `mask[0]`; con `"color"`, los que
 * tienen alguna banda por debajo de su umbral (`mask[1..3]`). Cada píxel mide 25,4 / dpi mm (1 / dpi pulgadas) y la
 * imagen queda reflejada en Y (la fila 0 arriba, en y = 0).
 * @param img Las bandas. @param units `MM` o `IN`. @param dpi Puntos por pulgada. @param mode `black` o `color`.
 * @param mask Los cuatro umbrales.
 * @return La unión (`unary_union`), o una colección vacía si no entra ningún píxel. En el modo `color`, un píxel
 *         entra si cualquiera de sus tres bandas está por debajo (o igual) de su umbral.
 * @note Las bandas `green` y `blue` vacías se reemplazan por la banda 1 (imágenes de una sola banda).
 */
Shape importImage(const ImageBands& img, const std::string& units, double dpi, const std::string& mode,
                  const std::array<double, 4>& mask);

}  // namespace flatcam
