#include "gui/CustomToolsTab.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QInputDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include "io/ProjectFile.h"
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QVBoxLayout>

#include "gui/App.h"
#include "gui/ToolsDBTab.h"
#include "gui/Translation.h"

namespace flatcam::gui {

namespace {

struct ProcessItem {
    ToolProcess p;
    const char* label;
};
const ProcessItem kProcesses[] = {{ToolProcess::Cut, "Cuts (mill, plasma, waterjet...)"},
                                  {ToolProcess::Burn, "Burns (laser, plasma...)"},
                                  {ToolProcess::Draw, "Draws (marker, pen...)"},
                                  {ToolProcess::Engrave, "Engraves"},
                                  {ToolProcess::Paste, "Dispenses (paste, glue)"},
                                  {ToolProcess::Punch, "Punches"},
                                  {ToolProcess::Other, "Other operation"}};
struct ShapeItem {
    ToolGeometry g;
    const char* label;
};
const ShapeItem kShapes[] = {{ToolGeometry::Flat, "Flat end"},
                             {ToolGeometry::Round, "Round (ball) end"},
                             {ToolGeometry::VBit, "V-bit"},
                             {ToolGeometry::Conical, "Cone"},
                             {ToolGeometry::Drill, "Drill"},
                             {ToolGeometry::Beam, "Beam (laser, plasma, water, pen)"}};

}  // namespace

CustomToolsTab::CustomToolsTab(App* app) : QWidget(nullptr), app_(app) {
    build();
    refresh();
}

void CustomToolsTab::build() {
    setObjectName("custom_tools_tab");
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    auto* split = new QSplitter(Qt::Horizontal);
    root->addWidget(split);

    // Izquierda: la lista y los botones de la biblioteca.
    auto* left = new QWidget();
    auto* ll = new QVBoxLayout(left);
    ll->setContentsMargins(0, 0, 0, 0);
    list_ = new QListWidget();
    list_->setObjectName("custom_tools_list");
    ll->addWidget(list_, 1);
    templates_ = new QComboBox();
    templates_->setObjectName("custom_tools_templates");
    templates_->setToolTip(tr_("Create a new tool starting from a template."));
    templates_->addItem(tr_("New from template"));
    for (const CustomTool& t : ToolLibrary::templates()) templates_->addItem(tr_(t.name.c_str()));
    templates_->addItem(tr_("Blank tool"));
    ll->addWidget(templates_);
    auto* row1 = new QHBoxLayout();
    dup_ = new QPushButton(tr_("Duplicate"));
    del_ = new QPushButton(tr_("Delete tool"));
    row1->addWidget(dup_);
    row1->addWidget(del_);
    ll->addLayout(row1);
    toDb_ = new QPushButton(tr_("Add to Tools Database..."));
    toDb_->setObjectName("custom_tools_to_db");
    toDb_->setToolTip(tr_("Adds the selected tool to the Tools Database, so the Paint, NCC, Isolation, Cutout and Geometry panels can use it."));
    ll->addWidget(toDb_);
    // Uno debajo del otro: en la columna angosta el texto de los dos juntos se corta (sobre todo en alemán y ruso).
    auto* imp = new QPushButton(tr_("Import tools..."));
    export_ = new QPushButton(tr_("Export tools..."));
    ll->addWidget(imp);
    ll->addWidget(export_);
    split->addWidget(left);

    // Derecha: el formulario con todos los parámetros.
    auto* scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    auto* form = new QWidget();
    auto* fl = new QVBoxLayout(form);
    scroll->setWidget(form);

    auto addNum = [&](QFormLayout* f, const QString& key, const QString& label, double lo, double hi, int dec,
                      const QString& suffix) {
        auto* sp = new QDoubleSpinBox();
        sp->setObjectName("ct_" + key);
        sp->setRange(lo, hi);
        sp->setDecimals(dec);
        sp->setSingleStep(dec >= 3 ? 0.01 : (dec == 2 ? 0.1 : 1.0));
        if (!suffix.isEmpty()) sp->setSuffix(suffix);
        f->addRow(label, sp);
        num_[key] = sp;
        connect(sp, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) {
            if (!loading_) setStatus(QString());
        });
    };

    auto* g1 = new QGroupBox(tr_("General"));
    auto* f1 = new QFormLayout(g1);
    name_ = new QLineEdit();
    name_->setObjectName("ct_name");
    f1->addRow(tr_("Name"), name_);
    process_ = new QComboBox();
    process_->setObjectName("ct_process");
    for (const ProcessItem& p : kProcesses) process_->addItem(tr_(p.label), static_cast<int>(p.p));
    f1->addRow(tr_("Process"), process_);
    technology_ = new QLineEdit();
    technology_->setObjectName("ct_technology");
    f1->addRow(tr_("Technology"), technology_);
    fl->addWidget(g1);

