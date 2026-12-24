// La pestaña "Herramientas personalizadas" (AGENTS.md 15.5, paso 2): crear, editar, duplicar, borrar, importar y exportar.
#include <gtest/gtest.h>
#include <memory>
#include <string>

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QTemporaryDir>

#include "gui/App.h"
#include "gui/CustomToolsTab.h"
#include "gui/MainGUI.h"
#include "gui/ToolsDBTab.h"
#include "gui/Translation.h"
#include "gui/ToolsDatabase.h"
#include "gui/Preferences.h"
#include "gui/sim/SimToolMesh.h"
#include "gui/objects/GeometryObject.h"
#include "gui/objects/ObjectCollection.h"
#include "gui/tools/ClearingTools.h"
#include "io/ProjectFile.h"

using namespace flatcam;
using namespace flatcam::gui;

namespace {
void setNum(CustomToolsTab* t, const char* key, double v) {
    auto* sp = qobject_cast<QDoubleSpinBox*>(t->field(key));
    ASSERT_NE(sp, nullptr) << key;
    sp->setValue(v);
}
}  // namespace

TEST(GuiCustomTools, OpensOnceAndCreatesFromATemplateAndPersists) {
    App app;
    app.customTools().clear();
    CustomToolsTab* tab = app.openCustomTools();
    ASSERT_NE(tab, nullptr);
    EXPECT_EQ(app.openCustomTools(), tab);  // una sola pestaña
    EXPECT_EQ(tab->list()->count(), 0);
    const std::string id = tab->newTool(4);  // Plasma
    ASSERT_FALSE(id.empty());
    EXPECT_EQ(tab->list()->count(), 1);
    EXPECT_EQ(tab->currentId(), id);
    EXPECT_EQ(app.customTools().findById(id)->technology, "plasma");
    EXPECT_EQ(tab->processCombo()->currentData().toInt(), static_cast<int>(ToolProcess::Cut));
    // Se guardó en la carpeta de datos.
    EXPECT_TRUE(QFile::exists(app.dataPath() + "/custom_tools.json"));
    // Una biblioteca nueva la lee.
    ToolLibrary other;
    std::string err;
    ASSERT_TRUE(other.loadFile((app.dataPath() + "/custom_tools.json").toStdString(), err).has_value()) << err;
    EXPECT_NE(other.findById(id), nullptr);
}

TEST(GuiCustomTools, EditSavesValidatesAndRevert) {
    App app;
    app.customTools().clear();
    CustomToolsTab* tab = app.openCustomTools();
    const std::string id = tab->newTool(0);
    setNum(tab, "diameter", 3.175);
    setNum(tab, "feed_cut", 250);
    qobject_cast<QPlainTextEdit*>(tab->field("on_code"))->setPlainText("M3 S9000");
    // Con código de encendido hace falta el de apagado: si no, no se guarda.
    EXPECT_FALSE(tab->saveCurrent());
    qobject_cast<QPlainTextEdit*>(tab->field("off_code"))->setPlainText("M5");
    EXPECT_TRUE(tab->saveCurrent());
    const CustomTool* t = app.customTools().findById(id);
    EXPECT_DOUBLE_EQ(t->diameter, 3.175);
    EXPECT_DOUBLE_EQ(t->feedCut, 250.0);
    EXPECT_EQ(t->onCode, "M3 S9000");
    // Un valor inválido no se guarda y se avisa.
    setNum(tab, "diameter", 0.0);
    EXPECT_FALSE(tab->saveCurrent());
    EXPECT_FALSE(tab->statusText().isEmpty());
    EXPECT_DOUBLE_EQ(app.customTools().findById(id)->diameter, 3.175);
    // La forma cónica habilita la punta y las demás no.
    auto* tip = tab->field("tip_angle");
    tab->shapeCombo()->setCurrentIndex(tab->shapeCombo()->findData(static_cast<int>(ToolGeometry::VBit)));
    EXPECT_TRUE(tip->isEnabled());
    tab->shapeCombo()->setCurrentIndex(tab->shapeCombo()->findData(static_cast<int>(ToolGeometry::Flat)));
    EXPECT_FALSE(tip->isEnabled());
}

