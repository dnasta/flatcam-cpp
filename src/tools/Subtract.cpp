#include "core/OriginalBugs.h"
#include "tools/Subtract.h"

#include <optional>

namespace flatcam {

namespace {

/// Las restas de una figura con cada figura del sustraendo que la toca; vacío si ninguna cambió nada.
std::optional<Shape> subtractEach(const Shape& target, const ShapeList& subs) {
    if (!reproduceOriginalBugs()) {
        // Corregido: se resta la unión de las figuras que la tocan (el original resta cada una por separado y une las
        // restas, así que lo que tapa una no se resta si otra no lo tapa) y una figura cubierta entera desaparece.
        ShapeList touching;
        for (const Shape& s : subs)
            if (target.intersects(s)) touching.push_back(s);
        if (touching.empty()) return std::nullopt;
        return target.difference(Shape::unaryUnion(touching));
    }
    ShapeList diff;
    for (const Shape& s : subs) {
        if (!target.intersects(s)) continue;
        const Shape d = target.difference(s);
        if (!d.isEmpty()) diff.push_back(d);
    }
    if (diff.empty()) return std::nullopt;
    return Shape::unaryUnion(diff);
}

}  // namespace

SubtractGerberResult subtractGerber(const Gerber& target, const Gerber& sub) {
    ShapeList subSolid, subClear;
    for (const std::string& id : sub.apertureOrder())
        for (const ApertureGeometry& el : sub.apertures().at(id).geometry) {
            if (el.solid) subSolid.push_back(*el.solid);
            if (el.clear) subClear.push_back(*el.clear);
        }
    SubtractGerberResult r;
    std::vector<std::string> order = target.apertureOrder();
    for (const std::string& id : order) {
        Aperture ap = target.apertures().at(id);
        ap.geometry.clear();
        r.apertures[id] = ap;
    }
    if (!r.apertures.count("0")) {
        Aperture reg;
        reg.type = "REG";
        reg.size = 0.0;
        r.apertures["0"] = reg;
        order.push_back("0");
    }
    std::vector<ApertureGeometry> modified;
    for (const std::string& id : target.apertureOrder()) {
        std::vector<ApertureGeometry> kept;
        for (const ApertureGeometry& el : target.apertures().at(id).geometry) {
            ApertureGeometry dest;
            dest.seq = el.seq;  // el orden del archivo (lo usa la exportación para lo borrado con LPC)
            bool changed = false;
            if (el.solid) {
                const auto s = subtractEach(*el.solid, subSolid);
                dest.solid = s ? *s : *el.solid;
                changed = changed || s.has_value();
            }
            if (el.clear) {
                const auto c = subtractEach(*el.clear, subClear);
                dest.clear = c ? *c : *el.clear;
                changed = changed || c.has_value();
            }
            // Corregido: un elemento que quedó vacío (cubierto entero) se descarta.
            const bool gone = !reproduceOriginalBugs() && changed && (!dest.solid || dest.solid->isEmpty()) &&
                              (!dest.clear || dest.clear->isEmpty());
            // Error del original: lo que no se tocó pierde su trazo (follow) y al exportar desaparecía. Corregido: lo
            // conserva.
            if (!changed && !reproduceOriginalBugs()) dest.follow = el.follow;
            if (!gone) (changed ? modified : kept).push_back(dest);
        }
        Aperture& ap = r.apertures[id];
        ap.geometry.insert(ap.geometry.end(), kept.begin(), kept.end());
        // Los modificados van a la apertura "0", en el orden de las aperturas.
        r.apertures["0"].geometry.insert(r.apertures["0"].geometry.end(), modified.begin(), modified.end());
        modified.clear();
    }
    for (auto it = r.apertures.begin(); it != r.apertures.end();) {
        it->second.hasGeometry = !it->second.geometry.empty();
        if (it->second.geometry.empty()) it = r.apertures.erase(it);
        else ++it;
    }
    // MultiPolygon(poly_buff).buffer(1e-7).buffer(-1e-7), con el MultiPolygon de Shapely 1.8: los polígonos vacíos se
    // descartan, de un MultiPolygon de la lista solo queda su primera parte, y si el primero de la lista es un
    // MultiPolygon falla ("Sequences of multi-polygons are not valid arguments").
    if (!reproduceOriginalBugs()) {
        // Error del original: la geometría sólida es la unión de los sólidos y pierde lo borrado (LPC) del objetivo
        // (un agujero de un pad desaparecía del dibujo y de lo que usan las herramientas, aunque el Gerber exportado lo
        // tenga). Corregido: los elementos en el orden del archivo, uniendo lo oscuro y restando lo borrado.
        std::vector<const ApertureGeometry*> els;
        for (const std::string& id : order) {
            const auto it = r.apertures.find(id);
            if (it == r.apertures.end()) continue;
            for (const ApertureGeometry& el : it->second.geometry) els.push_back(&el);
        }
        std::stable_sort(els.begin(), els.end(), [](const ApertureGeometry* a, const ApertureGeometry* b) {
            if ((a->seq >= 0) != (b->seq >= 0)) return a->seq >= 0;
            return a->seq < b->seq;
        });
        Shape acc;
        ShapeList dark, clear;
        auto flushDark = [&] {
            if (dark.empty()) return;
            if (!acc.isEmpty()) dark.push_back(acc);
            acc = Shape::unaryUnion(dark);
            dark.clear();
        };
        auto flushClear = [&] {
            if (clear.empty()) return;
            if (!acc.isEmpty()) acc = acc.difference(Shape::unaryUnion(clear));
            clear.clear();
        };
        for (const ApertureGeometry* el : els) {
            const bool hasSolid = el->solid && !el->solid->isEmpty();
            const bool hasClear = el->clear && !el->clear->isEmpty() && el->clear->area() > 0;
            if (hasSolid) {
                flushClear();
                for (const Shape& part : el->solid->parts())
                    if (part.type() == ShapeType::Polygon && !part.isEmpty()) dark.push_back(part);
            } else if (hasClear) {
                flushDark();
                clear.push_back(*el->clear);
            }
        }
        flushClear();
        flushDark();
        if (!acc.isEmpty()) {
            const Shape sh = acc.buffer(0.0000001).buffer(-0.0000001);
            r.solid = sh.parts().empty() ? ShapeList{sh} : sh.parts();
        }
        return r;
    }
    ShapeList flat;
    for (const std::string& id : order) {
        const auto it = r.apertures.find(id);
        if (it == r.apertures.end()) continue;
        for (const ApertureGeometry& el : it->second.geometry) {
            if (!el.solid || el.solid->isEmpty()) continue;
            if (el.solid->type() == ShapeType::MultiPolygon && !reproduceOriginalBugs()) {
                // Corregido: todas las partes de un elemento partido.
                for (const Shape& part : el.solid->parts()) flat.push_back(part);
            } else if (el.solid->type() == ShapeType::MultiPolygon) {
                if (flat.empty()) {
                    r.failed = true;
                    return r;
                }
                flat.push_back(el.solid->parts().front());
            } else {
                flat.push_back(*el.solid);
            }
        }
    }
    if (!flat.empty()) {
        const Shape s = Shape::collection(flat).buffer(0.0000001).buffer(-0.0000001);
        r.solid = s.parts().empty() ? ShapeList{s} : s.parts();
    }
    return r;
}

ShapeList subtractGeometry(const ShapeList& geo, const Shape& subUnion, bool closePaths) {
    ShapeList out;
    auto add = [&](const Shape& g) {
        const Shape d = g.difference(subUnion);
        if (!d.isEmpty()) out.push_back(d);
    };
    if (closePaths) {
        if (!geo.empty()) add(Shape::unaryUnion(geo));
        return out;
    }
    auto rings = [&](const Shape& poly) {
        add(poly.exterior());
        for (const Shape& h : poly.interiors()) add(h);
    };
    for (const Shape& g : geo) {
        switch (g.type()) {
            case ShapeType::Polygon: rings(g); break;
            case ShapeType::MultiPolygon:
                for (const Shape& p : g.parts()) rings(p);
                break;
            case ShapeType::LineString: add(g); break;
            case ShapeType::MultiLineString:
                for (const Shape& l : g.parts()) add(l);
                break;
            default: break;
        }
    }
    return out;
}

}  // namespace flatcam
