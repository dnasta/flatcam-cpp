#include "core/GeometryError.h"
#include "core/OriginalBugs.h"
#include "io/FileExport.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

#include "cam/PyNumber.h"
#include "parsers/Excellon.h"
#include "parsers/Gerber.h"

namespace flatcam {

namespace {

/// `"{:.{dec}f}".format(v)`.
std::string fixed(double v, int dec) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.*f", dec, v);
    return buf;
}

/// `lz_format` / ceros "L": el número con sus decimales, sin el punto.
std::string lz(double v, int fract) {
    std::string s = fixed(v, fract);
    s.erase(s.find('.'), 1);
    return s;
}

/// Los dígitos de la parte entera de |v| escrito con @p fract decimales.
int integerDigits(double v, int fract) {
    const std::string t = fixed(std::fabs(v), fract);
    return static_cast<int>(t.find('.'));
}

/// `tz_format` / "LZ" del Excellon: la parte entera completada con ceros a la izquierda hasta `whole`, sin el punto.
std::string tz(double v, int whole, int fract) {
    std::string s = fixed(v, fract);
    // Corregido (sección 14): el original cuenta el signo como un dígito y completa con ceros delante del signo
    // ("0-1..."): el signo va primero y se completan solo los dígitos.
    std::string sign;
    if (!reproduceOriginalBugs() && !s.empty() && s[0] == '-') {
        sign = "-";
        s.erase(0, 1);
    }
    const auto dot = s.find('.');
    std::string w = s.substr(0, dot);
    if (static_cast<int>(w.size()) < whole) w = std::string(whole - w.size(), '0') + w;
    return sign + w + s.substr(dot + 1);
}

struct GerberWriter {
    const GerberExportFormat& f;
    double factor;
    std::string out;

