#include "core/OriginalBugs.h"
#include "gui/objects/ObjectUIs.h"
#include "gui/Preferences.h"
#include <set>

#include <QTimer>
#include <QHeaderView>
#include <algorithm>
#include <cmath>

#include "gui/Translation.h"
#include "gui/tools/ClearingTools.h"
#include "gui/ToolsDatabase.h"
#include "gui/objects/CNCJobObject.h"
#include "gui/objects/FlatCAMObj.h"
#include "gui/objects/GeometryObject.h"
#include "gui/tools/ToolInfo.h"
#include "gui/widgets/FCComboBox.h"
#include "gui/widgets/FCCheckBox.h"

namespace flatcam::gui {

namespace {

constexpr int kDecimals = 4;  // App.decimals

QTableWidgetItem* item(const QString& text, Qt::ItemFlags flags) {
    auto* it = new QTableWidgetItem(text);
    it->setFlags(flags);
    return it;
}

QString fmt(double v) { return QString::number(v, 'f', kDecimals); }

}  // namespace

namespace {
/// Un número de las opciones (número o texto; de una lista separada por comas, el primero).
std::optional<double> optNum(const JsonValue& o, const char* k) {
    const JsonValue& v = o[k];
    if (v.isNumber()) return v.toDouble();
    if (v.isString()) {
        bool ok = false;
        const double d = QString::fromStdString(v.text()).split(',').value(0).trimmed().toDouble(&ok);
        if (ok) return d;
    }
    return std::nullopt;
}
void loadNum(FCDoubleSpinner* w, const JsonValue& o, const char* k, double f) {
    if (const auto v = optNum(o, k)) w->setValue(*v * f);
}
void loadBool(QCheckBox* w, const JsonValue& o, const char* k) {
    if (o[k].isBool()) w->setChecked(o[k].toBool());
}
void loadRadio(RadioSet* w, const JsonValue& o, const char* k) {
    if (o[k].isString()) w->setValue(QString::fromStdString(o[k].text()));
}
JsonValue numValue(double v) { return JsonValue::real(v); }
}  // namespace

void GerberObjectUI::loadOptions(const JsonValue& o, double f) {
    loadNum(bbmargin_entry, o, "bboxmargin", f);
    loadBool(bbrounded_cb, o, "bboxrounded");
    loadNum(noncopper_margin_entry, o, "noncoppermargin", f);
    loadBool(noncopper_rounded_cb, o, "noncopperrounded");
    loadBool(aperture_table_visibility_cb, o, "aperture_display");
}

void GerberObjectUI::saveOptions(JsonValue& o) const {
    o.set("bboxmargin", numValue(bbmargin_entry->value()));
    o.set("bboxrounded", JsonValue::boolean(bbrounded_cb->isChecked()));
    o.set("noncoppermargin", numValue(noncopper_margin_entry->value()));
    o.set("noncopperrounded", JsonValue::boolean(noncopper_rounded_cb->isChecked()));
    o.set("aperture_display", JsonValue::boolean(aperture_table_visibility_cb->isChecked()));
}

void ExcellonObjectUI::loadOptions(const JsonValue& o, double f) {
    loadNum(tooldia_entry, o, "tooldia", f);
    loadNum(slot_tooldia_entry, o, "slot_tooldia", f);
}

void ExcellonObjectUI::saveOptions(JsonValue& o) const {
    o.set("tooldia", numValue(tooldia_entry->value()));
    o.set("slot_tooldia", numValue(slot_tooldia_entry->value()));
}

void GeometryObjectUI::loadOptions(const JsonValue& o, double f) {
    loadNum(addtool_entry, o, "cnctooldia", f);
    loadBool(polish_cb, o, "polish");
    loadNum(polish_dia_entry, o, "polish_dia", f);
    loadNum(polish_pressure_entry, o, "polish_pressure", f);
    loadNum(polish_travelz_entry, o, "polish_travelz", f);
    loadNum(polish_margin_entry, o, "polish_margin", f);
    loadNum(polish_over_entry, o, "polish_overlap", 1.0);
    if (const auto m = optNum(o, "polish_method")) polish_method_combo->setIndexValue(static_cast<int>(*m));
    loadBool(exclusion_cb, o, "area_exclusion");
    loadRadio(area_shape_radio, o, "area_shape");
    loadRadio(strategy_radio, o, "area_strategy");
    loadNum(over_z_entry, o, "area_overz", f);
}

void GeometryObjectUI::saveOptions(JsonValue& o) const {
    o.set("cnctooldia", JsonValue::string(QString::number(addtool_entry->value(), 'g', 12).toStdString()));
    o.set("polish", JsonValue::boolean(polish_cb->isChecked()));
    o.set("polish_dia", numValue(polish_dia_entry->value()));
    o.set("polish_pressure", numValue(polish_pressure_entry->value()));
    o.set("polish_travelz", numValue(polish_travelz_entry->value()));
    o.set("polish_margin", numValue(polish_margin_entry->value()));
    o.set("polish_overlap", numValue(polish_over_entry->value()));
    o.set("polish_method", JsonValue::integer(polish_method_combo->currentIndex()));
    o.set("area_exclusion", JsonValue::boolean(exclusion_cb->isChecked()));
    o.set("area_shape", JsonValue::string(area_shape_radio->value().toString().toStdString()));
    o.set("area_strategy", JsonValue::string(strategy_radio->value().toString().toStdString()));
    o.set("area_overz", numValue(over_z_entry->value()));
}

GerberObjectUI::GerberObjectUI(QWidget* parent) : GerberObjectUIBase(parent) {
    setupUi();
    // set_ui: lo que depende del nivel (global_app_level).
    level->setText(appLevelLabel());
    for (QWidget* w : std::initializer_list<QWidget*>{apertures_table_label, aperture_table_visibility_cb, follow_cb})
        w->setVisible(!appLevelBasic());
    // on_follow_cb_click: se dibuja la geometría de seguimiento en vez de la sólida.
    // to_form con las opciones del objeto (gerber_* de las preferencias): faltaba y los campos quedaban en los del
    // panel generado (0,1 mm aunque la aplicación estuviera en pulgadas).
    bbmargin_entry->setValue(defNum("gerber_bboxmargin"));
    bbrounded_cb->setChecked(defBool("gerber_bboxrounded"));
    noncopper_margin_entry->setValue(defNum("gerber_noncoppermargin"));
    noncopper_rounded_cb->setChecked(defBool("gerber_noncopperrounded"));
    aperture_table_visibility_cb->setChecked(defBool("gerber_aperture_display"));
    connect(follow_cb, &QCheckBox::toggled, this, [this](bool on) {
        if (!obj_) return;
        obj_->setPlotFollow(on);
        if (onReplot) onReplot();
    });
    // on_solid_cb_click / on_multicolored_cb_click: se vuelve a dibujar.
    connect(solid_cb, &QCheckBox::toggled, this, [this](bool on) {
        if (!obj_) return;
        obj_->setPlotSolid(on);
        if (onReplot) onReplot();
    });
    connect(multicolored_cb, &QCheckBox::toggled, this, [this](bool on) {
        if (!obj_) return;
        obj_->setPlotMulticolored(on);
        if (onReplot) onReplot();
    });
    // on_mark_all_click: marca o desmarca todas las aperturas.
    connect(mark_all_cb, &QCheckBox::clicked, this, [this](bool on) {
        if (!obj_) return;
        for (int r = 0; r < apertures_table->rowCount(); ++r)
            if (auto* cb = qobject_cast<QCheckBox*>(apertures_table->cellWidget(r, 5))) {
                const QSignalBlocker block(cb);
                cb->setChecked(on);
                if (const QTableWidgetItem* it = apertures_table->item(r, 1))
                    obj_->setApertureMarked(it->text().toStdString(), on);
            }
        if (onReplot) onReplot();
    });
    // util_button: muestra u oculta las utilidades (caja delimitadora, regiones sin cobre).
    connect(util_button, &QPushButton::clicked, this, [this](bool on) { util_frame->setVisible(on); });
    connect(aperture_table_visibility_cb, &QCheckBox::toggled, this, [this](bool on) {
        // on_aperture_table_visibility_change: muestra la tabla (y la arma la primera vez); al esconderla desmarca
        // todas las aperturas (clear_plot_apertures) y esconde "Marcar todas".
        apertures_table->setVisible(on);
        mark_all_cb->setVisible(on);
        if (on && obj_) buildAperturesTable(*obj_);
        if (!on && obj_) {
            for (int r = 0; r < apertures_table->rowCount(); ++r)
                if (auto* cb = qobject_cast<QCheckBox*>(apertures_table->cellWidget(r, 5))) {
                    const QSignalBlocker block(cb);
                    cb->setChecked(false);
                }
            const QSignalBlocker block(mark_all_cb);
            mark_all_cb->setChecked(false);
            const bool hadMarks = !obj_->markedApertures().empty();
            obj_->clearMarkedApertures();
            if (hadMarks && onReplot) onReplot();
        }
    });
}

void GerberObjectUI::scaleUnits(double factor) {
    bbmargin_entry->setValue(bbmargin_entry->value() * factor);
    noncopper_margin_entry->setValue(noncopper_margin_entry->value() * factor);
}

void ExcellonObjectUI::scaleUnits(double factor) {
    tooldia_entry->setValue(tooldia_entry->value() * factor);
    slot_tooldia_entry->setValue(slot_tooldia_entry->value() * factor);
}

void GerberObjectUI::build(GerberObject& obj) {
    obj_ = &obj;
    if (!optionsLoaded_) {
        optionsLoaded_ = true;
        if (obj.projectData["options"].isObject()) loadOptions(obj.projectData["options"], 1.0);
    }
    name_entry->setText(obj.name());
    plot_cb->setChecked(obj.plotEnabled());
    const QSignalBlocker b1(solid_cb), b2(multicolored_cb), b3(follow_cb);
    follow_cb->setChecked(obj.plotFollow());
    solid_cb->setChecked(obj.plotSolid());
    multicolored_cb->setChecked(obj.plotMulticolored());
    apertures_table->setVisible(aperture_table_visibility_cb->isChecked());
    mark_all_cb->setVisible(aperture_table_visibility_cb->isChecked());
    if (aperture_table_visibility_cb->isChecked()) buildAperturesTable(obj);
}

void GerberObjectUI::buildAperturesTable(GerberObject& obj) {
    // GerberObject.build_ui: aperturas ordenadas por código numérico.
    std::vector<std::pair<int, const Aperture*>> sorted;
    for (const auto& [code, ap] : obj.gerber().apertures()) sorted.push_back({std::stoi(code), &ap});
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    apertures_table->setRowCount(static_cast<int>(sorted.size()));
    const auto sel = Qt::ItemIsSelectable | Qt::ItemIsEnabled;
    int row = 0;
    for (const auto& [code, ap] : sorted) {
        QString dim;
        if (ap->type == "R" || ap->type == "O") dim = fmt(ap->width) + ", " + fmt(ap->height);
        else if (ap->type == "P") dim = fmt(ap->diam) + ", " + fmt(ap->nVertices);
        apertures_table->setItem(row, 0, item(QString::number(row + 1), sel));
        apertures_table->setItem(row, 1, item(QString::number(code), Qt::ItemIsEnabled));
        apertures_table->setItem(row, 2, item(QString::fromStdString(ap->type), Qt::ItemIsEnabled));
        apertures_table->setItem(row, 3, item(ap->size ? fmt(*ap->size) : QString(), Qt::ItemIsEnabled));
        apertures_table->setItem(row, 4, item(dim, Qt::ItemIsEnabled));
        apertures_table->setItem(row, 5, item("", Qt::ItemIsEnabled));
        auto* mark = new FCCheckBox();
        mark->setLayoutDirection(Qt::RightToLeft);
        mark->setChecked(obj.markedApertures().count(std::to_string(code)) > 0);
        apertures_table->setCellWidget(row, 5, mark);
        // on_mark_cb_click_table: la apertura se marca en el canvas; "Marcar todas" sigue a las casillas.
        connect(mark, &QCheckBox::toggled, this, [this, code = code](bool on) {
            if (!obj_) return;
            obj_->setApertureMarked(std::to_string(code), on);
            bool all = apertures_table->rowCount() > 0;
            for (int r = 0; r < apertures_table->rowCount(); ++r)
                if (auto* cb = qobject_cast<QCheckBox*>(apertures_table->cellWidget(r, 5)); cb && !cb->isChecked())
                    all = false;
            const QSignalBlocker block(mark_all_cb);
            mark_all_cb->setChecked(all);
            if (onReplot) onReplot();
        });
        ++row;
    }
    apertures_table->selectColumn(0);
    apertures_table->resizeColumnsToContents();
    apertures_table->resizeRowsToContents();
    apertures_table->verticalHeader()->hide();
    apertures_table->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QHeaderView* h = apertures_table->horizontalHeader();
    h->setMinimumSectionSize(10);
    h->setDefaultSectionSize(70);
    h->setSectionResizeMode(0, QHeaderView::Fixed);
    h->resizeSection(0, 27);
    for (int c : {1, 2, 3}) h->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    h->setSectionResizeMode(4, QHeaderView::Stretch);
    h->setSectionResizeMode(5, QHeaderView::Fixed);
    h->resizeSection(5, 17);
    apertures_table->setColumnWidth(5, 17);
    apertures_table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    apertures_table->setSortingEnabled(false);
    apertures_table->setMinimumHeight(apertures_table->contentHeight());
    apertures_table->setMaximumHeight(apertures_table->contentHeight());
}

ExcellonObjectUI::ExcellonObjectUI(QWidget* parent) : ExcellonObjectUIBase(parent) {
    setupUi();
    // set_ui: lo que depende del nivel. to_form deja autoload_db como excellon_autoload_db.
    level->setText(appLevelLabel());
    autoload_db_cb->setChecked(defBool("excellon_autoload_db"));
    if (appLevelBasic()) {
        tools_table->setColumnHidden(4, true);
        tools_table->setColumnHidden(5, true);
        table_visibility_cb->setChecked(true);
        table_visibility_cb->hide();
        autoload_db_cb->setChecked(false);
        autoload_db_cb->hide();
    } else {
        tools_table->setColumnHidden(4, false);
        tools_table->setColumnHidden(5, false);
        table_visibility_cb->show();
        table_visibility_cb->setChecked(defBool("excellon_tools_table_display"));
        tools_table->setVisible(table_visibility_cb->isChecked());  // on_table_visibility_toggle
        autoload_db_cb->show();
    }
    connect(table_visibility_cb, &QCheckBox::toggled, this, [this](bool on) { tools_table->setVisible(on); });
    // on_toggle_rows: un clic en el encabezado elige todas las herramientas o ninguna (sin las 2 filas de totales).
    connect(tools_table->horizontalHeader(), &QHeaderView::sectionClicked, this, [this] {
        std::set<int> rows;
        for (const QModelIndex& i : tools_table->selectionModel()->selectedIndexes()) rows.insert(i.row());
        if (static_cast<int>(rows.size()) == tools_table->rowCount() - 2) tools_table->clearSelection();
        else tools_table->selectAll();
        onRowSelectionChange();
    });
    connect(solid_cb, &QCheckBox::toggled, this, [this](bool on) {
        if (!obj_) return;
        obj_->setPlotSolid(on);
        if (onReplot) onReplot();
    });
    connect(multicolored_cb, &QCheckBox::toggled, this, [this](bool on) {
        if (!obj_) return;
        obj_->setPlotMulticolored(on);
        if (onReplot) onReplot();
    });
    // util_button: muestra u oculta las utilidades (el fresado de agujeros y ranuras).
    connect(util_button, &QPushButton::clicked, this, [this](bool on) { util_frame->setVisible(on); });
    // on_autoload_db_toggled: es una opción de la aplicación (la usa Perforación al elegir el objeto).
    connect(autoload_db_cb, &QCheckBox::toggled, this,
            [](bool on) { setAppDefault("excellon_autoload_db", JsonValue::boolean(on)); });
    // to_form con las opciones del objeto (excellon_tooldia y excellon_slot_tooldia de las preferencias).
    tooldia_entry->setValue(defNum("excellon_tooldia"));
    slot_tooldia_entry->setValue(defNum("excellon_slot_tooldia"));
    connect(generate_milling_button, &QPushButton::clicked, this, [this] {
        if (onMill) onMill(false);
    });
    connect(generate_milling_slots_button, &QPushButton::clicked, this, [this] {
        if (onMill) onMill(true);
    });
    connect(tools_table, &QTableWidget::clicked, this, [this] { onRowSelectionChange(); });
}

std::vector<int> ExcellonObjectUI::selectedTools() const {
    // rows = set(...): las filas en orden creciente; las de los totales no se pueden elegir.
    std::set<int> rows;
    for (QTableWidgetItem* it : tools_table->selectedItems()) rows.insert(it->row());
    std::vector<int> ids;
    for (int r : rows) ids.push_back(tools_table->item(r, 0)->text().toInt());
    return ids;
}

void ExcellonObjectUI::onRowSelectionChange() {
    // on_row_selection_change: los botones de fresado según las herramientas elegidas tengan agujeros o ranuras.
    if (!obj_) return;
    std::set<int> rows;
    for (const QModelIndex& i : tools_table->selectionModel()->selectedIndexes()) rows.insert(i.row());
    const bool any = !rows.empty();
    bool drills = any, slots = any;
    for (int r : rows) {
        const QTableWidgetItem* it = tools_table->item(r, 1);
        if (!it) continue;
        const double rowDia = std::round(it->text().toDouble() * 1e4) / 1e4;  // dec_format
        for (const auto& [id, t] : obj_->excellon().drillTools()) {
            if (std::round(t.tooldia * 1e4) / 1e4 != rowDia) continue;
            if (t.drills.empty()) drills = false;
            if (t.slots.empty()) slots = false;
        }
    }
    tooldia_entry->setDisabled(!drills);
    generate_milling_button->setDisabled(!drills);
    slot_tooldia_entry->setDisabled(!slots);
    generate_milling_slots_button->setDisabled(!slots);
}

void ExcellonObjectUI::build(ExcellonObject& obj) {
    obj_ = &obj;
    if (!optionsLoaded_) {
        optionsLoaded_ = true;
        if (obj.projectData["options"].isObject()) loadOptions(obj.projectData["options"], 1.0);
    }
    name_entry->setText(obj.name());
    plot_cb->setChecked(obj.plotEnabled());
    {
        const QSignalBlocker b1(solid_cb), b2(multicolored_cb);
        solid_cb->setChecked(obj.plotSolid());
        multicolored_cb->setChecked(obj.plotMulticolored());
    }
    const auto& tools = obj.excellon().drillTools();
    std::vector<std::pair<int, double>> sorted;
    for (const auto& [id, t] : tools) sorted.push_back({id, t.tooldia});
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    tools_table->setRowCount(static_cast<int>(sorted.size()) + 2);
    const auto sel = Qt::ItemIsSelectable | Qt::ItemIsEnabled;
    int row = 0, totDrills = 0, totSlots = 0;
    bool hasDrills = false, hasSlots = false;
    const QColor fill = colorFromFlatCam("#C40000BF");  // excellon_plot_fill
    for (const auto& [id, dia] : sorted) {
        const ExcellonTool& t = tools.at(id);
        const int drills = static_cast<int>(t.drills.size()), slots = static_cast<int>(t.slots.size());
        totDrills += drills;
        totSlots += slots;
        hasDrills = hasDrills || drills > 0;
        hasSlots = hasSlots || slots > 0;
        tools_table->setItem(row, 0, item(QString::number(id), sel));
        tools_table->setItem(row, 1, item(fmt(dia), sel));
        tools_table->setItem(row, 2, item(QString::number(drills), Qt::ItemIsEnabled));
        tools_table->setItem(row, 3, item(slots > 0 ? QString::number(slots) : QString(), Qt::ItemIsEnabled));
        auto* color = item("", Qt::NoItemFlags);
        color->setBackground(fill);
        tools_table->setItem(row, 4, color);
        auto* plot = new FCCheckBox();
        plot->setLayoutDirection(Qt::RightToLeft);
        plot->setChecked(plot_cb->isChecked() && !obj.toolHidden(id));
        tools_table->setCellWidget(row, 5, plot);
        // on_plot_cb_click_table: muestra u oculta la herramienta.
        connect(plot, &QCheckBox::toggled, this, [this, id = id](bool on) {
            if (!obj_) return;
            obj_->setToolHidden(id, !on);
            if (onReplot) onReplot();
        });
        ++row;
    }
    // Filas de totales, en negrita y de color.
    QFont bold;
    bold.setBold(true);
    auto totals = [&](int r, const QString& label, int col, int count, const QColor& color) {
        for (int c = 0; c < 6; ++c) tools_table->setItem(r, c, item("", Qt::NoItemFlags));
        tools_table->setItem(r, 1, item(label, Qt::ItemIsEnabled));
        tools_table->setItem(r, col, item(QString::number(count), Qt::ItemIsEnabled));
        for (int c : {1, col}) {
            tools_table->item(r, c)->setForeground(color);
            tools_table->item(r, c)->setFont(bold);
        }
    };
    totals(row, tr_("Total Drills"), 2, totDrills, QColor(127, 0, 255));
    totals(row + 1, tr_("Total Slots"), 3, totSlots, QColor(0, 70, 255));
    tools_table->item(row + 1, 2)->setFont(bold);

    tools_table->selectColumn(0);
    tools_table->resizeColumnsToContents();
    tools_table->resizeRowsToContents();
    tools_table->verticalHeader()->hide();
    tools_table->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QHeaderView* h = tools_table->horizontalHeader();
    h->setMinimumSectionSize(10);
    h->setDefaultSectionSize(70);
    h->setSectionResizeMode(0, QHeaderView::Fixed);
    h->resizeSection(0, 20);
    h->setSectionResizeMode(1, QHeaderView::Stretch);
    h->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    h->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    h->setSectionResizeMode(4, QHeaderView::Fixed);
    h->resizeSection(4, 17);
    h->setSectionResizeMode(5, QHeaderView::Fixed);
    h->resizeSection(5, 17);
    tools_table->setColumnWidth(5, 17);
    tools_table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tools_table->setSortingEnabled(false);
    tools_table->setMinimumHeight(tools_table->contentHeight());
    tools_table->setMaximumHeight(tools_table->contentHeight());
    tooldia_entry->setDisabled(!hasDrills);
    generate_milling_button->setDisabled(!hasDrills);
    slot_tooldia_entry->setDisabled(!hasSlots);
    generate_milling_slots_button->setDisabled(!hasSlots);
    onRowSelectionChange();  // "update the milling section"
}

GeometryObjectUI::GeometryObjectUI(QWidget* parent) : GeometryObjectUIBase(parent) {
    setupUi();
    // set_ui: en Básico se esconden las columnas de desplazamiento y tipo y lo que agrega o borra herramientas; en
    // Avanzado el original no muestra nada a mano (lo que depende del postprocesador lo decide on_pp_changed).
    level->setText(appLevelLabel());
    const bool basic = appLevelBasic();
    geo_tools_table->setColumnHidden(2, basic);
    geo_tools_table->setColumnHidden(3, basic);
    for (QWidget* w : std::initializer_list<QWidget*>{addtool_entry_lbl, addtool_entry, search_and_add_btn, deltool_btn,
                                                      extracut_cb, e_cut_entry})
        w->setVisible(!basic);
    // FCTable(drag_drop=True) y rebuild_ui: las herramientas se renumeran en el orden de la tabla, pero la tabla no se
    // vuelve a armar (la columna oculta conserva los números viejos, como en el original).
    geo_tools_table->setDragDrop(true);
    connect(geo_tools_table, &FCTable::dragDropped, this, [this] {
        if (!obj_) return;
        if (auto t = reorderToolsByTable(geo_tools_table, 5, obj_->tools())) obj_->tools() = std::move(*t);
        // Corregido: la tabla se vuelve a armar con los números nuevos (si no, las filas apuntan a otras herramientas).
        if (!reproduceOriginalBugs())
            QTimer::singleShot(0, this, [this] {
                if (obj_) build(*obj_);
            });
    });
    // set_ui: los postprocesadores, con el nombre como tooltip; "default" es geometry_ppname_g.
    for (const QString& n : preprocessorNames()) {
        pp_geometry_name_cb->addItem(n);
        pp_geometry_name_cb->setItemData(pp_geometry_name_cb->count() - 1, n, Qt::ToolTipRole);
    }
    pp_geometry_name_cb->setValue("default");
    // to_form de las opciones geometry_* (faltaban: quedaban los valores fijos del panel, también en pulgadas).
    {
        bool ok = false;
        const double dia = defCsv("geometry_cnctooldia").split(',').value(0).trimmed().toDouble(&ok);
        if (ok) addtool_entry->setValue(dia);
    }
    polish_cb->setChecked(defBool("geometry_polish"));
    polish_dia_entry->setValue(defNum("geometry_polish_dia", polish_dia_entry->value()));
    polish_pressure_entry->setValue(defNum("geometry_polish_pressure", polish_pressure_entry->value()));
    polish_travelz_entry->setValue(defNum("geometry_polish_travelz", polish_travelz_entry->value()));
    polish_margin_entry->setValue(defNum("geometry_polish_margin", polish_margin_entry->value()));
    polish_over_entry->setValue(defNum("geometry_polish_overlap", polish_over_entry->value()));
    polish_method_combo->setIndexValue(defInt("geometry_polish_method"));  // FCComboBox2: por índice
    exclusion_cb->setChecked(defBool("geometry_area_exclusion"));
    area_shape_radio->setValue(defVariant("geometry_area_shape"));
    strategy_radio->setValue(defVariant("geometry_area_strategy"));
    over_z_entry->setValue(defNum("geometry_area_overz", over_z_entry->value()));
    connect(search_and_add_btn, &QPushButton::clicked, this, [this] { addTool(addtool_entry->value()); });
    connect(deltool_btn, &QPushButton::clicked, this, [this] { deleteTools(); });
    // set_ui del original: el menú del clic derecho de la tabla y el clic en su encabezado.
    geo_tools_table->addContextMenu(tr_("Pick from DB"), [this] { if (onAddFromDb) onAddFromDb(); }, ":/images/plus16.png");
    geo_tools_table->addContextMenu(tr_("Copy"), [this] { copyTools(); }, ":/images/copy16.png");
    geo_tools_table->addContextMenu(tr_("Delete"), [this] { deleteTools(); }, ":/images/trash16.png");
    connect(geo_tools_table->horizontalHeader(), &QHeaderView::sectionClicked, this, [this] { toggleAllRows(); });
    connect(addtool_from_db_btn, &QPushButton::clicked, this, [this] {
        if (onAddFromDb) onAddFromDb();
    });
    connect(generate_cnc_button, &QPushButton::clicked, this, [this] {
        if (onGenerateCnc) onGenerateCnc();
    });
    // ois_polish: "Agregar acabado" muestra sus parámetros.
    const std::vector<QWidget*> polish = {polish_dia_lbl,      polish_dia_entry,     polish_pressure_lbl,
                                                    polish_pressure_entry, polish_travelz_lbl, polish_travelz_entry,
                                                    polish_margin_lbl,   polish_margin_entry,  polish_over_lbl,
                                                    polish_over_entry,   polish_method_lbl,    polish_method_combo};
    for (QWidget* w : polish) w->setVisible(polish_cb->isChecked());
    connect(polish_cb, &QCheckBox::toggled, this, [polish](bool on) {
        for (QWidget* w : polish) w->setVisible(on);
    });
    connect(geo_tools_table, &QTableWidget::itemSelectionChanged, this, [this] {
        if (!muted_) updateUi();
    });
    // ui_connect: cada campo del formulario guarda en la herramienta de la fila actual.
    for (FCDoubleSpinner* w : {cutz_entry, maxdepth_entry, travelz_entry, cncfeedrate_entry, feedrate_z_entry,
                               feedrate_rapid_entry, e_cut_entry, dwelltime_entry})
        connect(w, &QDoubleSpinBox::valueChanged, this, [this] { formToStorage(); });
    connect(cncspindlespeed_entry, &QSpinBox::valueChanged, this, [this] { formToStorage(); });
    for (FCCheckBox* w : {mpass_cb, dwell_cb, extracut_cb})
        connect(w, &QCheckBox::toggled, this, [this] { formToStorage(); });
    connect(extracut_cb, &QCheckBox::toggled, this, [this](bool on) { e_cut_entry->setDisabled(!on); });
    // update_common_param_in_storage
    connect(toolchangeg_cb, &QCheckBox::toggled, this, [this] { commonToStorage(); });
    for (FCDoubleSpinner* w : {toolchangez_entry, endz_entry})
        connect(w, &QDoubleSpinBox::valueChanged, this, [this] { commonToStorage(); });
    connect(endxy_entry, &QLineEdit::editingFinished, this, [this] { commonToStorage(); });
    connect(pp_geometry_name_cb, &QComboBox::currentTextChanged, this, [this] {
        commonToStorage();
        onPpChanged(muted_);
    });
    // Faltaban en el port: on_tool_edit (el diámetro escrito en la tabla), on_offset_value_edited,
    // update_cutz (la punta y el ángulo de la V) y on_apply_param_to_all_clicked.
    oldCutz_ = defNum("geometry_cutz");
    connect(multicolored_cb, &QCheckBox::toggled, this, [this](bool on) {
        if (!obj_) return;
        obj_->setPlotMulticolored(on);
        if (onToolsChanged) onToolsChanged();
    });
    // on_cut_z_changed: la Z escrita a mano (no la calculada para la V, con el campo deshabilitado).
    connect(cutz_entry, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        if (!muted_ && cutz_entry->isEnabled()) oldCutz_ = v;
    });
    connect(geo_tools_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* it) { onToolEdit(it); });
    connect(tool_offset_entry, &QDoubleSpinBox::valueChanged, this, [this] { onOffsetValueEdited(); });
    for (FCDoubleSpinner* w : {tipdia_entry, tipangle_entry})
        connect(w, &QDoubleSpinBox::valueChanged, this, [this] {
            if (!muted_) updateCutz();
        });
    connect(apply_param_to_all, &QPushButton::clicked, this, [this] { applyParamToAll(); });
}

