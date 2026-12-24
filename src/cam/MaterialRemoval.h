/**
 * @file MaterialRemoval.h
 * @brief El material que se corta en el simulador (sin Qt): un mapa de alturas 2,5D de la plaqueta que baja con el barrido
 * de la herramienta, y su avance en el tiempo de una `flatcam::GcodeSimulation`.
 *
 * Es un agregado del port (`AGENTS.md`, sección 15.4, fase S4). La plaqueta es una caja del tamaño del recorrido (más el
 * radio de la herramienta) y de espesor configurable; cada celda guarda la altura de la superficie (0 arriba, hasta
 * `-espesor`: cortada de lado a lado, es decir un agujero). Cada tramo que corta rasteriza el perfil de su herramienta:
 * cilindro, cono de la fresa en V, punta de la broca; el láser quema una capa fina del ancho del haz.
 */
#pragma once

#include <cstddef>
#include <functional>
#include <vector>

#include "cam/GcodeSimulation.h"
#include "cam/SimTool.h"

namespace flatcam {

/// @brief Ajustes del material.
struct MaterialSettings {
    double thickness{1.6};     ///< Espesor de la plaqueta, en mm (cortar hasta ahí es atravesarla).
    double minCell{0.05};      ///< Lado mínimo de las celdas, en mm.
    int maxCells{4000000};     ///< Tope de celdas (el lado de la celda crece para no pasarlo).
    double laserDepth{0.05};   ///< Profundidad que quema el láser (la capa de cobre), en mm.
};

/// @brief Altura del perfil de una herramienta sobre su punta, a una distancia lateral.
/// @param shape La forma.
/// @param d Distancia al eje, en mm.
/// @return La altura, o un número negativo si la herramienta no llega a esa distancia.
double toolProfileHeight(const SimToolShape& shape, double d);

/// @brief Radio de corte de una herramienta (en el láser, la mitad del ancho del haz).
/// @param shape La forma.
/// @return Milímetros.
double toolCutRadius(const SimToolShape& shape);

/// @brief Mapa de alturas de la plaqueta.
class MaterialMap {
public:
    /// @brief Rectángulo de celdas (índices inclusive); vacío si `i0 > i1`.
    struct Rect {
        int i0{1};  ///< Primera columna.
        int j0{1};  ///< Primera fila.
        int i1{0};  ///< Última columna.
        int j1{0};  ///< Última fila.
        /// @brief Si no incluye ninguna celda.
        /// @return `true` si está vacío.
        bool empty() const { return i0 > i1 || j0 > j1; }
    };

    /**
     * @brief Arma el mapa para una caja y lo deja entero (todo a altura 0).
     * @param minX X mínima, en mm. @param minY Y mínima. @param maxX X máxima. @param maxY Y máxima.
     * @param settings Ajustes.
     */
    void init(double minX, double minY, double maxX, double maxY, const MaterialSettings& settings = {});
    /// @brief Si el mapa tiene celdas.
    /// @return `true` si sí.
    bool valid() const { return nx_ > 0 && ny_ > 0; }
    /// @brief Vuelve a dejar toda la plaqueta entera (y todo cambia).
    void reset();

