#include <QRandomGenerator>
#include <algorithm>

#include "gui/Preferences.h"
#include "gui/objects/FlatCAMObj.h"

#include "gui/objects/ObjectUIs.h"

namespace flatcam::gui {

ShapeList FlatCAMObj::polygonsOf(const Shape& s) {
    if (s.type() == ShapeType::Polygon) return {s};
    ShapeList out;
    for (const Shape& p : s.parts())
        if (p.type() == ShapeType::Polygon) out.push_back(p);
    return out;
}

QColor colorFromFlatCam(const QString& fc) {
    // FlatCAM guarda los colores como #RRGGBBAA; QColor entiende #AARRGGBB.
    if (fc.size() == 9 && fc.startsWith('#')) return QColor("#" + fc.mid(7, 2) + fc.mid(1, 6));
    return QColor(fc);
}

FlatCAMObj::FlatCAMObj(ObjectKind kind, QString name) : kind_(kind), name_(std::move(name)) {
    static int next = 1;
    id_ = next++;
}

FlatCAMObj::~FlatCAMObj() = default;

void FlatCAMObj::addShape(const Shape& s, PlotLayerData& out, bool fill) {
    PlotGroup g;
    g.fill = std::move(out.fill);
    g.lines = std::move(out.lines);
    addShape(s, g, out.bounds, fill);
    out.fill = std::move(g.fill);
    out.lines = std::move(g.lines);
}

void FlatCAMObj::addShape(const Shape& s, PlotGroup& out, QRectF& bounds, bool fill) {
    if (s.isEmpty()) return;
    const ShapeType t = s.type();
    if (t == ShapeType::MultiPolygon || t == ShapeType::MultiLineString || t == ShapeType::GeometryCollection) {
        for (const Shape& p : s.parts()) addShape(p, out, bounds, fill);
        return;
    }
    auto addLine = [&out](const std::vector<Point2D>& c) {
        for (std::size_t i = 0; i + 1 < c.size(); ++i) {
            out.lines.insert(out.lines.end(), {float(c[i].x), float(c[i].y), float(c[i + 1].x), float(c[i + 1].y)});
        }
    };
    if (t == ShapeType::Polygon) {
        if (fill) {
            // Un polígono inválido (por ejemplo un trayecto SVG abierto que el original cierra) no se puede
            // triangular: se rellena su versión corregida (buffer(0)) o, si tampoco, solo se dibuja el contorno.
            std::vector<Point2D> tri;
            try {
                tri = s.triangulate();
            } catch (const std::exception&) {
                try {
                    for (const Shape& part : FlatCAMObj::polygonsOf(s.buffer(0))) {
                        const auto t2 = part.triangulate();
                        tri.insert(tri.end(), t2.begin(), t2.end());
                    }
                } catch (const std::exception&) {
                    tri.clear();
                }
            }
            for (const Point2D& p : tri) out.fill.insert(out.fill.end(), {float(p.x), float(p.y)});
        }
        addLine(s.exterior().coordinates());
        for (const Shape& h : s.interiors()) addLine(h.coordinates());
    } else if (t == ShapeType::LineString || t == ShapeType::LinearRing) {
        addLine(s.coordinates());
    }
    if (const auto b = s.bounds()) {
        const QRectF r(b->xmin, b->ymin, b->xmax - b->xmin, b->ymax - b->ymin);
        bounds = bounds.isNull() ? r : bounds.united(r);
    }
}

bool FlatCAMObj::mirror(Axis, const Point2D&) { return false; }
bool FlatCAMObj::rotate(double, const Point2D&) { return false; }
bool FlatCAMObj::skew(double, double, const Point2D&) { return false; }
bool FlatCAMObj::scale(double, double, const Point2D&) { return false; }
bool FlatCAMObj::offset(double, double) { return false; }
bool FlatCAMObj::buffer(double, JoinStyle, bool) { return false; }

bool GerberObject::rotate(double angle, const Point2D& p) {
    gerber_->rotate(angle, p);
    return true;
}
bool GerberObject::skew(double ax, double ay, const Point2D& p) {
    gerber_->skew(ax, ay, p);
    return true;
}
bool GerberObject::scale(double fx, double fy, const Point2D& p) {
    gerber_->scale(fx, fy, p);
    return true;
}
bool GerberObject::offset(double dx, double dy) {
    gerber_->offset({dx, dy});
    return true;
}
bool GerberObject::buffer(double distance, JoinStyle join, bool factor) {
    gerber_->buffer(distance, join, factor);
    return true;
}

bool ExcellonObject::rotate(double angle, const Point2D& p) {
    excellon_->rotate(angle, p);
    return true;
}
bool ExcellonObject::skew(double ax, double ay, const Point2D& p) {
    excellon_->skew(ax, ay, p);
    return true;
}
bool ExcellonObject::scale(double fx, double fy, const Point2D& p) {
    excellon_->scale(fx, fy, p);
    return true;
}
bool ExcellonObject::offset(double dx, double dy) {
    excellon_->offset({dx, dy});
    return true;
}
bool ExcellonObject::buffer(double distance, JoinStyle join, bool factor) {
    excellon_->buffer(distance, join, factor);
    return true;
}


ShapeList GerberObject::solidShapes() const { return gerber_->solidGeometry(); }

bool GerberObject::mirror(Axis axis, const Point2D& point) {
    gerber_->mirror(axis, point);
    return true;
}

ShapeList ExcellonObject::solidShapes() const { return excellon_->solidGeometry(); }

bool ExcellonObject::mirror(Axis axis, const Point2D& point) {
    excellon_->mirror(axis, point);
    return true;
}

QColor FlatCAMObj::randomFgColor() {
    auto* r = QRandomGenerator::global();
    return QColor::fromRgbF(float(r->generateDouble() * 0.5), float(r->generateDouble() * 0.5),
                            float(r->generateDouble() * 0.5), 1.0f);
}

GerberObject::GerberObject(QString name, std::unique_ptr<Gerber> gerber)
    : FlatCAMObj(ObjectKind::Gerber, std::move(name)), gerber_(std::move(gerber)) {
    outlineColor = colorFromFlatCam(defStr("gerber_plot_line"));
    fillColor = colorFromFlatCam(defStr("gerber_plot_fill"));
    setPlotSolid(defBool("gerber_solid"));
    setPlotMulticolored(defBool("gerber_multicolored"));
    setPlotFollow(defBool("gerber_follow"));  // faltaba: la opción "Seguir" de las preferencias
}

PlotLayerData GerberObject::plotData() const {
    PlotLayerData d;
    d.lineColor = outlineColor;
    d.fillColor = fillColor;
    // GerberObject.plot: polígonos y líneas (los puntos no se dibujan); con "Sólido", rellenos (con "Multicolor",
    // cada figura con un relleno al azar); sin "Sólido", solo los contornos, negros o al azar. Con "Seguir"
    // (follow_cb), la geometría de seguimiento.
    const ShapeList& geo = plotFollow_ ? gerber_->followGeometry() : gerber_->solidGeometry();
    if (plotSolid() && !plotMulticolored()) {
        for (const Shape& g : geo) addShape(g, d);
    } else if (!plotSolid() && !plotMulticolored()) {
        d.lineColor = Qt::black;
        for (const Shape& g : geo) addShape(g, d, false);
    } else {
        for (const Shape& g : geo)
            for (const Shape& part : g.parts()) {
                PlotGroup grp;
                const QColor c = randomFgColor();
                grp.lineColor = plotSolid() ? outlineColor : c;
                grp.fillColor = c;
                addShape(part, grp, d.bounds, plotSolid());
                d.groups.push_back(std::move(grp));
            }
    }
    // plot_aperture: las aperturas marcadas en la tabla, encima con el color de la selección ('AF' de alfa).
    if (!marked_.empty()) {
        PlotGroup m;
        m.lineColor = m.fillColor = colorFromFlatCam(defStr("global_sel_draw_color").left(7) + "AF");
        QRectF ignored;
        for (const std::string& ap : marked_) {
            const auto it = gerber_->apertures().find(ap);
            if (it == gerber_->apertures().end()) continue;
            for (const ApertureGeometry& el : it->second.geometry)
                if (el.solid) addShape(*el.solid, m, ignored, true);
        }
        d.groups.push_back(std::move(m));
    }
    return d;
}

QRectF GerberObject::bounds() const {
    const BoundingBox b = gerber_->bounds();
    return QRectF(b.xmin, b.ymin, b.xmax - b.xmin, b.ymax - b.ymin);
}

QWidget* GerberObject::propertiesUi() {
    if (!ui_) ui_ = std::make_unique<GerberObjectUI>();
    static_cast<GerberObjectUI*>(ui_.get())->build(*this);
    return ui_.get();
}

ExcellonObject::ExcellonObject(QString name, std::unique_ptr<Excellon> excellon)
    : FlatCAMObj(ObjectKind::Excellon, std::move(name)), excellon_(std::move(excellon)) {
    outlineColor = colorFromFlatCam(defStr("excellon_plot_line"));
    fillColor = colorFromFlatCam(defStr("excellon_plot_fill"));
    setPlotSolid(defBool("excellon_solid"));
    setPlotMulticolored(defBool("excellon_multicolored"));
}

PlotLayerData ExcellonObject::plotData() const {
    PlotLayerData d;
    d.lineColor = outlineColor;
    d.fillColor = fillColor;
    // ExcellonObject.plot: la geometría sólida de cada herramienta (círculos de los agujeros y ranuras), salvo las que
    // tienen la casilla de su fila apagada; con "Multicolor" cada herramienta con un color al azar; sin "Sólido", los
    // contornos exteriores en rojo y los interiores en naranja.
    for (const auto& [id, tool] : excellon_->drillTools()) {
        if (toolHidden(id)) continue;
        if (!plotSolid()) {
            PlotGroup ext, ints;
            ext.lineColor = Qt::red;
            ints.lineColor = QColor("orange");
            for (const Shape& g : tool.solidGeometry)
                for (const Shape& part : g.parts()) {
                    if (part.isEmpty()) continue;
                    addShape(part.exterior(), ext, d.bounds, false);
                    for (const Shape& in : part.interiors()) addShape(in, ints, d.bounds, false);
                }
            d.groups.push_back(std::move(ext));
            d.groups.push_back(std::move(ints));
        } else if (plotMulticolored()) {
            PlotGroup grp;
            grp.lineColor = grp.fillColor = randomFgColor();
            for (const Shape& g : tool.solidGeometry) addShape(g, grp, d.bounds, true);
            d.groups.push_back(std::move(grp));
        } else {
            for (const Shape& g : tool.solidGeometry) addShape(g, d);
        }
    }
    return d;
}

QRectF ExcellonObject::bounds() const {
    const BoundingBox b = excellon_->bounds();
    return QRectF(b.xmin, b.ymin, b.xmax - b.xmin, b.ymax - b.ymin);
}

}  // namespace flatcam::gui