void GeometryObjectUI::scaleUnits(double factor) {
    for (FCDoubleSpinner* w : {addtool_entry, polish_dia_entry, polish_pressure_entry, polish_travelz_entry,
                               polish_margin_entry, over_z_entry})
        w->setValue(w->value() * factor);
}

void GeometryObjectUI::onToolEdit(QTableWidgetItem* item) {
    if (muted_ || !obj_ || !item || item->column() != 1) return;
    const int row = item->row();
    bool ok = false;
    double d = item->text().toDouble(&ok);
    if (!ok) d = QString(item->text()).replace(',', '.').toDouble(&ok);
    if (!ok) {
        if (inform) inform("[ERROR_NOTCL] " + tr_("Wrong value format entered, use a number."));
        QTimer::singleShot(0, this, [this] {
            if (obj_) build(*obj_);
        });
        return;
    }
    auto it = obj_->tools().find(toolAt(row));
    if (it == obj_->tools().end()) return;
    it->second.tooldia = QString::number(d, 'f', kDecimals).toDouble();
    if (inform) inform("[success] " + tr_("Tool was edited in Tool Table."));
    // builduiSig: la tabla se vuelve a armar (no dentro de la señal del elemento que se está editando).
    QTimer::singleShot(0, this, [this] {
        if (obj_) build(*obj_);
    });
}