    auto* g2 = new QGroupBox(tr_("Shape"));
    auto* f2 = new QFormLayout(g2);
    shape_ = new QComboBox();
    shape_->setObjectName("ct_shape");
    for (const ShapeItem& s : kShapes) shape_->addItem(tr_(s.label), static_cast<int>(s.g));
    f2->addRow(tr_("Shape"), shape_);
    addNum(f2, "diameter", tr_("Diameter / cutting width"), 0.0, 1000.0, 3, " mm");
    addNum(f2, "tip_diameter", tr_("Tip diameter"), 0.0, 1000.0, 3, " mm");
    addNum(f2, "tip_angle", tr_("Tip angle"), 0.0, 180.0, 1, QString::fromUtf8("\u00B0"));
    fl->addWidget(g2);

    auto* g3 = new QGroupBox(tr_("Motion"));
    auto* f3 = new QFormLayout(g3);
    addNum(f3, "feed_cut", tr_("Cutting feed rate"), 0.0, 1e6, 1, " mm/min");
    addNum(f3, "feed_plunge", tr_("Plunge feed rate"), 0.0, 1e6, 1, " mm/min");
    addNum(f3, "feed_rapid", tr_("Rapid feed rate"), 0.0, 1e6, 1, " mm/min");
    addNum(f3, "spindle", tr_("Spindle speed / power"), 0.0, 1e6, 0, QString());
    addNum(f3, "cut_z", tr_("Cutting Z"), -1000.0, 1000.0, 3, " mm");
    addNum(f3, "travel_z", tr_("Travel Z"), -1000.0, 1000.0, 3, " mm");
    addNum(f3, "depth_per_pass", tr_("Depth per pass"), 0.0, 1000.0, 3, " mm");
    passes_ = new QSpinBox();
    passes_->setObjectName("ct_passes");
    passes_->setRange(1, 1000);
    f3->addRow(tr_("Passes"), passes_);
    fl->addWidget(g3);

    auto* g4 = new QGroupBox(tr_("Pierce and leads"));
    auto* f4 = new QFormLayout(g4);
    addNum(f4, "pierce_height", tr_("Pierce height"), 0.0, 1000.0, 3, " mm");
    addNum(f4, "pierce_delay", tr_("Pierce delay"), 0.0, 3600.0, 2, " s");
    addNum(f4, "lead_in", tr_("Lead in"), 0.0, 1000.0, 3, " mm");
    addNum(f4, "lead_out", tr_("Lead out"), 0.0, 1000.0, 3, " mm");
    addNum(f4, "kerf_offset", tr_("Kerf offset"), -100.0, 100.0, 3, " mm");
    fl->addWidget(g4);

    auto* g5 = new QGroupBox(tr_("Codes"));
    auto* f5 = new QFormLayout(g5);
    onCode_ = new QPlainTextEdit();
    onCode_->setObjectName("ct_on_code");
    onCode_->setMaximumHeight(60);
    offCode_ = new QPlainTextEdit();
    offCode_->setObjectName("ct_off_code");
    offCode_->setMaximumHeight(60);
    notes_ = new QPlainTextEdit();
    notes_->setObjectName("ct_notes");
    notes_->setMaximumHeight(80);
    f5->addRow(tr_("Turn-on code"), onCode_);
    f5->addRow(tr_("Turn-off code"), offCode_);
    f5->addRow(tr_("Notes"), notes_);
    fl->addWidget(g5);
    fl->addStretch(1);

    auto* rightBox = new QWidget();
    auto* rl = new QVBoxLayout(rightBox);
    rl->setContentsMargins(0, 0, 0, 0);
    rl->addWidget(scroll, 1);
    auto* btns = new QHBoxLayout();
    save_ = new QPushButton(tr_("Save tool"));
    revert_ = new QPushButton(tr_("Revert"));
    btns->addWidget(save_);
    btns->addWidget(revert_);
    btns->addStretch(1);
    rl->addLayout(btns);
    status_ = new QLabel();
    status_->setWordWrap(true);
    rl->addWidget(status_);
    split->addWidget(rightBox);
    // La lista es angosta y el formulario ocupa el resto; las etiquetas van a la izquierda, pegadas a sus campos.
    left->setMinimumWidth(220);
    left->setMaximumWidth(340);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({280, 900});
    for (QGroupBox* g : form->findChildren<QGroupBox*>()) {
        g->setMaximumWidth(760);
        if (auto* f = qobject_cast<QFormLayout*>(g->layout())) {
            f->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
            f->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
            f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        }
    }
    for (auto& [key, sp] : num_) sp->setMaximumWidth(190);
    passes_->setMaximumWidth(190);
    process_->setMinimumWidth(260);
    shape_->setMinimumWidth(260);

