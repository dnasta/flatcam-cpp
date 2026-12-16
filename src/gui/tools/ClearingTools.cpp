#include "gui/tools/ClearingTools.h"

#include <QApplication>
#include <QTimer>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QTableWidget>
#include <algorithm>

#include "gui/MainGUI.h"
#include "gui/Preferences.h"
#include "core/OriginalBugs.h"
#include "gui/Translation.h"
#include "gui/widgets/FCComboBox.h"
#include "gui/widgets/FCSpinners.h"
#include "gui/widgets/FCTable.h"
#include "gui/ToolsDatabase.h"
#include "tools/Isolation.h"

namespace flatcam::gui {

BusyScope::BusyScope(MainGUI* ui) : ui_(ui) {
    ui_->activity_view->setBusy(tr_("Busy") + "...");
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QApplication::processEvents();
}

BusyScope::~BusyScope() {
    QApplication::restoreOverrideCursor();
    ui_->activity_view->setIdle();
}

std::vector<int> orderedClearingTools(const std::map<int, ClearingTool>& tools, std::vector<int> ids,
                                      const QString& order) {
    auto dia = [&tools](int id) { return QString::number(tools.at(id).geo.tooldia, 'f', 4).toDouble(); };
    if (order == "fwd") std::stable_sort(ids.begin(), ids.end(), [&](int a, int b) { return dia(a) < dia(b); });
    else if (order == "rev") std::stable_sort(ids.begin(), ids.end(), [&](int a, int b) { return dia(a) > dia(b); });
    return ids;
}

void buildClearingTable(QTableWidget* table, const std::map<int, ClearingTool>& tools, const QString& order) {
    std::vector<int> ids;
    for (const auto& [id, t] : tools) ids.push_back(id);
    ids = orderedClearingTools(tools, ids, order);
    const QSignalBlocker block(table);
    table->setRowCount(static_cast<int>(ids.size()));
    int row = 0;
    for (int id : ids) {
        const ClearingTool& t = tools.at(id);
        auto* num = new QTableWidgetItem(QString::number(row + 1));
        num->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
        table->setItem(row, 0, num);
        // La columna del diámetro se puede editar (build_ui la habilita al final).
        auto* dia = new QTableWidgetItem(QString::number(t.geo.tooldia, 'f', 4));
        dia->setFlags(Qt::ItemIsEditable | Qt::ItemIsSelectable | Qt::ItemIsEnabled);
        table->setItem(row, 1, dia);
        auto* tt = new FCComboBox();
        tt->addItems({"C1", "C2", "C3", "C4", "B", "V"});
        tt->setCurrentIndex(tt->findText(t.geo.toolType));
        table->setCellWidget(row, 2, tt);
        // on_tooltable_cellwidget_change: la forma y el tipo ("Iso" con la V) pasan a la herramienta.
        if (auto* store = static_cast<std::map<int, ClearingTool>*>(table->property("clearingTools").value<void*>()))
            QObject::connect(tt, &QComboBox::currentTextChanged, table, [store, id](const QString& text) {
                const auto f = store->find(id);
                if (f == store->end()) return;
                f->second.geo.toolType = text;
                f->second.geo.type = text == "V" ? QString("Iso") : QString("Rough");
            });
        table->setItem(row, 3, new QTableWidgetItem(QString::number(id)));
        ++row;
    }
    table->resizeColumnsToContents();
    table->resizeRowsToContents();
    table->verticalHeader()->hide();
    table->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QHeaderView* h = table->horizontalHeader();
    h->setMinimumSectionSize(10);
    h->setSectionResizeMode(0, QHeaderView::Fixed);
    h->resizeSection(0, 20);
    h->setSectionResizeMode(1, QHeaderView::Stretch);
    if (auto* fc = qobject_cast<FCTable*>(table)) {
        table->setMinimumHeight(fc->contentHeight());
        table->setMaximumHeight(fc->contentHeight());
    }
}

void connectClearingTableEdits(QTableWidget* table, std::map<int, ClearingTool>* tools, MainGUI* ui,
                               std::function<void()> rebuild) {
    QObject::connect(table, &QTableWidget::itemChanged, table, [=](QTableWidgetItem* item) {
        if (!item || item->column() != 1) return;
        const int row = item->row();
        const QTableWidgetItem* idItem = table->item(row, 3);
        if (!idItem) return;
        const int uid = idItem->text().toInt();
        const auto it = tools->find(uid);
        if (it == tools->end()) return;
        bool ok = false;
        double d = item->text().trimmed().toDouble(&ok);
        if (!ok) d = item->text().trimmed().replace(',', '.').toDouble(&ok);
        if (!ok) {
            ui->inform("[ERROR_NOTCL] " + tr_("Wrong value format entered, use a number."));
            QTimer::singleShot(0, table, rebuild);
            return;
        }
        const int dec = appDecimals();
        auto rounded = [dec](double x) { return QString::number(x, 'f', dec).toDouble(); };
        // El original compara solo con el diámetro de la última herramienta (pisa la lista en cada vuelta); corregido:
        // con el de todas las otras.
        bool repeated = false;
        if (reproduceOriginalBugs()) {
            if (!tools->empty()) repeated = rounded(tools->rbegin()->second.geo.tooldia) == d;
        } else {
            for (const auto& [id, t] : *tools)
                if (id != uid && rounded(t.geo.tooldia) == rounded(d)) repeated = true;
        }
        if (!repeated) {
            it->second.geo.tooldia = rounded(d);
            ui->inform("[success] " + tr_("Tool from Tool Table was edited."));
        } else {
            ui->inform("[WARNING_NOTCL] " + tr_("Cancelled. New diameter value is already in the Tool Table."));
        }
        // build_ui después de la señal (rearmar la tabla dentro de itemChanged borra el ítem en uso).
        QTimer::singleShot(0, table, rebuild);
    });
    table->setProperty("clearingTools", QVariant::fromValue(static_cast<void*>(tools)));
}

void applyClearingParamToAll(const QTableWidget* table, std::map<int, ClearingTool>& tools, MainGUI* ui) {
    if (table->rowCount() == 0) return;  // no hay herramientas: nada que guardar
    int row = table->currentRow();
    if (row < 0) row = 0;
    const QTableWidgetItem* idItem = table->item(row, 3);
    if (!idItem) return;
    const auto src = tools.find(idItem->text().toInt());
    if (src == tools.end()) return;
    const ClearingTool source = src->second;
    for (auto& [id, t] : tools) {
        ClearingTool n = source;
        n.geo.tooldia = t.geo.tooldia;
        n.geo.offset = t.geo.offset;
        n.geo.offsetValue = t.geo.offsetValue;
        n.geo.type = t.geo.type;
        n.geo.toolType = t.geo.toolType;
        n.geo.solidGeometry = t.geo.solidGeometry;
        t = n;
    }
    ui->inform("[success] " + tr_("Current Tool parameters were applied to all tools."));
}

std::vector<int> selectedClearingTools(const QTableWidget* table) {
    std::vector<int> rows;
    for (const QTableWidgetItem* it : table->selectedItems())
        if (std::find(rows.begin(), rows.end(), it->row()) == rows.end()) rows.push_back(it->row());
    std::sort(rows.begin(), rows.end());
    std::vector<int> ids;
    for (int r : rows)
        if (const QTableWidgetItem* it = table->item(r, 3)) ids.push_back(it->text().toInt());
    return ids;
}

std::optional<double> findSafeToolDia(MainGUI* ui, FlatCAMObj* obj, const QString& name) {
    ui->inform(tr_("Checking tools for validity."));
    auto* grb = dynamic_cast<GerberObject*>(obj);
    if (!grb) {
        ui->inform(QString("[ERROR_NOTCL] %1: %2").arg(tr_("Object not found"), name));
        return std::nullopt;
    }
    std::string error;
    const auto d = Isolation::safeToolDiameter(grb->gerber(), 4, error);
    if (!d && error.rfind("The Gerber object", 0) == 0) ui->inform("[ERROR_NOTCL] " + tr_(error.c_str()));
    return d;
}

DbAddResult lookupToolForAdd(MainGUI* ui, const QString& dataPath, const std::map<int, ClearingTool>& tools, double dia,
                             const std::function<bool(const JsonValue&)>& targetMatches, JsonValue& tool,
                             double& dia2) {
    const double d = QString::number(dia, 'f', 4).toDouble();
    if (d == 0.0) return DbAddResult::Default;
    auto inTable = [&](double x) {
        for (const auto& [id, t] : tools)
            if (QString::number(t.geo.tooldia, 'f', 4).toDouble() == x) return true;
        return false;
    };
    if (inTable(d)) return DbAddResult::Default;
    const auto r = ToolsDatabase::lookup(ToolsDatabase::fileName(dataPath), targetMatches, d);
    switch (r.status) {
        case ToolsDatabase::Lookup::NotLoaded:
            ui->inform("[ERROR] " + tr_("Could not load the file."));
            return DbAddResult::Default;
        case ToolsDatabase::Lookup::ParseError:
            ui->inform("[ERROR] " + tr_("Failed to parse Tools DB file."));
            return DbAddResult::Default;
        case ToolsDatabase::Lookup::NotFound:
            ui->inform("[WARNING_NOTCL] " + tr_("Tool not in Tools Database. Adding a default tool."));
            return DbAddResult::Default;
        case ToolsDatabase::Lookup::Multiple:
            ui->inform("[WARNING_NOTCL] " + tr_("Cancelled.\nMultiple tools for one tool diameter found in Tools Database."));
            return DbAddResult::Cancel;
        case ToolsDatabase::Lookup::Found: break;
    }
    if (r.updatedDia && inTable(*r.updatedDia)) {
        ui->inform("[WARNING_NOTCL] " + tr_("Cancelled. Tool already in Tool Table."));
        return DbAddResult::Cancel;
    }
    tool = r.tool;
    dia2 = r.updatedDia ? *r.updatedDia : d;
    return DbAddResult::FromDb;
}

void scaleClearingToolUnits(std::map<int, ClearingTool>& tools, double factor, int decimals) {
    for (auto& [id, t] : tools) {
        scaleGeometryToolUnits(t.geo, factor, decimals);
        t.margin *= factor;
        t.offset *= factor;
    }
}

void reselectClearingTools(QTableWidget* table, const std::vector<int>& ids) {
    table->clearSelection();
    for (int r = 0; r < table->rowCount(); ++r) {
        const QTableWidgetItem* it = table->item(r, 3);
        if (it && std::find(ids.begin(), ids.end(), it->text().toInt()) != ids.end())
            table->selectionModel()->select(table->model()->index(r, 0),
                                            QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
}

void scaleSpinners(std::initializer_list<FCDoubleSpinner*> fields, double factor) {
    for (FCDoubleSpinner* f : fields)
        if (f) f->setValue(f->value() * factor);
}

}  // namespace flatcam::gui