TEST(GuiCustomTools, DuplicateDeleteSelectionAndNameCollision) {
    App app;
    app.customTools().clear();
    CustomToolsTab* tab = app.openCustomTools();
    tab->askUnsaved = [] { return 1; };  // descartar lo sin guardar (no abrir el diálogo en la prueba)
    const std::string a = tab->newTool(0);
    const std::string b = tab->duplicateCurrent();
    ASSERT_FALSE(b.empty());
    EXPECT_NE(a, b);
    EXPECT_EQ(tab->list()->count(), 2);
    EXPECT_EQ(tab->currentId(), b);
    // Cambiar el nombre al de otra herramienta no se acepta.
    qobject_cast<QLineEdit*>(tab->field("name"))->setText(QString::fromStdString(app.customTools().findById(a)->name));
    EXPECT_FALSE(tab->saveCurrent());
    EXPECT_TRUE(tab->selectTool(a));
    EXPECT_EQ(tab->currentId(), a);
    EXPECT_TRUE(tab->deleteCurrent());
    EXPECT_EQ(tab->list()->count(), 1);
    EXPECT_EQ(app.customTools().findById(a), nullptr);
    EXPECT_TRUE(tab->deleteCurrent());
    EXPECT_FALSE(tab->deleteCurrent());  // nada elegido
    EXPECT_EQ(tab->list()->count(), 0);
}

TEST(GuiCustomTools, ExportAndImportThroughFiles) {
    App app;
    app.customTools().clear();
    CustomToolsTab* tab = app.openCustomTools();
    tab->newTool(0);
    const std::string second = tab->newTool(5);
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString all = dir.filePath("all.json"), one = dir.filePath("one.json");
    EXPECT_TRUE(tab->exportFile(all, false));
    EXPECT_TRUE(tab->exportFile(one, true));
    ToolLibrary lib;
    std::string err;
    EXPECT_EQ(lib.loadFile(all.toStdString(), err)->added, 2);
    ToolLibrary only;
    EXPECT_EQ(only.loadFile(one.toStdString(), err)->added, 1);
    EXPECT_NE(only.findById(second), nullptr);
    // Importar en una biblioteca vacía los trae a la lista y se guardan.
    app.customTools().clear();
    tab->refresh();
    EXPECT_EQ(tab->list()->count(), 0);
    EXPECT_TRUE(tab->importFile(all));
    EXPECT_EQ(tab->list()->count(), 2);
    EXPECT_FALSE(tab->importFile(dir.filePath("nope.json")));
    EXPECT_FALSE(tab->statusText().isEmpty());
}

TEST(GuiCustomTools, MenuEntryOpensTheTab) {
    App app;
    QAction* a = nullptr;
    for (QAction* x : app.ui()->menuoptions->actions())
        if (x->objectName() == "menuoptions_custom_tools") a = x;
    ASSERT_NE(a, nullptr);
    a->trigger();
    EXPECT_NE(app.customToolsTab(), nullptr);
}

TEST(GuiCustomTools, AddToTheToolsDatabaseConvertsTheParameters) {
    App app;
    app.customTools().clear();
    CustomToolsTab* tab = app.openCustomTools();
    CustomTool v = ToolLibrary::templates()[1];  // fresa en V
    std::string err;
    const std::string id = app.customTools().add(v, err);
    ASSERT_FALSE(id.empty());
    tab->refresh();
    ASSERT_TRUE(tab->selectTool(id));
    ASSERT_TRUE(tab->addToDatabase(5));  // NCC
    ToolsDBTab* db = nullptr;
    for (int i = 0; i < app.ui()->plot_tab_area->count(); ++i)
        if (auto* d = qobject_cast<ToolsDBTab*>(app.ui()->plot_tab_area->widget(i))) db = d;
    ASSERT_NE(db, nullptr);
    const JsonValue& all = db->tools();
    const JsonValue* last = all.find(std::to_string(all.members().size()));
    ASSERT_NE(last, nullptr);
    const CustomTool* t = app.customTools().findById(id);
    EXPECT_EQ((*last)["name"].text(), t->name);
    EXPECT_NEAR((*last)["tooldia"].toDouble(), t->diameter, 1e-9);
    EXPECT_EQ((*last)["tool_type"].text(), "V");
    EXPECT_EQ((*last)["data"]["tool_target"].toDouble(), 5.0);
    EXPECT_NEAR((*last)["data"]["feedrate"].toDouble(), t->feedCut, 1e-9);
    EXPECT_NEAR((*last)["data"]["vtipangle"].toDouble(), t->tipAngle, 1e-9);
    EXPECT_EQ((*last)["data"]["custom_tool_id"].text(), id);
    // Quedó guardada en el archivo de la base.
    JsonValue onDisk;
    QString e;
    ASSERT_TRUE(ToolsDatabase::load(ToolsDatabase::fileName(app.dataPath()), onDisk, e));
    EXPECT_NE(onDisk.find(std::to_string(all.members().size())), nullptr);
}