    std::string xy(const Point2D& p) const {
        return f.zeros == "T" ? "X" + tz(p.x * factor, f.whole, f.fract) + "Y" + tz(p.y * factor, f.whole, f.fract)
                              : "X" + lz(p.x * factor, f.fract) + "Y" + lz(p.y * factor, f.fract);
    }
    /// Recorre los puntos: el primero con D02 y los demás con D01; con @p skipDup se saltean los repetidos.
    void path(const std::vector<Point2D>& c, bool skipDup) {
        if (c.empty()) return;
        out += xy(c[0]) + "D02*\n";
        Point2D prev = c[0];
        for (std::size_t i = 1; i < c.size(); ++i) {
            if (!skipDup || !(c[i] == prev)) out += xy(c[i]) + "D01*\n";
            prev = c[i];
        }
    }
    void point(const Shape& s) { out += xy(s.coordinates().front()) + "D03*\n"; }
};

bool isLine(const Shape& s) {
    return s.type() == ShapeType::LineString || s.type() == ShapeType::LinearRing || s.type() == ShapeType::MultiLineString;
}

/**
 * Parte un polígono con agujeros en polígonos sin agujeros. En polaridad clara, un agujero borraría también el cobre
 * dibujado antes dentro de él. Cada corte es una vertical por el centro del agujero del medio (en X): ese agujero
 * desaparece y los demás se reparten entre las dos mitades, así que no hay límite de agujeros y el trabajo es
 * O(n log n) cortes.
 */
void splitHoles(const Shape& shape, ShapeList& out) {
    std::vector<Shape> work{shape};
    while (!work.empty()) {
        const Shape poly = work.back();
        work.pop_back();
        if (poly.isEmpty()) continue;
        if (poly.type() != ShapeType::Polygon) {
            for (const Shape& p : poly.parts())
                if (p.type() == ShapeType::Polygon && p.area() > 0) work.push_back(p);
            continue;
        }
        const ShapeList holes = poly.interiors();
        if (holes.empty()) {
            out.push_back(poly);
            continue;
        }
        std::vector<double> xs;
        for (const Shape& h : holes) {
            const BoundingBox hb = Shape::polygon(h.coordinates()).bounds().value_or(BoundingBox{});
            xs.push_back((hb.xmin + hb.xmax) / 2);
        }
        std::nth_element(xs.begin(), xs.begin() + xs.size() / 2, xs.end());
        const double x = xs[xs.size() / 2];
        const BoundingBox b = poly.bounds().value_or(BoundingBox{});
        const double m = 1.0 + (b.xmax - b.xmin) + (b.ymax - b.ymin);
        for (const Shape& half :
             {Shape::box(b.xmin - m, b.ymin - m, x, b.ymax + m), Shape::box(x, b.ymin - m, b.xmax + m, b.ymax + m)})
            for (const Shape& p : poly.intersection(half).parts())
                if (p.type() == ShapeType::Polygon && p.area() > 0) work.push_back(p);
    }
}

/**
 * Escribe @p shape como regiones sin agujeros (ver splitHoles), en la polaridad que esté. Cada pieza se escribe con los
 * decimales del archivo; si así redondeada no es un polígono válido (dos módulos de un código QR que se tocan en una
 * esquina dejan el contorno tocándose a sí mismo) se escribe en triángulos. Las astillas que redondeadas quedan sin área
 * no se escriben: el lector las rechaza ("un anillo requiere al menos 4 coordenadas").
 */
void writeRegionsNoHoles(GerberWriter& w, const Shape& shape) {
    ShapeList pieces;
    splitHoles(shape, pieces);
    const double q = std::pow(10.0, w.f.fract);
    const double unit = w.factor * q;  // de mm (o pulgadas) a unidades enteras del archivo
    // Los puntos redondeados como los escribe el archivo (sin repetidos seguidos ni el cierre); vacío si no tiene área.
    auto rounded = [&](const std::vector<Point2D>& c) {
        std::vector<Point2D> r;
        for (const Point2D& pt : c) {
            const Point2D k{std::llround(pt.x * unit) / unit, std::llround(pt.y * unit) / unit};
            if (r.empty() || !(r.back() == k)) r.push_back(k);
        }
        if (r.size() > 1 && r.front() == r.back()) r.pop_back();
        if (r.size() < 3) return std::vector<Point2D>{};
        long double area2 = 0;
        for (std::size_t i = 0; i < r.size(); ++i) {
            const Point2D& a = r[i];
            const Point2D& bb = r[(i + 1) % r.size()];
            area2 += static_cast<long double>(a.x) * bb.y - static_cast<long double>(bb.x) * a.y;
        }
        if (std::fabs(static_cast<double>(area2)) * unit * unit < 0.5) return std::vector<Point2D>{};
        return r;
    };
    auto emit = [&](const std::vector<Point2D>& r) {
        w.out += "G36*\n";
        std::vector<Point2D> closed = r;
        closed.push_back(r.front());
        w.path(closed, true);
        w.out += "D02*\nG37*\n";
    };
    for (const Shape& p : pieces) {
        std::vector<Point2D> r = rounded(p.exterior().coordinates());
        if (r.empty()) continue;
        std::vector<Point2D> ring = r;
        ring.push_back(r.front());
        if (ring.size() >= 4 && Shape::polygon(ring).isValid()) {
            emit(r);
            continue;
        }
        std::vector<Point2D> tri;
        try {
            tri = p.triangulate();
        } catch (const GeometryError&) {
            emit(r);  // no se pudo triangular: el contorno tal cual
            continue;
        }
        for (std::size_t i = 0; i + 2 < tri.size(); i += 3) {
            const std::vector<Point2D> t = rounded({tri[i], tri[i + 1], tri[i + 2], tri[i]});
            if (!t.empty()) emit(t);
        }
    }
}

/**
 * La figura que da trazar o destellar @p follow con @p ap (C, R y O; nada si no se sabe armarla). Sirve para ver si el
 * elemento se puede escribir como trazo o destello: Restar, el editor (engrosar, escalar, la goma), Compensación de
 * grabado o los fiduciales de tablero dejan elementos cuya figura ya no es la de su apertura.
 */
std::optional<Shape> apertureShape(const Aperture& ap, const Shape& follow) {
    if (follow.isEmpty()) return std::nullopt;
    if (ap.hole && *ap.hole > 0) return std::nullopt;  // con agujero: como región (la declaración no lo lleva)
    if (follow.type() == ShapeType::Point) {
        const Point2D c = follow.coordinates().front();
        if (ap.type == "C" && ap.size && *ap.size > 0) return follow.buffer(*ap.size / 2.0, 16);
        if (ap.type == "R" && ap.width > 0 && ap.height > 0)
            return Shape::box(c.x - ap.width / 2, c.y - ap.height / 2, c.x + ap.width / 2, c.y + ap.height / 2);
        if (ap.type == "O" && ap.width > 0 && ap.height > 0) {
            const double r = std::min(ap.width, ap.height) / 2, d = std::abs(ap.width - ap.height) / 2;
            if (d == 0) return follow.buffer(r, 16);
            return ap.width > ap.height ? Shape::lineString({{c.x - d, c.y}, {c.x + d, c.y}}).buffer(r, 16)
                                        : Shape::lineString({{c.x, c.y - d}, {c.x, c.y + d}}).buffer(r, 16);
        }
        if (ap.type == "P" && ap.diam > 0 && ap.nVertices >= 3) return Gerber::createFlashGeometry(c, ap, 64);
        return std::nullopt;
    }
    if (ap.type == "R" && ap.width > 0 && ap.height > 0 &&
        (follow.type() == ShapeType::LineString || follow.type() == ShapeType::LinearRing)) {
        // Un trazo con una apertura rectangular: el rectángulo arrastrado por cada tramo.
        const std::vector<Point2D> pts = follow.coordinates();
        const double hw = ap.width / 2, hh = ap.height / 2;
        auto rect = [&](const Point2D& p) { return Shape::box(p.x - hw, p.y - hh, p.x + hw, p.y + hh); };
        ShapeList parts;
        for (std::size_t i = 0; i + 1 < pts.size(); ++i)
            parts.push_back(Shape::unaryUnion({rect(pts[i]), rect(pts[i + 1])}).convexHull());
        if (parts.empty() && !pts.empty()) parts.push_back(rect(pts.front()));
        return Shape::unaryUnion(parts);
    }
    if (ap.type == "C" && ap.size && *ap.size > 0 &&
        (follow.type() == ShapeType::LineString || follow.type() == ShapeType::MultiLineString ||
         follow.type() == ShapeType::LinearRing))
        return follow.buffer(*ap.size / 2.0, 16);
    return std::nullopt;
}

/// @p shape es (a menos del 0,3 % del área) lo que da trazar o destellar @p follow con @p ap.
bool apertureReproduces(const Aperture& ap, const Shape& follow, const Shape& shape) {
    const std::optional<Shape> expected = apertureShape(ap, follow);
    if (!expected) return false;  // no se sabe armar su figura: como región, que siempre es exacta
    const double a = shape.area();
    return expected->symmetricDifference(shape).area() <= std::max(0.003 * a, 1e-9);
}

/**
 * Corregido (sección 14): todos los elementos (también los de la apertura "0" y los de las macros) en un solo flujo, en
 * el orden del archivo (ApertureGeometry::seq; lo agregado después de leer, al final). El original escribe primero la
 * "0" con los agujeros de cada región en polaridad clara y después las demás aperturas una por una, con el trazo o el
 * destello en polaridad oscura aunque fuera un borrado: los agujeros se agrandaban, lo borrado de una apertura anterior
 * se perdía y los agujeros de una región borraban lo dibujado antes adentro. Ahora cada elemento sale con su trazo o
 * destello si su figura sigue siendo la de su apertura y, si no (las regiones, las macros, lo que cambiaron Restar, el
 * editor o la Compensación de grabado), como regiones sin agujeros (splitHoles); lo borrado, igual en polaridad clara.
 */
void writeGerberFixed(const Gerber& g, const std::vector<std::string>& order, GerberWriter& w) {
    struct Ref {
        long long seq;
        std::size_t apIndex, elIndex;
        const std::string* id;
        const ApertureGeometry* el;
    };
    std::vector<Ref> refs;
    for (std::size_t a = 0; a < order.size(); ++a) {
        const Aperture& ap = g.apertures().at(order[a]);
        for (std::size_t e = 0; e < ap.geometry.size(); ++e)
            refs.push_back({ap.geometry[e].seq, a, e, &order[a], &ap.geometry[e]});
    }
    std::stable_sort(refs.begin(), refs.end(), [](const Ref& x, const Ref& y) {
        const bool fx = x.seq >= 0, fy = y.seq >= 0;
        if (fx != fy) return fx;
        if (fx) return x.seq < y.seq;
        return x.apIndex != y.apIndex ? x.apIndex < y.apIndex : x.elIndex < y.elIndex;
    });
    const std::string* current = nullptr;
    auto select = [&](const std::string* id) {
        if (current && *current == *id) return;
        w.out += "D" + *id + "*\n";
        current = id;
    };
    auto stroke = [&](const Shape& s) {
        if (s.type() == ShapeType::Point) w.point(s);
        else if (s.type() == ShapeType::MultiLineString) for (const Shape& part : s.parts()) w.path(part.coordinates(), true);
        else w.path(s.coordinates(), true);
    };
    // Un polígono inválido (un contorno en espiga o en moño de una región) se escribe como lo que vale su buffer(0),
    // lo mismo que usa la geometría sólida del objeto; con área 0 (con signo) se trazaba con la apertura elegida y su
    // triangulación hacía fallar la exportación.
    auto valid = [](const ApertureGeometry& src) {
        ApertureGeometry e = src;
        auto fix = [](std::optional<Shape>& s) {
            if (!s || s->isEmpty()) return;
            const ShapeType t = s->type();
            if ((t == ShapeType::Polygon || t == ShapeType::MultiPolygon || t == ShapeType::GeometryCollection) &&
                !s->isValid())
                s = s->buffer(0);
        };
        fix(e.solid);
        fix(e.clear);
        return e;
    };
    for (const Ref& r : refs) {
        const ApertureGeometry el = valid(*r.el);
        const Aperture& ap = g.apertures().at(*r.id);
        // La "0" y las macros no tienen una apertura que se pueda destellar (las macros no se declaran).
        const bool special = *r.id == "0" || ap.type == "AM" || ap.type == "REG";
        const bool hasFollow = el.follow && !el.follow->isEmpty();
        const bool hasSolid = el.solid && !el.solid->isEmpty();
        const bool hasClear = el.clear && !el.clear->isEmpty();
        if (hasSolid) {
            if (el.solid->area() > 0) {
                if (!special && hasFollow && apertureReproduces(ap, *el.follow, *el.solid)) {
                    select(r.id);
                    stroke(*el.follow);
                } else {
                    writeRegionsNoHoles(w, *el.solid);
                }
            } else if (!special && hasFollow) {
                select(r.id);
                stroke(*el.follow);
            } else if (el.solid->type() == ShapeType::Point) {
                w.point(*el.solid);  // un punto suelto de la "0", con la apertura elegida (como el original)
            } else if (el.solid->type() != ShapeType::MultiLineString) {
                w.path(el.solid->coordinates(), true);
            }
        } else if (!el.solid && !el.clear && !special && hasFollow) {
            // Solo el trazo. Un elemento con la figura vacía (borrado con la goma del editor) no se escribe.
            select(r.id);
            stroke(*el.follow);
        }
        if (!hasClear) continue;  // un borrado que quedó vacío (achicado) no se escribe
        if (el.clear->type() == ShapeType::Point) {
            if (!special) select(r.id);
            w.out += "%LPC*%\n";
            w.point(*el.clear);  // las perforaciones de Perforar Gerber
            w.out += "%LPD*%\n";
        } else if (el.clear->area() > 0) {
            w.out += "%LPC*%\n";
            if (!hasSolid && !special && hasFollow && apertureReproduces(ap, *el.follow, *el.clear)) {
                select(r.id);
                stroke(*el.follow);  // el mismo trazo o destello, borrando
            } else {
                writeRegionsNoHoles(w, *el.clear);
            }
            w.out += "%LPD*%\n";
        }
    }
}

}  // namespace