namespace flatcam::gui {

QWidget* ExcellonObject::propertiesUi() {
    if (!ui_) ui_ = std::make_unique<ExcellonObjectUI>();
    static_cast<ExcellonObjectUI*>(ui_.get())->build(*this);
    return ui_.get();
}

}  // namespace flatcam::gui

namespace flatcam::gui {

void FlatCAMObj::scaleProjectOptions(std::initializer_list<const char*> keys, double f) {
    if (f == 1.0 || !projectData["options"].isObject()) return;
    JsonValue o = projectData["options"];
    for (const char* k : keys) {
        const JsonValue& v = o[k];
        if (v.isNumber()) {
            o.set(k, JsonValue::real(v.toDouble() * f));
        } else if (v.isString()) {
            QStringList parts = QString::fromStdString(v.text()).split(',');
            bool all = !parts.isEmpty();
            for (QString& p : parts) {
                bool ok = false;
                const double d = p.trimmed().toDouble(&ok);
                if (!ok) {
                    all = false;
                    break;
                }
                p = QString::number(d * f, 'g', 12);
            }
            if (all) o.set(k, JsonValue::string(parts.join(", ").toStdString()));
        }
    }
    projectData.set("options", o);
}

double GerberObject::convertUnits(Units units) {
    const double f = gerber_->convertUnits(units);
    if (ui_ && f != 1.0) static_cast<GerberObjectUI*>(ui_.get())->scaleUnits(f);
    else scaleProjectOptions({"bboxmargin", "noncoppermargin"}, f);
    return f;
}

double ExcellonObject::convertUnits(Units units) {
    const double f = excellon_->convertUnits(units);
    if (ui_ && f != 1.0) static_cast<ExcellonObjectUI*>(ui_.get())->scaleUnits(f);
    else scaleProjectOptions({"tooldia", "slot_tooldia"}, f);
    return f;
}

std::optional<Units> GerberObject::objectUnits() const { return gerber_->units(); }

void GerberObject::setObjectUnits(Units units) { gerber_->setUnits(units); }

std::optional<Units> ExcellonObject::objectUnits() const { return excellon_->units(); }

void ExcellonObject::setObjectUnits(Units units) { excellon_->setUnits(units); }

}  // namespace flatcam::gui