namespace {
GeometryObject* addGeometryWithCustomTool(App& app, const std::string& id, const char* name) {
    const CustomTool* t = app.customTools().findById(id);
    JsonValue entry = ToolsDatabase::fromCustomTool(JsonValue::object(), app.defaults(), *t, 5, 1.0);
    ClearingTool ct;
    ct.geo = defaultGeometryTool();
    ToolsDatabase::applyTo(entry, ct);
    auto geo = std::make_unique<GeometryObject>(name);
    geo->tools()[1] = ct.geo;
    return static_cast<GeometryObject*>(app.addObject(std::move(geo), false));
}
}  // namespace

TEST(GuiCustomTools, PanelsCarryTheCustomToolDataAndTheProjectKeepsIt) {
    App app;
    app.customTools().clear();
    CustomTool plasma = ToolLibrary::templates()[4];
    std::string err;
    const std::string id = app.customTools().add(plasma, err);
    ASSERT_FALSE(id.empty());
    GeometryObject* g = addGeometryWithCustomTool(app, id, "plasma_geo");
    const GeometryToolSettings& d = g->tools().at(1).data;
    EXPECT_EQ(d.customToolId, id);
    EXPECT_EQ(d.toolOnCode, plasma.onCode);
    EXPECT_EQ(d.toolOffCode, plasma.offCode);
    EXPECT_DOUBLE_EQ(d.pierceHeight, plasma.pierceHeight);
    EXPECT_DOUBLE_EQ(d.pierceDelay, plasma.pierceDelay);
    EXPECT_DOUBLE_EQ(d.feedrate, plasma.feedCut);

    QTemporaryDir dir;
    const QString path = dir.filePath("p.FlatPrj");
    app.preferences()->set("global_project_compat", JsonValue::boolean(false));
    ASSERT_TRUE(app.saveProject(path));
    // Se abre en una aplicación con la biblioteca vacía: la herramienta del proyecto vuelve a la biblioteca.
    app.customTools().clear();
    ASSERT_TRUE(app.openProject(path));
    ASSERT_NE(app.customTools().findById(id), nullptr);
    EXPECT_EQ(app.customTools().findById(id)->name, plasma.name);
    auto* back = dynamic_cast<GeometryObject*>(app.collection()->byName("plasma_geo"));
    ASSERT_NE(back, nullptr);
    EXPECT_EQ(back->tools().at(1).data.customToolId, id);
    EXPECT_DOUBLE_EQ(back->tools().at(1).data.pierceHeight, plasma.pierceHeight);
    // Una herramienta que el usuario ya tiene no se pisa con la del proyecto.
    CustomTool mine = *app.customTools().findById(id);
    mine.diameter = 7.5;
    ASSERT_TRUE(app.customTools().update(mine, err));
    ASSERT_TRUE(app.openProject(path));
    EXPECT_DOUBLE_EQ(app.customTools().findById(id)->diameter, 7.5);

    // Con "Guardar compatible con el original" no se escribe nada de esto.
    app.preferences()->set("global_project_compat", JsonValue::boolean(true));
    const QString path2 = dir.filePath("compat.FlatPrj");
    ASSERT_TRUE(app.saveProject(path2));
    QFile f(path2);
    ASSERT_TRUE(f.open(QIODevice::ReadOnly));
    JsonValue root;
    std::string perr;
    ASSERT_TRUE(ProjectFile::read(path2.toStdString(), root, perr)) << perr;
    EXPECT_EQ(root.find("custom_tools"), nullptr);
    const std::string text = ProjectFile::dump(root, false);
    EXPECT_EQ(text.find("custom_tool_id"), std::string::npos);
    EXPECT_EQ(text.find("pierce_height"), std::string::npos);
    EXPECT_NE(text.find("plasma_geo"), std::string::npos);
}