void GeometryObjectUI::onCellWidgetChange(QComboBox* cw) {
    // on_tooltable_cellwidget_change: el desplazamiento, el tipo y la forma de la fila del combo.
    if (muted_ || !obj_) return;
    int row = -1, col = -1;
    for (int r = 0; r < geo_tools_table->rowCount() && row < 0; ++r)
        for (int c = 2; c <= 4; ++c)
            if (geo_tools_table->cellWidget(r, c) == cw) row = r, col = c;
    if (row < 0) return;
    auto it = obj_->tools().find(toolAt(row));
    if (it == obj_->tools().end()) return;
    GeometryTool& t = it->second;
    const QString txt = cw->currentText();
    auto* typeCombo = qobject_cast<QComboBox*>(geo_tools_table->cellWidget(row, 3));
    auto* shapeCombo = qobject_cast<QComboBox*>(geo_tools_table->cellWidget(row, 4));
    if (col == 2) {
        t.offset = txt;
        const bool custom = txt == "Custom";
        tool_offset_entry->setVisible(custom);
        tool_offset_lbl->setVisible(custom);
        if (!custom) t.offsetValue = 0.0;
    } else if (col == 3) {
        // Con la punta en V el trayecto es siempre "Iso".
        if (shapeCombo && shapeCombo->currentText() == "V") {
            t.type = "Iso";
            if (typeCombo) typeCombo->setCurrentIndex(typeCombo->findText("Iso"));
        } else {
            t.type = txt;
        }
    } else {
        t.toolType = txt;
        if (txt == "V") {
            if (typeCombo) typeCombo->setCurrentIndex(typeCombo->findText("Iso"));
        } else {
            cutz_entry->setValue(oldCutz_);
        }
    }
    if (shapeCombo) updateVShape(shapeCombo->currentText());
}

