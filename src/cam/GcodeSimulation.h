/**
 * @file GcodeSimulation.h
 * @brief Intérprete de G-code para el simulador de CNC: arma la línea de tiempo de una corrida (tramos con su tiempo de
 * inicio y fin) y dice dónde está la herramienta en cualquier instante.
 *
 * ### Por qué un intérprete nuevo
 * `ProjectIO::gcodeParse` (port de `CNCjob.gcode_parse`) sirve para dibujar, pero no para simular: ignora los arcos
 * (`G2`/`G3`), el avance (`F`), las esperas (`G4`), el husillo con velocidad, los cambios de herramienta y los números de
 * línea. Este intérprete lee el **texto** del G-code (el mismo que se exporta o el de un `.nc` abierto), así que lo que se
 * simula es lo que se manda a la máquina. No toca `gcode_parse`.
 *
 * ### Qué entiende
 * `G0`/`G1` (y `G38.x`, que se trata como un corte), `G2`/`G3` con `I J K` o `R` en los tres planos (`G17`/`G18`/`G19`,
 * con hélice), `G4` (`P`, y `S` en Marlin), `G20`/`G21`, `G90`/`G91`, `G94`, `M3`/`M4`/`M5`, `M6`, `T`, `S`, `F`, `M106`/
 * `M107` (Marlin con láser) y los números de línea `N`. Los comentarios `( ... )` y `; ...` se saltean. Lo que no se
 * entiende (otros `G`/`M`, las órdenes de hpgl y de Roland) se saltea y se cuenta en @ref flatcam::GcodeSimulation::warnings; no
 * corta la simulación.
 *
 * ### Tiempos (una estimación)
 * Cada tramo `G1`/`G2`/`G3` dura `largo / F` con el último `F` vigente; los rápidos `G0`, `largo / velocidad de rápidos`.
 * La velocidad de rápidos sale, en este orden, de @ref flatcam::SimSettings::rapidSpeed, del comentario del encabezado que escribe el
 * postprocesador (`Feedrate rapids`) o de @ref flatcam::SimSettings::fallbackRapid (de dónde salió lo dice
 * @ref flatcam::GcodeSimulation::rapidSource). **No hay aceleración**: es el tiempo ideal, que tiene que decirse en pantalla como
 * "tiempo estimado".
 *
 * ### Unidades
 * Todo se lleva a milímetros y segundos (`G20` multiplica por 25,4).
 *
 * ### Cuenta del G-code largo
 * `stateAt` y `timeOfLine` son O(log n) y O(1): el `B_Cu.nc` del usuario (500.000 líneas) se arma en una fracción de segundo.
 */
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace flatcam {

/// @brief Un punto 3D en milímetros.
struct SimPoint3 {
    double x{0.0};  ///< Coordenada X.
    double y{0.0};  ///< Coordenada Y.
    double z{0.0};  ///< Coordenada Z.
};

/// @brief Qué hace un tramo de la corrida.
enum class SimKind {
    Rapid,       ///< `G0`: desplazamiento rápido.
    Feed,        ///< `G1` (o `G38`): movimiento con avance.
    Arc,         ///< Un trozo de un arco `G2`/`G3` (cada arco se parte en tramos rectos).
    Dwell,       ///< `G4`: espera en el lugar.
    ToolChange,  ///< `M6`: cambio de herramienta (dura @ref SimSettings::toolChangeTime).
    SpindleOn,   ///< `M3`/`M4`/`M106`: se enciende el husillo o el láser (no dura nada).
    SpindleOff   ///< `M5`/`M107`: se apaga (no dura nada).
};

/// @brief Un tramo de la línea de tiempo.
struct SimSegment {
    int line{0};              ///< Línea del texto (desde 1) que lo generó.
    SimKind kind{SimKind::Rapid};  ///< Qué hace.
    bool cutting{false};      ///< Si corta (con el láser encendido o con la fresa por debajo de Z = 0).
    bool spindleOn{false};    ///< Si el husillo o el láser estaban encendidos.
    int tool{0};              ///< Número de herramienta vigente (`T`).
    SimPoint3 a;              ///< Dónde empieza.
    SimPoint3 b;              ///< Dónde termina.
    double feed{0.0};         ///< Avance en mm/min con que se recorre (la velocidad de rápidos en un `G0`).
    double spindle{0.0};      ///< Velocidad del husillo (`S`).
    double t0{0.0};           ///< Segundo de la corrida en que empieza.
    double t1{0.0};           ///< Segundo en que termina.
};

/// @brief Ajustes de la simulación.
struct SimSettings {
    double rapidSpeed{0.0};      ///< Velocidad de los rápidos en mm/min; 0: la del encabezado del G-code.
    double fallbackRapid{1500.0};///< Si no hay otra: 1500 mm/min, como el `GRBL_laser` de FlatCAM.
    double defaultFeed{0.0};     ///< Avance de un `G1` antes del primer `F` (0: se usa la velocidad de rápidos).
    double acceleration{0.0};    ///< Aceleración de la máquina en mm/s2 (0: sin aceleración; el tiempo es L / F).
    double toolChangeTime{0.0};  ///< Segundos que dura un `M6` (de fábrica 0: el original no lo cuenta).
    double arcTolerance{0.005};  ///< Error máximo, en mm, al partir un arco en tramos rectos.
    int maxSegments{20000000};   ///< Tope de tramos: el resto del G-code se saltea con un aviso.
    /// Postprocesador (como lo escribe FlatCAM: `GRBL_laser`, `Marlin`...); vacío: se lee del comentario del encabezado.
    std::string dialect;
};

/// @brief Dónde está la corrida en un instante.
struct SimState {
    SimPoint3 position;       ///< Posición de la herramienta.
    std::size_t segment{0};   ///< Índice del tramo en curso.
    int line{0};              ///< Línea del G-code en curso (0 si no hay tramos).
    int tool{0};              ///< Herramienta vigente.
    SimKind kind{SimKind::Rapid};  ///< Qué hace el tramo en curso.
    bool spindleOn{false};    ///< Husillo o láser encendido.
    bool cutting{false};      ///< Si el tramo en curso corta.
    double feed{0.0};         ///< Avance del tramo en curso, en mm/min.
    double spindle{0.0};      ///< Velocidad del husillo.
    double time{0.0};         ///< El instante pedido, acotado a la duración.
};

/// @brief Línea de tiempo de un G-code.
class GcodeSimulation {
public:
    /// De dónde salió la velocidad de rápidos.
    enum class RapidSource {
        Settings,  ///< De @ref flatcam::SimSettings::rapidSpeed.
        Header,    ///< Del comentario del encabezado del G-code.
        Fallback   ///< De @ref flatcam::SimSettings::fallbackRapid.
    };

    /**
     * @brief Interpreta el G-code y arma la línea de tiempo (reemplaza la anterior).
     * @param text El texto del G-code (`\n`, `\r\n` o `\r`).
     * @param settings Los ajustes.
     */
    void load(const std::string& text, const SimSettings& settings = SimSettings());

    /// @brief Si no hay ningún tramo.
    /// @return Si no hay ningún tramo.
    bool empty() const { return segments_.empty(); }

    /// @brief Los tramos, en orden de ejecución.
    /// @return Los tramos, en orden de ejecución.
    const std::vector<SimSegment>& segments() const { return segments_; }

    /// @brief Duración total estimada, en segundos.
    /// @return Duración total estimada, en segundos.
    double totalTime() const { return total_; }

    /// @brief Cantidad de líneas del texto.
    /// @return Cantidad de líneas del texto.
    int lineCount() const { return lineCount_; }

    /**
     * @brief Índice del tramo en curso en un instante (el primero cuyo fin es posterior; el último si se pasó).
     * @param t Segundos desde el comienzo.
     * @return El índice, o 0 si no hay tramos.
     */
    std::size_t segmentIndexAt(double t) const;

    /**
     * @brief Estado de la corrida en un instante, interpolando dentro del tramo.
     * @param t Segundos desde el comienzo (se acota a `0..totalTime()`).
     * @return La posición, la línea, la herramienta y el husillo; todo en cero si no hay tramos.
     */
    SimState stateAt(double t) const;

    /**
     * @brief Segundo en que empieza la línea del texto (la primera con movimiento o acción que no sea anterior).
     * @param line Número de línea, desde 1.
     * @return Los segundos; el total si la línea es posterior a la última acción; 0 si no hay tramos.
     */
    double timeOfLine(int line) const;

    /// @brief Desde dónde se mueve la herramienta al empezar (la primera posición).
    /// @return Desde dónde se mueve la herramienta al empezar (la primera posición).
    SimPoint3 startPosition() const { return segments_.empty() ? SimPoint3() : segments_.front().a; }

    /// @brief Esquina mínima de todo el recorrido.
    /// @return Esquina mínima de todo el recorrido.
    SimPoint3 boundsMin() const { return min_; }
    /// @brief Esquina máxima de todo el recorrido.
    /// @return Esquina máxima de todo el recorrido.
    SimPoint3 boundsMax() const { return max_; }

    /// @brief Largo recorrido cortando (avances y arcos con la herramienta cortando), en mm.
    /// @return Largo recorrido cortando (avances y arcos con la herramienta cortando), en mm.
    double cuttingDistance() const { return cutDistance_; }
    /// @brief Largo recorrido sin cortar (rápidos y avances en el aire), en mm.
    /// @return Largo recorrido sin cortar (rápidos y avances en el aire), en mm.
    double travelDistance() const { return travelDistance_; }
    /// @brief Segundos que se tarda cortando.
    /// @return Segundos que se tarda cortando.
    double cuttingTime() const { return cutTime_; }
    /// @brief Segundos que se tarda sin cortar (rápidos, avances en el aire, esperas y cambios de herramienta).
    /// @return Segundos que se tarda sin cortar (rápidos, avances en el aire, esperas y cambios de herramienta).
    double travelTime() const { return travelTime_; }

    /// @brief Velocidad de rápidos usada, en mm/min.
    /// @return Velocidad de rápidos usada, en mm/min.
    double rapidSpeed() const { return rapid_; }
    /// @brief De dónde salió la velocidad de rápidos.
    /// @return De dónde salió la velocidad de rápidos.
    RapidSource rapidSource() const { return rapidSource_; }
    /// @brief Postprocesador reconocido (el pedido o el del encabezado; vacío si no se sabe).
    /// @return Postprocesador reconocido (el pedido o el del encabezado; vacío si no se sabe).
    const std::string& dialect() const { return dialect_; }
    /// @brief Si el G-code es de láser (el husillo encendido es lo que corta).
    /// @return Si el G-code es de láser (el husillo encendido es lo que corta).
    bool isLaser() const { return laser_; }
    /// @brief Unidades del encabezado del G-code (`"MM"` o `"INCH"`; `"MM"` si no dice).
    /// @return Unidades del encabezado del G-code (`"MM"` o `"INCH"`; `"MM"` si no dice).
    const std::string& headerUnits() const { return headerUnits_; }

    /// @brief Avisos de lo que no se entendió (cada uno con su número de línea).
    /// @return Avisos de lo que no se entendió (cada uno con su número de línea).
    const std::vector<std::string>& warnings() const { return warnings_; }

private:
    void applyAcceleration(double accel);
    std::vector<SimSegment> segments_;
    std::vector<int> firstSegmentOfLine_;  ///< `firstSegmentOfLine_[n]`: primer tramo de la línea n o posterior.
    std::vector<std::string> warnings_;
    std::string dialect_;
    std::string headerUnits_{"MM"};
    SimPoint3 min_, max_;
    double total_{0.0};
    double cutDistance_{0.0};
    double travelDistance_{0.0};
    double cutTime_{0.0};
    double travelTime_{0.0};
    double rapid_{0.0};
    RapidSource rapidSource_{RapidSource::Fallback};
    int lineCount_{0};
    bool laser_{false};
};

}  // namespace flatcam