    connect(list_, &QListWidget::currentRowChanged, this, [this](int) { onSelection(); });
    connect(templates_, QOverload<int>::of(&QComboBox::activated), this, [this](int i) {
        if (i <= 0) return;
        const int n = static_cast<int>(ToolLibrary::templates().size());
        newTool(i - 1 < n ? i - 1 : -1);
        templates_->setCurrentIndex(0);
    });
    connect(dup_, &QPushButton::clicked, this, [this] { duplicateCurrent(); });
    connect(del_, &QPushButton::clicked, this, [this] {
        if (currentId_.empty()) return;
        if (QMessageBox::question(this, tr_("Delete tool"), tr_("Delete the selected tool from the library?")) ==
            QMessageBox::Yes)
            deleteCurrent();
    });
    connect(imp, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getOpenFileName(this, tr_("Import tools..."), QString(), "JSON (*.json)");
        if (!f.isEmpty()) importFile(f);
    });
    connect(export_, &QPushButton::clicked, this, [this] {
        const QString f = QFileDialog::getSaveFileName(this, tr_("Export tools..."), "flatcam_tools.json", "JSON (*.json)");
        if (!f.isEmpty()) exportFile(f, false);
    });
    connect(toDb_, &QPushButton::clicked, this, [this] { addToDatabase(-1); });
    connect(save_, &QPushButton::clicked, this, [this] { saveCurrent(); });
    connect(revert_, &QPushButton::clicked, this, [this] {
        loadForm(app_->customTools().findById(currentId_));
        setStatus(QString());
    });
    connect(shape_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { updateEnabled(); });
    connect(process_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { updateEnabled(); });
}

QWidget* CustomToolsTab::field(const QString& key) const {
    if (key == "name") return name_;
    if (key == "technology") return technology_;
    if (key == "passes") return passes_;
    if (key == "on_code") return onCode_;
    if (key == "off_code") return offCode_;
    if (key == "notes") return notes_;
    const auto it = num_.find(key);
    return it == num_.end() ? nullptr : it->second;
}

void CustomToolsTab::updateEnabled() {
    const auto g = static_cast<ToolGeometry>(shape_->currentData().toInt());
    const bool cone = g == ToolGeometry::VBit || g == ToolGeometry::Conical;
    num_["tip_diameter"]->setEnabled(cone);
    num_["tip_angle"]->setEnabled(cone);
    const bool hasTool = !currentId_.empty();
    for (QWidget* w : {static_cast<QWidget*>(save_), static_cast<QWidget*>(revert_), static_cast<QWidget*>(dup_),
                       static_cast<QWidget*>(del_), static_cast<QWidget*>(toDb_)})
        w->setEnabled(hasTool);
}

void CustomToolsTab::refresh() {
    const QSignalBlocker b(list_);
    list_->clear();
    int row = -1;
    for (const CustomTool& t : app_->customTools().tools()) {
        list_->addItem(QString::fromStdString(t.name));
        if (t.id == currentId_) row = list_->count() - 1;
    }
    if (row < 0 && list_->count() > 0) row = 0;
    list_->setCurrentRow(row);
    const CustomTool* cur = row >= 0 ? &app_->customTools().tools()[static_cast<std::size_t>(row)] : nullptr;
    currentId_ = cur ? cur->id : std::string();
    loadForm(cur);
}

void CustomToolsTab::refreshIfClean() {
    if (!dirty()) refresh();
}

bool CustomToolsTab::dirty() const {
    return !currentId_.empty() && ProjectFile::dump(formTool().toJson(), false) != loadedDump_;
}