void GeometryObjectUI::updateVShape(const QString& toolType) {
    // ui_update_v_shape
    const bool v = toolType == "V";
    for (QWidget* w : std::initializer_list<QWidget*>{tipdialabel, tipdia_entry, tipanglelabel, tipangle_entry})
        w->setVisible(v);
    cutz_entry->setDisabled(v);
    if (v) updateCutz();
}

double GeometryObjectUI::clampVCut(double cut) const {
    // Con la punta más grande que la fresa la cuenta da una Z positiva: el campo (máximo 0) muestra 0 y el G-code,
    // con la Z controlada (positiva a negativa), cortaba hondo. Corregido (sección 14): queda en 0, lo que se ve.
    return (!reproduceOriginalBugs() && cut > 0) ? 0.0 : cut;
}

void GeometryObjectUI::updateCutz() {
    // update_cutz: la Z de corte de la fila actual según la punta y el ángulo de la V.
    if (!obj_) return;
    const int row = geo_tools_table->currentRow();
    const QTableWidgetItem* uidItem = geo_tools_table->item(row, 5);
    const QTableWidgetItem* diaItem = geo_tools_table->item(row, 1);
    if (!uidItem || !diaItem) return;
    const double halfAngle = tipangle_entry->value() / 2.0 * M_PI / 180.0;
    const double tanHalf = std::tan(halfAngle);
    double cut = 0;
    if (tanHalf == 0) {
        // Con el ángulo 0 el original toma old_cutz y le cambia el signo (una Z de corte positiva). Corregido (sección
        // 14): queda la Z de antes.
        cut = reproduceOriginalBugs() ? -oldCutz_ : oldCutz_;
    } else {
        cut = (diaItem->text().toDouble() - tipdia_entry->value()) / (2.0 * tanHalf);
        cut = clampVCut(QString::number(cut, 'f', kDecimals).toDouble() * -1.0);
    }
    cutz_entry->setValue(cut);
    auto it = obj_->tools().find(uidItem->text().toInt());
    if (it != obj_->tools().end()) {
        it->second.data.cutZ = cut;
        it->second.vtipDia = tipdia_entry->value();  // la punta y el ángulo que dieron esta Z
        it->second.vtipAngle = tipangle_entry->value();
    }
}

