/**
 * @file Logger.h
 * @brief Registro de mensajes mínimo, equivalente al módulo `logging` que usa FlatCAM.
 *
 * El núcleo no conoce la interfaz gráfica; para informar de situaciones anómalas (avisos del parser, operaciones no
 * implementadas, depuración) usa este registro global. La aplicación instala su propio destino con
 * @ref flatcam::Logger::setSink para mostrar los mensajes en la consola y la barra de estado.
 */
#pragma once

#include <functional>
#include <iostream>
#include <string>
#include <utility>

namespace flatcam {

/**
 * @brief Severidad de un mensaje de registro.
 *
 * El orden de los valores importa: la comparación `level >= LogLevel::Warning` decide qué se imprime por defecto.
 * Corresponde a `logging.DEBUG`, `INFO`, `WARNING` y `ERROR` de Python.
 */
enum class LogLevel {
    Debug,    ///< Detalle para depuración.
    Info,     ///< Información general.
    Warning,  ///< Situación anómala que no impide continuar.
    Error     ///< Fallo de una operación.
};

/**
 * @brief Registro global con destino reemplazable.
 *
 * Por defecto escribe en `std::cerr` los mensajes de nivel Warning o superior (con el prefijo `[WARN]` o `[ERROR]`);
 * los de nivel Debug e Info se descartan. La interfaz gráfica puede instalar su propio destino con @ref setSink para
 * mostrarlos en la consola de la aplicación; ese destino recibe **todos** los niveles y decide qué hacer con cada uno.
 *
 * Es una clase solo de funciones estáticas; el destino se guarda en una variable estática local.
 *
 * @warning No es seguro entre hilos: @ref setSink y @ref log no se sincronizan. Instalar el destino al arrancar,
 *          antes de lanzar hilos de trabajo; el destino mismo debe ser reentrante si se llama desde varios hilos.
 *
 * @code
 * Logger::setSink([](flatcam::LogLevel level, const std::string& msg) {
 *     // enviar a la consola de la aplicación
 * });
 * Logger::warning("Not implemented.");
 * @endcode
 */
class Logger {
public:
    /** @brief Función que recibe cada mensaje: nivel y texto. */
    using Sink = std::function<void(LogLevel, const std::string&)>;

    /**
     * @brief Reemplaza el destino de los mensajes.
     * @param sink Nuevo destino; si está vacío se restablece el destino por defecto (`std::cerr`, solo Warning y
     *        Error).
     */
    static void setSink(Sink sink) { instance() = std::move(sink); }

    /**
     * @brief Registra un mensaje.
     *
     * Con un destino instalado se lo envía siempre, sea cual sea el nivel; sin destino se imprime en `std::cerr`
     * solo si el nivel es Warning o superior.
     * @param level Severidad.
     * @param message Texto del mensaje.
     */
    static void log(LogLevel level, const std::string& message) {
        if (instance()) {
            instance()(level, message);
        } else if (level >= LogLevel::Warning) {
            std::cerr << (level == LogLevel::Error ? "[ERROR] " : "[WARN] ") << message << '\n';
        }
    }

    /** @brief Registra un mensaje de depuración (atajo de @ref log con LogLevel::Debug). @param m Texto. */
    static void debug(const std::string& m) { log(LogLevel::Debug, m); }
    /** @brief Registra un mensaje informativo (atajo de @ref log con LogLevel::Info). @param m Texto. */
    static void info(const std::string& m) { log(LogLevel::Info, m); }
    /** @brief Registra una advertencia (atajo de @ref log con LogLevel::Warning). @param m Texto. */
    static void warning(const std::string& m) { log(LogLevel::Warning, m); }
    /** @brief Registra un error (atajo de @ref log con LogLevel::Error). @param m Texto. */
    static void error(const std::string& m) { log(LogLevel::Error, m); }

private:
    /** @brief Destino actual (almacenado como variable estática de la función, para evitar problemas de orden de inicialización). */
    static Sink& instance() {
        static Sink sink;
        return sink;
    }
};

}  // namespace flatcam
