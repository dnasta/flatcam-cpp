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

/// Una región (con sus agujeros) en polaridad oscura y los agujeros en clara.
void writeRegion(GerberWriter& w, const Shape& poly) {
    w.out += "G36*\n";
    w.path(poly.exterior().coordinates(), false);
    w.out += "D02*\nG37*\n";
    const ShapeList holes = poly.interiors();
    if (holes.empty()) return;
    w.out += "%LPC*%\n";
    for (const Shape& r : holes) {
        w.out += "G36*\n";
        w.path(r.coordinates(), true);
        w.out += "D02*\nG37*\n";
    }
    w.out += "%LPD*%\n";
}

/**
 * Corregido (sección 14): la apertura "0" y las macros como regiones, en un orden en que los agujeros (polaridad clara)
 * no borran lo que se dibujó antes adentro de ellos. El original escribe las regiones en el orden de la lista: una isla
 * dibujada antes que la región que la rodea desaparecía al escribir el agujero de esa región.
 */
/// Lo borrado de la apertura "0" o de una macro que se escribe junto con las aperturas comunes, en su orden.
struct DeferredClear {
    long long seq;  ///< ApertureGeometry::seq (-1: agregado después de leer el archivo, como la máscara del QR).
    std::optional<Shape> solid;  ///< Cobre de la "0" o de una macro dibujado después de un borrado diferido.
    std::optional<Shape> clear;  ///< Lo borrado.
};

/**
 * Si lo borrado de un elemento de la apertura "0" tiene que ir después del cobre de las aperturas comunes: cuando
 * toca cobre de una apertura que el archivo dibujó antes (o es un agregado posterior, seq -1). Si no, al escribir las
 * regiones primero, ese cobre volvía a tapar lo borrado (la máscara del código QR, una región LPC después de pistas).
 */
bool clearMustFollowApertures(const Gerber& g, const std::vector<std::string>& order, long long seq, const Shape& clear) {
    const BoundingBox cb = clear.bounds().value_or(BoundingBox{});
    std::optional<PreparedShape> prep;
    for (const std::string& id : order) {
        const Aperture& ap = g.apertures().at(id);
        if (id == "0" || ap.type == "AM") continue;
        for (const ApertureGeometry& el : ap.geometry) {
            if (!el.solid || el.solid->isEmpty() || el.seq < 0 || (seq >= 0 && el.seq > seq)) continue;
            const BoundingBox b = el.solid->bounds().value_or(BoundingBox{});
            if (b.xmin > cb.xmax || cb.xmin > b.xmax || b.ymin > cb.ymax || cb.ymin > b.ymax) continue;
            if (!prep) prep.emplace(clear);
            if (prep->intersects(*el.solid) && clear.intersection(*el.solid).area() > 1e-12) return true;
        }
    }
    return false;
}