void GeometryObjectUI::onOffsetValueEdited() {
    // on_offset_value_edited: el desplazamiento propio de las herramientas elegidas.
    if (muted_ || !obj_) return;
    for (int r : selectedRows()) {
        auto it = obj_->tools().find(toolAt(r));
        if (it != obj_->tools().end()) it->second.offsetValue = tool_offset_entry->value();
    }
}

void GeometryObjectUI::applyParamToAll() {
    // on_apply_param_to_all_clicked: los parámetros de la fila actual (o la primera) en todas las herramientas.
    if (!obj_ || geo_tools_table->rowCount() == 0) return;
    int row = geo_tools_table->currentRow();
    if (row < 0) row = 0;
    const QTableWidgetItem* diaItem = geo_tools_table->item(row, 1);
    const double dia = diaItem ? diaItem->text().toDouble() : 0.0;
    auto text = [this, row](int col) {
        const auto* c = qobject_cast<QComboBox*>(geo_tools_table->cellWidget(row, col));
        return c ? c->currentText() : QString();
    };
    const QString offset = text(2), type = text(3), toolType = text(4);
    for (auto& [uid, t] : obj_->tools()) {
        // Corregido (sección 14): el original copia también el diámetro de la fila, y todas las herramientas quedan
        // del mismo diámetro (la tabla, que no se vuelve a armar, sigue mostrando los de antes).
        if (reproduceOriginalBugs()) t.tooldia = dia;
        t.offset = offset;
        t.type = type;
        t.toolType = toolType;
        t.offsetValue = tool_offset_entry->value();
        formToTool(t);
    }
    if (!reproduceOriginalBugs()) build(*obj_);
}

int GeometryObjectUI::toolAt(int row) const {
    const QTableWidgetItem* it = geo_tools_table->item(row, 5);
    return it ? it->text().toInt() : -1;
}

std::vector<int> GeometryObjectUI::selectedRows() const {
    std::vector<int> rows;
    for (const QTableWidgetItem* it : geo_tools_table->selectedItems())
        if (std::find(rows.begin(), rows.end(), it->row()) == rows.end()) rows.push_back(it->row());
    std::sort(rows.begin(), rows.end());
    return rows;
}

std::vector<int> GeometryObjectUI::toolsForCnc() const {
    std::vector<int> ids;
    for (int r : selectedRows()) ids.push_back(toolAt(r));
    if (ids.empty() && geo_tools_table->rowCount() == 1) ids.push_back(toolAt(0));
    return ids;
}

void GeometryObjectUI::build(GeometryObject& obj) {
    obj_ = &obj;
    if (!optionsLoaded_) {
        optionsLoaded_ = true;
        if (obj.projectData["options"].isObject()) loadOptions(obj.projectData["options"], 1.0);
    }
    muted_ = true;
    name_entry->setText(obj.name());
    plot_cb->setChecked(obj.plotEnabled());
    {
        const QSignalBlocker block(multicolored_cb);
        multicolored_cb->setChecked(obj.plotMulticolored());
    }
    auto& tools = obj.tools();
    geo_tools_table->setRowCount(static_cast<int>(tools.size()));
    int row = 0;
    auto combo = [](const QStringList& options, const QString& value) {
        auto* c = new FCComboBox();
        c->addItems(options);
        const int idx = c->findText(value);
        c->setCurrentIndex(idx < 0 ? 0 : idx);
        return c;
    };
    for (const auto& [uid, t] : tools) {
        geo_tools_table->setItem(row, 0, item(QString::number(row + 1), Qt::ItemIsSelectable | Qt::ItemIsEnabled));
        // La columna del diámetro se puede editar (build_ui la habilita al final).
        geo_tools_table->setItem(row, 1, item(fmt(t.tooldia), Qt::ItemIsSelectable | Qt::ItemIsEditable | Qt::ItemIsEnabled));
        geo_tools_table->setCellWidget(row, 2, combo({"Path", "In", "Out", "Custom"}, t.offset));
        geo_tools_table->setCellWidget(row, 3, combo({"Iso", "Rough", "Finish"}, t.type));
        geo_tools_table->setCellWidget(row, 4, combo({"C1", "C2", "C3", "C4", "B", "V"}, t.toolType));
        for (int c = 2; c <= 4; ++c) {
            auto* cw = static_cast<QComboBox*>(geo_tools_table->cellWidget(row, c));
            connect(cw, &QComboBox::currentIndexChanged, this, [this, cw] { onCellWidgetChange(cw); });
        }
        geo_tools_table->setItem(row, 5, new QTableWidgetItem(QString::number(uid)));
        auto* plot = new FCCheckBox();
        plot->setLayoutDirection(Qt::RightToLeft);
        plot->setChecked(plot_cb->isChecked() && !obj.toolHidden(uid));
        geo_tools_table->setCellWidget(row, 6, plot);
        connect(plot, &QCheckBox::toggled, this, [this, uid = uid](bool on) {
            if (!obj_) return;
            obj_->setToolHidden(uid, !on);
            if (onToolsChanged) onToolsChanged();
        });
        ++row;
    }
    geo_tools_table->resizeColumnsToContents();
    geo_tools_table->resizeRowsToContents();
    geo_tools_table->verticalHeader()->hide();
    geo_tools_table->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QHeaderView* h = geo_tools_table->horizontalHeader();
    h->setMinimumSectionSize(10);
    h->setDefaultSectionSize(70);
    h->setSectionResizeMode(0, QHeaderView::Fixed);
    h->resizeSection(0, 20);
    h->setSectionResizeMode(1, QHeaderView::Stretch);
    h->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    h->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    h->setSectionResizeMode(4, QHeaderView::Fixed);
    h->setSectionResizeMode(6, QHeaderView::Fixed);
    h->resizeSection(4, 17);  // así en el original (pisa el 40 de la línea anterior)
    geo_tools_table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    geo_tools_table->setColumnWidth(0, 20);
    geo_tools_table->setColumnWidth(4, 40);
    geo_tools_table->setColumnWidth(6, 17);
    geo_tools_table->setMinimumHeight(geo_tools_table->contentHeight());
    geo_tools_table->setMaximumHeight(geo_tools_table->contentHeight());
    geo_tools_table->setColumnHidden(6, false);  // multigeo
    // select_tools_table_row(0, clearsel=True) + update_ui()
    geo_tools_table->clearSelection();
    if (row > 0) geo_tools_table->selectRow(0);
    muted_ = false;
    updateUi();
    e_cut_entry->setDisabled(!extracut_cb->isChecked());
}