std::string exportGerber(const Gerber& g, const GerberExportFormat& fmtIn, const ExportHeader& h) {
    if (g.apertures().empty()) return {};
    // Como el original, según las unidades de la aplicación; de mm a pulgadas usa 0,03937 (corregido: 1 / 25,4).
    const double factor = fmtIn.appUnits == "IN" ? (fmtIn.units == "MM" ? 25.4 : 1)
                                                  : (fmtIn.units == "MM" ? 1 : (reproduceOriginalBugs() ? 0.03937 : 1.0 / 25.4));
    GerberExportFormat fmt = fmtIn;
    if (!reproduceOriginalBugs() && fmt.zeros == "T") {
        // Corregido: con los ceros finales (la parte entera completa) una coordenada con más dígitos enteros que los
        // declarados se escribía igual y al leerla quedaba dividida por 10 (o más). Se agranda el formato.
        const BoundingBox b = const_cast<Gerber&>(g).bounds();
        for (double v : {b.xmin, b.ymin, b.xmax, b.ymax}) fmt.whole = std::max(fmt.whole, integerDigits(v * factor, fmt.fract));
    }
    std::string head = "G04*\n";
    head += "G04 RS-274X GERBER GENERATED BY FLATCAM v" + h.version + " - www.flatcam.org - Version Date: " +
            h.versionDate + "*\n";
    head += "G04 Filename: " + h.name + "*\n";
    head += "G04 Created on : " + h.createdOn + "*\n";
    head += "%FS" + fmt.zeros + "AX" + std::to_string(fmt.whole) + std::to_string(fmt.fract) + "Y" +
            std::to_string(fmt.whole) + std::to_string(fmt.fract) + "*%\n";
    head += "%MO" + fmt.units + "*%\n";
    const std::vector<std::string> order = g.apertureOrder();
    for (const std::string& id : order) {
        const Aperture& ap = g.apertures().at(id);
        if (ap.type == "C") head += "%ADD" + id + "C," + pyFloatRepr(factor * ap.size.value_or(0)) + "*%\n";
        else if (ap.type == "R" || ap.type == "O")
            head += "%ADD" + id + ap.type + "," + pyFloatRepr(factor * ap.width) + "X" + pyFloatRepr(factor * ap.height) +
                    "*%\n";
        else if (ap.type == "P" && !reproduceOriginalBugs())
            // Corregido: el original no declara las aperturas P (ni las AM) y el archivo no se puede volver a abrir.
            head += "%ADD" + id + "P," + pyFloatRepr(factor * ap.diam) + "X" + std::to_string(ap.nVertices) +
                    (ap.rotation ? "X" + pyFloatRepr(*ap.rotation) : std::string()) + "*%\n";
    }
    head += "\n";
    head += fmt.units == "IN" ? "G70*\n" : "G71*\n";
    head += "G90*\nG01*\n%LPD*%\n";

    GerberWriter w{fmt, factor, {}};
    if (!reproduceOriginalBugs()) {
        writeGerberFixed(g, order, w);
        return head + w.out + "M02*\n";
    }
    // La apertura "0": regiones (G36/G37) con sus agujeros en polaridad clara, y líneas o puntos sueltos.
    if (const auto it = g.apertures().find("0"); it != g.apertures().end()) {
        for (const ApertureGeometry& el : it->second.geometry) {
            if (el.solid) {
                const Shape& geo = *el.solid;
                if (!geo.isEmpty() && !isLine(geo) && geo.type() != ShapeType::Point) {
                    w.out += "G36*\n";
                    w.path(geo.exterior().coordinates(), false);
                    w.out += "D02*\nG37*\n";
                    const ShapeList holes = geo.interiors();
                    if (!holes.empty()) {
                        w.out += "%LPC*%\n";
                        for (const Shape& r : holes) {
                            w.out += "G36*\n";
                            w.path(r.coordinates(), true);
                            w.out += "D02*\nG37*\n";
                        }
                        w.out += "%LPD*%\n";
                    }
                } else if (!geo.isEmpty()) {
                    if (geo.type() == ShapeType::Point) w.point(geo);
                    // geo.coords de un MultiLineString falla y el original sigue con el próximo elemento.
                    else if (geo.type() != ShapeType::MultiLineString) w.path(geo.coordinates(), true);
                }
            }
            if (el.clear && !el.clear->isEmpty()) {
                w.out += "%LPC*%\nG36*\n";
                w.path(el.clear->exterior().coordinates(), true);
                w.out += "D02*\nG37*\n%LPD*%\n";
            }
        }
    }
    for (const std::string& id : order) {
        if (id == "0") continue;
        w.out += "D" + id + "*\n";
        for (const ApertureGeometry& el : g.apertures().at(id).geometry) {
            if (el.follow && !el.follow->isEmpty() && el.follow->type() != ShapeType::MultiLineString) {
                if (el.follow->type() == ShapeType::Point) w.point(*el.follow);
                else w.path(el.follow->coordinates(), true);
            }
            if (el.clear) {
                w.out += "%LPC*%\n";
                const Shape& geo = *el.clear;
                if (!geo.isEmpty()) {
                    if (geo.type() == ShapeType::Point) {
                        w.point(geo);
                    } else if (geo.type() == ShapeType::Polygon) {
                        w.path(geo.exterior().coordinates(), true);
                        for (const Shape& r : geo.interiors()) w.path(r.coordinates(), true);
                    } else {
                        w.path(geo.coordinates(), true);
                    }
                    w.out += "%LPD*%\n";
                }
            }
        }
    }
    return head + w.out + "M02*\n";
}