void writeRegionsFixed(const Gerber& g, const std::vector<std::string>& order, GerberWriter& w,
                       std::vector<DeferredClear>& deferred) {
    struct Item {
        std::optional<Shape> region;  // polígono (región)
        std::optional<Shape> other;   // línea o punto de la apertura "0"
        std::optional<Shape> clear;
        BoundingBox box;
    };
    std::vector<Item> items;
    auto addSolid = [&](const Shape& geo, const std::optional<Shape>& clear) {
        bool first = true;
        for (const Shape& part : geo.parts()) {
            if (part.isEmpty()) continue;
            Item it;
            if (part.type() == ShapeType::Polygon) it.region = part;
            else it.other = part;
            it.box = part.bounds().value_or(BoundingBox{});
            if (first) it.clear = clear;
            first = false;
            items.push_back(std::move(it));
        }
        if (first && clear) items.push_back(Item{std::nullopt, std::nullopt, clear, {}});
    };
    // Primero, qué borrados tienen que ir con las aperturas comunes. Lo que la "0" o una macro dibuja después de
    // uno de ellos también va en ese flujo (si no, el borrado lo taparía): los del archivo con seq mayor y los
    // agregados después (seq -1) que siguen en la lista.
    long long fileThreshold = -1;      // el menor seq del archivo con un borrado diferido (-1: ninguno)
    std::size_t addedFrom = SIZE_MAX;  // desde qué elemento (en este recorrido) se difieren los agregados después
    std::set<const ApertureGeometry*> deferClear;
    {
        std::size_t pos = 0;
        for (const std::string& id : order) {
            const Aperture& ap = g.apertures().at(id);
            if (id != "0" && ap.type != "AM") continue;
            for (const ApertureGeometry& el : ap.geometry) {
                if (el.clear && !el.clear->isEmpty() && clearMustFollowApertures(g, order, el.seq, *el.clear)) {
                    deferClear.insert(&el);
                    if (el.seq >= 0) fileThreshold = fileThreshold < 0 ? el.seq : std::min(fileThreshold, el.seq);
                    else addedFrom = std::min(addedFrom, pos);
                }
                ++pos;
            }
        }
    }
    std::size_t pos = 0;
    for (const std::string& id : order) {
        const Aperture& ap = g.apertures().at(id);
        if (id != "0" && ap.type != "AM") continue;
        for (const ApertureGeometry& el : ap.geometry) {
            const std::size_t here = pos++;
            std::optional<Shape> clear = el.clear && !el.clear->isEmpty() ? el.clear : std::nullopt;
            std::optional<Shape> solid = el.solid && !el.solid->isEmpty() ? el.solid : std::nullopt;
            const bool later = (el.seq >= 0 && fileThreshold >= 0 && el.seq > fileThreshold) ||
                               (el.seq < 0 && (fileThreshold >= 0 || here > addedFrom));
            if (deferClear.count(&el) || (later && (solid || clear))) {
                if (later) {
                    deferred.push_back({el.seq, solid, clear});
                    continue;
                }
                deferred.push_back({el.seq, std::nullopt, clear});
                clear.reset();
            }
            if (solid) addSolid(*solid, clear);
            else if (clear) items.push_back(Item{std::nullopt, std::nullopt, clear, {}});
        }
    }
    // i va antes que j si un agujero de i toca a j (orden topológico estable; con ciclos, el orden de la lista).
    const std::size_t n = items.size();
    std::vector<std::vector<std::size_t>> after(n);
    std::vector<int> indeg(n, 0);
    auto overlaps = [](const BoundingBox& a, const BoundingBox& b) {
        return a.xmin <= b.xmax && b.xmin <= a.xmax && a.ymin <= b.ymax && b.ymin <= a.ymax;
    };
    for (std::size_t i = 0; i < n; ++i) {
        if (!items[i].region) continue;
        for (const Shape& hole : items[i].region->interiors()) {
            const Shape hp = Shape::polygon(hole.coordinates());
            const BoundingBox hb = hp.bounds().value_or(BoundingBox{});
            const PreparedShape prep(hp);
            for (std::size_t j = 0; j < n; ++j) {
                if (j == i) continue;
                const Shape* s = items[j].region ? &*items[j].region : items[j].other ? &*items[j].other : nullptr;
                if (!s || !overlaps(hb, items[j].box) || !prep.intersects(*s)) continue;
                // Una región que solo toca el borde del agujero no se borra (y no arma un ciclo con su vecina).
                if (items[j].region && hp.intersection(*s).area() <= 1e-12) continue;
                if (std::find(after[i].begin(), after[i].end(), j) == after[i].end()) {
                    after[i].push_back(j);
                    ++indeg[j];
                }
            }
        }
    }
    std::vector<std::size_t> sorted;
    sorted.reserve(n);
    std::set<std::size_t> ready;
    for (std::size_t i = 0; i < n; ++i)
        if (indeg[i] == 0) ready.insert(i);
    while (!ready.empty()) {
        const std::size_t i = *ready.begin();
        ready.erase(ready.begin());
        sorted.push_back(i);
        for (std::size_t j : after[i])
            if (--indeg[j] == 0) ready.insert(j);
    }
    if (sorted.size() != n) {  // ciclo: lo que queda, en el orden de la lista
        std::vector<bool> done(n, false);
        for (std::size_t i : sorted) done[i] = true;
        for (std::size_t i = 0; i < n; ++i)
            if (!done[i]) sorted.push_back(i);
    }
    for (std::size_t i : sorted) {
        const Item& it = items[i];
        if (it.region) writeRegion(w, *it.region);
        else if (it.other && it.other->type() == ShapeType::Point) w.point(*it.other);
        else if (it.other) w.path(it.other->coordinates(), true);
        if (it.clear) {
            for (const Shape& c : it.clear->parts()) {
                if (c.type() != ShapeType::Polygon || c.isEmpty()) continue;
                w.out += "%LPC*%\nG36*\n";
                w.path(c.exterior().coordinates(), true);
                w.out += "D02*\nG37*\n%LPD*%\n";
            }
        }
    }
}

/**
 * Parte un polígono con agujeros en polígonos sin agujeros (cortándolo con una vertical por cada agujero). En el flujo
 * de las aperturas un agujero escrito en polaridad clara borraría también el cobre dibujado antes dentro de él.
 */