void GeometryObjectUI::updateUi() {
    if (!obj_) return;
    const std::vector<int> rows = selectedRows();
    // Color de get_fg_blue() (fgBlue: en el original siempre '#7777FF', por is_theme_black sin llamar).
    auto label = [this](const QString& what) {
        tool_data_label->setText(QString("<b>%1: <font color=\"%3\">%2</font></b>").arg(tr_("Parameters for"), what, fgBlue()));
    };
    if (rows.empty()) {
        generate_cnc_button->setDisabled(true);
        label(tr_("No Tool Selected"));
        return;
    }
    generate_cnc_button->setDisabled(false);
    if (rows.size() == 1) label(QString("%1 %2").arg(tr_("Tool")).arg(toolAt(rows.front())));
    else label(tr_("Multiple Tools"));
    muted_ = true;
    for (int r : rows) {
        auto it = obj_->tools().find(toolAt(r));
        if (it == obj_->tools().end()) continue;
        // ui_update_v_shape: con herramienta en V se muestran la punta y el ángulo y la Z de corte se calcula
        // (update_cutz, con los valores que tenga el formulario en ese momento, como el original).
        const QComboBox* tt = qobject_cast<QComboBox*>(geo_tools_table->cellWidget(r, 4));
        const bool vShape = tt && tt->currentText() == "V";
        for (QWidget* w : std::initializer_list<QWidget*>{tipdialabel, tipdia_entry, tipanglelabel, tipangle_entry})
            w->setVisible(vShape);
        cutz_entry->setDisabled(vShape);
        if (vShape) {
            // Con la punta y el ángulo de ESTA herramienta (el formulario todavía tiene los de la anterior; en el
            // original update_form vuelve a disparar update_cutz con los nuevos).
            const double halfAngle = it->second.vtipAngle / 2.0 * M_PI / 180.0;
            const double cut = (it->second.tooldia - it->second.vtipDia) / (2.0 * std::tan(halfAngle));
            if (std::isfinite(cut)) it->second.data.cutZ = clampVCut(QString::number(cut, 'f', 4).toDouble() * -1.0);
        }
        const GeometryTool& t = it->second;
        const GeometryToolSettings& d = t.data;
        cutz_entry->setValue(d.cutZ);
        tipdia_entry->setValue(t.vtipDia);
        tipangle_entry->setValue(t.vtipAngle);
        mpass_cb->setChecked(d.multidepth);
        maxdepth_entry->setValue(d.depthPerPass);
        travelz_entry->setValue(d.travelZ);
        cncfeedrate_entry->setValue(d.feedrate);
        feedrate_z_entry->setValue(d.feedrateZ);
        feedrate_rapid_entry->setValue(d.feedrateRapid);
        cncspindlespeed_entry->setValue(static_cast<int>(d.spindleSpeed));
        dwell_cb->setChecked(d.dwell);
        dwelltime_entry->setValue(d.dwellTime);
        extracut_cb->setChecked(d.extracut);
        e_cut_entry->setValue(d.extracutLength);
        toolchangeg_cb->setChecked(t.toolchange);
        toolchangez_entry->setValue(d.toolchangeZ);
        endz_entry->setValue(d.endZ);
        endxy_entry->setText(d.endXY ? QString("%1, %2").arg((*d.endXY)[0]).arg((*d.endXY)[1]) : QString("None"));
        pp_geometry_name_cb->setValue(t.ppname);
        tool_offset_entry->setValue(t.offsetValue);
    }
    muted_ = false;
    onPpChanged(true);
}

void GeometryObjectUI::addTool(double diaIn) {
    if (!obj_) return;
    auto say = [this](const QString& m) {
        if (inform) inform(m);
    };
    if (diaIn == 0) {
        build(*obj_);
        say("[WARNING_NOTCL] " + tr_("Please enter a tool diameter with non-zero value, in Float format."));
        return;
    }
    const double dia = std::round(diaIn * 1e4) / 1e4;
    auto& tools = obj_->tools();
    const int uid = tools.empty() ? 1 : tools.rbegin()->first + 1;
    // on_tool_default_add: copia de la última herramienta (o la de fábrica), con el diámetro nuevo.
    auto defaultAdd = [&] {
        GeometryTool t;
        if (!tools.empty()) {
            t = tools.rbegin()->second;
            if (t.solidGeometry.empty()) t.solidGeometry = obj_->solidGeometry();
        } else {
            t = defaultGeometryTool();
            t.solidGeometry = obj_->solidGeometry();
        }
        t.tooldia = dia;
        tools[uid] = t;
        say("[success] " + tr_("Tool added in Tool Table."));
        build(*obj_);
        if (onToolsChanged) onToolsChanged();
    };
    JsonValue db;
    QString error;
    if (!ToolsDatabase::load(ToolsDatabase::fileName(dataPath), db, error)) {
        say("[ERROR] " + tr_(error.startsWith("Could") ? "Could not load Tools DB file." : "Failed to parse Tools DB file."));
        defaultAdd();
        return;
    }
    // El original deja offset, tipo y forma de la ÚLTIMA herramienta recorrida de la base y, por la tolerancia, copia
    // los tools_iso*. Corregido: los de la herramienta encontrada y siempre los tools_mill_* (de fresado).
    int found = 0;
    std::optional<double> updated;
    JsonValue match, last;
    std::string prefix;
    for (const auto& [id, t] : db.members()) {
        last = t;
        const JsonValue& d = t["data"];
        if (!(d["tool_target"].isNumber() && d["tool_target"].toDouble() == 1)) continue;  // Fresado
        const double dbDia = t["tooldia"].toDouble();
        if (dia == dbDia) {
            ++found;
            match = t;
            prefix = "tools_mill_";
        } else if (d["tol_max"].toDouble() >= dia && dia >= d["tol_min"].toDouble()) {
            ++found;
            match = t;
            updated = dbDia;
            prefix = reproduceOriginalBugs() ? "tools_iso" : "tools_mill_";
        }
    }
    if (found == 0) {
        say("[WARNING_NOTCL] " + tr_("Tool not in Tools Database. Adding a default tool."));
        defaultAdd();
        return;
    }
    if (found > 1) {
        say("[WARNING_NOTCL] " + tr_("Cancelled.\nMultiple tools for one tool diameter found in Tools Database."));
        return;
    }
    ClearingTool ct;
    ct.geo = defaultGeometryTool();
    ToolsDatabase::applyTo(match, ct, prefix);
    ct.geo.tooldia = updated ? *updated : dia;
    const JsonValue& from = reproduceOriginalBugs() ? last : match;
    ct.geo.offset = QString::fromStdString(from["offset"].text());
    ct.geo.offsetValue = from["offset_value"].toDouble();
    ct.geo.type = QString::fromStdString(from["type"].text());
    ct.geo.toolType = QString::fromStdString(from["tool_type"].text());
    ct.geo.solidGeometry = obj_->solidGeometry();
    tools[uid] = ct.geo;
    build(*obj_);
    for (int r = 0; r < geo_tools_table->rowCount(); ++r)
        if (toolAt(r) == uid) geo_tools_table->selectRow(r);
    say("[success] " + tr_("New tool added to Tool Table from Tools Database."));
    if (onToolsChanged) onToolsChanged();
}

