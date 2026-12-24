#include "gui/sim/SimFlatView.h"

#include <algorithm>
#include <cmath>

namespace flatcam::gui {

namespace {

void addLine(std::vector<float>& v, double x0, double y0, double x1, double y1) {
    v.push_back(static_cast<float>(x0));
    v.push_back(static_cast<float>(y0));
    v.push_back(static_cast<float>(x1));
    v.push_back(static_cast<float>(y1));
}

const QColor kCutDone("#0000FF");
const QColor kTravelDone("#CC9900");
const QColor kCutRemaining("#B4B4C8");
const QColor kTravelRemaining("#E6E6C8");
const QColor kToolColor("#FF0000");

}  // namespace

SimFlatView::~SimFlatView() {
    if (!canvas_) return;
    canvas_->removeLayer(kRemainingLayer);
    canvas_->removeLayer(kToolLayer);
    canvas_->removeLayer(kTailLayer);
    clearChunks();
}

void SimFlatView::clearChunks() {
    for (std::size_t c : built_) canvas_->removeLayer(kChunkLayerBase + static_cast<int>(c));
    built_.clear();
}

void SimFlatView::setSimulation(const GcodeSimulation* sim, double toolDia) {
    sim_ = sim;
    toolDia_ = toolDia;
    clearChunks();
    canvas_->removeLayer(kTailLayer);
    canvas_->removeLayer(kToolLayer);
    canvas_->removeLayer(kRemainingLayer);
    if (!sim_ || sim_->empty()) return;
    PlotLayerData d;
    d.lineColor = kCutRemaining;
    d.travelColor = kTravelRemaining;
    for (const SimSegment& s : sim_->segments()) {
        if (s.a.x == s.b.x && s.a.y == s.b.y) continue;
        addLine(s.cutting ? d.lines : d.travel, s.a.x, s.a.y, s.b.x, s.b.y);
    }
    const SimPoint3 lo = sim_->boundsMin();
    const SimPoint3 hi = sim_->boundsMax();
    d.bounds = QRectF(lo.x, lo.y, hi.x - lo.x, hi.y - lo.y);
    canvas_->setLayer(kRemainingLayer, std::move(d));
    setTime(0.0);
}

PlotLayerData SimFlatView::chunkData(std::size_t from, std::size_t to, double upTo, bool partial) const {
    PlotLayerData d;
    d.lineColor = kCutDone;
    d.travelColor = kTravelDone;
    const auto& segs = sim_->segments();
    for (std::size_t i = from; i < to && i < segs.size(); ++i) {
        const SimSegment& s = segs[i];
        double bx = s.b.x;
        double by = s.b.y;
        if (partial && s.t1 > upTo) {
            // El tramo en curso: solo hasta donde llegó.
            const double dur = s.t1 - s.t0;
            const double f = dur > 0.0 ? std::clamp((upTo - s.t0) / dur, 0.0, 1.0) : 1.0;
            bx = s.a.x + (s.b.x - s.a.x) * f;
            by = s.a.y + (s.b.y - s.a.y) * f;
        }
        if (s.a.x == bx && s.a.y == by) continue;
        addLine(s.cutting ? d.lines : d.travel, s.a.x, s.a.y, bx, by);
    }
    d.bounds = QRectF(0, 0, 1, 1);  // el canvas ignora las capas auxiliares al encuadrar, pero pide un rectángulo no nulo
    return d;
}

void SimFlatView::setTime(double t) {
    if (!sim_ || sim_->empty()) return;
    const SimState st = sim_->stateAt(t);
    const std::size_t cur = st.segment / kChunk;
    // Los bloques completos que quedan antes del en curso son capas fijas; los de adelante (si se volvió atrás) se quitan.
    for (auto it = built_.begin(); it != built_.end();) {
        if (*it >= cur) {
            canvas_->removeLayer(kChunkLayerBase + static_cast<int>(*it));
            it = built_.erase(it);
        } else {
            ++it;
        }
    }
    for (std::size_t c = 0; c < cur; ++c) {
        if (built_.count(c)) continue;
        canvas_->setLayer(kChunkLayerBase + static_cast<int>(c), chunkData(c * kChunk, (c + 1) * kChunk, 0.0, false));
        built_.insert(c);
    }
    // El bloque en curso, hasta el tramo en curso (parcial).
    if (t <= 0.0) {
        canvas_->removeLayer(kTailLayer);
    } else {
        canvas_->setLayer(kTailLayer, chunkData(cur * kChunk, st.segment + 1, t, true));
    }
    drawTool(st);
}

void SimFlatView::drawTool(const SimState& st) {
    const double r = std::max(toolDia_ / 2.0, 0.25);
    PlotLayerData d;
    d.lineColor = st.spindleOn ? kToolColor : QColor("#808080");
    const int n = 32;
    for (int i = 0; i < n; ++i) {
        const double a0 = 2.0 * M_PI * i / n;
        const double a1 = 2.0 * M_PI * (i + 1) / n;
        addLine(d.lines, st.position.x + r * std::cos(a0), st.position.y + r * std::sin(a0),
                st.position.x + r * std::cos(a1), st.position.y + r * std::sin(a1));
    }
    const double c = r * 1.6;
    addLine(d.lines, st.position.x - c, st.position.y, st.position.x + c, st.position.y);
    addLine(d.lines, st.position.x, st.position.y - c, st.position.x, st.position.y + c);
    d.bounds = QRectF(st.position.x - c, st.position.y - c, 2 * c, 2 * c);
    canvas_->setLayer(kToolLayer, std::move(d));
}

void SimFlatView::fit() {
    if (!sim_ || sim_->empty()) return;
    const SimPoint3 lo = sim_->boundsMin();
    const SimPoint3 hi = sim_->boundsMax();
    const double mx = std::max(1.0, (hi.x - lo.x) * 0.05);
    const double my = std::max(1.0, (hi.y - lo.y) * 0.05);
    canvas_->fitTo(QRectF(lo.x - mx, lo.y - my, hi.x - lo.x + 2 * mx, hi.y - lo.y + 2 * my));
}

}  // namespace flatcam::gui