bool CustomToolsTab::confirmLeave() {
    if (loading_ || !dirty()) return true;
    int answer = 1;
    if (askUnsaved) answer = askUnsaved();
    else {
        const auto b = QMessageBox::question(this, tr_("Unsaved changes"), tr_("The tool has unsaved changes. Save them?"),
                                             QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        answer = b == QMessageBox::Save ? 0 : (b == QMessageBox::Discard ? 1 : 2);
    }
    if (answer == 0) return saveCurrent();
    return answer == 1;
}

void CustomToolsTab::onSelection() {
    const int row = list_->currentRow();
    const auto& tools = app_->customTools().tools();
    const std::string target = row >= 0 && row < static_cast<int>(tools.size()) ? tools[static_cast<std::size_t>(row)].id : std::string();
    // Cambios sin guardar en la herramienta que se deja: se pregunta antes de descartarlos.
    if (target != currentId_ && !confirmLeave()) {
        const std::string keep = currentId_;
        QSignalBlocker block(list_);
        for (int i = 0; i < static_cast<int>(tools.size()); ++i)
            if (tools[static_cast<std::size_t>(i)].id == keep) list_->setCurrentRow(i);
        return;
    }
    // Al guardar, la lista se vuelve a armar sobre la herramienta vieja: se resalta la elegida.
    int now = -1;
    for (int i = 0; i < static_cast<int>(tools.size()); ++i)
        if (!target.empty() && tools[static_cast<std::size_t>(i)].id == target) now = i;
    {
        QSignalBlocker block(list_);
        list_->setCurrentRow(now);
    }
    if (now < 0) {
        currentId_.clear();
        loadForm(nullptr);
        return;
    }
    currentId_ = target;
    loadForm(&tools[static_cast<std::size_t>(now)]);
    setStatus(QString());
}

bool CustomToolsTab::selectTool(const std::string& id) {
    const auto& tools = app_->customTools().tools();
    for (std::size_t i = 0; i < tools.size(); ++i)
        if (tools[i].id == id) {
            list_->setCurrentRow(static_cast<int>(i));
            return true;
        }
    return false;
}

void CustomToolsTab::loadForm(const CustomTool* t) {
    loading_ = true;
    const CustomTool d = t ? *t : CustomTool();
    name_->setText(QString::fromStdString(d.name));
    technology_->setText(QString::fromStdString(d.technology));
    process_->setCurrentIndex(std::max(0, process_->findData(static_cast<int>(d.process))));
    shape_->setCurrentIndex(std::max(0, shape_->findData(static_cast<int>(d.geometry))));
    const std::pair<const char*, double> v[] = {
        {"diameter", d.diameter},         {"tip_diameter", d.tipDiameter}, {"tip_angle", d.tipAngle},
        {"feed_cut", d.feedCut},          {"feed_plunge", d.feedPlunge},   {"feed_rapid", d.feedRapid},
        {"spindle", d.spindle},           {"cut_z", d.cutZ},               {"travel_z", d.travelZ},
        {"depth_per_pass", d.depthPerPass}, {"pierce_height", d.pierceHeight}, {"pierce_delay", d.pierceDelay},
        {"lead_in", d.leadIn},            {"lead_out", d.leadOut},         {"kerf_offset", d.kerfOffset}};
    for (const auto& [k, x] : v) num_[k]->setValue(x);
    passes_->setValue(d.passes);
    onCode_->setPlainText(QString::fromStdString(d.onCode));
    offCode_->setPlainText(QString::fromStdString(d.offCode));
    notes_->setPlainText(QString::fromStdString(d.notes));
    loading_ = false;
    loadedDump_ = currentId_.empty() ? std::string() : ProjectFile::dump(formTool().toJson(), false);
    updateEnabled();
}

CustomTool CustomToolsTab::formTool() const {
    CustomTool t;
    if (const CustomTool* cur = app_->customTools().findById(currentId_)) t = *cur;
    t.id = currentId_;
    t.name = name_->text().toStdString();
    t.technology = technology_->text().toStdString();
    t.process = static_cast<ToolProcess>(process_->currentData().toInt());
    t.geometry = static_cast<ToolGeometry>(shape_->currentData().toInt());
    auto n = [&](const char* k) { return num_.at(k)->value(); };
    t.diameter = n("diameter");
    t.tipDiameter = n("tip_diameter");
    t.tipAngle = n("tip_angle");
    t.feedCut = n("feed_cut");
    t.feedPlunge = n("feed_plunge");
    t.feedRapid = n("feed_rapid");
    t.spindle = n("spindle");
    t.cutZ = n("cut_z");
    t.travelZ = n("travel_z");
    t.depthPerPass = n("depth_per_pass");
    t.passes = passes_->value();
    t.pierceHeight = n("pierce_height");
    t.pierceDelay = n("pierce_delay");
    t.leadIn = n("lead_in");
    t.leadOut = n("lead_out");
    t.kerfOffset = n("kerf_offset");
    t.onCode = onCode_->toPlainText().toStdString();
    t.offCode = offCode_->toPlainText().toStdString();
    t.notes = notes_->toPlainText().toStdString();
    return t;
}

QString CustomToolsTab::translated(const std::string& problem) const { return tr_(problem.c_str()); }

void CustomToolsTab::setStatus(const QString& text, bool error) {
    status_->setText(text);
    status_->setStyleSheet(error ? "color:#B00020;" : QString());
}

QString CustomToolsTab::statusText() const { return status_->text(); }

std::string CustomToolsTab::newTool(int templateIndex) {
    if (!confirmLeave()) return {};
    CustomTool t;
    const auto tpl = ToolLibrary::templates();
    if (templateIndex >= 0 && templateIndex < static_cast<int>(tpl.size())) {
        t = tpl[static_cast<std::size_t>(templateIndex)];
        t.name = tr_(t.name.c_str()).toStdString();
    }
    else t.name = tr_("New tool").toStdString();
    std::string err;
    const std::string id = app_->customTools().add(t, err);
    if (id.empty()) {
        setStatus(translated(err), true);
        return {};
    }
    app_->saveCustomTools();
    currentId_ = id;
    refresh();
    selectTool(id);
    setStatus(tr_("Tool created. Edit its parameters and press Save tool."));
    return id;
}

bool CustomToolsTab::saveCurrent() {
    if (currentId_.empty()) return false;
    const CustomTool t = formTool();
    const auto problems = t.validate();
    if (!problems.empty()) {
        setStatus(translated(problems.front()), true);
        return false;
    }
    std::string err;
    if (!app_->customTools().update(t, err)) {
        setStatus(translated(err), true);
        return false;
    }
    if (!app_->saveCustomTools()) {
        setStatus(tr_("The tool library could not be saved."), true);
        return false;
    }
    refresh();
    setStatus(tr_("Tool saved."));
    return true;
}

std::string CustomToolsTab::duplicateCurrent() {
    if (currentId_.empty() || !confirmLeave()) return {};
    const std::string id = app_->customTools().duplicate(currentId_);
    if (id.empty()) return {};
    app_->saveCustomTools();
    currentId_ = id;
    refresh();
    selectTool(id);
    return id;
}

bool CustomToolsTab::deleteCurrent() {
    if (currentId_.empty()) return false;
    const bool ok = app_->customTools().remove(currentId_);
    if (ok) app_->saveCustomTools();
    currentId_.clear();
    refresh();
    if (ok) setStatus(tr_("Tool deleted."));
    return ok;
}

bool CustomToolsTab::addToDatabase(int target) {
    if (currentId_.empty()) return false;
    if (target < 0) {
        // Los nombres de los objetivos son los del combo de la base.
        ToolsDBTab* db = app_->openToolsDatabase();
        if (!db) {
            setStatus(tr_("Could not load the file."), true);
            return false;
        }
        QStringList items;
        for (int i = 0; i < db->tool_op_combo->count(); ++i) items << db->tool_op_combo->itemText(i);
        bool ok = false;
        const QString pick = QInputDialog::getItem(this, tr_("Add to Tools Database..."), tr_("Target"), items, 1, false, &ok);
        if (!ok) return false;
        target = static_cast<int>(items.indexOf(pick));
    }
    if (!app_->addCustomToolToDatabase(currentId_, target)) {
        setStatus(tr_("Could not load the file."), true);
        return false;
    }
    setStatus(tr_("Tool added to DB."));
    return true;
}

bool CustomToolsTab::importFile(const QString& path) {
    if (!confirmLeave()) return false;
    std::string err;
    const auto rep = app_->customTools().loadFile(path.toStdString(), err);
    if (!rep) {
        setStatus(err.rfind("The file is not valid JSON", 0) == 0 ? tr_("The file is not valid JSON.") : translated(err), true);
        return false;
    }
    app_->saveCustomTools();
    refresh();
    setStatus(tr_("Imported tools: %1 added, %2 updated, %3 renamed, %4 skipped.")
                  .arg(rep->added).arg(rep->updated).arg(rep->renamed).arg(rep->skipped));
    return true;
}

bool CustomToolsTab::exportFile(const QString& path, bool onlyCurrent) {
    ToolLibrary& lib = app_->customTools();
    std::vector<std::string> ids;
    if (onlyCurrent && !currentId_.empty()) ids.push_back(currentId_);
    // Se exporta un documento armado con las elegidas: una biblioteca temporal con las mismas herramientas.
    ToolLibrary out;
    std::string err;
    out.importJson(lib.toJson(ids), err);
    if (!out.saveFile(path.toStdString(), err)) {
        setStatus(translated(err), true);
        return false;
    }
    setStatus(tr_("Tools exported."));
    return true;
}

}  // namespace flatcam::gui