TEST(GuiCustomTools, SimulatorUsesTheProcessOfTheCustomToolOfTheJob) {
    // La forma sale de la herramienta personalizada (por su custom_tool_id), con el diámetro del trabajo.
    CustomTool plasma = ToolLibrary::templates()[4];
    CncToolRow row;
    row.tool = 1;
    row.dia = 2.0;
    row.toolType = "C1";
    const SimToolShape s = toolShapeFor(&row, false, false, &plasma);
    EXPECT_EQ(s.kind, SimToolKind::Laser);
    EXPECT_TRUE(s.through);
    EXPECT_DOUBLE_EQ(s.diameter, 2.0);
    const SimToolShape plain = toolShapeFor(&row, false, false, nullptr);
    EXPECT_EQ(plain.kind, SimToolKind::Flat);
    CustomTool vbit = ToolLibrary::templates()[1];
    row.data = JsonValue::object();
    row.data.set("vtipangle", JsonValue::real(45.0));
    const SimToolShape v = toolShapeFor(&row, false, false, &vbit);
    EXPECT_EQ(v.kind, SimToolKind::VBit);
    EXPECT_DOUBLE_EQ(v.tipAngle, 45.0);  // lo del trabajo manda sobre la plantilla
}

// ---- Correcciones de la auditoría (ronda 50)

#include "gui/widgets/FCComboBox.h"

namespace {
GeometryObject* plasmaGeometryWithCncJob(App& app) {
    CustomTool plasma = ToolLibrary::templates()[4];
    std::string err;
    const std::string id = app.customTools().add(plasma, err);
    const CustomTool* t = app.customTools().findById(id);
    JsonValue entry = ToolsDatabase::fromCustomTool(JsonValue::object(), app.defaults(), *t, 5, 1.0);
    ClearingTool ct;
    ct.geo = defaultGeometryTool();
    ToolsDatabase::applyTo(entry, ct);
    auto geo = std::make_unique<GeometryObject>("g");
    geo->tools()[1] = ct.geo;
    geo->tools()[1].solidGeometry = {Shape::lineString({{0, 0}, {10, 0}, {10, 10}})};
    auto* g = static_cast<GeometryObject*>(app.addObject(std::move(geo), false));
    QString e;
    auto job = g->makeCncJob({1}, e);
    EXPECT_TRUE(job) << e.toStdString();
    if (job) app.addObject(std::move(job), false);
    return g;
}
std::string savedProjectText(App& app, bool compat) {
    QTemporaryDir dir;
    app.preferences()->set("global_project_compat", JsonValue::boolean(compat));
    EXPECT_TRUE(app.saveProject(dir.filePath("p.FlatPrj")));
    JsonValue root;
    std::string pe;
    EXPECT_TRUE(ProjectFile::read(dir.filePath("p.FlatPrj").toStdString(), root, pe));
    return ProjectFile::dump(root, false);
}
}  // namespace

TEST(GuiCustomToolsAudit, CompatModeWritesNoNewKeysEvenInTheCncJobs) {
    App app;
    app.customTools().clear();
    plasmaGeometryWithCncJob(app);
    const std::string compat = savedProjectText(app, true);
    for (const char* k : {"custom_tool_id", "tool_on_code", "tool_off_code", "pierce_height", "pierce_delay", "custom_tools"})
        EXPECT_EQ(compat.find(k), std::string::npos) << "clave nueva en modo compatible: " << k;
    // Sin la casilla sí viajan, y el estado global vuelve a como estaba.
    const std::string full = savedProjectText(app, false);
    EXPECT_NE(full.find("custom_tool_id"), std::string::npos);
    EXPECT_NE(full.find("custom_tools"), std::string::npos);
    EXPECT_TRUE(projectWritesCustomTools());
}

