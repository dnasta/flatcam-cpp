#include "cam/MaterialRemoval.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace flatcam {

namespace {
constexpr double kPi = 3.14159265358979323846;
}

double toolCutRadius(const SimToolShape& shape) {
    const double r = std::max(shape.diameter, 0.0) / 2.0;
    return shape.kind == SimToolKind::Laser ? std::max(r, 0.025) : std::max(r, 0.01);
}

double toolProfileHeight(const SimToolShape& shape, double d) {
    const double R = toolCutRadius(shape);
    if (d > R) return -1.0;
    switch (shape.kind) {
        case SimToolKind::VBit: {
            const double rt = std::clamp(shape.tipDiameter / 2.0, 0.0, R);
            if (d <= rt) return 0.0;
            const double ang = std::clamp(shape.tipAngle, 1.0, 170.0) * kPi / 180.0;
            return (d - rt) / std::tan(ang / 2.0);
        }
        case SimToolKind::Drill: return d / std::tan(59.0 * kPi / 180.0);
        default: return 0.0;
    }
}

void MaterialMap::init(double minX, double minY, double maxX, double maxY, const MaterialSettings& st) {
    thickness_ = std::max(st.thickness, 0.01);
    // Una caja con límites no finitos o absurdos (un typo de 1e12 en el G-code) no puede pedir una grilla enorme.
    constexpr double kMaxSpan = 1.0e6;
    if (!std::isfinite(minX) || !std::isfinite(minY) || !std::isfinite(maxX) || !std::isfinite(maxY)) {
        minX = minY = 0.0;
        maxX = maxY = 1.0;
    }
    minX = std::clamp(minX, -kMaxSpan, kMaxSpan);
    minY = std::clamp(minY, -kMaxSpan, kMaxSpan);
    maxX = std::clamp(maxX, minX, minX + kMaxSpan);
    maxY = std::clamp(maxY, minY, minY + kMaxSpan);
    minX_ = minX;
    minY_ = minY;
    const double w = std::max(maxX - minX, 0.1);
    const double h = std::max(maxY - minY, 0.1);
    const double cap = static_cast<double>(std::max(st.maxCells, 1000));
    cell_ = std::max(st.minCell, std::sqrt(w * h / cap));
    // Con una dimensión muy delgada el tope por área no alcanza: cada lado también se acota.
    cell_ = std::max(cell_, std::max(w, h) / cap);
    nx_ = std::max(1, static_cast<int>(std::ceil(w / cell_)));
    ny_ = std::max(1, static_cast<int>(std::ceil(h / cell_)));
    reset();
}

void MaterialMap::reset() {
    z_.assign(static_cast<std::size_t>(nx_) * static_cast<std::size_t>(ny_), 0.0f);
    ink_.assign(z_.size(), 0);
    through_ = 0;
    touched_ = 0;
    dirty_ = Rect{0, 0, nx_ - 1, ny_ - 1};
}

double MaterialMap::heightAt(double x, double y) const {
    if (!valid()) return 0.0;
    const double fi = std::floor((x - minX_) / cell_), fj = std::floor((y - minY_) / cell_);
    if (!(fi >= 0.0 && fi < nx_ && fj >= 0.0 && fj < ny_)) return 0.0;
    const int i = static_cast<int>(fi);
    const int j = static_cast<int>(fj);
    if (i < 0 || j < 0 || i >= nx_ || j >= ny_) return 0.0;
    return z(i, j);
}

void MaterialMap::markDirty(int i0, int j0, int i1, int j1) {
    if (dirty_.empty()) {
        dirty_ = Rect{i0, j0, i1, j1};
        return;
    }
    dirty_.i0 = std::min(dirty_.i0, i0);
    dirty_.j0 = std::min(dirty_.j0, j0);
    dirty_.i1 = std::max(dirty_.i1, i1);
    dirty_.j1 = std::max(dirty_.j1, j1);
}