    /// @brief Columnas.
    /// @return Cantidad.
    int nx() const { return nx_; }
    /// @brief Filas.
    /// @return Cantidad.
    int ny() const { return ny_; }
    /// @brief Lado de la celda, en mm.
    /// @return Milímetros.
    double cell() const { return cell_; }
    /// @brief X del borde izquierdo.
    /// @return Milímetros.
    double minX() const { return minX_; }
    /// @brief Y del borde de abajo.
    /// @return Milímetros.
    double minY() const { return minY_; }
    /// @brief Espesor de la plaqueta.
    /// @return Milímetros.
    double thickness() const { return thickness_; }
    /// @brief Altura de la superficie en una celda (0: entera; `-espesor`: atravesada).
    /// @param i Columna. @param j Fila.
    /// @return La altura en mm.
    float z(int i, int j) const { return z_[static_cast<std::size_t>(j) * static_cast<std::size_t>(nx_) + static_cast<std::size_t>(i)]; }
    /// @brief Todas las alturas, fila por fila (la fila 0 es la de menor Y).
    /// @return El vector.
    const std::vector<float>& heights() const { return z_; }
    /// @brief Altura de la superficie en un punto (0 fuera de la plaqueta).
    /// @param x X en mm. @param y Y en mm.
    /// @return La altura.
    double heightAt(double x, double y) const;
    /// @brief Si la celda tiene tinta de un marcador o lápiz.
    /// @param i Columna. @param j Fila.
    /// @return Verdadero si la marcó una herramienta que dibuja.
    bool inked(int i, int j) const { return ink_[static_cast<std::size_t>(j) * static_cast<std::size_t>(nx_) + static_cast<std::size_t>(i)] != 0; }
    /// @brief Cantidad de celdas atravesadas de lado a lado.
    /// @return Cantidad.
    std::size_t throughCells() const { return through_; }
    /// @brief Cantidad de celdas que bajaron algo.
    /// @return Cantidad.
    std::size_t touchedCells() const { return touched_; }

    /**
     * @brief Baja la superficie con el barrido de una herramienta de un punto a otro.
     * @param a Dónde empieza la punta. @param b Dónde termina.
     * @param tool La forma. @param laserDepth Profundidad del láser (para `SimToolKind::Laser`).
     */
    void applyCut(const SimPoint3& a, const SimPoint3& b, const SimToolShape& tool, double laserDepth);

    /// @brief Las celdas que cambiaron desde la última vez que se las dio por vistas.
    /// @return El rectángulo (vacío si nada cambió).
    Rect dirty() const { return dirty_; }
    /// @brief Da por vistos los cambios.
    void clearDirty() { dirty_ = Rect(); }

private:
    void markDirty(int i0, int j0, int i1, int j1);

    int nx_{0};
    int ny_{0};
    double cell_{0.05};
    double minX_{0};
    double minY_{0};
    double thickness_{1.6};
    std::vector<float> z_;
    std::vector<unsigned char> ink_;
    std::size_t through_{0};
    std::size_t touched_{0};
    Rect dirty_;
};

/// @brief El material en el tiempo: aplica a la plaqueta los tramos que ya se recorrieron.
class MaterialSimulation {
public:
    /// Forma de la herramienta con un número `T`.
    using ToolProvider = std::function<SimToolShape(int tool)>;

    /**
     * @brief Prepara la plaqueta para una simulación (caja del recorrido más el radio de la mayor herramienta).
     * @param sim La simulación (debe vivir más que esta clase) o nula.
     * @param provider Forma de la herramienta por número.
     * @param settings Ajustes.
     */
    void setup(const GcodeSimulation* sim, ToolProvider provider, const MaterialSettings& settings = {});
    /// @brief Si hay plaqueta.
    /// @return `true` si sí.
    bool ready() const { return map_.valid(); }
    /**
     * @brief Lleva el material al estado de un instante. Hacia adelante aplica solo lo nuevo; hacia atrás rehace desde cero.
     * @param t Segundos.
     */
    void advanceTo(double t);
    /// @brief El mapa.
    /// @return El mapa.
    MaterialMap& map() { return map_; }
    /// @brief El mapa.
    /// @return El mapa.
    const MaterialMap& map() const { return map_; }
    /// @brief Ajustes con que se armó.
    /// @return Los ajustes.
    const MaterialSettings& settings() const { return settings_; }

private:
    void applySegment(const SimSegment& s, const SimPoint3& to);

    const GcodeSimulation* sim_{nullptr};
    ToolProvider provider_;
    MaterialSettings settings_;
    MaterialMap map_;
    std::size_t next_{0};
    double lastT_{0.0};
    int lastTool_{-1};
    SimToolShape lastShape_;
};

}  // namespace flatcam