void splitHoles(const Shape& poly, ShapeList& out, int depth = 0) {
    if (poly.isEmpty()) return;
    if (poly.type() != ShapeType::Polygon) {
        for (const Shape& p : poly.parts()) splitHoles(p, out, depth);
        return;
    }
    const ShapeList holes = poly.interiors();
    if (holes.empty() || depth > 64) {
        out.push_back(poly);
        return;
    }
    const BoundingBox b = poly.bounds().value_or(BoundingBox{});
    const BoundingBox hb = Shape::polygon(holes.front().coordinates()).bounds().value_or(BoundingBox{});
    const double x = (hb.xmin + hb.xmax) / 2;
    const double m = 1.0 + (b.xmax - b.xmin) + (b.ymax - b.ymin);
    for (const Shape& half : {Shape::box(b.xmin - m, b.ymin - m, x, b.ymax + m), Shape::box(x, b.ymin - m, b.xmax + m, b.ymax + m)})
        for (const Shape& p : poly.intersection(half).parts())
            if (p.type() == ShapeType::Polygon && p.area() > 0) splitHoles(p, out, depth + 1);
}

/// Escribe @p shape como regiones sin agujeros (ver splitHoles), en la polaridad que esté.
void writeRegionsNoHoles(GerberWriter& w, const Shape& shape) {
    ShapeList pieces;
    splitHoles(shape, pieces);
    for (const Shape& p : pieces) {
        w.out += "G36*\n";
        w.path(p.exterior().coordinates(), false);
        w.out += "D02*\nG37*\n";
    }
}

/**
 * La figura que da trazar o destellar @p follow con @p ap (C, R y O; nada si no se sabe armarla). Sirve para ver si el
 * elemento se puede escribir como trazo o destello: Restar, el editor (engrosar, escalar, la goma), Compensación de
 * grabado o los fiduciales de tablero dejan elementos cuya figura ya no es la de su apertura.
 */
std::optional<Shape> apertureShape(const Aperture& ap, const Shape& follow) {
    if (follow.isEmpty()) return std::nullopt;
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
        return std::nullopt;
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
    if (!expected) return !follow.isEmpty();  // P y trazos con otras aperturas: como siempre
    const double a = shape.area();
    return expected->symmetricDifference(shape).area() <= std::max(0.003 * a, 1e-9);
}

/**
 * Las aperturas comunes (no la "0" ni las macros, que ya escribió writeRegionsFixed). Errores del original corregidos:
 * de un elemento borrado (polaridad clara, leído de un archivo) escribía el trazo o el destello en polaridad oscura y
 * después el contorno de lo borrado como un trazo de la apertura en polaridad clara (un agujero de radio r quedaba de
 * radio 2r), y al escribir apertura por apertura lo borrado de una apertura anterior se perdía. Ahora los elementos
 * salen en el orden del archivo (ApertureGeometry::seq) y lo borrado con su trazo o destello en polaridad clara.
 */