TEST(GuiCustomToolsAudit, ReopenedNonCompatProjectSavedAsCompatDropsTheKeysToo) {
    App app;
    app.customTools().clear();
    plasmaGeometryWithCncJob(app);
    QTemporaryDir dir;
    app.preferences()->set("global_project_compat", JsonValue::boolean(false));
    ASSERT_TRUE(app.saveProject(dir.filePath("a.FlatPrj")));
    ASSERT_TRUE(app.openProject(dir.filePath("a.FlatPrj")));
    const std::string compat = savedProjectText(app, true);
    EXPECT_EQ(compat.find("tool_on_code"), std::string::npos);
    EXPECT_EQ(compat.find("custom_tool_id"), std::string::npos);
}

TEST(GuiCustomToolsAudit, DrillingPreferencesComboHasNoGenericCustom) {
    App app;
    auto* cb = app.preferences()->tab()->tools_drill_group_pp_excellon_name_cb;
    EXPECT_EQ(cb->findText("Generic_Custom"), -1);
    EXPECT_EQ(cb->findText("hpgl"), -1);
    EXPECT_GE(app.preferences()->tab()->geometry_opt_group_pp_geometry_name_cb->findText("Generic_Custom"), 0);
}

TEST(GuiCustomToolsAudit, LeavingAToolWithUnsavedChangesAsksAndKeepsOrDiscards) {
    App app;
    app.customTools().clear();
    CustomToolsTab* tab = app.openCustomTools();
    const std::string a = tab->newTool(0);
    const std::string b = tab->newTool(2);
    ASSERT_TRUE(tab->selectTool(a));
    auto* list = tab->findChild<QListWidget*>();
    ASSERT_NE(list, nullptr);
    auto spin = [&] { return qobject_cast<QDoubleSpinBox*>(tab->field("diameter")); };
    // Hay cambios: quedarse en la herramienta.
    int asked = 0;
    tab->askUnsaved = [&] { ++asked; return 2; };
    const double before = spin()->value();
    spin()->setValue(before + 3.0);
    int rowB = 0;
    for (int i = 0; i < list->count(); ++i)
        if (app.customTools().tools()[static_cast<std::size_t>(i)].id == b) rowB = i;
    list->setCurrentRow(rowB);
    EXPECT_EQ(asked, 1);
    EXPECT_EQ(tab->currentId(), a);
    EXPECT_NEAR(spin()->value(), before + 3.0, 1e-9);
    // Guardar y pasar.
    tab->askUnsaved = [&] { ++asked; return 0; };
    list->setCurrentRow(rowB);
    EXPECT_EQ(tab->currentId(), b);
    EXPECT_NEAR(app.customTools().findById(a)->diameter, before + 3.0, 1e-9);
    // Sin cambios no pregunta.
    const int n = asked;
    tab->selectTool(a);
    EXPECT_EQ(asked, n);
}