void MaterialMap::applyCut(const SimPoint3& a, const SimPoint3& b, const SimToolShape& tool, double laserDepth) {
    if (!valid()) return;
    if (!std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(a.z) || !std::isfinite(b.x) || !std::isfinite(b.y) ||
        !std::isfinite(b.z))
        return;
    // Al menos una celda y media de ancho, para que un corte más fino que la celda no deje huecos.
    const double R = std::max(toolCutRadius(tool), cell_ * 0.72);
    const bool laser = tool.kind == SimToolKind::Laser;
    // Se acota en double antes de pasar a int (una coordenada enorme desbordaría el entero).
    auto cellIndex = [&](double v, double origin, int n) {
        return static_cast<int>(std::clamp(std::floor((v - origin) / cell_), -1.0, static_cast<double>(n)));
    };
    const int i0 = std::max(0, cellIndex(std::min(a.x, b.x) - R, minX_, nx_));
    const int i1 = std::min(nx_ - 1, cellIndex(std::max(a.x, b.x) + R, minX_, nx_));
    const int j0 = std::max(0, cellIndex(std::min(a.y, b.y) - R, minY_, ny_));
    const int j1 = std::min(ny_ - 1, cellIndex(std::max(a.y, b.y) + R, minY_, ny_));
    if (i0 > i1 || j0 > j1) return;
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double l2 = dx * dx + dy * dy;
    const float floorZ = static_cast<float>(-thickness_);
    bool changed = false;
    int ci0 = i1 + 1, cj0 = j1 + 1, ci1 = i0 - 1, cj1 = j0 - 1;
    for (int j = j0; j <= j1; ++j) {
        const double cy = minY_ + (j + 0.5) * cell_;
        // Solo las celdas de esta fila que pueden estar a menos de R del tramo (no toda la caja de un tramo diagonal largo).
        int ri0 = i0, ri1 = i1;
        if (l2 > 0.0) {
            double tlo = 0.0, thi = 1.0;
            if (std::fabs(dy) > 1e-12) {
                const double t1 = (cy - R - a.y) / dy, t2 = (cy + R - a.y) / dy;
                tlo = std::max(0.0, std::min(t1, t2));
                thi = std::min(1.0, std::max(t1, t2));
            } else if (std::fabs(a.y - cy) > R) {
                continue;
            }
            if (tlo > thi) continue;
            const double xa = a.x + tlo * dx, xb = a.x + thi * dx;
            ri0 = std::max(i0, cellIndex(std::min(xa, xb) - R, minX_, nx_));
            ri1 = std::min(i1, cellIndex(std::max(xa, xb) + R, minX_, nx_));
        }
        for (int i = ri0; i <= ri1; ++i) {
            const double cx = minX_ + (i + 0.5) * cell_;
            double t = 0.0;
            if (l2 > 0.0) t = std::clamp(((cx - a.x) * dx + (cy - a.y) * dy) / l2, 0.0, 1.0);
            const double d = std::hypot(cx - (a.x + t * dx), cy - (a.y + t * dy));
            if (d > R) continue;
            if (tool.paint) {
                unsigned char& ink = ink_[static_cast<std::size_t>(j) * static_cast<std::size_t>(nx_) + static_cast<std::size_t>(i)];
                if (!ink) {
                    ink = 1;
                    changed = true;
                    ci0 = std::min(ci0, i);
                    cj0 = std::min(cj0, j);
                    ci1 = std::max(ci1, i);
                    cj1 = std::max(cj1, j);
                }
            }
            double zc;
            if (laser) {
                zc = tool.through ? -thickness_ : -(tool.markDepth >= 0.0 ? tool.markDepth : laserDepth);
            } else {
                const double h = toolProfileHeight(tool, std::min(d, toolCutRadius(tool)));
                // Una bajada o subida vertical corta con el punto más bajo; en un tramo inclinado, con el de su posición.
                const double tipZ = l2 > 0.0 ? a.z + t * (b.z - a.z) : std::min(a.z, b.z);
                zc = tipZ + std::max(h, 0.0);
            }
            if (zc >= 0.0) continue;
            float& cellZ = z_[static_cast<std::size_t>(j) * static_cast<std::size_t>(nx_) + static_cast<std::size_t>(i)];
            const float nz = std::max(static_cast<float>(zc), floorZ);
            if (nz < cellZ) {
                if (cellZ == 0.0f) ++touched_;
                if (nz <= floorZ && cellZ > floorZ) ++through_;
                cellZ = nz;
                changed = true;
                ci0 = std::min(ci0, i);
                cj0 = std::min(cj0, j);
                ci1 = std::max(ci1, i);
                cj1 = std::max(cj1, j);
            }
        }
    }
    if (changed) markDirty(ci0, cj0, ci1, cj1);
}

void MaterialSimulation::setup(const GcodeSimulation* sim, ToolProvider provider, const MaterialSettings& settings) {
    sim_ = sim;
    provider_ = std::move(provider);
    settings_ = settings;
    next_ = 0;
    lastT_ = 0.0;
    lastTool_ = -1;
    map_ = MaterialMap();
    if (!sim_ || sim_->empty() || !provider_) return;
    double maxR = 0.0;
    std::set<int> tools;
    for (const SimSegment& s : sim_->segments()) tools.insert(s.tool);
    for (int t : tools) maxR = std::max(maxR, toolCutRadius(provider_(t)));
    const SimPoint3 lo = sim_->boundsMin();
    const SimPoint3 hi = sim_->boundsMax();
    map_.init(lo.x - maxR, lo.y - maxR, hi.x + maxR, hi.y + maxR, settings_);
}

void MaterialSimulation::applySegment(const SimSegment& s, const SimPoint3& to) {
    if (!s.cutting) return;
    if (s.tool != lastTool_) {
        lastShape_ = provider_(s.tool);
        lastTool_ = s.tool;
    }
    map_.applyCut(s.a, to, lastShape_, settings_.laserDepth);
}

void MaterialSimulation::advanceTo(double t) {
    if (!ready()) return;
    if (t < lastT_) {
        map_.reset();
        next_ = 0;
    }
    lastT_ = t;
    const SimState st = sim_->stateAt(t);
    const auto& segs = sim_->segments();
    for (; next_ < st.segment; ++next_) applySegment(segs[next_], segs[next_].b);
    // El tramo en curso, hasta donde llegó la herramienta (es idempotente: cada cuadro solo suma lo nuevo).
    if (st.segment < segs.size() && t > segs[st.segment].t0) applySegment(segs[st.segment], st.position);
}

}  // namespace flatcam
