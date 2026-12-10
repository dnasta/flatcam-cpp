// Cambiar las unidades de la aplicación (App.on_toggle_units, on_toggle_units_click, scale_defaults y
// set_screen_units del original).
#include <functional>
#include <set>
#include <utility>
#include <vector>

#include <QDateTime>
#include <QFileDialog>
#include <QIcon>
#include <QMessageBox>
#include <QPushButton>

#include "gui/ExclusionAreasManager.h"
#include "gui/tools/PropertiesTool.h"
#include "core/OriginalBugs.h"
#include "gui/tools/ToolPanels.h"
#include "gui/App.h"
#include "gui/Preferences.h"
#include "gui/Translation.h"
#include "gui/widgets/FCCheckBox.h"
#include "gui/widgets/FCEntry.h"
#include "gui/widgets/FCLabel.h"
#include "gui/widgets/RadioSet.h"

namespace flatcam::gui {

namespace {

/// Las claves de `defaults` que se escalan al cambiar de unidades (la lista `dimensions` de on_toggle_units).
const char* const kDimensions[] = {
    // General
    "global_gridx", "global_gridy", "global_snap_max", "global_tolerance", "global_tpdf_bmargin", "global_tpdf_tmargin",
    "global_tpdf_rmargin", "global_tpdf_lmargin",
    // Gerber
    "gerber_noncoppermargin", "gerber_bboxmargin", "gerber_editor_newsize", "gerber_editor_lin_pitch",
    "gerber_editor_buff_f", "gerber_editor_newdim", "gerber_editor_ma_low", "gerber_editor_ma_high",
    // Excellon
    "excellon_milling_dia", "excellon_tooldia", "excellon_slot_tooldia", "excellon_editor_newdia",
    "excellon_editor_lin_pitch", "excellon_editor_slot_lin_pitch", "excellon_editor_slot_length",
    // Geometría
    "geometry_cutz", "geometry_depthperpass", "geometry_travelz", "geometry_feedrate", "geometry_feedrate_rapid",
    "geometry_toolchangez", "geometry_feedrate_z", "geometry_toolchangexy", "geometry_cnctooldia", "geometry_endz",
    "geometry_endxy", "geometry_extracut_length", "geometry_z_pdepth", "geometry_feedrate_probe", "geometry_startz",
    "geometry_segx", "geometry_segy", "geometry_area_overz",
    // CNC Job
    "cncjob_tooldia", "cncjob_al_travelz", "cncjob_al_probe_depth", "cncjob_al_grbl_jog_step", "cncjob_al_grbl_jog_fr",
    "cncjob_al_grbl_travelz",
    // Isolation
    "tools_iso_tool_vtipdia", "tools_iso_tooldia", "tools_iso_tool_cutz",
    // Perforación
    "tools_drill_cutz", "tools_drill_depthperpass", "tools_drill_travelz", "tools_drill_endz", "tools_drill_endxy",
    "tools_drill_feedrate_z", "tools_drill_toolchangez", "tools_drill_drill_overlap", "tools_drill_offset",
    "tools_drill_toolchangexy", "tools_drill_startz", "tools_drill_feedrate_rapid", "tools_drill_feedrate_probe",
    "tools_drill_z_pdepth", "tools_drill_area_overz",
    // NCC
    "tools_ncc_tools", "tools_ncc_margin", "tools_ncc_offset_value", "tools_ncc_cutz", "tools_ncc_tipdia",
    "tools_ncc_newdia",
    // Corte
    "tools_cutout_tooldia", "tools_cutout_margin", "tools_cutout_z", "tools_cutout_depthperpass", "tools_cutout_gapsize",
    "tools_cutout_gap_depth", "tools_cutout_mb_dia", "tools_cutout_mb_spacing",
    // Paint
    "tools_paint_tooldia", "tools_paint_offset", "tools_paint_cutz", "tools_paint_tipdia", "tools_paint_newdia",
    // PCB a 2 caras, Film, Panelizar, Calculadoras, Transformaciones
    "tools_2sided_drilldia", "tools_film_boundary", "tools_film_scale_stroke", "tools_panelize_spacing_columns",
    "tools_panelize_spacing_rows", "tools_panelize_constrainx", "tools_panelize_constrainy", "tools_calc_vshape_tip_dia",
    "tools_calc_vshape_cut_z", "tools_transform_ref_point", "tools_transform_offset_x", "tools_transform_offset_y",
    "tools_transform_buffer_dis",
    // Pasta de soldar
    "tools_solderpaste_tools", "tools_solderpaste_new", "tools_solderpaste_z_start", "tools_solderpaste_z_dispense",
    "tools_solderpaste_z_stop", "tools_solderpaste_z_travel", "tools_solderpaste_z_toolchange",
    "tools_solderpaste_xy_toolchange", "tools_solderpaste_frxy", "tools_solderpaste_frz",
    "tools_solderpaste_frz_dispense",
    // Esquinas, reglas, QR, "copper thieving", fiduciales, calibración, extraer taladros, perforar, invertir
    "tools_corners_thickness", "tools_corners_length", "tools_corners_margin", "tools_cr_trace_size_val",
    "tools_cr_c2c_val", "tools_cr_c2o_val", "tools_cr_s2s_val", "tools_cr_s2sm_val", "tools_cr_s2o_val",
    "tools_cr_sm2sm_val", "tools_cr_ri_val", "tools_cr_h2h_val", "tools_cr_dh_val", "tools_qrcode_border_size",
    "tools_copper_thieving_clearance", "tools_copper_thieving_margin", "tools_copper_thieving_dots_dia",
    "tools_copper_thieving_dots_spacing", "tools_copper_thieving_squares_size",
    "tools_copper_thieving_squares_spacing", "tools_copper_thieving_lines_size",
    "tools_copper_thieving_lines_spacing", "tools_copper_thieving_rb_margin", "tools_copper_thieving_rb_thickness",
    "tools_copper_thieving_mask_clearance", "tools_fiducials_dia", "tools_fiducials_margin",
    "tools_fiducials_line_thickness", "tools_cal_travelz", "tools_cal_verz", "tools_cal_toolchangez",
    "tools_cal_toolchange_xy", "tools_edrills_hole_fixed_dia", "tools_edrills_circular_ring",
    "tools_edrills_oblong_ring", "tools_edrills_square_ring", "tools_edrills_rectangular_ring",
    "tools_edrills_others_ring", "tools_punch_hole_fixed_dia", "tools_punch_circular_ring", "tools_punch_oblong_ring",
    "tools_punch_square_ring", "tools_punch_rectangular_ring", "tools_punch_others_ring", "tools_invert_margin"};

/// Las que son listas de números (o un número o un texto con comas).
const std::set<std::string> kListKeys = {
    "geometry_cnctooldia", "tools_ncc_tools", "tools_solderpaste_tools", "tools_iso_tooldia", "tools_paint_tooldia",
    "tools_transform_ref_point", "tools_cal_toolchange_xy", "gerber_editor_newdim", "tools_drill_toolchangexy",
    "tools_drill_endxy", "geometry_toolchangexy", "geometry_endxy", "tools_solderpaste_xy_toolchange"};

/// `dec_format`: float('%.*f' % (dec, val)).
JsonValue decFormat(double v, int dec) { return JsonValue::real(QString::number(v, 'f', dec).toDouble()); }

/// `float(v)` de Python (número, booleano o texto con un número).
std::optional<double> toFloat(const JsonValue& v) {
    if (v.isNumber() || v.isBool()) return v.toDouble();
    if (v.isString()) {
        bool ok = false;
        const double d = QString::fromStdString(v.text()).trimmed().toDouble(&ok);
        if (ok) return d;
    }
    return std::nullopt;
}

/// `bool(v)` de Python.
bool truthy(const JsonValue& v) {
    if (v.isNull()) return false;
    if (v.isBool() || v.isNumber()) return v.toDouble() != 0;
    if (v.isString()) return !v.text().empty();
    if (v.isArray()) return !v.items().empty();
    return true;
}

}  // namespace

void App::scaleDefaults(double factor) {
    Preferences* p = prefs_;
    const int dec = appDecimals();
    for (const char* dim : kDimensions) {
        const JsonValue v = p->value(dim);
        if (kListKeys.count(dim)) {
            if (!truthy(v)) continue;
            JsonValue list;
            if (v.isString()) {
                list = pyEvalLiteral(QString::fromStdString(v.text()));  // eval(...): falla -> se saltea
                if (list.isNull()) continue;
            } else {
                list = v;
            }
            std::vector<JsonValue> items;
            if (list.isNumber()) items = {list};
            else if (list.isArray()) items = list.items();
            else continue;
            JsonValue conv = JsonValue::array();
            QStringList asText;
            for (const JsonValue& x : items) {
                const auto f = toFloat(x);
                if (!f) return;  // float() falla: el original se corta con la excepción
                conv.push(decFormat(*f * factor, dec));
                asText << QString::fromStdString(PropertiesTool::pyStr(conv.items().back()).toStdString());
            }
            // El original guarda la lista también donde había un texto ("2.4" pasa a ser "[0.0945]"); corregido: un
            // texto queda como texto, con los valores separados por comas.
            if (v.isString() && !reproduceOriginalBugs()) p->set(dim, JsonValue::string(asText.join(", ").toStdString()));
            // Corregido: un número queda como número (el original lo guarda como lista y float() deja de leerlo).
            else if (v.isNumber() && !reproduceOriginalBugs()) p->set(dim, conv.items().front());
            else p->set(dim, conv);
        } else if (std::string(dim) == "global_gridx" || std::string(dim) == "global_gridy") {
            if (auto f = toFloat(v)) p->set(dim, decFormat(*f * factor, dec));
        } else if (truthy(v)) {
            if (auto f = toFloat(v)) p->set(dim, decFormat(*f * factor, dec));
        }
    }
    // Corregido: el original no escala la punta en V de las Geometrías (`geometry_vtipdia` no está en `dimensions`):
    // en pulgadas quedaba 0,1" (2,54 mm), más ancha que la fresa, y la Z de corte de una herramienta en V salía en 0.
    // Lo mismo con el pulido, el diámetro nuevo de Isolation, el taladro de Marcas de esquina y el avance de la sonda
    // de la autonivelación (en pulgadas, el pulido salía de 10" y el taladro de 0,5").
    if (!reproduceOriginalBugs())
        for (const char* k : {"geometry_vtipdia", "geometry_polish_dia", "geometry_polish_pressure",
                              "geometry_polish_travelz", "geometry_polish_margin", "tools_iso_newdia",
                              "tools_corners_drill_dia", "cncjob_al_probe_fr"})
            if (const auto f = toFloat(p->value(k)); f && *f != 0) p->set(k, decFormat(*f * factor, dec));
}

void App::setScreenUnits(const QString& units) { ui_->units_label->setText("[" + units.toLower() + "]"); }

void App::onToggleUnitsClick() {
    // on_toggle_units_click (tecla Q y Editar -> Cambiar unidades): cambia la opción de la pestaña sin escalar las
    // preferencias (no_pref=True).
    RadioSet* r = prefs_->tab()->general_app_group_units_radio;
    unitsRadioMuted_ = true;  // el original desconecta activated_custom mientras cambia la opción
    r->setValue(prefs_->value("units").text() == "MM" ? QString("IN") : QString("MM"));
    unitsRadioMuted_ = false;
    // Corregido (sección 14): también se escalan las preferencias, como desde la pestaña; si no, al volver a abrir
    // una herramienta sus valores de mm se leían como pulgadas.
    onToggleUnits(reproduceOriginalBugs());
}

void App::onToggleUnits(bool noPref) {
    if (toggleUnitsIgnore_) return;
    RadioSet* radio = prefs_->tab()->general_app_group_units_radio;
    const QString newUnits = radio->value().toString().toUpper();
    if (newUnits == QString::fromStdString(prefs_->value("units").text()).toUpper()) return;
    const double factor = newUnits == "MM" ? 25.4 : 1 / 25.4;
    bool ok = true;
    // Corregido (sección 14): con un editor abierto el original convierte los objetos pero no lo que está en el
    // editor, y al guardar lo editado queda en las unidades anteriores. Se cancela el cambio.
    const bool blockedByEditor = !reproduceOriginalBugs() && editorActive();
    if (blockedByEditor) {
        ui_->inform("[WARNING_NOTCL] " + tr_("Exit the editor before changing the units."));
        ok = false;
    } else if (!unitsAutoAnswer_) {
        QMessageBox box(ui_.get());
        box.setWindowTitle(tr_("Toggle Units"));
        box.setWindowIcon(QIcon(":/images/toggle_units32.png"));
        box.setIcon(QMessageBox::Question);
        box.setText(tr_("Changing the units of the project\nwill scale all objects.\n\nDo you want to continue?"));
        QPushButton* bOk = box.addButton(tr_("Ok"), QMessageBox::AcceptRole);
        box.addButton(tr_("Cancel"), QMessageBox::RejectRole);
        box.setDefaultButton(bOk);
        box.exec();
        ok = box.clickedButton() == bOk;
    } else {
        ok = *unitsAutoAnswer_;
    }
    double valX = 0, valY = 0;
    if (ok) {
        if (!noPref) {
            prefs_->readForm();
            scaleDefaults(factor);
            // defaults_write_form(fl_units=...): con unidades solo escribe la grilla (el resto ya lo escribió el
            // aviso de cada cambio).
            prefs_->writeFormField("global_gridx");
            prefs_->writeFormField("global_gridy");
            prefs_->set("units", JsonValue::string(newUnits.toStdString()));
            Q_EMIT prefs_->optionsToProject();  // on_options_app2project
        }
        const Units u = newUnits == "MM" ? Units::Millimeters : Units::Inches;
        for (FlatCAMObj* o : collection_->objects()) {
            o->convertUnits(u);
            objectChanged(o);  // las propiedades guardadas y el panel (build_ui)
        }
        // Corregido (sección 14): los parámetros que ya tiene Perforación también cambian de unidades (el original los
        // deja: con la tecla Q el G-code en pulgadas salía con las Z y los avances en mm).
        // Lo mismo con lo que ya tienen NCC, Paint, Isolation y Corte (con Q, una fresa de 2,4 mm pasaba a ser de 2,4").
        if (!reproduceOriginalBugs()) {
            scaleOpenToolUnits(factor);
        }
        // Error del original: con el área de trabajo encendida llama a draw_workspace(pagesize=...), que no tiene ese
        // parámetro (TypeError), y no sigue (corregido: vuelve a dibujar la hoja en las unidades nuevas).
        if (defBool("global_workspace")) {
            if (reproduceOriginalBugs()) return;
            deleteWorkspace();
            drawWorkspace();
        }
        // La grilla de la barra: global_gridx por el factor (la Y igual a la X si están enlazadas; así, con gridx,
        // también en el original). Corregido: si las preferencias ya se escalaron, la grilla también (el original la
        // escalaba dos veces) y la Y es la Y.
        const bool fixed = !reproduceOriginalBugs();
        const double gf = fixed && !noPref ? 1.0 : factor;
        valX = toFloatOr(prefs_->value("global_gridx")) * gf;
        valY = ui_->grid_gap_link_cb->isChecked()
                   ? valX
                   : toFloatOr(prefs_->value(fixed ? "global_gridy" : "global_gridx")) * gf;
        plotAll();
        setScreenUnits(newUnits);
        shouldWeSave_ = true;
        ui_->inform("[success] " + tr_("Converted units to") + ": " + newUnits);
    } else {
        toggleUnitsIgnore_ = true;  // deshacer el cambio de la opción
        // Error del original: pone la opción en las unidades NUEVAS (lo contrario de las guardadas) y después
        // defaults_read_form las toma, así que cancelar cambiaba las unidades sin convertir nada. Corregido: vuelve a
        // las guardadas.
        const QString saved = QString::fromStdString(prefs_->value("units").text()).toUpper();
        if (reproduceOriginalBugs()) radio->setValue(saved == "MM" ? QString("IN") : QString("MM"));
        else radio->setValue(saved == "IN" ? QString("IN") : QString("MM"));
        toggleUnitsIgnore_ = false;
        valX = toFloatOr(prefs_->value("global_gridx"));
        valY = toFloatOr(prefs_->value("global_gridy"));
        if (!blockedByEditor) ui_->inform("[WARNING_NOTCL] " + tr_("Cancelled."));
    }
    // defaults_read_form(): todas las opciones desde la pestaña, salvo la grilla.
    prefs_->readForm();
    prefs_->set("global_gridx", JsonValue::real(valX));
    prefs_->set("global_gridy", JsonValue::real(valY));
    const int dec = appDecimals();
    ui_->grid_gap_x_entry->setValue(valX, dec);
    ui_->grid_gap_y_entry->setValue(valY, dec);
}

void App::scaleOpenToolUnits(double factor) {
    if (excAreas_) excAreas_->scaleUnits(factor);  // las áreas de exclusión que usan todos los CNC Job
    if (drillingTool) drillingTool->scaleUnits(factor);
    if (nccTool) nccTool->scaleUnits(factor);
    if (paintTool) paintTool->scaleUnits(factor);
    if (isolationTool) isolationTool->scaleUnits(factor);
    if (cutoutTool) cutoutTool->scaleUnits(factor);
    // Las demás herramientas leen sus medidas de las preferencias al abrirse (setToolUi), que ya se
    // escalaron; la que está a la vista se vuelve a armar, si no seguiría con los números de antes.
    QWidget* shown = ui_->tool_scroll_area->widget();
    const std::vector<std::pair<QWidget*, std::function<void()>>> reload = {
        {solderPasteTool, [this] { solderPasteTool->setToolUi(); }},
        {transformTool, [this] { transformTool->setToolUi(); }},
        {filmTool, [this] { filmTool->setToolUi(); }},
        {panelizeTool, [this] { panelizeTool->setToolUi(); }},
        {dblsidedTool, [this] { dblsidedTool->setToolUi(); }},
        {cornersTool, [this] { cornersTool->setToolUi(); }},
        {calibrationTool, [this] { calibrationTool->setToolUi(); }},
        {fiducialsTool, [this] { fiducialsTool->setToolUi(); }},
        {thievingTool, [this] { thievingTool->setToolUi(); }},
        {extractDrillsTool, [this] { extractDrillsTool->setToolUi(); }},
        {punchTool, [this] { punchTool->setToolUi(); }},
        {qrcodeTool, [this] { qrcodeTool->setToolUi(); }},
        {rulesTool, [this] { rulesTool->setToolUi(); }},
        {invertTool, [this] { invertTool->setToolUi(); }},
        {etchTool, [this] { etchTool->setToolUi(); }},
    };
    for (const auto& [panel, setUi] : reload)
        if (panel && panel == shown) setUi();
}

void App::followLoadedUnits(const QString& oldUnits) {
    if (reproduceOriginalBugs()) return;
    const QString newUnits = appUnits();
    if (newUnits == oldUnits.toUpper()) {
        setScreenUnits(newUnits);
        return;
    }
    const double factor = newUnits == "MM" ? 25.4 : 1 / 25.4;
    for (FlatCAMObj* o : collection_->objects()) {
        o->convertUnits(appUnitsKind());
        objectChanged(o);
    }
    scaleOpenToolUnits(factor);
    if (defBool("global_workspace")) {
        deleteWorkspace();
        drawWorkspace();
    }
    const int dec = appDecimals();
    ui_->grid_gap_x_entry->setValue(toFloatOr(prefs_->value("global_gridx")), dec);
    ui_->grid_gap_y_entry->setValue(toFloatOr(prefs_->value("global_gridy")), dec);
    plotAll();
    setScreenUnits(newUnits);
    shouldWeSave_ = true;
    ui_->inform("[success] " + tr_("Converted units to") + ": " + newUnits);
}

void App::onImportPreferences(QString filename) {
    if (filename.isEmpty())
        filename = QFileDialog::getOpenFileName(ui_.get(), tr_("Import FlatCAM Preferences"), dataPath(),
                                                "Config File (*.FlatConfig);;All Files (*.*)");
    if (filename.isEmpty()) {
        ui_->inform("[WARNING_NOTCL] " + tr_("Cancelled."));
        return;
    }
    // Corregido: con un editor abierto lo editado quedaría en las unidades de antes; no se importa.
    if (!reproduceOriginalBugs() && editorActive()) {
        ui_->inform("[WARNING_NOTCL] " + tr_("Save the work in Editor and try again ..."));
        return;
    }
    const QString oldUnits = appUnits();
    prefs_->load(filename);
    followLoadedUnits(oldUnits);  // corregido: el original cambia las unidades sin convertir los objetos
    prefs_->onPreferencesEdited();
    ui_->inform("[success] " + tr_("Imported Defaults from") + ": " + filename);
}

bool App::onExportPreferences(QString filename) {
    if (filename.isEmpty()) {
        // str(datetime.today()).rpartition('.')[0] sin ':' ni '-', con '_' en vez del espacio: 20261109_183000.
        const QString date = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
        filename = QFileDialog::getSaveFileName(ui_.get(), tr_("Export FlatCAM Preferences"),
                                                dataPath() + "/preferences_" + date,
                                                "Config File .FlatConfig (*.FlatConfig);;All Files (*.*)");
    }
    if (filename.isEmpty()) {
        ui_->inform("[WARNING_NOTCL] " + tr_("Cancelled."));
        return false;
    }
    prefs_->readForm();
    if (!prefs_->write(filename)) {
        ui_->inform("[ERROR_NOTCL] " + tr_("Failed to write defaults to file.") + " " + filename);
        return false;
    }
    if (!defBool("global_open_style")) registerRecent("preferences", filename);  // file_opened
    ui_->inform("[success] " + tr_("Exported preferences to") + ": " + filename);
    return true;
}

double App::toFloatOr(const JsonValue& v, double def) { return toFloat(v).value_or(def); }

}  // namespace flatcam::gui
