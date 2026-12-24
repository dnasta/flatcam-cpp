/**
 * @file HeightMap.h
 * @brief Mapa de alturas de la autonivelación aplicado al G-code (AGENTS.md 15.1).
 *
 * El FlatCAM original puede sondear e importar el mapa, pero no lo aplica (`on_grbl_apply_autolevel` y `autolevell_*` están
 * vacíos). Esto es del port: suma a cada Z la altura interpolada en su X,Y y parte los tramos largos en tramos cortos.
 * No hay original contra el cual comparar: se verifica con cuentas conocidas.
 */
#pragma once

#include <string>
#include <vector>

#include "core/Types.h"

namespace flatcam {

/** @brief Cómo se interpola la altura entre los puntos sondeados. */
enum class HeightInterpolation {
    Nearest,   ///< La altura del punto sondeado más cercano (las celdas de Voronoi del panel).
    Bilinear,  ///< Bilineal en la grilla de puntos; si no forman una grilla completa, ponderada por distancia inversa.
};

/** @brief Un punto sondeado. */
struct HeightSample {
    Point2D point;       ///< X,Y de la sonda.
    double height{0.0};  ///< Altura medida en ese punto.
};

/** @brief Alturas sondeadas y su interpolación. Inmutable una vez armado. */
class HeightMap {
public:
    HeightMap() = default;
    /**
     * @brief Arma el mapa.
     * @param samples Puntos sondeados (valores no finitos se descartan).
     * @param method Interpolación.
     */
    HeightMap(std::vector<HeightSample> samples, HeightInterpolation method);

    /** @brief @return `true` si no hay ningún punto. */
    bool empty() const { return samples_.empty(); }
    /** @brief @return Cantidad de puntos. */
    std::size_t size() const { return samples_.size(); }
    /** @brief @return `true` si los puntos forman una grilla completa (bilineal exacto). */
    bool isGrid() const { return grid_; }
    /** @brief @return La interpolación elegida. */
    HeightInterpolation method() const { return method_; }
    /**
     * @brief Altura en un punto. Fuera de la grilla o de los puntos se toma el borde más cercano (nunca extrapola).
     * @param x Coordenada X.
     * @param y Coordenada Y.
     * @return La altura; 0 si el mapa está vacío.
     */
    double at(double x, double y) const;

private:
    std::vector<HeightSample> samples_;
    HeightInterpolation method_{HeightInterpolation::Nearest};
    bool grid_{false};
    std::vector<double> xs_, ys_;   ///< Coordenadas únicas ordenadas (si es grilla).
    std::vector<double> gridH_;     ///< Alturas por `iy * xs_.size() + ix` (si es grilla).
};

/** @brief Resultado de @ref applyHeightMap. */
struct HeightMapResult {
    std::string text;           ///< El G-code compensado.
    int linesChanged{0};        ///< Líneas de movimiento que cambiaron.
    int segmentsAdded{0};       ///< Tramos que se agregaron al partir los largos.
    int arcsSkipped{0};         ///< Arcos (G2/G3) que quedaron sin compensar.
    bool relativeSeen{false};   ///< Hubo G91 (incremental): lo que viene después no se compensa.
};

/**
 * @brief Suma a cada Z la altura del mapa en su X,Y (como Candle y los demás: la altura medida se agrega a la Z pedida).
 *
 * - `G1`: se parte en tramos de a lo sumo `maxSegment` y cada tramo lleva su Z (la Z pedida interpolada más la altura).
 * - `G0` con Z: la Z lleva la altura del destino; un `G0` sin Z no cambia.
 * - Arcos (`G2`/`G3`) y modo incremental (`G91`) no se compensan (se cuentan en el resultado). Lo que no es un
 *   movimiento `G` se copia tal cual. Respeta los fines de línea y los comentarios.
 * @param gcode Texto del G-code (coordenadas absolutas en las unidades del mapa).
 * @param map Mapa de alturas.
 * @param maxSegment Largo máximo de un tramo, en las unidades del G-code (> 0).
 * @param decimals Decimales con que se escriben las coordenadas nuevas.
 * @return El resultado.
 */
HeightMapResult applyHeightMap(const std::string& gcode, const HeightMap& map, double maxSegment, int decimals = 4);

}  // namespace flatcam
