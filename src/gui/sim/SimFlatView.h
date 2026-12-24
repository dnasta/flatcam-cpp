/**
 * @file SimFlatView.h
 * @brief La vista plana (XY) del simulador: dibuja sobre un `PlotCanvas` el recorrido completo atenuado, lo ya hecho
 * encima y la herramienta en su posición.
 *
 * Para no rehacer 500.000 tramos por cuadro, lo hecho se parte en bloques de @ref flatcam::gui::SimFlatView::kChunk tramos: cada bloque terminado
 * es una capa fija y solo el bloque en curso se rearma en cada cuadro.
 */
#pragma once

#include <set>

#include "cam/GcodeSimulation.h"
#include "gui/PlotCanvas.h"

namespace flatcam::gui {

/** @brief Dibuja una simulación en un `PlotCanvas` (que le presta la pestaña; no es suyo). */
class SimFlatView {
public:
    /// Tramos por bloque de lo ya hecho.
    static constexpr std::size_t kChunk = 4096;
    /// Identificador de la capa con todo el recorrido atenuado.
    static constexpr int kRemainingLayer = -200000;
    /// Identificador del primer bloque de lo hecho (los siguientes suman 1).
    static constexpr int kChunkLayerBase = -190000;
    /// Identificador de la capa de la herramienta.
    static constexpr int kToolLayer = -2;
    /// Identificador del bloque en curso de lo hecho.
    static constexpr int kTailLayer = -3;

    /**
     * @brief Crea la vista.
     * @param canvas El canvas donde dibuja.
     */
    explicit SimFlatView(PlotCanvas* canvas) : canvas_(canvas) {}
    /** @brief Quita sus capas del canvas. */
    ~SimFlatView();

    /**
     * @brief Cambia la simulación y dibuja el recorrido entero atenuado (nada hecho).
     * @param sim La simulación (debe vivir más que la vista) o nula.
     * @param toolDia Diámetro de la herramienta en mm (0: uno chico por defecto).
     */
    void setSimulation(const GcodeSimulation* sim, double toolDia = 0.0);
    /** @brief Cambia el diámetro con que se dibuja la herramienta. @param dia Milímetros. */
    void setToolDiameter(double dia) { toolDia_ = dia; }
    /** @brief Pone la simulación en un instante y redibuja lo que cambió. @param t Segundos. */
    void setTime(double t);
    /** @brief Encuadra el recorrido. */
    void fit();
    /** @brief Cantidad de bloques de lo hecho que están dibujados como capas fijas (para los tests). @return Cantidad. */
    std::size_t fixedChunks() const { return built_.size(); }

private:
    void clearChunks();
    PlotLayerData chunkData(std::size_t from, std::size_t to, double upTo, bool partial) const;
    void drawTool(const SimState& st);

    PlotCanvas* canvas_;
    const GcodeSimulation* sim_{nullptr};
    double toolDia_{0.0};
    std::set<std::size_t> built_;  ///< Bloques terminados que ya son capa.
};

}  // namespace flatcam::gui
