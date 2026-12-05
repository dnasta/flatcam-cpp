#include "core/OriginalBugs.h"
#include "tools/EtchCompensation.h"

#include <algorithm>
#include <cmath>

namespace flatcam {

std::optional<double> etchOffset(EtchRatio ratio, double thicknessUm, double factor, const std::string& etchant,
                                 double offsetUm) {
    const double thickness = thicknessUm / 1000.0;
    switch (ratio) {
        case EtchRatio::Factor:
            // etch_factor = 1 / factor; offset = thickness / etch_factor (con 0, ZeroDivisionError).
            if (factor == 0.0) return std::nullopt;
            return thickness / (1.0 / factor);
        case EtchRatio::EtchList:
            return thickness / (etchant == "CuCl2" ? 0.33 : 0.25);
        case EtchRatio::Manual:
            break;
    }
    return offsetUm / 1000.0;
}

EtchResult etchCompensate(const Gerber& g, double offset, int steps) {
    EtchResult r;
    ShapeList grown;
    for (const Shape& poly : g.solidGeometry()) grown.push_back(poly.buffer(offset, steps));
    const Shape u = Shape::unaryUnion(grown);
    r.solid = u.parts();
    r.apertures = g.apertures();
    if (!reproduceOriginalBugs()) {
        // Corregido: engrosar `offset` agranda las medidas en 2 * offset (el original les suma offset); las regiones
        // (tamaño 0) y las macros no tienen medida que cambiar, y las P cambian también su diámetro.
        const double d = 2 * offset;
        for (auto& [id, ap] : r.apertures) {
            const Aperture before = ap;
            // Con un desplazamiento negativo las medidas no bajan de 0 (una medida negativa hace ilegible el archivo).
            if (ap.type == "R" || ap.type == "O") {
                ap.width = std::max(0.0, ap.width + d);
                ap.height = std::max(0.0, ap.height + d);
                if (ap.size) ap.size = std::sqrt(ap.width * ap.width + ap.height * ap.height);
            } else if (ap.type == "C" || ap.type == "P") {
                if (ap.size) *ap.size = std::max(0.0, *ap.size + d);
                if (ap.type == "P") ap.diam = std::max(0.0, ap.diam + d);
            }
            for (ApertureGeometry& el : ap.geometry) {
                if (el.solid) el.solid = el.solid->buffer(offset, steps);
                // Lo borrado (LPC) se achica lo que crece el cobre (antes quedaba igual, y al exportarlo con la apertura
                // agrandada el agujero salía más grande).
                if (el.clear && el.clear->area() > 0) el.clear = el.clear->buffer(-offset, steps);
                // Un borrado que es un destello (los agujeros de Perforar Gerber) se achica también: pasa a ser la
                // figura de la apertura de antes, achicada (antes la apertura crecía y el agujero salía más grande).
                else if (el.clear && el.clear->type() == ShapeType::Point && !el.clear->isEmpty() &&
                         (before.type == "C" || before.type == "R" || before.type == "O" || before.type == "P"))
                    el.clear = Gerber::createFlashGeometry(el.clear->coordinates().front(), before, steps)
                                   .buffer(-offset, steps);
            }
            // Un borrado que desaparece al achicarse (más chico que dos veces el desplazamiento) ya no borra nada.
            ap.geometry.erase(std::remove_if(ap.geometry.begin(), ap.geometry.end(),
                                             [](const ApertureGeometry& el) {
                                                 return !el.solid && el.clear && el.clear->isEmpty();
                                             }),
                              ap.geometry.end());
        }
        r.follow = g.followGeometry();
        return r;
    }
    for (auto& [id, ap] : r.apertures) {
        if (ap.type == "R" || ap.type == "O") {
            ap.width += offset;
            ap.height += offset;
            if (ap.size) ap.size = std::sqrt(ap.width * ap.width + ap.height * ap.height);
        } else if (ap.size) {
            *ap.size += offset;
        }
        for (ApertureGeometry& el : ap.geometry)
            if (el.solid) el.solid = el.solid->buffer(offset, steps);
    }
    return r;
}

}  // namespace flatcam
