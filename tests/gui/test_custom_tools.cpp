// La pestaña "Herramientas personalizadas" (AGENTS.md 15.5, paso 2): crear, editar, duplicar, borrar, importar y exportar.
#include <gtest/gtest.h>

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
#include "gui/ToolsDatabase.h"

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
