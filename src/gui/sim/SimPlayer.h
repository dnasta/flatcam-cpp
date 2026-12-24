/**
 * @file SimPlayer.h
 * @brief El reproductor del simulador de CNC: avanza un tiempo simulado sobre una `flatcam::GcodeSimulation`.
 *
 * Es un agregado del port (no existe en el original). El tiempo real se lee de una función inyectable (`Clock`), así los
 * tests lo manejan sin esperas; en la aplicación un `QTimer` llama a @ref flatcam::gui::SimPlayer::tick unas 60 veces
 * por segundo.
 */
#pragma once

#include <QObject>
#include <QTimer>
#include <functional>

#include "cam/GcodeSimulation.h"

namespace flatcam::gui {

/**
 * @brief Controla la reproducción: reproducir, pausa, detener, saltar, paso por línea y velocidad.
 */
class SimPlayer : public QObject {
    Q_OBJECT
public:
    /// Reloj en segundos (monótono). Vacío: `QElapsedTimer`.
    using Clock = std::function<double()>;

    /**
     * @brief Crea el reproductor.
     * @param clock Reloj; vacío usa el del sistema.
     * @param parent Padre.
     */
    explicit SimPlayer(Clock clock = {}, QObject* parent = nullptr);

    /**
     * @brief Cambia la simulación (vuelve al comienzo y se detiene). La simulación debe vivir más que el reproductor.
     * @param sim La simulación, o nula.
     */
    void setSimulation(const GcodeSimulation* sim);
    /** @brief La simulación. @return La simulación o nula. */
    const GcodeSimulation* simulation() const { return sim_; }

    /** @brief Segundos simulados transcurridos. @return El tiempo. */
    double time() const { return time_; }
    /** @brief Duración total estimada. @return Segundos. */
    double total() const { return sim_ ? sim_->totalTime() : 0.0; }
    /** @brief Si está reproduciendo. @return `true` si sí. */
    bool playing() const { return playing_; }
    /** @brief Velocidad (1 = tiempo real estimado). @return El factor. */
    double speed() const { return speed_; }

    /** @brief Lleva el reloj interno un cuadro adelante (lo llama el `QTimer`; los tests lo llaman a mano). */
    void tick();

public Q_SLOTS:
    /** @brief Reproduce; si está al final, vuelve a empezar. */
    void play();
    /** @brief Pausa. */
    void pause();
    /** @brief Alterna reproducir y pausa. */
    void toggle();
    /** @brief Detiene y vuelve al comienzo. */
    void stop();
    /** @brief Salta a un instante (se acota a 0..total). @param t Segundos. */
    void seek(double t);
    /** @brief Salta al principio. */
    void toStart() { seek(0.0); }
    /** @brief Salta al final (y pausa). */
    void toEnd();
    /** @brief Salta al comienzo de la línea siguiente del G-code que haga algo. */
    void stepForward();
    /** @brief Salta al comienzo de la línea anterior (o al principio de la actual si ya pasó). */
    void stepBack();
    /** @brief Cambia la velocidad (se acota a 0,01..10000). @param factor Factor. */
    void setSpeed(double factor);

Q_SIGNALS:
    /** @brief Cambió el tiempo simulado. @param t Segundos. */
    void timeChanged(double t);
    /** @brief Empezó o se detuvo la reproducción. @param playing Si está reproduciendo. */
    void playingChanged(bool playing);
    /** @brief Cambió la velocidad. @param factor Factor. */
    void speedChanged(double factor);

private:
    double now() const;
    void setPlaying(bool on);

    const GcodeSimulation* sim_{nullptr};
    Clock clock_;
    QTimer timer_;
    double time_{0.0};
    double speed_{1.0};
    bool playing_{false};
    double lastNow_{0.0};
};

}  // namespace flatcam::gui