void GeometryObjectUI::deleteTools() {
    if (!obj_) return;
    const std::vector<int> rows = selectedRows();
    if (rows.empty()) {
        if (inform) inform("[WARNING_NOTCL] " + tr_("Failed. Select a tool to delete."));
        return;
    }
    std::vector<int> ids;
    for (int r : rows) ids.push_back(toolAt(r));
    for (int id : ids) {
        if (obj_->tools().size() == 1) obj_->solidGeometry() = obj_->tools().begin()->second.solidGeometry;
        obj_->tools().erase(id);
    }
    build(*obj_);
    if (inform) inform("[success] " + tr_("Tool was deleted in Tool Table."));
    if (onToolsChanged) onToolsChanged();
}

void GeometryObjectUI::copyTools() {
    if (!obj_) return;
    const std::vector<int> rows = selectedRows();
    if (rows.empty()) {
        if (inform) inform("[WARNING_NOTCL] " + tr_("Failed. Select a tool to copy."));
        return;
    }
    std::vector<int> ids;
    for (int r : rows) ids.push_back(toolAt(r));
    auto& tools = obj_->tools();
    int maxUid = tools.empty() ? 0 : tools.rbegin()->first;
    for (int id : ids) {
        auto it = tools.find(id);
        if (it != tools.end()) tools[++maxUid] = it->second;
    }
    build(*obj_);
    if (inform) inform("[success] " + tr_("Tool was copied in Tool Table."));
    if (onToolsChanged) onToolsChanged();
}

void GeometryObjectUI::toggleAllRows() {
    std::set<int> rows;
    for (const QModelIndex& i : geo_tools_table->selectionModel()->selectedIndexes()) rows.insert(i.row());
    const bool all = static_cast<int>(rows.size()) != geo_tools_table->rowCount();
    if (all) geo_tools_table->selectAll();
    else geo_tools_table->clearSelection();
    // Como el original: el rótulo se escribe después de la selección, así que gana sobre el de la fila elegida.
    tool_data_label->setText(QString("<b>%1: <font color=\"%3\">%2</font></b>")
                                 .arg(tr_("Parameters for"), all ? tr_("Multiple Tools") : tr_("No Tool Selected"), fgBlue()));
}

void GeometryObjectUI::formToStorage() {
    if (muted_ || !obj_ || geo_tools_table->rowCount() == 0) return;
    // gui_form_to_storage: solo la herramienta de la fila actual (o la primera).
    int row = geo_tools_table->currentRow();
    if (row < 0) row = 0;
    auto it = obj_->tools().find(toolAt(row));
    if (it == obj_->tools().end()) return;
    GeometryTool& t = it->second;
    formToTool(t);
    if (const auto* c = qobject_cast<QComboBox*>(geo_tools_table->cellWidget(row, 2))) t.offset = c->currentText();
    if (const auto* c = qobject_cast<QComboBox*>(geo_tools_table->cellWidget(row, 3))) t.type = c->currentText();
    if (const auto* c = qobject_cast<QComboBox*>(geo_tools_table->cellWidget(row, 4))) t.toolType = c->currentText();
    t.offsetValue = tool_offset_entry->value();
}

void GeometryObjectUI::formToTool(GeometryTool& t) {
    GeometryToolSettings& d = t.data;
    d.cutZ = cutz_entry->value();
    t.vtipDia = tipdia_entry->value();
    t.vtipAngle = tipangle_entry->value();
    d.multidepth = mpass_cb->isChecked();
    d.depthPerPass = maxdepth_entry->value();
    d.travelZ = travelz_entry->value();
    d.feedrate = cncfeedrate_entry->value();
    d.feedrateZ = feedrate_z_entry->value();
    d.feedrateRapid = feedrate_rapid_entry->value();
    d.spindleSpeed = cncspindlespeed_entry->value();
    d.dwell = dwell_cb->isChecked();
    d.dwellTime = dwelltime_entry->value();
    d.extracut = extracut_cb->isChecked();
    d.extracutLength = e_cut_entry->value();
}

void GeometryObjectUI::commonToStorage() {
    if (muted_ || !obj_) return;
    const auto xy = endxy_entry->evaluated();
    for (auto& [uid, t] : obj_->tools()) {
        t.toolchange = toolchangeg_cb->isChecked();
        t.data.toolchangeZ = toolchangez_entry->value();
        t.data.endZ = endz_entry->value();
        if (xy && xy->size() == 2) t.data.endXY = std::array<double, 2>{(*xy)[0], (*xy)[1]};
        else t.data.endXY.reset();
        t.ppname = pp_geometry_name_cb->currentText();
    }
}

void GeometryObjectUI::onPpChanged(bool fromBuild) {
    // on_pp_changed.
    const QString pp = pp_geometry_name_cb->currentText().toLower();
    if (pp == "hpgl") {
        // El plotter no tiene profundidad: sin pasadas múltiples y con cambio de herramienta (SPn).
        // Corregido: pasar de hpgl a hpgl (o recargar) no pisa lo guardado con las casillas ya forzadas.
        if (reproduceOriginalBugs() || !wasHpgl_) {
            oldPpState_ = mpass_cb->isChecked();
            oldToolchangeState_ = toolchangeg_cb->isChecked();
        }
        wasHpgl_ = true;
        mpass_cb->setChecked(false);
        mpass_cb->setDisabled(true);
        toolchangeg_cb->setChecked(true);
        toolchangeg_cb->setDisabled(true);
    } else {
        // Al abrir el panel (fromBuild) el original ya restauró estos valores antes de cargar los de la herramienta.
        // El original las restaura en cada cambio de postprocesador (aunque el anterior no fuera hpgl) y así
        // apaga la profundidad múltiple y el cambio de herramienta del usuario; corregido: solo al salir de hpgl.
        if (!fromBuild && (reproduceOriginalBugs() || wasHpgl_)) {
            mpass_cb->setChecked(oldPpState_);
            toolchangeg_cb->setChecked(oldToolchangeState_);
        }
        wasHpgl_ = false;
        mpass_cb->setDisabled(false);
        toolchangeg_cb->setDisabled(false);
    }
    const bool probe = pp.contains("toolchange_probe");
    for (QWidget* w : std::initializer_list<QWidget*>{pdepth_entry, pdepth_label, feedrate_probe_entry, feedrate_probe_label})
        w->setVisible(probe);
    const bool rapid = pp.contains("marlin") || pp.contains("custom");
    fr_rapidlabel->setVisible(rapid);
    feedrate_rapid_entry->setVisible(rapid);
    const bool laser = pp.contains("laser");
    cutzlabel->setVisible(!laser);
    cutz_entry->setVisible(!laser);
    mpass_cb->setVisible(!laser);
    maxdepth_entry->setVisible(!laser);
    frzlabel->setVisible(!laser);
    feedrate_z_entry->setVisible(!laser);
    dwell_cb->setVisible(!laser);
    dwelltime_entry->setVisible(!laser);
    if (laser && pp.contains("marlin")) {
        travelzlabel->setText(tr_("Focus Z") + ":");
        endz_label->show();
        endz_entry->show();
    } else if (laser) {
        travelzlabel->hide();
        travelz_entry->hide();
        endz_label->hide();
        endz_entry->hide();
    } else {
        travelzlabel->setText(tr_("Travel Z") + ":");
        travelzlabel->show();
        travelz_entry->show();
        endz_label->show();
        endz_entry->show();
        // El original muestra el rótulo del offset (y falla al mostrar `offset_entry`, que no existe).
        tool_offset_lbl->show();
    }
    spindle_label->setText((laser ? tr_("Laser Power") : tr_("Spindle speed")) + ":");
}

