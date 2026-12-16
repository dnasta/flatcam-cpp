/**
 * @file GeometryError.h
 * @brief Excepción lanzada cuando falla una operación geométrica.
 */
#pragma once

#include <stdexcept>
#include <string>

namespace flatcam {

/**
 * @brief Error de una operación geométrica (por ejemplo, una geometría inválida o un fallo de GEOS).
 *
 * Reemplaza a las excepciones de Shapely/GEOS (`TopologicalError`, `ValueError`, `ShapelyError`...) que FlatCAM
 * captura con `try/except` en Python. `Shape` la lanza cuando una función de GEOS devuelve error (el mensaje incluye
 * el último texto informado por GEOS en el hilo, ver `detail::GeosContext::lastError`) y cuando se construye una
 * figura con datos inválidos (por ejemplo un anillo con menos de 4 coordenadas).
 *
 * Deriva de `std::runtime_error`, de modo que `what()` devuelve el mensaje. Las capas superiores deben atraparla donde
 * el original atrapaba la excepción de Shapely; si escapa de una ranura de Qt cierra la aplicación.
 *
 * @code
 * try {
 *     Shape p = Shape::polygon({{0, 0}, {1, 0}});   // faltan vértices
 * } catch (const flatcam::GeometryError& e) {
 *     // e.what() -> "Un anillo requiere al menos 4 coordenadas"
 * }
 * @endcode
 */
class GeometryError : public std::runtime_error {
public:
    /**
     * @brief Crea el error con un mensaje descriptivo.
     * @param what Descripción del fallo (se devuelve en `what()`).
     */
    explicit GeometryError(const std::string& what) : std::runtime_error(what) {}
};

}  // namespace flatcam