std::string exportExcellon(const Excellon& e, const ExcellonExportFormat& fmtIn, const ExportHeader& h) {
    const double factor = fmtIn.appUnits == "IN" ? (fmtIn.units == "METRIC" ? 25.4 : 1)
                                                  : (fmtIn.units == "METRIC" ? 1 : (reproduceOriginalBugs() ? 0.03937 : 1.0 / 25.4));
    ExcellonExportFormat fmt = fmtIn;
    if (!reproduceOriginalBugs() && fmt.format != "dec" && fmt.zeros == "LZ") {
        // Corregido: un agujero con más dígitos enteros que los declarados (X-120123 con 2:3) se leía como -12,0123.
        // Se agranda el formato (y lo declara la cabecera).
        for (const auto& [id, t] : e.drillTools()) {
            for (const Point2D& d : t.drills)
                fmt.whole = std::max({fmt.whole, integerDigits(d.x * factor, fmt.fract), integerDigits(d.y * factor, fmt.fract)});
            for (const auto& [a, b] : t.slots)
                for (const Point2D& d : {a, b})
                    fmt.whole = std::max({fmt.whole, integerDigits(d.x * factor, fmt.fract), integerDigits(d.y * factor, fmt.fract)});
        }
    }
    bool hasDrills = false, hasSlots = false;
    for (const auto& [id, t] : e.drillTools()) {
        hasDrills = hasDrills || !t.drills.empty();
        hasSlots = hasSlots || !t.slots.empty();
    }
    if (!hasDrills && !hasSlots) return {};
    const bool dec = fmt.format == "dec";
    auto num = [&](double v) {
        if (dec) return fixed(v, fmt.fract);
        return fmt.zeros == "LZ" ? tz(v, fmt.whole, fmt.fract) : lz(v, fmt.fract);
    };
    auto toolName = [](int id) { return (id < 10 ? "T0" : "T") + std::to_string(id) + "\n"; };
    std::string code;
    if (hasDrills) {
        for (const auto& [id, t] : e.drillTools()) {
            code += toolName(id);
            for (const Point2D& d : t.drills) code += "X" + num(d.x * factor) + "Y" + num(d.y * factor) + "\n";
        }
    }
    if (hasSlots && !reproduceOriginalBugs()) {
        // Corregido: el original falla con slot.x sobre la tupla (inicio, fin) y, aun sin eso, escribe el inicio como
        // fin y formatea mal los ceros. Cada ranura con el mismo formato que los agujeros: "routing" (G00 + M15, G01 +
        // M16) o "drilling" (G85).
        for (const auto& [id, t] : e.drillTools()) {
            code += "G05\n" + toolName(id);
            for (const auto& [a, b] : t.slots) {
                const std::string sx = num(a.x * factor), sy = num(a.y * factor);
                const std::string ex = num(b.x * factor), ey = num(b.y * factor);
                if (fmt.slotType == "drilling")
                    code += "X" + sx + "Y" + sy + "G85X" + ex + "Y" + ey + "\nG05\n";
                else
                    code += "G00X" + sx + "Y" + sy + "\nM15\nG01X" + ex + "Y" + ey + "\nM16\n";
            }
        }
    } else if (hasSlots) {
        // slot.x sobre una tupla: falla con la primera ranura y corta el resto.
        for (const auto& [id, t] : e.drillTools()) {
            code += "G05\n" + toolName(id);
            if (!t.slots.empty()) break;
        }
    }
    std::string head = "M48\n";
    head += ";EXCELLON GENERATED BY FLATCAM v" + h.version + " - www.flatcam.org - Version Date: " + h.versionDate + "\n";
    head += ";Filename: " + h.name + "\n";
    head += ";Created on : " + h.createdOn + "\n";
    if (dec) {
        head += fmt.units + "\n";
    } else {
        head += fmt.units + "," + fmt.zeros + "\n";
        head += ";FILE_FORMAT=" + std::to_string(fmt.whole) + ":" + std::to_string(fmt.fract) + "\n";
    }
    // Corregido (sección 14): en METRIC el original escribe los diámetros con 2 decimales (0,762 pasa a 0,76).
    const int diaDecimals = fmt.units == "METRIC" && reproduceOriginalBugs() ? 2 : 4;
    for (const auto& [id, t] : e.drillTools())
        head += "T" + std::to_string(id) + "F00S00C" + fixed(t.tooldia * factor, diaDecimals) + "\n";
    head += "%\n";
    return head + code + "M30\n";
}

}  // namespace flatcam
