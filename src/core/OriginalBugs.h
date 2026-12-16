/**
 * @file OriginalBugs.h
 * @brief Interruptor global para reproducir los errores del FlatCAM original.
 *
 * El port corrige los errores conocidos del FlatCAM 2024.4 en Python (desvíos conscientes; la lista completa está en
 * la sección 14 de `AGENTS.md`). Mientras se portaba se los reproducía a propósito para poder comparar el G-code y los
 * archivos con el original; esos comportamientos siguen en el código detrás de este interruptor:
 * - apagado (de fábrica, en la aplicación): el comportamiento corregido;
 * - encendido: exactamente como el original. Lo encienden los tests que comparan con los oráculos y la opción
 *   `--original-bugs` de la línea de comandos (o la variable de entorno `FLATCAM_ORIGINAL_BUGS=1`).
 *
 * El código que corrige un error del original consulta @ref flatcam::reproduceOriginalBugs en el punto de decisión y
 * elige una rama u otra. Cada corrección lleva un test `*Fixed.*` que la prueba con un @ref flatcam::OriginalBugsScope
 * apagado.
 */
#ifndef FLATCAM_CORE_ORIGINALBUGS_H
#define FLATCAM_CORE_ORIGINALBUGS_H

namespace flatcam {

/**
 * @brief Si se reproducen los errores del original.
 *
 * La lectura es atómica (`std::atomic<bool>`, orden relajado), por lo que se puede llamar desde cualquier hilo.
 * @return `true` si está encendido (comportamiento idéntico al del FlatCAM en Python); `false` de fábrica.
 */
bool reproduceOriginalBugs();

/**
 * @brief Enciende o apaga la reproducción de los errores del original.
 *
 * Escritura atómica. Se llama al arrancar (por `--original-bugs`) y desde los `main` de los tests; no está pensado
 * para alternarlo en medio de una operación larga.
 * @param on `true` para reproducir los errores del original, `false` para el comportamiento corregido.
 */
void setReproduceOriginalBugs(bool on);

/**
 * @brief Cambia el interruptor mientras vive el objeto y lo restaura al destruirse (RAII, para los tests).
 *
 * Permite que un test pruebe una corrección (`OriginalBugsScope fixed(false);`) o el comportamiento original
 * (`OriginalBugsScope orig(true);`) sin dejar el estado cambiado al salir, ni siquiera si el test lanza una excepción.
 * No se puede copiar.
 *
 * @code
 * {
 *     OriginalBugsScope scope(false);   // comportamiento corregido solo dentro de este bloque
 *     // ... llamar al código a probar ...
 * }                                     // al salir se restaura el valor anterior
 * @endcode
 */
class OriginalBugsScope {
public:
    /**
     * @brief Fija el estado, guardando el anterior.
     * @param on El estado mientras vive el objeto (`true` = errores del original).
     */
    explicit OriginalBugsScope(bool on) : saved_(reproduceOriginalBugs()) { setReproduceOriginalBugs(on); }
    /** @brief Restaura el estado que había al construirse el objeto. */
    ~OriginalBugsScope() { setReproduceOriginalBugs(saved_); }
    OriginalBugsScope(const OriginalBugsScope&) = delete;             ///< No se copia.
    OriginalBugsScope& operator=(const OriginalBugsScope&) = delete;  ///< No se copia.

private:
    bool saved_;  ///< Valor del interruptor antes de crear el objeto.
};

}  // namespace flatcam

#endif