CNCObjectUI::CNCObjectUI(QWidget* parent) : CNCObjectUIBase(parent) {
    setupUi();
    connect(export_gcode_button, &QPushButton::clicked, this, [this] {
        if (onExport) onExport();
    });
    connect(review_gcode_button, &QToolButton::clicked, this, [this] {
        if (onReview) onReview();
    });
    connect(editor_button, &QPushButton::clicked, this, [this] {
        if (onEdit) onEdit();
    });
    // Agregado del port: el botón del simulador, debajo del del editor de G-code (fila 5 de la grilla, que está libre).
    simulate_button = new QPushButton(tr_("Simulator"));
    simulate_button->setToolTip(tr_("Play the G-code of this job in a simulator (estimated time)."));
    { QFont f = simulate_button->font(); f.setBold(true); simulate_button->setFont(f); }
    connect(simulate_button, &QPushButton::clicked, this, [this] {
        if (onSimulate) onSimulate();
    });
    if (QLayout* top = editor_button->parentWidget() ? editor_button->parentWidget()->layout() : nullptr)
        for (auto* grid : top->findChildren<QGridLayout*>())
            if (grid->indexOf(editor_button) >= 0) {
                grid->addWidget(simulate_button, 5, 0, 1, 3);
                break;
            }
}

void CNCObjectUI::build(CNCJobObject& obj) {
    name_entry->setText(obj.name());
    plot_cb->setChecked(obj.plotEnabled());
    {
        const QSignalBlocker b1(cncplot_method_combo), b2(annotation_cb);
        cncplot_method_combo->setValue(obj.plotKind());
        annotation_cb->setChecked(obj.annotations());
    }
    // on_updateplot_button_click (el tipo de dibujo) y on_annotation_change; una sola vez por panel (el panel es
    // del objeto).
    if (!property("plotKindConnected").toBool()) {
        setProperty("plotKindConnected", true);
        CNCJobObject* o = &obj;
        connect(updateplot_button, &QPushButton::clicked, this, [this, o] {
            o->setPlotKind(cncplot_method_combo->value().toString());
            if (onReplot) onReplot();
        });
        // cncplot_method_combo.activated_custom -> on_plot_kind_change: redibuja con el tipo elegido.
        connect(cncplot_method_combo, &RadioSet::activatedCustom, this, [this, o](const QString& kind) {
            o->setPlotKind(kind);
            if (onReplot) onReplot();
        });
        connect(annotation_cb, &QCheckBox::toggled, this, [this, o](bool on) {
            o->setAnnotations(on);
            if (onReplot) onReplot();
        });
    }
    // set_ui: distancia recorrida y duración estimada, si el trabajo se generó en esta sesión (travel_distance no se
    // guarda en los proyectos).
    if (const double travel = obj.job().travelDistance(); travel != 0) {
        t_distance_label->show();
        t_distance_entry->setVisible(true);
        t_distance_entry->setDisabled(true);
        t_distance_entry->setText(QString::asprintf("%.4f", travel));
        units_label->setText(QString::fromStdString(obj.header().units).toLower());
        units_label->setDisabled(true);
        t_time_label->show();
        t_time_entry->setVisible(true);
        t_time_entry->setDisabled(true);
        // Más de 1: minutos; si no, segundos.
        const double r = obj.job().routingTime();
        if (r > 1) {
            t_time_entry->setText(QString::asprintf("%.4f", std::ceil(r)));
            units_time_label->setText("min");
        } else {
            t_time_entry->setText(QString::asprintf("%.4f", std::ceil(r * 60)));
            units_time_label->setText("sec");
        }
        units_time_label->setDisabled(true);
    }
    // CNCJobObject.build_ui: los trabajos de taladrado muestran la tabla de herramientas de Excellon.
    const auto& tools = obj.tools();
    const bool excellon = !tools.empty() && tools.front().drills > 0;
    cnc_tools_table->setVisible(!excellon);
    exc_cnc_tools_table->setVisible(excellon);
    if (!excellon) {
        // build_cnc_tools_table: herramientas de un trabajo de geometría.
        cnc_tools_table->setRowCount(static_cast<int>(tools.size()));
        int r = 0;
        for (const CncToolRow& t : tools) {
            QString off = t.offset;
            if (!off.isEmpty()) off[0] = off[0].toUpper();
            cnc_tools_table->setItem(r, 0, item(QString::number(r + 1), Qt::ItemIsEnabled));
            cnc_tools_table->setItem(r, 1, item(fmt(t.dia), Qt::ItemIsEnabled));
            cnc_tools_table->setItem(r, 2, item(off, Qt::ItemIsEnabled));
            cnc_tools_table->setItem(r, 3, item(t.type, Qt::ItemIsEnabled));
            cnc_tools_table->setItem(r, 4, item(t.toolType, Qt::ItemIsEnabled));
            cnc_tools_table->setItem(r, 5, new QTableWidgetItem(QString::number(t.tool)));
            auto* plot = new FCCheckBox();
            plot->setLayoutDirection(Qt::RightToLeft);
            plot->setChecked(plot_cb->isChecked() && !obj.toolHidden(r));
            cnc_tools_table->setCellWidget(r, 6, plot);
            connect(plot, &QCheckBox::toggled, this, [this, o = &obj, r](bool on) {
                o->setToolHidden(r, !on);
                if (onReplot) onReplot();
            });
            ++r;
        }
        cnc_tools_table->resizeColumnsToContents();
        cnc_tools_table->resizeRowsToContents();
        cnc_tools_table->verticalHeader()->hide();
        cnc_tools_table->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        QHeaderView* h = cnc_tools_table->horizontalHeader();
        h->setMinimumSectionSize(10);
        h->setDefaultSectionSize(70);
        h->setSectionResizeMode(0, QHeaderView::Fixed);
        h->resizeSection(0, 20);
        h->setSectionResizeMode(1, QHeaderView::Stretch);
        h->setSectionResizeMode(3, QHeaderView::ResizeToContents);
        h->setSectionResizeMode(4, QHeaderView::Fixed);
        h->resizeSection(4, 40);
        h->setSectionResizeMode(6, QHeaderView::Fixed);
        h->resizeSection(4, 17);  // así en el original
        cnc_tools_table->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        cnc_tools_table->setColumnWidth(0, 20);
        cnc_tools_table->setColumnWidth(4, 40);
        cnc_tools_table->setColumnWidth(6, 17);
        cnc_tools_table->setMinimumHeight(cnc_tools_table->contentHeight());
        cnc_tools_table->setMaximumHeight(cnc_tools_table->contentHeight());
        return;
    }
    exc_cnc_tools_table->setRowCount(static_cast<int>(tools.size()));
    int row = 0;
    for (const CncToolRow& t : tools) {
        exc_cnc_tools_table->setItem(row, 0, item(QString::number(row + 1), Qt::ItemIsEnabled));
        exc_cnc_tools_table->setItem(row, 1, item(fmt(t.dia), Qt::ItemIsSelectable | Qt::ItemIsEnabled));
        exc_cnc_tools_table->setItem(row, 2, item(QString::number(t.drills), Qt::ItemIsSelectable | Qt::ItemIsEnabled));
        exc_cnc_tools_table->setItem(row, 3, item(QString::number(t.slots), Qt::ItemIsSelectable | Qt::ItemIsEnabled));
        exc_cnc_tools_table->setItem(row, 4, item(QString::number(t.tool), Qt::ItemIsSelectable | Qt::ItemIsEnabled));
        exc_cnc_tools_table->setItem(row, 5, item(QString::asprintf("%f", t.cutZ), Qt::ItemIsSelectable | Qt::ItemIsEnabled));
        auto* plot = new FCCheckBox();
        plot->setLayoutDirection(Qt::RightToLeft);
        plot->setChecked(!obj.toolHidden(row));
        exc_cnc_tools_table->setCellWidget(row, 6, plot);
        connect(plot, &QCheckBox::toggled, this, [this, o = &obj, row](bool on) {
            o->setToolHidden(row, !on);
            if (onReplot) onReplot();
        });
        ++row;
    }
    exc_cnc_tools_table->resizeColumnsToContents();
    exc_cnc_tools_table->resizeRowsToContents();
    exc_cnc_tools_table->verticalHeader()->hide();
    exc_cnc_tools_table->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    exc_cnc_tools_table->setColumnHidden(4, true);  // identificador interno de la herramienta
    exc_cnc_tools_table->setMinimumHeight(exc_cnc_tools_table->contentHeight());
    exc_cnc_tools_table->setMaximumHeight(exc_cnc_tools_table->contentHeight());
}

}  // namespace flatcam::gui