void writeAperturesFixed(const Gerber& g, const std::vector<std::string>& order, GerberWriter& w,
                         const std::vector<DeferredClear>& deferred) {
    struct Ref {
        long long seq;
        std::size_t apIndex, elIndex;
        const std::string* id;
        const ApertureGeometry* el;   // nullptr: un elemento diferido de la apertura "0" o de una macro
        const DeferredClear* def{nullptr};
    };
    std::vector<Ref> refs;
    for (std::size_t a = 0; a < order.size(); ++a) {
        const std::string& id = order[a];
        const Aperture& ap = g.apertures().at(id);
        if (id == "0" || ap.type == "AM") continue;
        for (std::size_t e = 0; e < ap.geometry.size(); ++e) refs.push_back({ap.geometry[e].seq, a, e, &id, &ap.geometry[e]});
    }
    // Los del archivo, en su lugar; los agregados después a la "0" (seq -1, la máscara del QR) antes que los
    // agregados después a las aperturas comunes (los módulos del QR van encima de su máscara).
    for (std::size_t k = 0; k < deferred.size(); ++k)
        refs.push_back({deferred[k].seq, 0, k, nullptr, nullptr, &deferred[k]});
    // Los del archivo en su orden; los agregados después (seq -1: perforaciones, fiduciales...) al final, por apertura.
    std::stable_sort(refs.begin(), refs.end(), [](const Ref& x, const Ref& y) {
        const bool fx = x.seq >= 0, fy = y.seq >= 0;
        if (fx != fy) return fx;
        if (fx) return x.seq < y.seq;
        if ((x.def != nullptr) != (y.def != nullptr)) return x.def != nullptr;
        return x.apIndex != y.apIndex ? x.apIndex < y.apIndex : x.elIndex < y.elIndex;
    });
    const std::string* current = nullptr;
    auto stroke = [&](const Shape& s) {
        if (s.type() == ShapeType::Point) w.point(s);
        else if (s.type() == ShapeType::MultiLineString) for (const Shape& part : s.parts()) w.path(part.coordinates(), true);
        else w.path(s.coordinates(), true);
    };
    // Las figuras diferidas seguidas (sin borrado entre ellas) se escriben de afuera hacia adentro: un polígono con
    // agujeros antes que lo que está dentro de ellos (el negativo de un código QR y sus islas), porque los agujeros se
    // escriben en polaridad clara y borrarían lo de adentro escrito antes.
    std::vector<Shape> pendingParts;
    auto flushParts = [&] {
        auto outerArea = [](const Shape& s) {
            return s.type() == ShapeType::Polygon ? Shape::polygon(s.exterior().coordinates()).area() : 0.0;
        };
        std::stable_sort(pendingParts.begin(), pendingParts.end(),
                         [&](const Shape& a, const Shape& b) { return outerArea(a) > outerArea(b); });
        for (const Shape& part : pendingParts) {
            if (part.type() == ShapeType::Polygon) writeRegionsNoHoles(w, part);
            else if (part.type() == ShapeType::Point) w.point(part);
            else w.path(part.coordinates(), true);
        }
        pendingParts.clear();
    };
    for (const Ref& r : refs) {
        if (!r.def || r.def->clear) flushParts();
        if (r.def) {
            if (r.def->solid) {
                for (const Shape& part : r.def->solid->parts())
                    if (!part.isEmpty()) pendingParts.push_back(part);
            }
            if (r.def->clear) flushParts();
            if (r.def->clear) {
                w.out += "%LPC*%\n";
                writeRegionsNoHoles(w, *r.def->clear);
                w.out += "%LPD*%\n";
            }
            continue;
        }
        if (current != r.id && (!current || *current != *r.id)) {
            w.out += "D" + *r.id + "*\n";
            current = r.id;
        }
        const ApertureGeometry& el = *r.el;
        const Aperture& ap = g.apertures().at(*r.id);
        const bool clearOnly = el.clear && !el.clear->isEmpty() && !el.solid;
        const bool hasFollow = el.follow && !el.follow->isEmpty();
        if (!clearOnly && el.solid && !el.solid->isEmpty() && el.solid->area() > 0 &&
            (!hasFollow || !apertureReproduces(ap, *el.follow, *el.solid))) {
            // La figura ya no es la de la apertura (o no tiene trazo): como región, tal cual.
            writeRegionsNoHoles(w, *el.solid);
            if (el.clear && !el.clear->isEmpty() && el.clear->type() == ShapeType::Point) {
                w.out += "%LPC*%\n";
                w.point(*el.clear);
                w.out += "%LPD*%\n";
            }
            continue;
        }
        if (clearOnly && el.clear->area() > 0 && (!hasFollow || !apertureReproduces(ap, *el.follow, *el.clear))) {
            w.out += "%LPC*%\n";
            writeRegionsNoHoles(w, *el.clear);
            w.out += "%LPD*%\n";
            continue;
        }
        if (!clearOnly) {
            if (el.follow && !el.follow->isEmpty()) stroke(*el.follow);
            if (el.clear && !el.clear->isEmpty() && el.clear->type() == ShapeType::Point) {
                w.out += "%LPC*%\n";
                w.point(*el.clear);
                w.out += "%LPD*%\n";
            }
            continue;
        }
        w.out += "%LPC*%\n";
        if (el.follow && !el.follow->isEmpty()) {
            stroke(*el.follow);  // el mismo trazo o destello, borrando
        } else if (el.clear->type() == ShapeType::Point) {
            w.point(*el.clear);  // las perforaciones de Perforar Gerber
        } else {
            for (const Shape& c : el.clear->parts()) {  // sin trazo: la figura como región
                if (c.type() != ShapeType::Polygon || c.isEmpty()) continue;
                w.out += "G36*\n";
                w.path(c.exterior().coordinates(), true);
                w.out += "D02*\nG37*\n";
            }
        }
        w.out += "%LPD*%\n";
    }
    flushParts();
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
    std::vector<DeferredClear> deferredClears;
    if (!reproduceOriginalBugs()) {
        writeRegionsFixed(g, order, w, deferredClears);
    } else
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
    if (!reproduceOriginalBugs()) {
        writeAperturesFixed(g, order, w, deferredClears);
        return head + w.out + "M02*\n";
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
