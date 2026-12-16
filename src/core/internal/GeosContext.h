/**
 * @file GeosContext.h
 * @brief Detalle interno: manejo del contexto reentrante de GEOS (no forma parte de la API pública).
 *
 * Este encabezado incluye `geos_c.h`, por eso **no** debe incluirse desde los encabezados públicos (`Shape.h` solo
 * declara `struct GEOSGeom_t;`). Lo usan únicamente los `.cpp` que hablan directamente con GEOS.
 */
#pragma once

#include <geos_c.h>

#include <string>

namespace flatcam::detail {

/**
 * @brief Acceso al contexto GEOS del hilo actual y al último mensaje de error.
 *
 * Cada hilo tiene su propio contexto (API reentrante `_r` de GEOS), por lo que las operaciones
 * geométricas se pueden ejecutar en paralelo en hilos distintos. El contexto se crea la primera vez que el hilo lo
 * pide (variable `thread_local`) y se destruye al terminar el hilo. Sus manejadores de avisos y de errores se
 * instalan al crearlo: los avisos se descartan y los errores se guardan en @ref lastError.
 *
 * @note Una figura creada en un hilo se puede usar en otro, pero el contexto con que se opera es siempre el del hilo
 *       que llama.
 */
class GeosContext {
public:
    /**
     * @brief Contexto GEOS del hilo actual (se crea la primera vez que se pide).
     * @return Identificador del contexto, para pasarlo a las funciones `*_r` de GEOS.
     */
    static GEOSContextHandle_t handle();

    /**
     * @brief Último mensaje de error informado por GEOS en este hilo.
     *
     * `GeometryError` lo agrega al texto de la excepción. No se borra solo: puede contener el mensaje de una
     * operación anterior si la actual falló sin que GEOS informara nada.
     * @return Referencia modificable al texto (vacío si GEOS nunca informó un error en este hilo).
     */
    static std::string& lastError();
};

}  // namespace flatcam::detail
