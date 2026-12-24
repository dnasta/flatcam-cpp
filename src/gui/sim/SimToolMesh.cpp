#include "gui/sim/SimToolMesh.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace flatcam::gui {

namespace {

constexpr double kPi = 3.14159265358979323846;

/// Parte cónica de la punta: (radio de arriba, radio de abajo, altura).
struct Tip {
    double rTop, rBottom, height;
};

Tip tipOf(const SimToolShape& s) {
    const double R = std::max(s.diameter, 0.01) / 2.0;
    if (s.kind == SimToolKind::VBit) {
        const double rt = std::clamp(s.tipDiameter / 2.0, 0.0, R);
        const double ang = std::clamp(s.tipAngle, 1.0, 170.0) * kPi / 180.0;
        const double h = rt >= R ? 0.0 : (R - rt) / std::tan(ang / 2.0);
        return {R, rt, h};
    }
    if (s.kind == SimToolKind::Drill) return {R, 0.0, R / std::tan(59.0 * kPi / 180.0)};
    return {R, R, 0.0};
}

}  // namespace

SimToolShape toolShapeFor(const CncToolRow* row, bool drilling, bool laser, const CustomTool* custom) {
    SimToolShape s;
    if (custom) {
        s = custom->simShape();
        if (row && row->dia > 0.0) s.diameter = row->dia;
        if (s.kind == SimToolKind::VBit) {
            if (row && row->data.find("vtipdia")) s.tipDiameter = row->data["vtipdia"].toDouble(s.tipDiameter);
            if (row && row->data.find("vtipangle")) s.tipAngle = row->data["vtipangle"].toDouble(s.tipAngle);
        }
        return s;
    }
    if (row && row->dia > 0.0) s.diameter = row->dia;
    if (laser) {
        s.kind = SimToolKind::Laser;
        if (!row || !(row->dia > 0.0)) s.diameter = 0.2;
        return s;
    }
    if (drilling) {
        s.kind = SimToolKind::Drill;
        return s;
    }
    if (row && !row->toolType.isEmpty() && row->toolType[0].toUpper() == 'V') {
        s.kind = SimToolKind::VBit;
        s.tipDiameter = row->data["vtipdia"].toDouble(0.1);
        s.tipAngle = row->data["vtipangle"].toDouble(30.0);
    }
    return s;
}

double toolTipHeight(const SimToolShape& shape) { return tipOf(shape).height; }

double toolMeshLength(const SimToolShape& shape) {
    const double len = std::max(10.0, 8.0 * shape.diameter);
    return std::max(len, tipOf(shape).height * 1.3);
}

std::vector<float> buildToolMesh(const SimToolShape& shape, int sides) {
    sides = std::max(sides, 8);
    const Tip tip = tipOf(shape);
    const double L = toolMeshLength(shape);
    double R = tip.rTop;
    if (shape.kind == SimToolKind::Laser) {
        R = std::clamp(shape.diameter / 2.0, 0.1, 0.5);
    }
    // Perfil (radio, z) de la punta hacia arriba.
    std::vector<std::pair<double, double>> prof;
    if (shape.kind == SimToolKind::Laser || shape.kind == SimToolKind::Flat) {
        prof = {{0, 0}, {R, 0}, {R, L}, {0, L}};
    } else if (shape.kind == SimToolKind::VBit) {
        prof = {{0, 0}, {tip.rBottom, 0}, {R, tip.height}, {R, L}, {0, L}};
    } else {
        prof = {{0, 0}, {R, tip.height}, {R, L}, {0, L}};
    }
    std::vector<float> out;
    out.reserve(prof.size() * static_cast<std::size_t>(sides) * 36);
    auto vert = [&](double r, double z, double a, double nr, double nz, double na) {
        out.push_back(static_cast<float>(r * std::cos(a)));
        out.push_back(static_cast<float>(r * std::sin(a)));
        out.push_back(static_cast<float>(z));
        out.push_back(static_cast<float>(nr * std::cos(na)));
        out.push_back(static_cast<float>(nr * std::sin(na)));
        out.push_back(static_cast<float>(nz));
    };
    for (std::size_t k = 0; k + 1 < prof.size(); ++k) {
        const auto [r0, z0] = prof[k];
        const auto [r1, z1] = prof[k + 1];
        const double dr = r1 - r0;
        const double dz = z1 - z0;
        const double len = std::hypot(dr, dz);
        if (len < 1e-12) continue;
        const double nr = dz / len;   // normal en el plano (r, z): (dz, -dr)
        const double nz = -dr / len;
        for (int i = 0; i < sides; ++i) {
            const double a0 = 2.0 * kPi * i / sides;
            const double a1 = 2.0 * kPi * (i + 1) / sides;
            const double am = (a0 + a1) / 2.0;
            vert(r0, z0, a0, nr, nz, am);
            vert(r0, z0, a1, nr, nz, am);
            vert(r1, z1, a1, nr, nz, am);
            vert(r0, z0, a0, nr, nz, am);
            vert(r1, z1, a1, nr, nz, am);
            vert(r1, z1, a0, nr, nz, am);
        }
    }
    return out;
}

}  // namespace flatcam::gui
