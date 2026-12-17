#include "core/OriginalBugs.h"
#include "gui/Preferences.h"
#include "gui/tools/CutOutTool.h"

#include <cmath>

#include "gui/App.h"
#include "gui/Translation.h"
#include "gui/tools/ClearingTools.h"
#include "gui/ProjectIO.h"
#include "gui/ToolsDatabase.h"
#include "gui/objects/GeometryObject.h"
#include "tools/CutOut.h"

namespace flatcam::gui {

void CutOutTool::onGapType(const QString& val) {
    const bool thin = val == "bt", bites = val == "mb";
    for (QWidget* w : std::initializer_list<QWidget*>{thin_depth_label, thin_depth_entry}) w->setVisible(thin);
    for (QWidget* w : std::initializer_list<QWidget*>{mb_dia_label, mb_dia_entry, mb_spacing_label, mb_spacing_entry})
        w->setVisible(bites);
}

CutOutTool::CutOutTool(App* app, QWidget* parent) : CutOutToolUIBase(parent), app_(app) {
    setupUi();
    connect(ff_cutout_object_btn, &QPushButton::clicked, this, [this] { freeformCutout(); });
    connect(rect_cutout_object_btn, &QPushButton::clicked, this, [this] { rectangularCutout(); });
    connect(man_geo_creation_btn, &QPushButton::clicked, this, [this] { manualGeo(); });
    // El combo de puentes manuales sigue a la colección (en el original es un combo sobre el grupo Geometría).
    for (auto sig : {&QAbstractItemModel::rowsInserted, &QAbstractItemModel::rowsRemoved})
        connect(app_->collection(), sig, this, [this] { fillManualCombo(); });
    connect(app_->collection(), &QAbstractItemModel::modelReset, this, [this] { fillManualCombo(); });
    connect(app_->collection(), &ObjectCollection::objectRenamed, this, [this] { fillManualCombo(); });
    connect(man_gaps_creation_btn, &QPushButton::clicked, this, [this] { manualGaps(); });
    // on_gap_type_radio: según el tipo de puente se ven la profundidad de los finos o los "mouse bites".
    connect(gaptype_radio, &RadioSet::activatedCustom, this, [this](const QString& v) { onGapType(v); });
    // "Buscar y agregar" (on_tool_add): busca en la base comparando tool_target con el texto "Cutout" (la base guarda
    // números: no encuentra nunca) y deja la herramienta de fábrica (on_tool_default_add: los parámetros del corte de
    // fábrica; el diámetro queda el escrito).
    connect(add_newtool_button, &QPushButton::clicked, this, [this] {
        if (dia_value() == 0.0) {  // on_tool_add: un diámetro 0 avisa y vuelve sin tocar nada
            app_->ui()->inform("[WARNING_NOTCL] " +
                               tr_("Please enter a tool diameter with non-zero value, in Float format."));
            return;
        }
        JsonValue dbTool;
        double dia = 0;
        const QString cut = tr_("Cutout");
        const auto r = lookupToolForAdd(app_->ui(), app_->dataPath(), {}, dia_value(),
                                        [cut](const JsonValue& t) {
                                            // Corregido: el número de Corte (6); el original compara con el texto.
                                            if (!reproduceOriginalBugs()) return t.isNumber() && t.toDouble() == 6;
                                            return t.isString() && QString::fromStdString(t.text()) == cut;
                                        },
                                        dbTool, dia);
        if (r == DbAddResult::Cancel) return;
        if (r == DbAddResult::FromDb) {
            dbTool_ = dbTool;
            applyCutoutData(dbTool["data"]);
            this->dia->setValue(dia);
            app_->ui()->inform("[success] " + tr_("New tool added to Tool Table from Tools Database."));
            return;
        }
        dbTool_.reset();
        applyCutoutData(app_->defaults());  // self.app.defaults
        app_->ui()->inform("[success] " + tr_("Default tool added."));
    });
    // "Agregar desde la base" (on_cutout_tool_add_from_db_executed).
    connect(addtool_from_db_btn, &QPushButton::clicked, this, [this] {
        app_->openToolsDatabase([this](const JsonValue& tool) {
            const double target = tool["data"]["tool_target"].toDouble(-1);
            if (target != 0 && target != 6) {  // [General, Corte]
                app_->closeToolsDatabase();
                app_->ui()->inform("[ERROR_NOTCL] " + tr_("Selected tool can't be used here. Pick another."));
                return;
            }
            JsonValue data = tool["data"];
            data.set("tools_cutout_tooldia", tool["tooldia"]);
            data.set("tools_cutout_z", data["cutz"]);
            data.set("tools_cutout_mdepth", data["multidepth"]);
            data.set("tools_cutout_depthperpass", data["depthperpass"]);
            applyCutoutData(data);
            dbTool_ = tool;  // cut_tool_dict.update(tool_from_db)
            this->dia->setValue(tool["tooldia"].toDouble());
            app_->closeToolsDatabase();
            app_->ui()->inform("[success] " + tr_("Tool updated from Tools Database."));
        });
    });
    connect(type_obj_radio, &RadioSet::activatedCustom, this, [this] { onTypeObjChanged(); });
    connect(reset_button, &QPushButton::clicked, this, [this] {
        dbTool_.reset();
        setToolUi();
    });
}

double CutOutTool::dia_value() const { return dia->value(); }

void CutOutTool::applyCutoutData(const JsonValue& d) {
    // update_ui(tool_dict): los parámetros del corte.
    auto num = [&](const char* k, double def) {
        const JsonValue& v = d[k];
        return v.isNumber() || v.isBool() ? v.toDouble(def) : v.isString() ? QString::fromStdString(v.text()).toDouble() : def;
    };
    margin->setValue(num("tools_cutout_margin", margin->value()));
    gapsize->setValue(num("tools_cutout_gapsize", gapsize->value()));
    if (d["tools_cutout_gap_type"].isString()) gaptype_radio->setValue(QString::fromStdString(d["tools_cutout_gap_type"].text()));
    onGapType(gaptype_radio->value().toString());
    thin_depth_entry->setValue(num("tools_cutout_gap_depth", thin_depth_entry->value()));
    mb_dia_entry->setValue(num("tools_cutout_mb_dia", mb_dia_entry->value()));
    mb_spacing_entry->setValue(num("tools_cutout_mb_spacing", mb_spacing_entry->value()));
    if (!d["tools_cutout_convexshape"].isNull()) convex_box_cb->setChecked(d["tools_cutout_convexshape"].toBool());
    if (!d["tools_cutout_gaps_ff"].isNull()) gaps->setValue(QString::fromStdString(d["tools_cutout_gaps_ff"].text()));
    cutz_entry->setValue(num("tools_cutout_z", cutz_entry->value()));
    if (!d["tools_cutout_mdepth"].isNull()) mpass_cb->setChecked(d["tools_cutout_mdepth"].toBool());
    maxdepth_entry->setValue(num("tools_cutout_depthperpass", maxdepth_entry->value()));
}

ToolInfo CutOutTool::info() { return {tr_("Cutout PCB"), tr_("Cutout Tool")}; }

void CutOutTool::onTypeObjChanged() {
    // on_type_obj_changed: el combo muestra los objetos del grupo elegido, desde el primero.
    const bool gerber = type_obj_radio->value().toString() == "grb";
    obj_combo->clear();
    for (FlatCAMObj* o : app_->collection()->objects())
        if (o->kind() == (gerber ? ObjectKind::Gerber : ObjectKind::Geometry)) obj_combo->addItem(o->name());
    obj_combo->setCurrentIndex(0);
    convex_box_label->setDisabled(!gerber);
    convex_box_cb->setDisabled(!gerber);
}

void CutOutTool::scaleUnits(double factor) {
    scaleSpinners({dia, margin, gapsize, cutz_entry, maxdepth_entry, mb_dia_entry, mb_spacing_entry, thin_depth_entry},
                  factor);
}

void CutOutTool::setToolUi() {
    // set_tool_ui: el objeto activo (Gerber o, si no, Geometría) queda elegido.
    FlatCAMObj* active = app_->activeObject();
    const bool gerber = !active || active->kind() == ObjectKind::Gerber;
    type_obj_radio->setValue(gerber ? "grb" : "geo");
    onTypeObjChanged();
    fillManualCombo();
    if (active && (active->kind() == ObjectKind::Gerber || active->kind() == ObjectKind::Geometry))
        obj_combo->setValue(active->name());
    // tools_cutout_* de las preferencias (update_ui con default_data; de fábrica: 2.4, margen 0.1, puentes de 4, -1.8).
    dia->setValue(defNum("tools_cutout_tooldia"));
    obj_kind_combo->setValue(defStr("tools_cutout_kind"));
    big_cursor_cb->setChecked(defBool("tools_cutout_big_cursor"));
    applyCutoutData(appDefaults());
}

FlatCAMObj* CutOutTool::freeformCutout() { return cutout(false); }
FlatCAMObj* CutOutTool::manualGeo() { return cutout(false, true); }
FlatCAMObj* CutOutTool::rectangularCutout() { return cutout(true); }

FlatCAMObj* CutOutTool::cutout(bool rectangular, bool manual) {
    const QString name = obj_combo->currentText();
    FlatCAMObj* src = app_->collection()->byName(name);
    if (manual && src && src->kind() != ObjectKind::Gerber) {
        app_->ui()->inform("[ERROR_NOTCL] " + tr_("The selected object has to be of Gerber type.\nSelect a Gerber file and try again."));
        return nullptr;
    }
    if (!src) {
        app_->ui()->inform("[ERROR_NOTCL] " + tr_("There is no object selected for Cutout.\nSelect one and try again."));
        return nullptr;
    }
    const double d = dia->value();
    if (d == 0.0) {
        app_->ui()->inform("[WARNING_NOTCL] " +
                           tr_("Tool Diameter is zero value. Change it to a positive real number."));
        return nullptr;
    }
    static const std::map<QString, CutoutGaps> kGaps = {
        {"None", CutoutGaps::None}, {"LR", CutoutGaps::LR},       {"TB", CutoutGaps::TB}, {"2LR", CutoutGaps::TwoLR},
        {"2TB", CutoutGaps::TwoTB}, {"4", CutoutGaps::Four},      {"8", CutoutGaps::Eight}};
    const auto g = kGaps.find(gaps->currentText());
    if (g == kGaps.end()) {
        app_->ui()->inform("[WARNING_NOTCL] " + tr_("Gaps value can be only one of: 'None', 'lr', 'tb', '2lr', '2tb', 4 or 8.\n"
                                                    "Fill in a correct value and retry."));
        return nullptr;
    }
    CutoutOptions o;
    o.toolDia = d;
    o.margin = margin->value();
    o.gaps = g->second;
    o.gapSize = gapsize->value();
    o.convexBox = convex_box_cb->isChecked();
    o.kind = obj_kind_combo->value().toString() == "panel" ? CutoutKind::Multi : CutoutKind::Single;
    const QString gapType = manual ? QString("b") : gaptype_radio->value().toString();
    if (manual) o.gaps = CutoutGaps::None;  // on_manual_geo: el contorno sin puentes
    o.thinBridges = gapType == "bt";
    o.thinDepth = thin_depth_entry->value();
    o.mouseBites = gapType == "mb";
    o.mbDia = mb_dia_entry->value();
    o.mbSpacing = mb_spacing_entry->value();

    ShapeList geometry;
    const bool isGerber = src->kind() == ObjectKind::Gerber;
    if (isGerber) {
        geometry = static_cast<GerberObject*>(src)->gerber().solidGeometry();
    } else {
        auto* geo = static_cast<GeometryObject*>(src);
        if (!geo->tools().empty()) geometry = geo->tools().begin()->second.solidGeometry;  // la primera herramienta
    }
    CutoutResult r;
    std::string error;
    const bool ok = rectangular ? CutOut::rectangular(geometry, isGerber, o, r, error)
                                : CutOut::freeform(geometry, isGerber, o, r, error);
    if (!ok || r.solidGeometry.isEmpty()) {
        app_->ui()->inform("[ERROR_NOTCL] " + tr_("Failed.") + (error.empty() ? QString() : " " + tr_(QString::fromStdString(error))));
        return nullptr;
    }
    // excellon_init (puentes con "mouse bites"): un Excellon `<objeto>_mouse_bites` con los agujeros, antes que la
    // Geometría, como el original.
    if (o.mouseBites) {
        if (r.mouseBiteHoles.empty()) {
            app_->ui()->inform("[ERROR_NOTCL] " + tr_("Mouse bites failed."));
        } else {
            auto exc = std::make_unique<Excellon>();
            exc->addDrillTool(1, o.mbDia, r.mouseBiteHoles);
            exc->createGeometry();
            app_->addObjectWithSource(std::make_unique<ExcellonObject>(src->name() + "_mouse_bites", std::move(exc)));
        }
    }
    // geo_init: una herramienta con cut_tool_dict (geometry_* de fábrica) y la Z del panel.
    auto obj = std::make_unique<GeometryObject>(src->name() + "_cutout");
    obj->solidGeometry() = {r.solidGeometry};
    GeometryTool t = defaultGeometryTool();
    if (dbTool_) {
        // Los parámetros de fresado de la herramienta de la base (avances, husillo, Z de viaje, postprocesador...),
        // como cut_tool_dict del original; la Z y la profundidad múltiple son las del panel.
        ClearingTool ct;
        ct.geo = t;
        ToolsDatabase::applyTo(*dbTool_, ct, "tools_cutout");
        t = ct.geo;
    }
    t.tooldia = d;
    t.data.cutZ = cutz_entry->value();
    t.data.multidepth = mpass_cb->isChecked();
    t.data.depthPerPass = maxdepth_entry->value();
    t.solidGeometry = {r.solidGeometry};
    obj->tools()[1] = t;
    if (!r.gapsSolidGeometry.empty()) {
        GeometryTool thin = t;
        thin.data.cutZ = thin_depth_entry->value();
        thin.overrideColor = colorFromFlatCam("#29a3a3fa");
        thin.solidGeometry = r.gapsSolidGeometry;
        obj->tools()[9999] = thin;
    }
    FlatCAMObj* added = app_->addObjectWithSource(std::move(obj));
    if (!manual)
        app_->ui()->inform("[success] " + (rectangular ? tr_("Rectangular CutOut operation finished.")
                                                       : tr_("Any-form Cutout operation finished.")));
    return added;
}


void CutOutTool::fillManualCombo() {
    const QString cur = man_object_combo->currentText();
    man_object_combo->clear();
    for (FlatCAMObj* o : app_->collection()->objects())
        if (o->kind() == ObjectKind::Geometry) man_object_combo->addItem(o->name());
    if (!cur.isEmpty()) man_object_combo->setValue(cur);
}

void CutOutTool::manualGaps() {
    if (manualActive_) return;
    const QString name = man_object_combo->currentText();
    FlatCAMObj* o = app_->collection()->byName(name);
    if (!o || o->kind() != ObjectKind::Geometry) {
        app_->ui()->inform("[ERROR_NOTCL] " + tr_("Could not retrieve object") + ": " + name);
        return;
    }
    app_->ui()->inform(tr_("Click on the selected geometry object perimeter to create a bridge gap ..."));
    manObj_ = o;
    auto* geo = static_cast<GeometryObject*>(o);
    manualSolid_ = CutOut::flatten(geo->solidGeometry());
    manDia_ = dia->value();
    if (manDia_ == 0.0) {
        app_->ui()->inform("[ERROR_NOTCL] " + tr_("Tool Diameter is zero value. Change it to a positive real number."));
        return;
    }
    mbSolid_.clear();
    mbCuts_.clear();
    if (gaptype_radio->value().toString() == "mb") {
        const double bDia = manDia_ / 2.0 - mb_dia_entry->value() / 2.0;
        std::vector<Shape> rings = Shape::unaryUnion(manualSolid_).buffer(bDia).interiors();
        mbSolid_ = CutOut::flatten(ShapeList(rings.begin(), rings.end()));
    }
    manGap_ = gapsize->value();
    manualActive_ = true;
    // on_manual_gap_click: con la casilla, el cursor grande mientras dura (se restaura al terminar).
    oldCursorBig_ = app_->cursorBig();
    if (big_cursor_cb->isChecked()) app_->setCursorBig(true);
    PlotCanvas* canvas = app_->ui()->plotCanvas();
    for (auto& c : manConns_) disconnect(c);
    manConns_.clear();
    manConns_.push_back(connect(canvas, &PlotCanvas::mouseMoved, this, [this](QPointF w) { drawManualCursor(w); }));
    manConns_.push_back(connect(canvas, &PlotCanvas::mouseReleased, this, [this](QPointF w, Qt::MouseButton b, bool dragged) {
        if (!manualActive_) return;
        if (b == Qt::LeftButton) {
            app_->ui()->inform(tr_("Making manual bridge gap..."));
            addManualGap(w);
        } else if (b == Qt::RightButton && !dragged) {
            finishManual(false);
        }
    }));
    app_->ui()->setCanvasHandlersEnabled(false);
}

void CutOutTool::endManualConnections() {
    for (auto& c : manConns_) disconnect(c);
    manConns_.clear();
    app_->ui()->setCanvasHandlersEnabled(true);
    app_->ui()->plotCanvas()->removeLayer(kManualLayer);
}

void CutOutTool::drawManualCursor(const QPointF& pos) {
    if (!manualActive_ || !manObj_) return;
    Shape cut = CutOut::cuttingBox({pos.x(), pos.y()}, manDia_, manGap_);
    // get_angle: la inclinación del tramo del contorno que cruza la caja (la caja se gira con él).
    double rot = 0.0;
    for (const Shape& el : manualSolid_) {
        if (!cut.intersects(el)) continue;
        const std::vector<Point2D> c = cut.intersection(el).coordinates();
        if (c.size() >= 2) {
            const double dx = c[0].x - c[1].x, dy = c[0].y - c[1].y;
            if (dx != 0 && dy != 0) rot = std::atan(dx / dy) * 180.0 / M_PI;
        }
        if (rot != 0) break;
    }
    if (rot != 0) cut = cut.rotate(-rot);
    PlotLayerData d;
    d.lineColor = colorFromFlatCam(defStr("global_draw_color") + "80");
    PlotGroup g;
    QRectF bounds;
    FlatCAMObj::addShapeTo(cut, g, bounds, false);
    d.lines = std::move(g.lines);
    app_->ui()->plotCanvas()->setLayer(kManualLayer, std::move(d));
}

void CutOutTool::addManualGap(const QPointF& pos) {
    auto* geo = static_cast<GeometryObject*>(manObj_.data());
    if (!geo) {
        app_->ui()->inform("[ERROR_NOTCL] " + tr_("Geometry object for manual cutout not found"));
        return;
    }
    const Point2D p{pos.x(), pos.y()};
    const Shape cut = CutOut::cuttingBox(p, manDia_, manGap_);
    const QString gapType = gaptype_radio->value().toString();
    ShapeList gapsSolid;
    if (gapType == "bt" && thin_depth_entry->value() != 0) gapsSolid = CutOut::intersectGeo(manualSolid_, cut);
    if (gapType == "mb") {
        const ShapeList rests = CutOut::intersectGeo(mbSolid_, cut);
        mbCuts_.insert(mbCuts_.end(), rests.begin(), rests.end());
    }
    const Shape merged = CutOut::manualGap(Shape::collection(geo->solidGeometry()), p, manDia_, manGap_);
    auto first = geo->tools().find(1);
    if (first == geo->tools().end()) {
        app_->ui()->inform("[ERROR_NOTCL] " + tr_("No tool in the Geometry object."));
        return;
    }
    geo->solidGeometry() = {merged};
    first->second.solidGeometry = {merged};
    first->second.data.cutZ = cutz_entry->value();
    first->second.data.multidepth = mpass_cb->isChecked();
    first->second.data.depthPerPass = maxdepth_entry->value();
    if (!gapsSolid.empty()) {
        auto thin = geo->tools().find(9999);
        if (thin == geo->tools().end()) {
            GeometryTool t = first->second;
            t.tooldia = dia->value();
            t.data.cutZ = thin_depth_entry->value();
            t.overrideColor = colorFromFlatCam("#29a3a3fa");
            t.solidGeometry = gapsSolid;
            geo->tools()[9999] = t;
        } else {
            thin->second.solidGeometry.insert(thin->second.solidGeometry.end(), gapsSolid.begin(), gapsSolid.end());
        }
    }
    app_->ui()->plotCanvas()->setLayer(geo->id(), geo->plotData());
    app_->ui()->inform(tr_("Added manual Bridge Gap. Left click to add another or right click to finish."));
    app_->markChanged();
}

void CutOutTool::finishManual(bool escape) {
    if (!manualActive_) return;
    manualActive_ = false;
    app_->setCursorBig(oldCursorBig_);
    endManualConnections();
    if (escape) return;
    auto* geo = static_cast<GeometryObject*>(manObj_.data());
    if (geo) app_->ui()->plotCanvas()->setLayer(geo->id(), geo->plotData());
    if (geo && gaptype_radio->value().toString() == "mb") {
        // Los agujeros a lo largo de cada tramo, uno cada (diámetro + separación).
        const double mbDia = mb_dia_entry->value(), mbSpacing = mb_spacing_entry->value();
        std::vector<Point2D> holes;
        for (const Shape& line : mbCuts_) {
            double len = 0;
            while (len < line.length()) {
                const auto c = line.interpolate(len).coordinates();
                if (!c.empty()) holes.push_back(c.front());
                len += mbDia + mbSpacing;
                if (mbDia + mbSpacing <= 0) break;
            }
        }
        mbCuts_.clear();
        if (holes.empty()) {
            app_->ui()->inform("[ERROR_NOTCL] " + tr_("Mouse bites failed."));
        } else {
            auto exc = std::make_unique<Excellon>();
            exc->addDrillTool(1, mbDia, holes);
            exc->createGeometry();
            app_->addObjectWithSource(std::make_unique<ExcellonObject>(geo->name() + "_mouse_bites", std::move(exc)));
        }
    }
    app_->ui()->inform("[success] " + tr_("Finished manual adding of gaps."));
}

}  // namespace flatcam::gui