TEST(GuiCustomToolsAudit, UnsavedPromptCoversNewDuplicateImportAndKeepsTheListInSyncAfterSaving) {
    App app;
    app.customTools().clear();
    CustomToolsTab* tab = app.openCustomTools();
    const std::string a = tab->newTool(0);
    const std::string b = tab->newTool(2);
    ASSERT_TRUE(tab->selectTool(a));
    auto diam = [&] { return qobject_cast<QDoubleSpinBox*>(tab->field("diameter")); };
    int asked = 0, answer = 2;
    tab->askUnsaved = [&] { ++asked; return answer; };
    // Nueva y Duplicar con cambios: preguntan y, si se cancela, no hacen nada.
    diam()->setValue(7.0);
    EXPECT_TRUE(tab->newTool(1).empty());
    EXPECT_TRUE(tab->duplicateCurrent().empty());
    EXPECT_EQ(asked, 2);
    EXPECT_EQ(tab->list()->count(), 2);
    EXPECT_NEAR(diam()->value(), 7.0, 1e-9);
    // Importar también pregunta.
    QTemporaryDir dir;
    ASSERT_TRUE(tab->exportFile(dir.filePath("x.json"), false));
    EXPECT_FALSE(tab->importFile(dir.filePath("x.json")));
    EXPECT_EQ(asked, 3);
    // Guardar y pasar a otra: la lista resalta la elegida (antes quedaba en la vieja).
    answer = 0;
    int rowB = 0;
    for (int i = 0; i < tab->list()->count(); ++i)
        if (app.customTools().tools()[static_cast<std::size_t>(i)].id == b) rowB = i;
    tab->list()->setCurrentRow(rowB);
    EXPECT_EQ(tab->currentId(), b);
    EXPECT_EQ(tab->list()->currentRow(), rowB);
    EXPECT_NEAR(app.customTools().findById(a)->diameter, 7.0, 1e-9);
    // Un diámetro con más decimales que el campo no cuenta como cambio (no hay pregunta sin haber editado).
    CustomTool odd = *app.customTools().findById(a);
    odd.diameter = 0.12345;
    std::string err;
    ASSERT_TRUE(app.customTools().update(odd, err));
    ASSERT_TRUE(tab->selectTool(a));
    const int before = asked;
    ASSERT_TRUE(tab->selectTool(b));
    EXPECT_EQ(asked, before);
}

TEST(GuiCustomToolsAudit, ReopeningTheTabKeepsUnsavedEdits) {
    App app;
    app.customTools().clear();
    CustomToolsTab* tab = app.openCustomTools();
    tab->newTool(0);
    auto* d = qobject_cast<QDoubleSpinBox*>(tab->field("diameter"));
    d->setValue(5.5);
    EXPECT_EQ(app.openCustomTools(), tab);
    EXPECT_NEAR(qobject_cast<QDoubleSpinBox*>(tab->field("diameter"))->value(), 5.5, 1e-9);
}

// Ayuda -> "Ayuda en línea": abre el manual web en el idioma de la interfaz.
TEST(GuiHelpOnline, MenuItemOpensTheWebManualInTheInterfaceLanguage) {
    flatcam::gui::App app;
    QStringList opened;
    app.urlOpener = [&opened](const QString& u) { opened << u; };
    QAction* item = nullptr;
    for (QAction* a : app.ui()->menuhelp->actions())
        if (a->text() == flatcam::gui::tr_("Online Help (web)")) item = a;
    ASSERT_NE(item, nullptr);
    item->trigger();
    ASSERT_EQ(opened.size(), 1);
    EXPECT_EQ(opened[0], "https://dnasta.github.io/flatcam-cpp/" + flatcam::gui::language() + "/index.html");
    EXPECT_EQ(opened[0], "https://dnasta.github.io/flatcam-cpp/es/index.html");  // los tests corren en español
}

// Archivo -> Nuevo proyecto cierra la pestaña de herramientas: con ediciones sin guardar pregunta antes.
TEST(GuiCustomToolsAudit, NewProjectAsksBeforeClosingTheTabWithUnsavedEdits) {
    App app;
    app.customTools().clear();
    CustomToolsTab* tab = app.openCustomTools();
    const std::string a = tab->newTool(0);
    ASSERT_TRUE(tab->selectTool(a));
    auto* d = qobject_cast<QDoubleSpinBox*>(tab->field("diameter"));
    ASSERT_NE(d, nullptr);
    d->setValue(d->value() + 1.0);
    int asked = 0;
    tab->askUnsaved = [&] { ++asked; return 2; };  // cancelar
    app.onFileNewClick();
    EXPECT_EQ(asked, 1);
    EXPECT_EQ(app.customToolsTab(), tab);  // la pestaña sigue abierta
    tab->askUnsaved = [&] { ++asked; return 1; };  // descartar
    app.onFileNewClick();
    EXPECT_EQ(asked, 2);
    EXPECT_EQ(app.customToolsTab(), nullptr);
}
