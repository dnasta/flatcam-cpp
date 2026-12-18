// Errores que encontró la auditoría adversarial de la GUI (1.0.0): objetos borrados mientras una herramienta los
// usa, herramientas borradas mientras se elige un área, el cambio de unidades con Perforación abierta y los
// "mouse bites" que colgaban el programa.
#include <gtest/gtest.h>
#include <cmath>
#include <sstream>
#include <QFile>
#include <QComboBox>
#include "io/FileExport.h"

#include <QAbstractButton>
#include <QKeyEvent>
#include <QTemporaryDir>
#include <QApplication>
#include <QMessageBox>
#include <QTimer>

#include "core/OriginalBugs.h"
#include "gui/App.h"
#include "gui/CanvasPicker.h"
#include "gui/MainGUI.h"
#include "gui/PlotCanvas.h"
#include "gui/editors/GrbEditor.h"
#include "gui/editors/GeoEditor.h"
#include "gui/tools/CutOutTool.h"
#include "gui/tools/DrillingTool.h"
#include "gui/tools/CornersTool.h"
#include "gui/widgets/RadioSet.h"
#include "gui/tools/TransformTool.h"
#include "gui/tools/DblSidedTool.h"
#include "gui/tools/IsolationTool.h"
#include "gui/tools/NccTool.h"
#include "gui/Preferences.h"
#include "gui/ToolsDBTab.h"
#include "gui/ToolsDatabase.h"
#include "gui/widgets/FCDetachableTab.h"
#include "gui/Translation.h"
#include "gui/ExclusionAreasManager.h"
#include "gui/editors/GCodeEditor.h"
#include "gui/objects/CNCJobObject.h"
#include "gui/objects/ObjectUIs.h"
#include "gui/objects/CNCAutolevel.h"
#include "gui/tools/InvertTool.h"
#include "gui/tools/PropertiesTool.h"
#include <QTreeWidgetItemIterator>
#include "gui/tools/ClearingTools.h"
#include "gui/shell/FCShell.h"
#include "gui/objects/ObjectCollection.h"
#include "gui/tools/ToolPanels.h"
#include "gui/objects/GeometryObject.h"
#include "io/ProjectFile.h"
#include "io/JsonValue.h"
#include <algorithm>
#include "gui/widgets/FCLabel.h"

using namespace flatcam;
using namespace flatcam::gui;

namespace {

const QString kLuz = QString(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz de noche Pascual-";

/// Acepta cualquier diálogo modal que aparezca (la confirmación de borrar, la de cambiar las unidades).
struct AutoAccept {
    QTimer timer;
    AutoAccept() {
        timer.setInterval(20);
        QObject::connect(&timer, &QTimer::timeout, [] {
            QWidget* w = QApplication::activeModalWidget();
            if (auto* mb = qobject_cast<QMessageBox*>(w)) {
                if (!mb->buttons().isEmpty()) mb->buttons().first()->click();
            } else if (auto* d = qobject_cast<QDialog*>(w)) {
                d->accept();
            }
        });
        timer.start();
    }
};

QString info(App& app) { return app.ui()->fcinfo->text->text(); }

void select(App& app, FlatCAMObj* o) { app.ui()->collection_view->setCurrentIndex(app.collection()->indexOf(o)); }

void deleteObject(App& app, FlatCAMObj* o) {
    select(app, o);
    ASSERT_TRUE(app.deleteSelected(true));
}

/// Un rectángulo con el mouse y el clic derecho que termina la elección.
void pickArea(App& app) {
    app.picker()->onRelease(QPointF(-200, -200), Qt::LeftButton, false);
    app.picker()->onRelease(QPointF(200, 200), Qt::LeftButton, false);
    app.picker()->onRelease(QPointF(200, 200), Qt::RightButton, false);
}

}  // namespace

TEST(GuiAudit, DrillingWithTheExcellonDeletedOrANewProject) {
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    FlatCAMObj* exc = app.openExcellon(kLuz + "PTH.drl");
    ASSERT_NE(exc, nullptr);
    select(app, exc);
    app.ui()->drill_btn->trigger();
    deleteObject(app, exc);
    EXPECT_EQ(app.drillingTool->generateCnc(), nullptr);  // antes: memoria liberada
    EXPECT_TRUE(info(app).contains(tr_("Object not found")));

    FlatCAMObj* again = app.openExcellon(kLuz + "PTH.drl");
    select(app, again);
    app.ui()->drill_btn->trigger();
    app.clearProject();
    EXPECT_EQ(app.drillingTool->generateCnc(), nullptr);
}

TEST(GuiAudit, ToolsThatWaitForClicksSurviveTheObjectBeingDeleted) {
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    // Código QR: generar, borrar el Gerber y hacer el clic.
    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    select(app, logo);
    app.ui()->qrcode_btn->trigger();
    app.qrcodeTool->text_data->setPlainText("hola");
    ASSERT_TRUE(app.qrcodeTool->execute());
    deleteObject(app, logo);
    app.qrcodeTool->onRelease(QPointF(1, 1), Qt::LeftButton);
    EXPECT_TRUE(app.collection()->objects().empty());

    // PCB a 2 caras: "Elegir agujero" y borrar el Excellon.
    FlatCAMObj* exc = app.openExcellon(kLuz + "PTH.drl");
    select(app, exc);
    app.ui()->dblsided_btn->trigger();
    app.dblsidedTool->exc_combo->setValue(exc->name());
    app.dblsidedTool->pick_hole_button->click();
    deleteObject(app, exc);
    EXPECT_FALSE(app.dblsidedTool->pickHoleAt(QPointF(-1.61, -4.31)));

    // Fiduciales a mano: los tres clics después de borrar el Gerber.
    FlatCAMObj* cu = app.openByExtension(kLuz + "B_Cu.gbr");
    select(app, cu);
    app.ui()->fiducials_btn->trigger();
    app.fiducialsTool->mode_radio->setValue(QString("manual"));
    app.fiducialsTool->addFiducials();
    deleteObject(app, cu);
    for (int i = 0; i < 3; ++i) app.fiducialsTool->onRelease(QPointF(i * 10, i * 10), Qt::LeftButton);
    EXPECT_TRUE(app.collection()->objects().empty());
    EXPECT_FALSE(app.fiducialsTool->isPicking());
}

TEST(GuiAudit, ClearingToolsDeletedWhilePickingTheArea) {
    // Antes: std::out_of_range desde un slot de Qt (el programa terminaba).
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    const std::size_t objects = app.collection()->objects().size();

    select(app, logo);
    app.ui()->ncc_btn->trigger();
    app.nccTool->select_combo->setCurrentIndex(1);
    app.nccTool->tools_table->selectAll();
    app.nccTool->generate_ncc_button->click();
    ASSERT_TRUE(app.picker()->active());
    app.nccTool->tools_table->selectAll();
    app.nccTool->deltool_btn->click();
    pickArea(app);
    EXPECT_EQ(app.collection()->objects().size(), objects);
    EXPECT_TRUE(info(app).contains(tr_("There are no tools selected in the Tool Table."))) << info(app).toStdString();

    select(app, logo);
    app.ui()->paint_btn->trigger();
    app.paintTool->selectmethod_combo->setCurrentIndex(2);
    app.paintTool->tools_table->selectAll();
    app.paintTool->generate_paint_button->click();
    ASSERT_TRUE(app.picker()->active());
    app.paintTool->tools_table->selectAll();
    app.paintTool->deltool_btn->click();
    pickArea(app);
    EXPECT_EQ(app.collection()->objects().size(), objects);

    select(app, logo);
    app.ui()->isolation_btn->trigger();
    app.isolationTool->select_combo->setCurrentIndex(1);
    app.isolationTool->tools_table->selectAll();
    app.isolationTool->generate_iso_button->click();
    ASSERT_TRUE(app.picker()->active());
    app.isolationTool->tools_table->selectAll();
    app.isolationTool->deltool_btn->click();
    pickArea(app);
    EXPECT_EQ(app.collection()->objects().size(), objects);
}

TEST(GuiAudit, DrillingParametersFollowTheUnits) {
    // Con la tecla Q el G-code en pulgadas salía con las Z en mm (-1,7 pulgadas = 43 mm de bajada).
    auto cutZ = [](bool original) {
        OriginalBugsScope scope(original);
        App app;
        FlatCAMObj* exc = app.openExcellon(kLuz + "PTH.drl");
        select(app, exc);
        app.ui()->drill_btn->trigger();
        const double before = app.drillingTool->cutz_entry->value();
        app.setUnitsAutoAnswer(true);
        app.onToggleUnitsClick();
        app.drillingTool->tools_table->selectAll();
        auto* cnc = dynamic_cast<CNCJobObject*>(app.drillingTool->generateCnc());
        EXPECT_NE(cnc, nullptr);
        const std::string g = cnc ? cnc->job().gcode() : std::string();
        return std::make_tuple(before, app.drillingTool->cutz_entry->value(), g);
    };
    {
        const auto [before, after, g] = cutZ(true);
        EXPECT_DOUBLE_EQ(after, before);  // el original deja los mm
    }
    const auto [before, after, g] = cutZ(false);
    EXPECT_NEAR(after, before / 25.4, 1e-3);
    EXPECT_EQ(g.find("Z-1.7000"), std::string::npos) << g.substr(0, 800);
    EXPECT_NE(g.find("Z-0.0669"), std::string::npos) << g.substr(0, 800);
}

TEST(GuiAudit, MouseBitesWithZeroDiameterAndSpacingDoNotHang) {
    OriginalBugsScope fixed(false);
    App app;
    FlatCAMObj* edge = app.openByExtension(kLuz + "Edge_Cuts.gbr");
    select(app, edge);
    app.ui()->cutout_btn->trigger();
    CutOutTool* c = app.cutoutTool;
    c->gaptype_radio->setValue(QString("mb"));
    c->mb_dia_entry->setValue(0);
    c->mb_spacing_entry->setValue(0);
    EXPECT_EQ(c->freeformCutout(), nullptr);
    EXPECT_TRUE(info(app).contains(tr_("Mouse bites diameter and spacing can't both be zero.")));
    EXPECT_EQ(c->rectangularCutout(), nullptr);
}

TEST(GuiAudit, DeletingTheEditedObjectFromTclDoesNotClaimItWasSaved) {
    AutoAccept accept;
    App app;
    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    select(app, logo);
    app.objectToEditor();
    bool ok = false;
    app.shell()->eval("delete {" + logo->name() + "}", &ok);
    // Como on_delete del original (ronda 7): con un editor abierto no se borra nada y se avisa.
    EXPECT_TRUE(info(app).contains(tr_("Save the work in Editor and try again ..."))) << info(app).toStdString();
    EXPECT_EQ(app.collection()->objects().size(), 1u);
    // Lo mismo desde Editar -> Borrar y el botón de la barra (antes borraba el objeto editado y se perdía lo editado).
    app.ui()->menueditdelete->trigger();
    EXPECT_EQ(app.collection()->objects().size(), 1u);
    app.editorToObject(true);
    EXPECT_FALSE(app.editorActive());
}

TEST(GuiAudit, GCodeEditorAfterItsCncJobIsDeleted) {
    // Antes: memoria liberada (el editor guardaba un puntero crudo al CNC Job).
    AutoAccept accept;
    App app;
    FlatCAMObj* cnc = app.openGcode(kLuz + "PTH.drl_cnc.nc");
    ASSERT_NE(cnc, nullptr);
    select(app, cnc);
    app.objectToEditor();
    bool ok = false;
    app.shell()->eval("delete {" + cnc->name() + "}", &ok);  // con el editor abierto no se borra (on_delete)
    app.gcodeEditor->onToggleAllRows();
    app.gcodeEditor->onRowSelectionChange();
    EXPECT_EQ(app.collection()->objects().size(), 1u);
    app.editorToObject(false);
    ASSERT_TRUE(app.deleteByName(cnc->name()));

    // Nuevo proyecto con el editor abierto: sale del editor.
    FlatCAMObj* again = app.openGcode(kLuz + "PTH.drl_cnc.nc");
    select(app, again);
    app.objectToEditor();
    ASSERT_TRUE(app.editorActive());
    app.clearProject();
    EXPECT_FALSE(app.editorActive());
    app.gcodeEditor->onToggleAllRows();
}

TEST(GuiAudit, ExclusionAreaWhileItsGeometryIsDeleted) {
    // Antes: el área terminada leía la estrategia y la Z del panel de la Geometría borrada.
    AutoAccept accept;
    App app;
    for (int round = 0; round < 2; ++round) {
        FlatCAMObj* geo = app.newGeometryObject();
        select(app, geo);
        app.showProperties(geo);
        auto* ui = qobject_cast<GeometryObjectUI*>(app.ui()->properties_scroll_area->widget());
        ASSERT_NE(ui, nullptr);
        ui->exclusion_cb->setChecked(true);
        ui->area_shape_radio->setValue("square");
        ui->add_area_button->click();
        ASSERT_TRUE(app.picker()->active());
        if (round == 0) {
            bool ok = false;
            app.shell()->eval("delete {" + geo->name() + "}", &ok);
            for (const QPointF& p : {QPointF(-200, -200), QPointF(200, 200)})
                app.picker()->onRelease(p, Qt::LeftButton, false);
            app.picker()->onRelease(QPointF(200, 200), Qt::RightButton, false);
            EXPECT_TRUE(app.excAreas()->areas().empty());
        } else {
            app.clearProject();  // Nuevo proyecto: la elección se cancela
            EXPECT_FALSE(app.picker()->active());
        }
    }
}

TEST(GuiAudit, OpenToolsFollowTheUnits) {
    // Con la tecla Q, NCC, Paint, Isolation y Corte se quedaban con los números en mm leídos como pulgadas.
    OriginalBugsScope fixed(false);
    App app;
    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    FlatCAMObj* edge = app.openByExtension(kLuz + "Edge_Cuts.gbr");
    select(app, logo);
    app.ui()->ncc_btn->trigger();
    app.ui()->paint_btn->trigger();
    app.ui()->isolation_btn->trigger();
    select(app, edge);
    app.ui()->cutout_btn->trigger();
    auto firstDia = [](const std::map<int, ClearingTool>& tools) { return tools.begin()->second.geo.tooldia; };
    ASSERT_FALSE(app.nccTool->tools().empty());
    const double ncc = firstDia(app.nccTool->tools()), paint = firstDia(app.paintTool->tools()),
                 iso = firstDia(app.isolationTool->tools()), cut = app.cutoutTool->dia->value(),
                 margin = app.nccTool->ncc_margin_entry->value();
    app.setUnitsAutoAnswer(true);
    app.onToggleUnitsClick();
    EXPECT_NEAR(firstDia(app.nccTool->tools()), ncc / 25.4, 1e-4);
    EXPECT_NEAR(firstDia(app.paintTool->tools()), paint / 25.4, 1e-4);
    EXPECT_NEAR(firstDia(app.isolationTool->tools()), iso / 25.4, 1e-4);
    EXPECT_NEAR(app.cutoutTool->dia->value(), cut / 25.4, 1e-4);
    EXPECT_NEAR(app.nccTool->ncc_margin_entry->value(), margin / 25.4, 1e-4);
    EXPECT_NE(app.cutoutTool->rectangularCutout(), nullptr) << info(app).toStdString();
    // Al volver a abrir una herramienta, sus valores de las preferencias también están en pulgadas.
    select(app, edge);
    app.ui()->cutout_btn->trigger();
    EXPECT_NEAR(app.cutoutTool->dia->value(), cut / 25.4, 1e-3);
    select(app, logo);
    app.ui()->ncc_btn->trigger();
    EXPECT_NEAR(firstDia(app.nccTool->tools()), ncc / 25.4, 1e-3);
}

// ======================================================================== ronda 4

TEST(GuiAudit, TuplePreferencesAfterSavingOrToggleUnits) {
    // readForm guarda los NumericalEvalTupleEntry como listas: después de Aplicar, Guardar o la tecla Q, Pasta de
    // soldar se quedaba con boquillas de 0 y el X,Y de cambio en (0, 0), y Calibración sin el X,Y de cambio.
    OriginalBugsScope fixed(false);
    App app;
    app.preferences()->open();
    app.preferences()->readForm();
    ASSERT_TRUE(app.preferences()->value("tools_solderpaste_tools").isArray());
    EXPECT_EQ(defCsv("tools_solderpaste_tools"), "1.0, 0.3");
    FlatCAMObj* mask = app.openGerber(QString(FLATCAM_TEST_DATA_DIR) + "/PCB principal-B_Mask.gbs");
    ASSERT_NE(mask, nullptr);
    QKeyEvent alt(QEvent::KeyPress, Qt::Key_K, Qt::AltModifier);
    QApplication::sendEvent(app.ui(), &alt);
    SolderPasteTool* t = app.solderPasteTool;
    ASSERT_EQ(t->tools_table->rowCount(), 2);
    EXPECT_EQ(t->tools_table->item(0, 1)->text(), "0.3000");
    EXPECT_EQ(t->tools_table->item(1, 1)->text(), "1.0000");
    EXPECT_FALSE(t->xy_toolchange_entry->text().contains('['));
    app.calibrationTool->setToolUi();
    EXPECT_FALSE(app.calibrationTool->toolchange_xy_entry->text().contains('['));

    // Con la tecla Q, el X,Y de cambio queda en pulgadas y llega al G-code.
    app.preferences()->set("tools_solderpaste_xy_toolchange", JsonValue::string("25.4, 50.8"));
    app.setUnitsAutoAnswer(true);
    app.onToggleUnitsClick();
    QApplication::sendEvent(app.ui(), &alt);
    EXPECT_EQ(t->xy_toolchange_entry->text(), "1.0, 2.0");
    t->obj_combo->setValue(mask->name());
    ASSERT_NE(t->createGeometry(), nullptr) << info(app).toStdString();
    FlatCAMObj* cnc = t->createGcode();
    ASSERT_NE(cnc, nullptr) << info(app).toStdString();
    const std::string txt = static_cast<CNCJobObject*>(cnc)->exportText();
    EXPECT_NE(txt.find("X1.0000 Y2.0000"), std::string::npos) << txt.substr(0, 1500);
    EXPECT_EQ(txt.find("G00 X0.0000 Y0.0000"), std::string::npos);
}

TEST(GuiAudit, GeometryToolPositionsFollowTheUnits) {
    // Con Q, la Z inicial, el X,Y final y el de cambio de herramienta de una Geometría quedaban en mm.
    OriginalBugsScope fixed(false);
    App app;
    bool ok = false;
    app.shell()->eval("new_geometry g", &ok);
    app.shell()->eval("add_rectangle g 0 0 10 10", &ok);
    auto* geo = dynamic_cast<GeometryObject*>(app.collection()->byName("g"));
    ASSERT_NE(geo, nullptr);
    const int id = geo->tools().begin()->first;
    GeometryTool& tool = geo->tools().begin()->second;
    tool.toolchange = true;
    tool.data.toolchangeXY = std::array<double, 2>{25.4, 50.8};
    tool.data.endXY = std::array<double, 2>{76.2, 101.6};
    tool.data.startZ = 12.7;
    tool.data.extracutLength = 2.54;
    app.setUnitsAutoAnswer(true);
    app.onToggleUnitsClick();
    const GeometryTool& t = geo->tools().at(id);
    EXPECT_NEAR(t.data.toolchangeXY->at(0), 1.0, 1e-9);
    EXPECT_NEAR(t.data.toolchangeXY->at(1), 2.0, 1e-9);
    EXPECT_NEAR(t.data.endXY->at(0), 3.0, 1e-9);
    EXPECT_NEAR(*t.data.startZ, 0.5, 1e-9);
    EXPECT_NEAR(t.data.extracutLength, 0.1, 1e-9);
    FlatCAMObj* cnc = app.generateCncJob(geo, {id}, nullptr);
    ASSERT_NE(cnc, nullptr) << info(app).toStdString();
    const std::string txt = static_cast<CNCJobObject*>(cnc)->exportText();
    EXPECT_NE(txt.find("G00 X1.0000 Y2.0000"), std::string::npos) << txt.substr(0, 1500);
    EXPECT_EQ(txt.find("X25.4000"), std::string::npos);
}

TEST(GuiAudit, ProjectsKeepTheUnitsOfTheirObjects) {
    // Un objeto en pulgadas se guardaba con "units": "MM" y al abrir el proyecto no se convertía.
    OriginalBugsScope fixed(false);
    QTemporaryDir tmp;
    const QString file = tmp.filePath("units.FlatPrj");
    double width = 0;
    {
        App app;
        FlatCAMObj* edge = app.openByExtension(kLuz + "Edge_Cuts.gbr");
        ASSERT_NE(edge, nullptr);
        width = edge->bounds().width();
        app.setUnitsAutoAnswer(true);
        app.onToggleUnitsClick();  // a pulgadas
        ASSERT_NEAR(edge->bounds().width(), width / 25.4, 1e-6);
        ASSERT_TRUE(app.saveProject(file));
        app.onToggleUnitsClick();  // de vuelta a mm (las preferencias quedan en mm)
    }
    JsonValue root;
    std::string error;
    ASSERT_TRUE(ProjectFile::read(file.toStdString(), root, error));
    EXPECT_EQ(root["objs"].items().at(0)["units"].text(), "IN");
    App again;
    ASSERT_EQ(appUnits(), "MM");
    ASSERT_TRUE(again.openProject(file));
    FlatCAMObj* edge = again.collection()->objects().at(0);
    EXPECT_NEAR(edge->bounds().width(), width, 1e-6);
}

TEST(GuiAudit, UnitsCannotChangeInsideAnEditorAndCancelKeepsThem) {
    OriginalBugsScope fixed(false);
    App app;
    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    ASSERT_NE(logo, nullptr);
    const double width = logo->bounds().width();
    // Cancelar el diálogo: el original ponía la opción en las unidades nuevas y las tomaba sin convertir nada.
    app.setUnitsAutoAnswer(false);
    app.onToggleUnitsClick();
    EXPECT_EQ(appUnits(), "MM");
    EXPECT_NEAR(logo->bounds().width(), width, 1e-9);
    // Con el editor abierto lo editado quedaba en las unidades anteriores: se cancela con un aviso.
    select(app, logo);
    app.objectToEditor();
    ASSERT_TRUE(app.editorActive());
    app.setUnitsAutoAnswer(true);
    app.onToggleUnitsClick();
    EXPECT_EQ(appUnits(), "MM");
    EXPECT_NEAR(logo->bounds().width(), width, 1e-9);
    EXPECT_TRUE(info(app).contains(tr_("Exit the editor before changing the units."))) << info(app).toStdString();
    app.editorToObject(false, true);
    app.onToggleUnitsClick();
    EXPECT_EQ(appUnits(), "IN");
}

TEST(GuiAudit, SolderPasteRecognisesItsGeometryByTheObject) {
    // Se reconocía por la dirección del objeto: una Geometría nueva en la misma dirección pasaba por suya.
    OriginalBugsScope fixed(false);
    App app;
    FlatCAMObj* mask = app.openGerber(QString(FLATCAM_TEST_DATA_DIR) + "/PCB principal-B_Mask.gbs");
    QKeyEvent alt(QEvent::KeyPress, Qt::Key_K, Qt::AltModifier);
    QApplication::sendEvent(app.ui(), &alt);
    SolderPasteTool* t = app.solderPasteTool;
    t->obj_combo->setValue(mask->name());
    FlatCAMObj* paste = t->createGeometry();
    ASSERT_NE(paste, nullptr);
    deleteObject(app, paste);
    FlatCAMObj* plain = app.newGeometryObject();
    ASSERT_NE(plain, nullptr);
    t->setToolUi();
    t->geo_obj_combo->setValue(plain->name());
    EXPECT_EQ(t->createGcode(), nullptr);
    EXPECT_TRUE(info(app).contains("solder_paste_tool")) << info(app).toStdString();
}

TEST(GuiAudit, PythonLiteralsWithExponent) {
    // eval("1e1") es 10.0 en Python; set_origin y los campos con fórmulas lo rechazaban.
    EXPECT_DOUBLE_EQ(pyEvalLiteral("1e1").toDouble(), 10.0);
    EXPECT_FALSE(pyEvalLiteral("1e1").isInteger());
    EXPECT_DOUBLE_EQ(pyEvalLiteral("1.5E-3").toDouble(), 0.0015);
    EXPECT_DOUBLE_EQ(pyEvalLiteral("007e1").toDouble(), 70.0);
    EXPECT_TRUE(pyEvalLiteral("1e").isNull());
    EXPECT_TRUE(pyEvalLiteral("012").isNull());
    EXPECT_TRUE(pyEvalLiteral("12").isInteger());
    App app;
    bool ok = false;
    app.shell()->eval("new_geometry g", &ok);
    app.shell()->eval("add_rectangle g 0 0 10 10", &ok);
    app.shell()->eval("set_origin 1e1,2", &ok);
    EXPECT_FALSE(info(app).contains("could not convert")) << info(app).toStdString();
    EXPECT_NEAR(app.collection()->byName("g")->bounds().left(), 10.0, 1e-9);
}

TEST(GuiAudit, ObjectsCreatedInTheAppHaveTheAppUnits) {
    // Ronda 5: un Gerber o Excellon que arma la aplicación (Archivo -> Nuevo, herramientas, unir, convertir) con la
    // aplicación en pulgadas decía MM, y al guardar el proyecto y volver a abrirlo se escalaba 25,4 veces.
    OriginalBugsScope fixed(false);
    App app;
    app.setUnitsAutoAnswer(true);
    app.onToggleUnitsClick();
    ASSERT_EQ(appUnitsKind(), Units::Inches);
    FlatCAMObj* g = app.newGerberObject();
    FlatCAMObj* e = app.newExcellonObject();
    ASSERT_NE(g, nullptr);
    ASSERT_NE(e, nullptr);
    EXPECT_EQ(g->objectUnits(), std::optional<Units>(Units::Inches));
    EXPECT_EQ(e->objectUnits(), std::optional<Units>(Units::Inches));
}

TEST(GuiAudit, NumericPreferencesStayNumbersAfterToggleOrSave) {
    // Ronda 5: la tecla Q guardaba como lista las opciones de un número (tools_paint_tooldia) y defNum daba 0
    // (Pintar del editor de Geometría, los comandos Tcl isolate, follow y paint); después de Guardar,
    // ncc_clear y paint sin -tooldia fallaban con el texto de la lista.
    OriginalBugsScope fixed(false);
    App app;
    app.setUnitsAutoAnswer(true);
    app.onToggleUnitsClick();
    EXPECT_TRUE(app.preferences()->value("tools_paint_tooldia").isNumber());
    EXPECT_NEAR(defNum("tools_paint_tooldia"), 0.3 / 25.4, 1e-4);
    app.onToggleUnitsClick();
    EXPECT_NEAR(defNum("tools_paint_tooldia"), 0.3, 1e-3);
    app.preferences()->open();
    app.preferences()->readForm();
    ASSERT_TRUE(app.preferences()->value("tools_ncc_tools").isArray());
    EXPECT_NEAR(defNum("tools_iso_tooldia"), 0.1, 1e-3);  // ida y vuelta: 4 decimales en pulgadas
    bool ok = false;
    app.shell()->eval("new_geometry g", &ok);
    app.shell()->eval("add_rectangle g 0 0 10 10", &ok);
    const QString r = app.shell()->eval("ncc_clear g -all -outname g_ncc", &ok);
    EXPECT_NE(app.collection()->byName("g_ncc"), nullptr) << r.toStdString() << info(app).toStdString();
}

TEST(GuiAudit, TheShownToolFollowsTheUnits) {
    // Ronda 5: con Film (o Pasta de soldar, Panelizar, ...) a la vista, la tecla Q dejaba sus medidas en mm.
    OriginalBugsScope fixed(false);
    App app;
    app.ui()->film_tool_menuAction->trigger();
    ASSERT_EQ(app.ui()->tool_scroll_area->widget(), app.filmTool);
    EXPECT_NEAR(app.filmTool->boundary_entry->value(), 1.0, 1e-9);
    app.setUnitsAutoAnswer(true);
    app.onToggleUnitsClick();
    EXPECT_NEAR(app.filmTool->boundary_entry->value(), 1.0 / 25.4, 1e-4);
}

TEST(GuiAudit, SetSysUnitsTogglesLikeTheKey) {
    // Ronda 5: set_sys units IN solo cambiaba la opción (sin convertir los objetos ni el rótulo) y aceptaba "XX".
    OriginalBugsScope fixed(false);
    App app;
    bool ok = false;
    app.shell()->eval("new_geometry g", &ok);
    app.shell()->eval("add_rectangle g 0 0 25.4 25.4", &ok);
    app.shell()->eval("set_sys units in", &ok);
    EXPECT_TRUE(ok);
    EXPECT_EQ(appUnits(), "IN");
    EXPECT_EQ(app.ui()->units_label->text(), "[in]");
    EXPECT_NEAR(app.collection()->byName("g")->bounds().right(), 1.0, 1e-6);
    app.shell()->eval("set_sys units XX", &ok);
    EXPECT_EQ(appUnits(), "IN");
    EXPECT_TRUE(info(app).contains("IN or MM") || !ok) << info(app).toStdString();
}

TEST(GuiAudit, ProjectsKeepTheFileOrderOfClearElements) {
    // Ronda 5: el orden del archivo (ApertureGeometry::seq) no se guardaba en el proyecto; al abrirlo y exportar el
    // Gerber, lo borrado (LPC) de la apertura declarada antes iba antes que el cobre y el agujero se perdía.
    OriginalBugsScope fixed(false);
    QTemporaryDir tmp;
    const QString gbr = tmp.filePath("hole.gbr");
    {
        QFile f(gbr);
        ASSERT_TRUE(f.open(QIODevice::WriteOnly));
        f.write("%FSLAX46Y46*%\n%MOMM*%\n%ADD10C,0.5*%\n%ADD11R,4.0X4.0*%\nD11*\nX0Y0D03*\n%LPC*%\nD10*\nX0Y0D03*\nM02*\n");
    }
    const QString file = tmp.filePath("hole.FlatPrj");
    {
        App app;
        ASSERT_NE(app.openGerber(gbr), nullptr);
        ASSERT_TRUE(app.saveProject(file));
    }
    App again;
    ASSERT_TRUE(again.openProject(file));
    auto* obj = dynamic_cast<GerberObject*>(again.collection()->objects().at(0));
    ASSERT_NE(obj, nullptr);
    GerberExportFormat fmt;
    fmt.units = "MM";
    fmt.appUnits = "MM";
    fmt.whole = 3;
    fmt.fract = 6;
    const std::string out = exportGerber(obj->gerber(), fmt, {});
    std::vector<std::string> lines;
    std::istringstream in(out);
    for (std::string l; std::getline(in, l);) lines.push_back(l);
    Gerber back;
    ASSERT_TRUE(back.parseLines(lines));
    EXPECT_NEAR(Shape::unaryUnion(back.solidGeometry()).area(), 16.0 - 0.0625 * M_PI, 1e-3) << out;
}

namespace {
/// Un CNC Job de geometría de un cuadrado de 10 x 10 (en las unidades de la aplicación), con el postprocesador.
CNCJobObject* squareJob(App& app, const QString& pp, double side = 10.0, double offset = 5.0) {
    bool ok = false;
    app.shell()->eval("new_geometry g", &ok);
    app.shell()->eval(QString("add_rectangle g %1 %1 %2 %2").arg(offset).arg(offset + side), &ok);
    auto* geo = dynamic_cast<GeometryObject*>(app.collection()->byName("g"));
    if (!geo) return nullptr;
    geo->tools().begin()->second.ppname = pp;
    return static_cast<CNCJobObject*>(app.generateCncJob(geo, {geo->tools().begin()->first}, nullptr));
}
}  // namespace

TEST(GuiAudit, ReopenedCncJobsExportTheSameCode) {
    // Ronda 6: un CNC Job en pulgadas reabierto de un proyecto exportaba G21 con las coordenadas en pulgadas (la
    // máquina cortaba 25,4 veces más chico) y el rango de la cabecera crecía con el radio de la herramienta.
    QTemporaryDir tmp;
    for (bool original : {false, true}) {  // con las correcciones se guarda gc_start; en modo original se reconstruye
        OriginalBugsScope scope(original);
        const QString file = tmp.filePath(original ? "o.FlatPrj" : "f.FlatPrj");
        std::string before;
        {
            App app;
            app.setUnitsAutoAnswer(true);
            app.onToggleUnitsClick();  // a pulgadas
            CNCJobObject* cnc = squareJob(app, "default", 1.0, 0.2);
            ASSERT_NE(cnc, nullptr) << info(app).toStdString();
            before = cnc->exportText();
            ASSERT_NE(before.find("G20"), std::string::npos) << before;
            ASSERT_TRUE(app.saveProject(file));
            app.onToggleUnitsClick();  // las preferencias vuelven a mm
        }
        App again;
        again.setUnitsAutoAnswer(true);
        again.onToggleUnitsClick();
        ASSERT_TRUE(again.openProject(file));
        auto* cnc = dynamic_cast<CNCJobObject*>(again.collection()->byName("g_cnc"));
        ASSERT_NE(cnc, nullptr);
        const std::string after = cnc->exportText();
        EXPECT_NE(after.find("G20"), std::string::npos) << after;
        EXPECT_EQ(after.find("G21"), std::string::npos) << after;
        if (!original) EXPECT_EQ(after, before);
        again.onToggleUnitsClick();
    }
}

TEST(GuiAudit, CncJobsWithG0AndG1AreDrawn) {
    // Ronda 6: los trabajos con G0/G1 (Marlin, Repetier, Marlin_laser_*), Roland ("Z x,y,z;") y hpgl ("PA x,y;") no
    // se dibujaban y sus límites eran (0, 0, 0, 0).
    OriginalBugsScope fixed(false);
    for (const char* pp : {"Marlin", "Repetier", "Marlin_laser_FAN_pin", "Roland_MDX_20", "hpgl", "default"}) {
        App app;
        CNCJobObject* cnc = squareJob(app, pp);
        ASSERT_NE(cnc, nullptr) << pp << " " << info(app).toStdString();
        const PlotLayerData d = cnc->plotData();
        EXPECT_FALSE(d.fill.empty()) << pp;
        EXPECT_NEAR(d.pathBounds.right(), 15.0, 0.05) << pp;
        EXPECT_NEAR(d.pathBounds.bottom(), 15.0, 0.05) << pp;
    }
}

TEST(GuiAudit, DrillcncjobHasItsToolsAndKeepsItsStartCode) {
    // Ronda 6: drillcncjob creaba el trabajo sin filas de herramientas (panel vacío, dibujado como geometría) y al
    // reabrir el proyecto perdía el código de inicio (sin G21 G90 G94).
    OriginalBugsScope fixed(false);
    QTemporaryDir tmp;
    const QString file = tmp.filePath("drill.FlatPrj");
    std::string before;
    {
        App app;
        bool ok = false;
        app.shell()->eval(QString("open_excellon {%1} -outname pth").arg(kLuz + "PTH.drl"), &ok);
        const QString r = app.shell()->eval("drillcncjob pth -drilled_dias all -outname pth_cnc", &ok);
        auto* cnc = dynamic_cast<CNCJobObject*>(app.collection()->byName("pth_cnc"));
        ASSERT_NE(cnc, nullptr) << r.toStdString() << info(app).toStdString();
        EXPECT_TRUE(cnc->isDrilling());
        EXPECT_FALSE(cnc->tools().empty());
        before = cnc->exportText();
        ASSERT_NE(before.find("G21"), std::string::npos);
        ASSERT_TRUE(app.saveProject(file));
    }
    App again;
    ASSERT_TRUE(again.openProject(file));
    auto* cnc = dynamic_cast<CNCJobObject*>(again.collection()->byName("pth_cnc"));
    ASSERT_NE(cnc, nullptr);
    EXPECT_EQ(cnc->exportText(), before);
}

TEST(GuiAudit, ImportedOrRestoredPreferencesConvertTheObjects) {
    // Ronda 7: importar unas preferencias en pulgadas (o restaurar las de fábrica estando en pulgadas) cambiaba las
    // unidades sin convertir los objetos ni el rótulo: el corte de una placa de 70 mm salía de 70 pulgadas.
    OriginalBugsScope fixed(false);
    QTemporaryDir tmp;
    const QString inches = tmp.filePath("in.FlatConfig");
    {
        App app;
        app.setUnitsAutoAnswer(true);
        app.onToggleUnitsClick();
        ASSERT_TRUE(app.onExportPreferences(inches));
        app.onToggleUnitsClick();
    }
    App app;
    FlatCAMObj* edge = app.openByExtension(kLuz + "Edge_Cuts.gbr");
    ASSERT_NE(edge, nullptr);
    const double width = edge->bounds().width();
    app.onImportPreferences(inches);
    EXPECT_EQ(appUnits(), "IN");
    EXPECT_EQ(app.ui()->units_label->text(), "[in]");
    EXPECT_NEAR(edge->bounds().width(), width / 25.4, 1e-6);
    app.preferences()->onRestoreDefaults();
    EXPECT_EQ(appUnits(), "MM");
    EXPECT_EQ(app.ui()->units_label->text(), "[mm]");
    EXPECT_NEAR(edge->bounds().width(), width, 1e-6);
}

TEST(GuiAudit, ToolsDatabaseRenumbersAfterDeleting) {
    // Ronda 8: borrar una herramienta que no es la última dejaba las claves {1, 3}; la fila 2 no apuntaba a nada y
    // "Agregar" creaba la clave 3, que pisaba una herramienta guardada.
    OriginalBugsScope fixed(false);
    QTemporaryDir data;
    App app;
    app.setDataPath(data.path());
    ToolsDatabase::ensureFile(data.path());
    app.ui()->menuoptions_tools_db->trigger();
    auto* tab = qobject_cast<ToolsDBTab*>(app.ui()->plot_tab_area->currentWidget());
    ASSERT_NE(tab, nullptr);
    for (int i = 0; i < 3; ++i) tab->addTool();
    tab->tree_widget->clearSelection();
    tab->tree_widget->setCurrentItem(tab->tree_widget->topLevelItem(1));
    tab->tree_widget->topLevelItem(1)->setSelected(true);
    tab->deleteTools();
    ASSERT_EQ(tab->tree_widget->topLevelItemCount(), 2);
    EXPECT_NE(tab->tools().find("2"), nullptr);
    EXPECT_EQ(tab->tools().find("3"), nullptr);
    tab->addTool();
    EXPECT_EQ(tab->tree_widget->topLevelItemCount(), 3);
    EXPECT_EQ(tab->tools().members().size(), 3u);
}

TEST(GuiAudit, PreferencesAreNotImportedOrRestoredWithAnEditorOpen) {
    // Ronda 8: con un editor abierto se volvía a "MM" pero las demás opciones quedaban en pulgadas.
    OriginalBugsScope fixed(false);
    QTemporaryDir tmp;
    const QString inches = tmp.filePath("in.FlatConfig");
    {
        App app;
        app.setUnitsAutoAnswer(true);
        app.onToggleUnitsClick();
        ASSERT_TRUE(app.onExportPreferences(inches));
        app.onToggleUnitsClick();
    }
    App app;
    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    select(app, logo);
    app.objectToEditor();
    ASSERT_TRUE(app.editorActive());
    const double dia = defNum("tools_cutout_tooldia");
    app.onImportPreferences(inches);
    EXPECT_EQ(appUnits(), "MM");
    EXPECT_DOUBLE_EQ(defNum("tools_cutout_tooldia"), dia);
    EXPECT_TRUE(info(app).contains(tr_("Save the work in Editor and try again ..."))) << info(app).toStdString();
    app.preferences()->set("tools_cutout_tooldia", flatcam::JsonValue::real(1.0));
    app.preferences()->onRestoreDefaults();
    EXPECT_DOUBLE_EQ(defNum("tools_cutout_tooldia"), 1.0);
    app.editorToObject(false);
}

TEST(GuiAudit, EditorSavesIntoTheEditedObjectAfterSetActive) {
    // Ronda 9: al salir del editor se guardaba en el objeto activo; un `set_active` durante la edición mandaba lo
    // editado a otro objeto.
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    bool ok = false;
    for (const char* cmd : {"new_geometry a", "add_rectangle a 0 0 1 1", "new_geometry b", "add_circle b 5 5 1"})
        app.shell()->eval(cmd, &ok);
    auto* a = dynamic_cast<GeometryObject*>(app.collection()->byName("a"));
    auto* b = dynamic_cast<GeometryObject*>(app.collection()->byName("b"));
    ASSERT_TRUE(a && b);
    const double circle = Shape::unaryUnion(b->solidGeometry()).length();
    const double rect = Shape::unaryUnion(a->solidGeometry()).length();
    ASSERT_GT(circle, 0.0);
    ASSERT_GT(rect, 0.0);
    select(app, a);
    app.objectToEditor();
    ASSERT_TRUE(app.editorActive());
    // `set_active` suma b a la selección; con a fuera de ella (como si b fuera antes en la lista) el activo es b.
    app.shell()->eval("set_active b", &ok);
    app.setActive(a, false);
    ASSERT_EQ(app.activeObject(), b);
    app.editorToObject(true);
    EXPECT_FALSE(app.editorActive());
    // Ronda 12: al salir, las Propiedades del objeto que quedó elegido (no el panel del editor).
    EXPECT_EQ(app.ui()->properties_scroll_area->widget(), b->propertiesUi());
    EXPECT_NEAR(Shape::unaryUnion(b->solidGeometry()).length(), circle, 1e-9);
    EXPECT_NEAR(Shape::unaryUnion(a->solidGeometry()).length(), rect, 1e-9);
}

TEST(GuiAudit, ToolsDatabaseRenumbersAKeyGapWhenOpened) {
    // Ronda 9: una base con huecos (borrados en otra versión o a mano) dejaba filas que no apuntaban a nada.
    OriginalBugsScope fixed(false);
    QTemporaryDir data;
    App app;
    app.setDataPath(data.path());
    ToolsDatabase::ensureFile(data.path());
    app.ui()->menuoptions_tools_db->trigger();
    auto* tab = qobject_cast<ToolsDBTab*>(app.ui()->plot_tab_area->currentWidget());
    ASSERT_NE(tab, nullptr);
    for (int i = 0; i < 3; ++i) tab->addTool();
    tab->save(true);
    app.ui()->plot_tab_area->closeTab(app.ui()->plot_tab_area->indexOf(tab));
    JsonValue db;
    QString error;
    const QString file = ToolsDatabase::fileName(data.path());
    ASSERT_TRUE(ToolsDatabase::load(file, db, error)) << error.toStdString();
    auto& m = db.members();
    m.erase(std::remove_if(m.begin(), m.end(), [](const auto& kv) { return kv.first == "2"; }), m.end());
    ASSERT_TRUE(ToolsDatabase::save(file, db));
    app.ui()->menuoptions_tools_db->trigger();
    tab = qobject_cast<ToolsDBTab*>(app.ui()->plot_tab_area->currentWidget());
    ASSERT_NE(tab, nullptr);
    ASSERT_EQ(tab->tree_widget->topLevelItemCount(), 2);
    EXPECT_NE(tab->tools().find("2"), nullptr);
    EXPECT_EQ(tab->tools().find("3"), nullptr);
}

TEST(GuiAudit, TclDeleteWithAnEditorOpenKeepsTheEditedObjectActive) {
    // Ronda 9: `delete` de otro objeto con un editor abierto lo elegía antes de negarse, y al salir del editor se
    // guardaba en ese objeto.
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    FlatCAMObj* cut = app.openByExtension(kLuz + "Edge_Cuts.gbr");
    ASSERT_TRUE(logo && cut);
    select(app, logo);
    app.objectToEditor();
    bool ok = false;
    app.shell()->eval("delete {" + cut->name() + "}", &ok);
    EXPECT_EQ(app.collection()->objects().size(), 2u);
    EXPECT_EQ(app.activeObject(), logo);
    app.editorToObject(false);
}

namespace {
int codeEditorTabs(App& app) {
    int n = 0;
    FCDetachableTab2* area = app.ui()->plot_tab_area;
    for (int i = 0; i < area->count(); ++i)
        if (area->tabText(i) == tr_("Code Editor")) ++n;
    return n;
}
}  // namespace

TEST(GuiAudit, OpeningAProjectStartsLikeNewProject) {
    // Ronda 10: abrir un proyecto no borraba las áreas de exclusión (seguían desviando los viajes de los CNC Job del
    // proyecto abierto) ni cerraba la pestaña del editor de código (quedaba protegida, con el texto viejo).
    AutoAccept accept;
    App app;
    auto* exc = static_cast<ExcellonObject*>(app.openByExtension(kLuz + "PTH.drl"));
    ASSERT_NE(exc, nullptr);
    app.ui()->collection_view->setCurrentIndex(app.collection()->indexOf(exc));
    DrillingTool* t = app.drillingTool;
    app.runTool(t, DrillingTool::info());
    t->setToolUi();
    t->exclusion_cb->setEnabled(true);
    t->exclusion_cb->setChecked(true);
    t->area_shape_radio->setValue("square");
    PlotCanvas* canvas = app.ui()->plotCanvas();
    auto click = [&](double x, double y, Qt::MouseButton b) { Q_EMIT canvas->mouseReleased(QPointF(x, y), b, false); };
    t->add_area_button->click();
    click(100, 100, Qt::LeftButton);
    click(110, 110, Qt::LeftButton);
    click(110, 110, Qt::RightButton);
    ASSERT_EQ(app.excAreas()->areas().size(), 1u);
    FlatCAMObj* cnc = app.openGcode(kLuz + "PTH.drl_cnc.nc");
    ASSERT_NE(cnc, nullptr);
    select(app, cnc);
    app.objectToEditor();
    ASSERT_EQ(codeEditorTabs(app), 1);
    ASSERT_TRUE(app.openProject(QString(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz_de_noche_reducido.FlatPrj"));
    EXPECT_TRUE(app.excAreas()->areas().empty());
    EXPECT_EQ(codeEditorTabs(app), 0);
    EXPECT_FALSE(app.editorActive());
}

TEST(GuiAudit, NoSecondEditorWhileEditing) {
    // Ronda 10: desde el editor de G-code se podía entrar al de Gerber (el menú Editar sigue habilitado); al salir
    // quedaba la pestaña del editor de código.
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    FlatCAMObj* cnc = app.openGcode(kLuz + "PTH.drl_cnc.nc");
    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    ASSERT_TRUE(cnc && logo);
    select(app, cnc);
    app.objectToEditor();
    select(app, logo);
    app.ui()->menueditedit->trigger();
    EXPECT_FALSE(app.grbEditor->active());
    EXPECT_TRUE(info(app).contains(tr_("Save the work in Editor and try again ..."))) << info(app).toStdString();
    app.editorToObject(false);
    EXPECT_FALSE(app.editorActive());
    EXPECT_EQ(codeEditorTabs(app), 0);
}

TEST(GuiAudit, ToolsDatabaseSendsToTheLastRequester) {
    // Ronda 10: con la base ya abierta desde el menú, "Agregar desde la base" de NCC mandaba la herramienta a donde se
    // la abrió primero.
    OriginalBugsScope fixed(false);
    QTemporaryDir data;
    App app;
    app.setDataPath(data.path());
    ToolsDatabase::ensureFile(data.path());
    app.ui()->menuoptions_tools_db->trigger();
    auto* tab = qobject_cast<ToolsDBTab*>(app.ui()->plot_tab_area->currentWidget());
    ASSERT_NE(tab, nullptr);
    tab->addTool();
    NccTool* ncc = app.nccTool;
    app.ui()->ncc_btn->trigger();
    const std::size_t before = ncc->tools().size();
    ncc->addtool_from_db_btn->click();
    tab = qobject_cast<ToolsDBTab*>(app.ui()->plot_tab_area->currentWidget());
    ASSERT_NE(tab, nullptr);
    tab->tree_widget->clearSelection();
    tab->tree_widget->topLevelItem(0)->setSelected(true);
    // Llega a NCC (antes iba a la Geometría activa, que no hay: no pasaba nada).
    tab->requestTool();
    EXPECT_EQ(ncc->tools().size(), before + 1);
}

TEST(GuiAudit, SetSysUnitsWithAnEditorOpenIsATclError) {
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    select(app, logo);
    app.objectToEditor();
    bool ok = true;
    app.shell()->eval("set_sys units IN", &ok);
    EXPECT_FALSE(ok);
    EXPECT_EQ(appUnits(), "MM");
    app.editorToObject(false);
}

TEST(GuiAudit, ExportAndSaveUseThePreferencesAfterOpeningAProject) {
    // Ronda 11: con un proyecto abierto, exportar y guardar tomaban las opciones guardadas en el proyecto.
    QTemporaryDir tmp;
    App app;
    app.preferences()->set("gerber_exp_zeros", JsonValue::string("T"));
    app.preferences()->set("gerber_exp_units", JsonValue::string("MM"));
    app.preferences()->set("global_save_compressed", JsonValue::boolean(false));
    ASSERT_TRUE(app.openProject(QString(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz_de_noche_reducido.FlatPrj"));
    FlatCAMObj* grb = nullptr;
    for (FlatCAMObj* o : app.collection()->objects())
        if (o->kind() == ObjectKind::Gerber) grb = o;
    ASSERT_NE(grb, nullptr);
    const QString text = app.exportedText(grb);
    EXPECT_TRUE(text.contains("%FST")) << text.left(400).toStdString();
    EXPECT_TRUE(text.contains("%MOMM*%")) << text.left(400).toStdString();
    const QString p = tmp.filePath("p.FlatPrj");
    ASSERT_TRUE(app.saveProject(p));
    QFile f(p);
    ASSERT_TRUE(f.open(QIODevice::ReadOnly));
    EXPECT_EQ(f.read(1), QByteArray("{"));
}

TEST(GuiAudit, TclOpenProjectAddsToTheCurrentProject) {
    // Ronda 11: `open_project` de Tcl (cli=True en el original) no empieza un proyecto nuevo: agrega los objetos.
    AutoAccept accept;
    App app;
    bool ok = false;
    app.shell()->eval("open_gerber {" + kLuz + "Logo.gbr} -outname keepme", &ok);
    ASSERT_NE(app.collection()->byName("keepme"), nullptr);
    app.shell()->eval(QString("open_project {%1/luz_de_noche/luz_de_noche_reducido.FlatPrj}").arg(FLATCAM_TEST_DATA_DIR),
                      &ok);
    EXPECT_NE(app.collection()->byName("keepme"), nullptr);
    EXPECT_GT(app.collection()->objects().size(), 1u);
}

TEST(GuiAudit, TclObjectsDuringAnEditKeepTheEditorPanel) {
    // Ronda 11: crear o elegir objetos desde la consola durante una edición reemplazaba el panel del editor.
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    select(app, logo);
    app.objectToEditor();
    QWidget* panel = app.ui()->properties_scroll_area->widget();
    ASSERT_NE(panel, nullptr);
    bool ok = false;
    app.shell()->eval("new_geometry gg", &ok);
    app.shell()->eval("set_active gg", &ok);
    EXPECT_EQ(app.ui()->properties_scroll_area->widget(), panel);
    app.editorToObject(false);
}

TEST(GuiAudit, TclCommandsOnTheEditedObjectKeepTheEditorPanel) {
    // Ronda 13: offset, scale, mirror, add_*, geo_union y subtract_* sobre el objeto activo durante una edición
    // reemplazaban el panel del editor por las Propiedades.
    AutoAccept accept;
    App app;
    bool ok = false;
    app.shell()->eval("new_geometry a", &ok);
    app.shell()->eval("add_rectangle a 0 0 1 1", &ok);
    FlatCAMObj* a = app.collection()->byName("a");
    ASSERT_NE(a, nullptr);
    select(app, a);
    app.objectToEditor();
    QWidget* panel = app.ui()->properties_scroll_area->widget();
    ASSERT_NE(panel, nullptr);
    for (const char* cmd : {"offset a 1 1", "scale a 2", "mirror a -axis X -origin 0,0", "add_circle a 0 0 1",
                            "geo_union a", "subtract_rectangle a 0 0 0.5 0.5"}) {
        app.shell()->eval(cmd, &ok);
        EXPECT_EQ(app.ui()->properties_scroll_area->widget(), panel) << cmd;
    }
    app.editorToObject(false);
}

TEST(GuiAudit, ToolsDatabaseFromTheMenuDoesNotAddOnDoubleClick) {
    // Ronda 13: abierta desde el menú, un doble clic agregaba la herramienta a la Geometría activa y cerraba la base
    // (el original solo lo hace con ok_to_add, que ponen las herramientas al pedirla, y una vez).
    OriginalBugsScope fixed(false);
    QTemporaryDir data;
    App app;
    app.setDataPath(data.path());
    ToolsDatabase::ensureFile(data.path());
    bool ok = false;
    app.shell()->eval("new_geometry a", &ok);
    app.shell()->eval("add_rectangle a 0 0 1 1", &ok);
    auto* a = dynamic_cast<GeometryObject*>(app.collection()->byName("a"));
    ASSERT_NE(a, nullptr);
    select(app, a);
    app.ui()->menuoptions_tools_db->trigger();
    auto* tab = qobject_cast<ToolsDBTab*>(app.ui()->plot_tab_area->currentWidget());
    ASSERT_NE(tab, nullptr);
    tab->addTool();
    const std::size_t before = a->tools().size();
    Q_EMIT tab->tree_widget->itemDoubleClicked(tab->tree_widget->topLevelItem(0), 0);
    EXPECT_EQ(a->tools().size(), before);
    EXPECT_EQ(app.ui()->plot_tab_area->currentWidget(), tab);
    // Pedida desde NCC y vuelta a abrir desde el menú: el destino sigue siendo NCC.
    NccTool* ncc = app.nccTool;
    app.ui()->ncc_btn->trigger();
    const std::size_t nccBefore = ncc->tools().size();
    ncc->addtool_from_db_btn->click();
    app.ui()->menuoptions_tools_db->trigger();
    tab = qobject_cast<ToolsDBTab*>(app.ui()->plot_tab_area->currentWidget());
    ASSERT_NE(tab, nullptr);
    tab->tree_widget->clearSelection();
    tab->tree_widget->topLevelItem(0)->setSelected(true);
    Q_EMIT tab->tree_widget->itemDoubleClicked(tab->tree_widget->topLevelItem(0), 0);
    EXPECT_EQ(ncc->tools().size(), nccBefore + 1);
    EXPECT_EQ(a->tools().size(), before);
}

TEST(GuiAudit, ToolsDatabaseRequestedShowsTransferAndCancel) {
    // Ronda 14: pedida desde una herramienta, la base no mostraba "Transferir la herramienta" ni "Cancelar" (y el
    // doble clic transfiere una sola vez).
    OriginalBugsScope fixed(false);
    QTemporaryDir data;
    App app;
    app.setDataPath(data.path());
    ToolsDatabase::ensureFile(data.path());
    app.ui()->ncc_btn->trigger();
    app.nccTool->addtool_from_db_btn->click();
    auto* tab = qobject_cast<ToolsDBTab*>(app.ui()->plot_tab_area->currentWidget());
    ASSERT_NE(tab, nullptr);
    EXPECT_FALSE(tab->add_tool_from_db->isHidden());
    EXPECT_FALSE(tab->cancel_tool_from_db->isHidden());
    EXPECT_TRUE(tab->buttons_frame->isHidden());
}

TEST(GuiAudit, ShowingPlotsWithAnEditorOpenKeepsTheEditorPanel) {
    // Ronda 14: Ver -> mostrar/ocultar todos (y plot_objects) reemplazaban el panel del editor.
    AutoAccept accept;
    App app;
    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    select(app, logo);
    app.objectToEditor();
    QWidget* panel = app.ui()->properties_scroll_area->widget();
    ASSERT_NE(panel, nullptr);
    app.ui()->menuviewdisableall->trigger();
    EXPECT_EQ(app.ui()->properties_scroll_area->widget(), panel);
    app.ui()->menuviewenable->trigger();
    EXPECT_EQ(app.ui()->properties_scroll_area->widget(), panel);
    app.editorToObject(false);
}

TEST(GuiAudit, OriginalModeGeometryEditorShowsPropertiesAfterSaving) {
    // Ronda 14: en el modo original, después de guardar el editor de Geometría quedaba el panel del editor.
    AutoAccept accept;
    App app;
    bool ok = false;
    app.shell()->eval("new_geometry a", &ok);
    app.shell()->eval("add_rectangle a 0 0 1 1", &ok);
    FlatCAMObj* a = app.collection()->byName("a");
    ASSERT_NE(a, nullptr);
    select(app, a);
    app.objectToEditor();
    app.editorToObject(true);
    EXPECT_EQ(app.ui()->properties_scroll_area->widget(), a->propertiesUi());
}

TEST(GuiAudit, GeometryCncJobUsesProbeAndSegmentationPreferences) {
    // Ronda 15: el CNC Job de la Geometría no leía geometry_z_pdepth, geometry_feedrate_probe ni geometry_segx/segy
    // (mtool_gen_cncjob los toma de las preferencias): la sonda bajaba -0,02 a 75 y no segmentaba.
    App app;
    app.preferences()->set("geometry_z_pdepth", JsonValue::real(-0.5));
    app.preferences()->set("geometry_feedrate_probe", JsonValue::real(10.0));
    CNCJobObject* plain = squareJob(app, "Toolchange_Probe_MACH3");
    ASSERT_NE(plain, nullptr) << info(app).toStdString();
    const std::string a = plain->exportText();
    EXPECT_NE(a.find("G31 Z-0.5000"), std::string::npos) << a;
    EXPECT_NE(a.find("F10.00"), std::string::npos) << a;
    app.preferences()->set("geometry_segx", JsonValue::real(1.0));
    app.preferences()->set("geometry_segy", JsonValue::real(1.0));
    CNCJobObject* seg = squareJob(app, "default");
    ASSERT_NE(seg, nullptr);
    const std::string b = seg->exportText();
    EXPECT_GT(std::count(b.begin(), b.end(), '\n'), std::count(a.begin(), a.end(), '\n') + 20) << b;
}

TEST(GuiAudit, ImportedGeometriesUseThePreferredToolDiameter) {
    // Ronda 15: SVG, DXF y HPGL2 importados como Geometría tenían una herramienta de 2,4 fija (2,4" en pulgadas).
    App app;
    app.preferences()->set("geometry_cnctooldia", JsonValue::string("1.5"));
    const QString data = QString(FLATCAM_TEST_DATA_DIR);
    for (FlatCAMObj* o : {app.importSvg(data + "/svg/shapes.svg", false), app.importDxf(data + "/dxf/entities.dxf", false),
                          app.openHpgl2(data + "/hpgl2/basic.plt")}) {
        auto* geo = dynamic_cast<GeometryObject*>(o);
        ASSERT_NE(geo, nullptr) << info(app).toStdString();
        ASSERT_FALSE(geo->tools().empty());
        for (const auto& [id, t] : geo->tools()) EXPECT_NEAR(t.tooldia, 1.5, 1e-9) << geo->name().toStdString();
    }
}

TEST(GuiAudit, ToggleUnitsScalesTheExclusionAreas) {
    // Ronda 16: con Q las áreas de exclusión quedaban en las unidades viejas (100 mm pasaba a leerse como 100").
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    app.setUnitsAutoAnswer(true);
    auto* exc = static_cast<ExcellonObject*>(app.openByExtension(kLuz + "PTH.drl"));
    ASSERT_NE(exc, nullptr);
    app.ui()->collection_view->setCurrentIndex(app.collection()->indexOf(exc));
    DrillingTool* t = app.drillingTool;
    app.runTool(t, DrillingTool::info());
    t->setToolUi();
    t->exclusion_cb->setEnabled(true);
    t->exclusion_cb->setChecked(true);
    t->area_shape_radio->setValue("square");
    PlotCanvas* canvas = app.ui()->plotCanvas();
    auto click = [&](double x, double y, Qt::MouseButton b) { Q_EMIT canvas->mouseReleased(QPointF(x, y), b, false); };
    t->add_area_button->click();
    click(100, 100, Qt::LeftButton);
    click(110, 110, Qt::LeftButton);
    click(110, 110, Qt::RightButton);
    ASSERT_EQ(app.excAreas()->areas().size(), 1u);
    const double z = app.excAreas()->areas()[0].overZ;
    app.onToggleUnitsClick();
    const BoundingBox b = app.excAreas()->areas()[0].shape.bounds().value_or(BoundingBox{});
    EXPECT_NEAR(b.xmin, 100 / 25.4, 1e-6);
    EXPECT_NEAR(b.xmax, 110 / 25.4, 1e-6);
    EXPECT_NEAR(app.excAreas()->areas()[0].overZ, z / 25.4, 1e-9);
    app.onToggleUnitsClick();
}

TEST(GuiAudit, ReopenedProjectKeepsANullStartZ) {
    // Ronda 16: una herramienta guardada sin Z inicial tomaba la geometry_startz de las preferencias al reabrir.
    QTemporaryDir tmp;
    const QString file = tmp.path() + "/p.FlatPrj";
    std::string before;
    {
        App app;
        CNCJobObject* cnc = squareJob(app, "default");
        ASSERT_NE(cnc, nullptr);
        before = cnc->exportText();
        ASSERT_TRUE(app.saveProject(file));
    }
    App again;
    again.preferences()->set("geometry_startz", JsonValue::real(5.0));
    ASSERT_TRUE(again.openProject(file));
    auto* geo = dynamic_cast<GeometryObject*>(again.collection()->byName("g"));
    ASSERT_NE(geo, nullptr);
    EXPECT_FALSE(geo->tools().begin()->second.data.startZ.has_value());
}

TEST(GuiAudit, TclMillCommandsWithAMissingObjectAreTclErrors) {
    // Ronda 17: milldrills / millslots con un nombre que no existe tiraban la aplicación (pyType de un nulo).
    OriginalBugsScope fixed(false);
    App app;
    for (const QString cmd : {"milldrills noexiste", "millslots noexiste", "milldrills {}"}) {
        bool ok = true;
        app.shell()->eval(cmd, &ok);
        EXPECT_FALSE(ok) << cmd.toStdString();
    }
}

TEST(GuiAudit, Round18SourceFilePropertiesUnitsSingleGeoCopyAndProbingPoints) {
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    app.setUnitsAutoAnswer(true);
    // Los Gerber que crean las herramientas quedaban sin texto fuente ("Guardar" y "Ver fuente" vacíos).
    FlatCAMObj* edge = app.openGerber(QString(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz de noche Pascual-Edge_Cuts.gbr");
    ASSERT_NE(edge, nullptr);
    select(app, edge);
    app.runTool(app.invertTool, InvertTool::info());
    app.invertTool->setToolUi();
    auto* inv = static_cast<GerberObject*>(app.invertTool->invert());
    ASSERT_NE(inv, nullptr);
    EXPECT_FALSE(inv->gerber().sourceFile().empty());
    // Propiedades en pulgadas: decía "mm" y cm2.
    app.onToggleUnitsClick();
    select(app, edge);
    app.propertiesTool->run(false);
    QString all;
    QTreeWidgetItemIterator it(app.propertiesTool->treeWidget);
    for (; *it; ++it) all += (*it)->text(0) + "=" + (*it)->text(1) + "\n";
    EXPECT_TRUE(all.contains(" in\n")) << all.toStdString();
    EXPECT_TRUE(all.contains(" in2\n")) << all.toStdString();
    EXPECT_FALSE(all.contains(" mm\n")) << all.toStdString();
    app.onToggleUnitsClick();
    // Una Geometría de una sola geometría sigue siéndolo al copiarla: el mismo G-code de cncjob.
    bool ok = false;
    app.shell()->eval("new_geometry g", &ok);
    app.shell()->eval("add_rectangle g 10 10 20 15", &ok);
    app.shell()->eval("cncjob g -dia 1 -z_cut -1 -outname g_cnc", &ok);
    ASSERT_TRUE(ok);
    auto* cnc1 = dynamic_cast<CNCJobObject*>(app.collection()->byName("g_cnc"));
    ASSERT_NE(cnc1, nullptr);
    select(app, app.collection()->byName("g"));
    const std::vector<FlatCAMObj*> copies = app.copySelected();
    ASSERT_EQ(copies.size(), 1u);
    auto* copy = dynamic_cast<GeometryObject*>(copies[0]);
    ASSERT_NE(copy, nullptr);
    EXPECT_TRUE(copy->isSingleGeo());
    app.shell()->eval("cncjob {" + copy->name() + "} -dia 1 -z_cut -1 -outname g_cnc2", &ok);
    ASSERT_TRUE(ok);
    auto* cnc2 = dynamic_cast<CNCJobObject*>(app.collection()->byName("g_cnc2"));
    ASSERT_NE(cnc2, nullptr);
    EXPECT_EQ(cnc2->job().gcode(), cnc1->job().gcode());
    // Los puntos de sondeo quedaban dibujados después de borrar el CNC Job.
    FlatCAMObj* nc = app.openGcode(QString(FLATCAM_TEST_DATA_DIR) + "/DosCau_PPal-Edge_Cuts.nc");
    ASSERT_NE(nc, nullptr);
    app.showProperties(nc);
    auto* ncui = static_cast<CNCObjectUI*>(nc->propertiesUi());
    ncui->plot_probing_pts_cb->setChecked(true);
    static_cast<CNCJobObject*>(nc)->autolevel(&app)->addProbePoints();
    PlotCanvas* canvas = app.ui()->plotCanvas();
    ASSERT_TRUE(canvas->hasLayer(-16));
    select(app, nc);
    app.deleteSelected();
    EXPECT_FALSE(canvas->hasLayer(-16));
}

TEST(GuiAudit, Round19PanelButtonsAndGeometryToolTableEdits) {
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    // Los botones de los paneles de Propiedades no estaban conectados.
    FlatCAMObj* edge = app.openGerber(QString(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz de noche Pascual-Edge_Cuts.gbr");
    ASSERT_NE(edge, nullptr);
    select(app, edge);
    auto* gui = static_cast<GerberObjectUI*>(edge->propertiesUi());
    gui->util_button->click();
    EXPECT_FALSE(gui->util_frame->isHidden());
    gui->iso_button->click();
    EXPECT_EQ(app.ui()->tool_scroll_area->widget(), app.isolationTool);
    gui->properties_button->click();
    EXPECT_FALSE(gui->properties_frame->isHidden());
    EXPECT_GT(gui->treeWidget->topLevelItemCount(), 0);
    gui->generate_bb_button->click();
    auto* geo = dynamic_cast<GeometryObject*>(app.collection()->byName(edge->name() + "_bbox"));
    ASSERT_NE(geo, nullptr);
    FlatCAMObj* drl = app.openExcellon(QString(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz de noche Pascual-PTH.drl");
    ASSERT_NE(drl, nullptr);
    select(app, drl);
    auto* eui = static_cast<ExcellonObjectUI*>(drl->propertiesUi());
    eui->util_button->click();
    EXPECT_FALSE(eui->util_frame->isHidden());  // el fresado estaba escondido para siempre
    eui->drill_button->click();
    EXPECT_EQ(app.ui()->tool_scroll_area->widget(), app.drillingTool);
    // La tabla de herramientas de la Geometría: el diámetro, los combos y "aplicar a todas" no llegaban a la herramienta.
    select(app, geo);
    auto* m = static_cast<GeometryObjectUI*>(geo->propertiesUi());
    m->addTool(1.5);
    ASSERT_EQ(geo->tools().size(), 2u);
    const int uid0 = m->geo_tools_table->item(0, 5)->text().toInt();
    const int uid1 = m->geo_tools_table->item(1, 5)->text().toInt();
    m->geo_tools_table->item(0, 1)->setText("3.0");
    QCoreApplication::processEvents();
    EXPECT_DOUBLE_EQ(geo->tools()[uid0].tooldia, 3.0);
    static_cast<QComboBox*>(m->geo_tools_table->cellWidget(0, 2))->setCurrentText("Out");
    EXPECT_EQ(geo->tools()[uid0].offset, "Out");
    m->geo_tools_table->selectRow(0);
    m->cutz_entry->setValue(-3.3);
    m->apply_param_to_all->click();
    EXPECT_DOUBLE_EQ(geo->tools()[uid1].data.cutZ, -3.3);
    EXPECT_DOUBLE_EQ(geo->tools()[uid1].tooldia, 1.5);  // corregido: no copia el diámetro
}

TEST(GuiAudit, Round20PanelOptionsVTipAndDisplayControls) {
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    app.setUnitsAutoAnswer(true);
    // Caja delimitadora: los campos del panel quedaban en 0,1 aunque las preferencias dijeran otra cosa.
    app.preferences()->set("gerber_bboxmargin", JsonValue::real(2.0));
    app.preferences()->set("gerber_bboxrounded", JsonValue::boolean(true));
    FlatCAMObj* edge = app.openGerber(QString(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz de noche Pascual-Edge_Cuts.gbr");
    ASSERT_NE(edge, nullptr);
    select(app, edge);
    auto* gui = static_cast<GerberObjectUI*>(edge->propertiesUi());
    EXPECT_DOUBLE_EQ(gui->bbmargin_entry->value(), 2.0);
    EXPECT_TRUE(gui->bbrounded_cb->isChecked());
    app.onToggleUnitsClick();  // a pulgadas: el margen del objeto también
    EXPECT_NEAR(gui->bbmargin_entry->value(), 2.0 / 25.4, 1e-4);
    app.onToggleUnitsClick();
    // Sin "Sólido", solo contornos; las aperturas marcadas, encima.
    gui->solid_cb->setChecked(false);
    EXPECT_TRUE(edge->plotData().fill.empty());
    gui->aperture_table_visibility_cb->setChecked(true);
    ASSERT_GT(gui->apertures_table->rowCount(), 0);
    static_cast<QCheckBox*>(gui->apertures_table->cellWidget(0, 5))->setChecked(true);
    EXPECT_FALSE(edge->plotData().groups.empty());
    // Herramienta en V: la Z de la herramienta elegida con su punta y su ángulo (no con los de la anterior).
    bool ok = false;
    app.shell()->eval("new_geometry g", &ok);
    app.shell()->eval("add_rectangle g 10 10 20 15", &ok);
    auto* geo = dynamic_cast<GeometryObject*>(app.collection()->byName("g"));
    ASSERT_NE(geo, nullptr);
    select(app, geo);
    auto* m = static_cast<GeometryObjectUI*>(geo->propertiesUi());
    m->addTool(1.0);
    ASSERT_EQ(geo->tools().size(), 2u);
    const int uid0 = m->geo_tools_table->item(0, 5)->text().toInt();
    const int uid1 = m->geo_tools_table->item(1, 5)->text().toInt();
    geo->tools()[uid0].tooldia = 1.0;
    geo->tools()[uid0].vtipDia = 0.1;
    geo->tools()[uid0].vtipAngle = 30;
    geo->tools()[uid1].vtipDia = 0.5;
    geo->tools()[uid1].vtipAngle = 60;
    m->build(*geo);
    static_cast<QComboBox*>(m->geo_tools_table->cellWidget(0, 4))->setCurrentText("V");
    static_cast<QComboBox*>(m->geo_tools_table->cellWidget(1, 4))->setCurrentText("V");
    m->geo_tools_table->selectRow(0);
    m->geo_tools_table->selectRow(1);
    EXPECT_NEAR(geo->tools()[uid1].data.cutZ, -0.433, 1e-3);
    // Punta más grande que la fresa: la Z queda en 0 (lo que muestra el campo), no positiva.
    geo->tools()[uid1].vtipDia = 5.0;
    m->geo_tools_table->selectRow(0);
    m->geo_tools_table->selectRow(1);
    EXPECT_LE(geo->tools()[uid1].data.cutZ, 0.0);
    // Las casillas de dibujo por herramienta y el tipo de dibujo del CNC Job.
    m->geo_tools_table->selectRow(0);
    static_cast<QComboBox*>(m->geo_tools_table->cellWidget(0, 4))->setCurrentText("C1");
    m->cutz_entry->setValue(-1.0);
    auto* cnc = static_cast<CNCJobObject*>(app.generateCncJob(geo, {uid0}, nullptr));
    ASSERT_NE(cnc, nullptr);
    select(app, cnc);
    auto* cui = static_cast<CNCObjectUI*>(cnc->propertiesUi());
    EXPECT_FALSE(cnc->plotData().texts.empty());  // anotaciones (cncjob_annotation)
    cui->annotation_cb->setChecked(false);
    EXPECT_TRUE(cnc->plotData().texts.empty());
    ASSERT_FALSE(cnc->plotData().fill.empty());
    cui->cncplot_method_combo->setValue(QString("travel"));
    cui->updateplot_button->click();
    EXPECT_TRUE(cnc->plotData().fill.empty());  // sin los cortes
    cui->cncplot_method_combo->setValue(QString("all"));
    cui->updateplot_button->click();
    // Ronda 32: elegir el tipo en el radio redibuja sin apretar el botón (on_plot_kind_change).
    Q_EMIT cui->cncplot_method_combo->activatedCustom("travel");
    EXPECT_TRUE(cnc->plotData().fill.empty());
    EXPECT_EQ(cnc->plotKind(), QString("travel"));
    Q_EMIT cui->cncplot_method_combo->activatedCustom("all");
    EXPECT_FALSE(cnc->plotData().fill.empty());
    static_cast<QCheckBox*>(cui->cnc_tools_table->cellWidget(0, 6))->setChecked(false);
    EXPECT_TRUE(cnc->plotData().fill.empty());
}

TEST(GuiAudit, Round21GeometryToolPreferencesVTipInInchesPlotToggleAndMarks) {
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    app.setUnitsAutoAnswer(true);
    // Las herramientas nuevas de Geometría toman de las preferencias el postprocesador, la punta en V y el cambio de
    // herramienta (antes, fijos en "default", 0,1, 30 y sin cambio: el NCC del láser salía con Mach3).
    app.preferences()->set("geometry_ppname_g", JsonValue::string("GRBL_laser"));
    app.preferences()->set("geometry_vtipdia", JsonValue::real(0.25));
    app.preferences()->set("geometry_vtipangle", JsonValue::real(45.0));
    app.preferences()->set("geometry_toolchange", JsonValue::boolean(true));
    auto* fresh = dynamic_cast<GeometryObject*>(app.newGeometryObject());
    ASSERT_NE(fresh, nullptr);
    ASSERT_FALSE(fresh->tools().empty());
    const GeometryTool& t = fresh->tools().begin()->second;
    EXPECT_EQ(t.ppname, QString("GRBL_laser"));
    EXPECT_DOUBLE_EQ(t.vtipDia, 0.25);
    EXPECT_DOUBLE_EQ(t.vtipAngle, 45.0);
    EXPECT_TRUE(t.toolchange);
    app.preferences()->set("geometry_ppname_g", JsonValue::string("default"));
    app.preferences()->set("geometry_vtipdia", JsonValue::real(0.1));
    app.preferences()->set("geometry_vtipangle", JsonValue::real(30.0));

    // En pulgadas, una herramienta en V corta (antes la punta quedaba en 0,1" y la Z de corte en 0).
    app.onToggleUnitsClick();
    bool ok = false;
    app.shell()->eval("new_geometry g", &ok);
    app.shell()->eval("add_rectangle g 0.1 0.1 1 1", &ok);
    auto* geo = dynamic_cast<GeometryObject*>(app.collection()->byName("g"));
    ASSERT_NE(geo, nullptr);
    select(app, geo);
    auto* m = static_cast<GeometryObjectUI*>(geo->propertiesUi());
    ASSERT_GT(m->geo_tools_table->rowCount(), 0);
    const int uid = m->geo_tools_table->item(0, 5)->text().toInt();
    static_cast<QComboBox*>(m->geo_tools_table->cellWidget(0, 4))->setCurrentText("V");
    m->geo_tools_table->clearSelection();
    m->geo_tools_table->selectRow(0);
    EXPECT_LT(geo->tools()[uid].data.cutZ, -0.1);
    app.onToggleUnitsClick();

    // Apagar "Dibujar" y volver a encenderlo desde Ver no deja las herramientas ocultas.
    FlatCAMObj* exc = app.openExcellon(QString(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz de noche Pascual-PTH.drl");
    ASSERT_NE(exc, nullptr);
    select(app, exc);
    auto* eui = static_cast<ExcellonObjectUI*>(exc->propertiesUi());
    const auto before = exc->plotData().fill.size();
    ASSERT_GT(before, 0u);
    eui->plot_cb->setChecked(false);
    app.enablePlots({exc});
    EXPECT_EQ(exc->plotData().fill.size(), before);

    // Esconder la tabla de aperturas desmarca todas.
    FlatCAMObj* edge = app.openGerber(QString(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz de noche Pascual-Edge_Cuts.gbr");
    ASSERT_NE(edge, nullptr);
    select(app, edge);
    auto* gui = static_cast<GerberObjectUI*>(edge->propertiesUi());
    gui->aperture_table_visibility_cb->setChecked(true);
    static_cast<QCheckBox*>(gui->apertures_table->cellWidget(0, 5))->setChecked(true);
    ASSERT_FALSE(static_cast<GerberObject*>(edge)->markedApertures().empty());
    gui->aperture_table_visibility_cb->setChecked(false);
    EXPECT_TRUE(static_cast<GerberObject*>(edge)->markedApertures().empty());
}

TEST(GuiAudit, Round22ClearingTableEditsAndDrillingCommonFields) {
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    const QString luz = QString(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz de noche Pascual-";
    // El diámetro y la forma que se editan en la tabla de NCC, Paint e Isolation llegan a la herramienta.
    FlatCAMObj* logo = app.openByExtension(luz + "Logo.gbr");
    ASSERT_NE(logo, nullptr);
    select(app, logo);
    app.ui()->ncc_btn->trigger();
    app.ui()->paint_btn->trigger();
    app.ui()->isolation_btn->trigger();
    auto edit = [](QTableWidget* t, const std::map<int, ClearingTool>& tools, const char* who) {
        ASSERT_GT(t->rowCount(), 0) << who;
        const int uid = t->item(0, 3)->text().toInt();
        t->item(0, 1)->setText("0.7777");
        EXPECT_NEAR(tools.at(uid).geo.tooldia, 0.7777, 1e-9) << who;
        QCoreApplication::processEvents();  // build_ui
        const int row = [&] {
            for (int r = 0; r < t->rowCount(); ++r)
                if (t->item(r, 3)->text().toInt() == uid) return r;
            return -1;
        }();
        ASSERT_GE(row, 0) << who;
        auto* cb = qobject_cast<QComboBox*>(t->cellWidget(row, 2));
        ASSERT_NE(cb, nullptr) << who;
        cb->setCurrentText("V");
        EXPECT_EQ(tools.at(uid).geo.toolType, QString("V")) << who;
        EXPECT_EQ(tools.at(uid).geo.type, QString("Iso")) << who;
    };
    edit(app.nccTool->tools_table, app.nccTool->tools(), "ncc");
    edit(app.paintTool->tools_table, app.paintTool->tools(), "paint");
    edit(app.isolationTool->tools_table, app.isolationTool->tools(), "iso");

    // Perforación: los campos comunes muestran las preferencias y lo que se ve es lo que va al G-code.
    app.preferences()->set("tools_drill_toolchangez", JsonValue::real(30.0));
    app.preferences()->set("tools_drill_endz", JsonValue::real(3.3));
    FlatCAMObj* pth = app.openExcellon(luz + "PTH.drl");
    FlatCAMObj* other = app.openExcellon(QString(FLATCAM_TEST_DATA_DIR) + "/excellon_samples/renumber.drl");
    ASSERT_TRUE(pth && other);
    select(app, pth);
    app.ui()->drill_btn->trigger();
    DrillingTool* d = app.drillingTool;
    EXPECT_DOUBLE_EQ(d->toolchangez_entry->value(), 30.0);
    EXPECT_DOUBLE_EQ(d->endz_entry->value(), 3.3);
    // Cambiar de objeto y volver conserva lo escrito.
    d->endz_entry->setValue(7.25);
    d->object_combo->setCurrentText(other->name());
    d->object_combo->setCurrentText(pth->name());
    EXPECT_DOUBLE_EQ(d->endz_entry->value(), 7.25);
    auto* cnc = dynamic_cast<CNCJobObject*>(d->generateCnc());
    ASSERT_NE(cnc, nullptr);
    EXPECT_NE(cnc->exportText().find("Z7.25"), std::string::npos);
    // Con Q, los campos comunes siguen a las unidades.
    app.setUnitsAutoAnswer(true);
    app.onToggleUnitsClick();
    EXPECT_NEAR(d->endz_entry->value(), 7.25 / 25.4, 1e-3);
    EXPECT_NEAR(d->toolchangez_entry->value(), 30.0 / 25.4, 1e-3);
    app.onToggleUnitsClick();
}

TEST(GuiAudit, Round23CutoutWithoutGapsInSpanishAndToolFromTheDatabase) {
    OriginalBugsScope fixed(false);
    QTemporaryDir data;
    App app;
    app.setDataPath(data.path());
    ToolsDatabase::ensureFile(data.path());
    FlatCAMObj* e = app.openByExtension(kLuz + "Edge_Cuts.gbr");
    ASSERT_NE(e, nullptr);
    select(app, e);
    app.ui()->cutout_btn->trigger();
    CutOutTool* c = app.cutoutTool;
    // "None" de los puentes no se traduce (el original lo compara en inglés): el corte sin puentes sale en español.
    c->gaps->setCurrentIndex(0);
    EXPECT_EQ(c->gaps->currentText(), "None");
    {
        auto* plain = dynamic_cast<GeometryObject*>(c->rectangularCutout());
        ASSERT_NE(plain, nullptr);
        const ShapeList& lines = plain->tools().at(1).solidGeometry;
        double len = 0;
        for (const Shape& l : lines) len += Shape::unaryUnion({l}).length();
        ASSERT_FALSE(lines.empty());
        const auto b = Shape::unaryUnion(lines).bounds();
        ASSERT_TRUE(b);
        // Un contorno cerrado: el perímetro del rectángulo (las esquinas redondeadas restan unos 2 mm).
        EXPECT_NEAR(len, 2 * ((b->xmax - b->xmin) + (b->ymax - b->ymin)), 4.0);
    }
    {
        const auto m = app.preferences()->tab()->membersByName();
        EXPECT_EQ(qobject_cast<QComboBox*>(m.at("tools_cutout_group_gaps_combo"))->itemText(0), "None");
    }
    // La herramienta transferida de la base lleva sus avances a la Geometría del corte.
    c->addtool_from_db_btn->click();
    auto* tab = qobject_cast<ToolsDBTab*>(app.ui()->plot_tab_area->currentWidget());
    ASSERT_NE(tab, nullptr);
    tab->addTool();
    tab->mill_frxy_entry->setValue(333.0);
    tab->mill_spindle_entry->setValue(12345.0);
    tab->requestTool();
    auto* geo = dynamic_cast<GeometryObject*>(c->rectangularCutout());
    ASSERT_NE(geo, nullptr);
    EXPECT_DOUBLE_EQ(geo->tools().at(1).data.feedrate, 333.0);
    EXPECT_DOUBLE_EQ(geo->tools().at(1).data.spindleSpeed, 12345.0);
    EXPECT_DOUBLE_EQ(geo->tools().at(1).data.cutZ, c->cutz_entry->value());
    // "Reiniciar herramienta" vuelve a la de fábrica.
    c->reset_button->click();
    c = app.cutoutTool;
    auto* geo2 = dynamic_cast<GeometryObject*>(c->rectangularCutout());
    ASSERT_NE(geo2, nullptr);
    EXPECT_NE(geo2->tools().at(1).data.feedrate, 333.0);
}

TEST(GuiAudit, Round24TransformReferenceIsolationSelectionHoleAlignmentAndAligndrillGrid) {
    OriginalBugsScope fixed(false);
    {
        // La referencia de fábrica de Transformaciones ("Selección") en cualquier idioma.
        struct Restore {
            ~Restore() { setLanguage("es"); }
        } restore;
        ASSERT_TRUE(setLanguage("en"));
        App app;
        FlatCAMObj* edge = app.openGerber(kLuz + "Edge_Cuts.gbr");
        ASSERT_NE(edge, nullptr);
        select(app, edge);
        app.ui()->transform_btn->trigger();
        EXPECT_EQ(app.transformTool->ref_combo->currentIndex(), 1);
    }
    App app;
    {
        App* a = &app;
        FlatCAMObj* edge = a->openGerber(kLuz + "Edge_Cuts.gbr");
        ASSERT_NE(edge, nullptr);
        select(*a, edge);
        a->ui()->transform_btn->trigger();
        EXPECT_EQ(a->transformTool->ref_combo->currentIndex(), 1);
        // Isolation: la selección de las preferencias (por índice).
        a->preferences()->set("global_app_level", JsonValue::string("a"));
        a->preferences()->set("tools_iso_selection", JsonValue::integer(2));
        a->ui()->isolation_btn->trigger();
        EXPECT_EQ(a->isolationTool->select_combo->currentIndex(), 2);
        // PCB a 2 caras con "Agujero": los agujeros de alineación se reflejan respecto del punto.
        a->ui()->dblsided_btn->trigger();
        DblSidedTool* t = a->dblsidedTool;
        t->setToolUi();
        t->axis_location->setValue(QString("hole"));
        t->point_entry->setText("(0.0000, 5.0000)");
        t->align_axis_radio->setValue(QString("X"));
        t->alignment_holes->setText("(10, 10)");
        FlatCAMObj* o = t->createAlignmentHoles();
        ASSERT_NE(o, nullptr);
        const QRectF b = o->bounds();
        const double r = t->drill_dia->value() / 2;
        EXPECT_NEAR(b.top(), 0 - r, 1e-6);  // el reflejo de (10, 10) en y = 5
        EXPECT_NEAR(b.bottom(), 10 + r, 1e-6);
    }
    // aligndrill con la grilla en 0: un error de Tcl (antes no terminaba).
    bool ok = true;
    app.shell()->eval("new_geometry g", &ok);
    app.shell()->eval("add_rectangle g 0 0 10 10", &ok);
    app.shell()->eval("aligndrill g -dia 1 -axis X -grid 0 -gridoffset 5 -minoffset 1", &ok);
    EXPECT_FALSE(ok);
}

TEST(GuiAudit, Round25SolidMulticolorInProjectsAndGeometryAndDrillingPanelPreferences) {
    OriginalBugsScope fixed(false);
    QTemporaryDir tmp;
    const QString file = tmp.filePath("solid.FlatPrj");
    {
        // "Sólido" y "Multicolor" se guardan con el proyecto.
        App app;
        FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
        ASSERT_NE(logo, nullptr);
        select(app, logo);
        auto* ui = qobject_cast<GerberObjectUI*>(logo->propertiesUi());
        ASSERT_NE(ui, nullptr);
        ui->solid_cb->setChecked(false);
        ui->multicolored_cb->setChecked(true);
        ASSERT_TRUE(app.saveProject(file));
    }
    {
        App again;
        ASSERT_TRUE(again.openProject(file));
        FlatCAMObj* logo = again.collection()->objects().at(0);
        select(again, logo);
        auto* ui = qobject_cast<GerberObjectUI*>(logo->propertiesUi());
        EXPECT_FALSE(logo->plotSolid());
        EXPECT_TRUE(logo->plotMulticolored());
        EXPECT_FALSE(ui->solid_cb->isChecked());
        EXPECT_TRUE(ui->multicolored_cb->isChecked());
    }
    App app;
    // El panel de la Geometría lee el diámetro nuevo, el pulido y las áreas de exclusión de las preferencias.
    app.preferences()->set("geometry_cnctooldia", JsonValue::string("1.5"));
    app.preferences()->set("geometry_polish_dia", JsonValue::real(3.0));
    app.preferences()->set("geometry_polish_method", JsonValue::integer(2));
    app.preferences()->set("geometry_polish_overlap", JsonValue::integer(20));
    app.preferences()->set("geometry_area_strategy", JsonValue::string("around"));
    app.preferences()->set("geometry_area_overz", JsonValue::real(5.0));
    auto* geo = dynamic_cast<GeometryObject*>(app.newGeometryObject());
    ASSERT_NE(geo, nullptr);
    select(app, geo);
    auto* gui = qobject_cast<GeometryObjectUI*>(geo->propertiesUi());
    ASSERT_NE(gui, nullptr);
    EXPECT_DOUBLE_EQ(gui->addtool_entry->value(), 1.5);
    EXPECT_DOUBLE_EQ(gui->polish_dia_entry->value(), 3.0);
    EXPECT_EQ(gui->polish_method_combo->currentIndex(), 2);
    EXPECT_DOUBLE_EQ(gui->polish_over_entry->value(), 20.0);
    EXPECT_EQ(gui->strategy_radio->value().toString(), QString("around"));
    EXPECT_DOUBLE_EQ(gui->over_z_entry->value(), 5.0);
    // Perforación: las áreas de exclusión de las preferencias.
    app.preferences()->set("tools_drill_area_strategy", JsonValue::string("around"));
    app.preferences()->set("tools_drill_area_overz", JsonValue::real(5.0));
    app.preferences()->set("tools_drill_area_shape", JsonValue::string("square"));
    FlatCAMObj* exc = app.openByExtension(kLuz + "PTH.drl");
    ASSERT_NE(exc, nullptr);
    select(app, exc);
    app.ui()->drill_btn->trigger();
    EXPECT_EQ(app.drillingTool->strategy_radio->value().toString(), QString("around"));
    EXPECT_DOUBLE_EQ(app.drillingTool->over_z_entry->value(), 5.0);
    EXPECT_EQ(app.drillingTool->area_shape_radio->value().toString(), QString("square"));
    // Con Q, los campos ya armados siguen las unidades.
    app.setUnitsAutoAnswer(true);
    app.onToggleUnitsClick();  // a pulgadas
    EXPECT_NEAR(gui->addtool_entry->value(), 1.5 / 25.4, 1e-3);
    EXPECT_NEAR(gui->over_z_entry->value(), 5.0 / 25.4, 1e-3);
    EXPECT_NEAR(app.drillingTool->over_z_entry->value(), 5.0 / 25.4, 1e-3);
    // Y una Geometría nueva en pulgadas toma el diámetro convertido.
    auto* geo2 = dynamic_cast<GeometryObject*>(app.newGeometryObject());
    ASSERT_NE(geo2, nullptr);
    select(app, geo2);
    auto* gui2 = qobject_cast<GeometryObjectUI*>(geo2->propertiesUi());
    EXPECT_NEAR(gui2->addtool_entry->value(), 1.5 / 25.4, 1e-3);
    app.onToggleUnitsClick();
}

TEST(GuiAudit, Round26FollowPanelOptionsInProjectsAndUnitsOfPolishIsolationAndCorners) {
    OriginalBugsScope fixed(false);
    QTemporaryDir tmp;
    const QString file = tmp.filePath("r26.FlatPrj");
    {
        App app;
        app.preferences()->set("global_app_level", JsonValue::string("a"));
        // "Seguir" y "Mostrar la tabla" de las preferencias.
        app.preferences()->set("gerber_follow", JsonValue::boolean(true));
        app.preferences()->set("gerber_aperture_display", JsonValue::boolean(true));
        FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
        ASSERT_NE(logo, nullptr);
        select(app, logo);
        auto* ui = qobject_cast<GerberObjectUI*>(logo->propertiesUi());
        EXPECT_TRUE(static_cast<GerberObject*>(logo)->plotFollow());
        EXPECT_TRUE(ui->follow_cb->isChecked());
        EXPECT_TRUE(ui->aperture_table_visibility_cb->isChecked());
        ui->bbmargin_entry->setValue(0.7);
        // Lo escrito en el panel de la Geometría se guarda con el proyecto.
        auto* geo = dynamic_cast<GeometryObject*>(app.newGeometryObject());
        ASSERT_NE(geo, nullptr);
        select(app, geo);
        auto* gui = qobject_cast<GeometryObjectUI*>(geo->propertiesUi());
        gui->polish_cb->setChecked(true);
        gui->polish_dia_entry->setValue(3.0);
        gui->polish_margin_entry->setValue(1.5);
        ASSERT_TRUE(app.saveProject(file));
    }
    {
        App again;
        again.preferences()->set("global_app_level", JsonValue::string("a"));
        ASSERT_TRUE(again.openProject(file));
        FlatCAMObj* logo = nullptr;
        GeometryObject* geo = nullptr;
        for (FlatCAMObj* o : again.collection()->objects()) {
            if (o->kind() == ObjectKind::Gerber) logo = o;
            if (o->kind() == ObjectKind::Geometry) geo = static_cast<GeometryObject*>(o);
        }
        ASSERT_TRUE(logo && geo);
        select(again, logo);
        auto* ui = qobject_cast<GerberObjectUI*>(logo->propertiesUi());
        EXPECT_TRUE(ui->follow_cb->isChecked());
        EXPECT_DOUBLE_EQ(ui->bbmargin_entry->value(), 0.7);
        select(again, geo);
        auto* gui = qobject_cast<GeometryObjectUI*>(geo->propertiesUi());
        EXPECT_TRUE(gui->polish_cb->isChecked());
        EXPECT_DOUBLE_EQ(gui->polish_dia_entry->value(), 3.0);
        EXPECT_DOUBLE_EQ(gui->polish_margin_entry->value(), 1.5);
    }
    // La tecla Q escala el pulido, el diámetro nuevo de Isolation y el taladro de las marcas de esquina.
    App app;
    app.setUnitsAutoAnswer(true);
    app.onToggleUnitsClick();  // a pulgadas
    auto p = [&](const char* k) { return app.preferences()->value(k).toDouble(); };
    EXPECT_NEAR(p("geometry_polish_dia"), 10.0 / 25.4, 1e-3);
    EXPECT_NEAR(p("geometry_polish_travelz"), 2.0 / 25.4, 1e-3);
    EXPECT_NEAR(p("geometry_polish_pressure"), -1.0 / 25.4, 1e-3);
    EXPECT_NEAR(p("tools_iso_newdia"), 0.1 / 25.4, 1e-3);
    EXPECT_NEAR(p("tools_corners_drill_dia"), 0.5 / 25.4, 1e-3);
    auto* geo = dynamic_cast<GeometryObject*>(app.newGeometryObject());
    select(app, geo);
    auto* gui = qobject_cast<GeometryObjectUI*>(geo->propertiesUi());
    EXPECT_NEAR(gui->polish_dia_entry->value(), 10.0 / 25.4, 1e-3);
    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    select(app, logo);
    app.ui()->isolation_btn->trigger();
    EXPECT_NEAR(app.isolationTool->new_tooldia_entry->value(), 0.1 / 25.4, 1e-3);
    app.ui()->corners_tool_btn->trigger();
    EXPECT_NEAR(app.cornersTool->drill_dia_entry->value(), 0.5 / 25.4, 1e-3);
    app.onToggleUnitsClick();
}

TEST(GuiAudit, Round27PanelOptionsOfAProjectInOtherUnitsFollowQAndSave) {
    OriginalBugsScope fixed(false);
    QTemporaryDir tmp;
    const QString file = tmp.filePath("in.FlatPrj");
    const QString file2 = tmp.filePath("again.FlatPrj");
    {
        // Un proyecto guardado en pulgadas con el margen de 1 mm.
        App app;
        app.setUnitsAutoAnswer(true);
        FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
        ASSERT_NE(logo, nullptr);
        select(app, logo);
        auto* ui = qobject_cast<GerberObjectUI*>(logo->propertiesUi());
        ui->bbmargin_entry->setValue(1.0);
        app.onToggleUnitsClick();  // a pulgadas
        ASSERT_TRUE(app.saveProject(file));
        app.onToggleUnitsClick();
    }
    {
        // Abierto en mm y con Q antes de armar el panel: el margen sigue siendo 1 mm (0,0394").
        App app;
        app.setUnitsAutoAnswer(true);
        ASSERT_TRUE(app.openProject(file));
        FlatCAMObj* logo = app.collection()->objects().at(0);
        app.onToggleUnitsClick();  // a pulgadas, sin el panel
        select(app, logo);
        auto* ui = qobject_cast<GerberObjectUI*>(logo->propertiesUi());
        EXPECT_NEAR(ui->bbmargin_entry->value(), 1.0 / 25.4, 1e-3);
        app.onToggleUnitsClick();
    }
    {
        // Abierto en mm y guardado sin armar el panel: al reabrirlo, 1 mm.
        App app;
        ASSERT_TRUE(app.openProject(file));
        // Una copia sin el panel también lleva el margen convertido.
        app.onSelectAll();
        const auto copies = app.copySelected();
        ASSERT_EQ(copies.size(), 1u);
        select(app, copies.front());
        EXPECT_NEAR(qobject_cast<GerberObjectUI*>(copies.front()->propertiesUi())->bbmargin_entry->value(), 1.0, 1e-3);
        app.collection()->remove(copies.front());
        ASSERT_TRUE(app.saveProject(file2));
    }
    App app;
    ASSERT_TRUE(app.openProject(file2));
    FlatCAMObj* logo = app.collection()->objects().at(0);
    select(app, logo);
    auto* ui = qobject_cast<GerberObjectUI*>(logo->propertiesUi());
    EXPECT_NEAR(ui->bbmargin_entry->value(), 1.0, 1e-3);
}

// Ronda 28: los combos de postprocesador de Preferencias estaban vacíos y Guardar/Aplicar escribía "" en las opciones.
TEST(GuiAudit, Round28PreferencesPostprocessorCombosAreFilledAndSaveKeepsThem) {
    App app;
    app.setUnitsAutoAnswer(true);
    auto* p = app.preferences();
    p->open();
    EXPECT_GT(p->tab()->geometry_opt_group_pp_geometry_name_cb->count(), 15);
    EXPECT_EQ(p->tab()->geometry_opt_group_pp_geometry_name_cb->itemText(0), "default");
    EXPECT_GT(p->tab()->tools_drill_group_pp_excellon_name_cb->count(), 15);
    EXPECT_EQ(p->tab()->tools_drill_group_pp_excellon_name_cb->findText("hpgl"), -1);
    EXPECT_GE(p->tab()->geometry_opt_group_pp_geometry_name_cb->findText("hpgl"), 0);
    EXPECT_EQ(p->tab()->tools_solderpaste_group_pp_combo->count(), 1);
    p->onSave(true);
    EXPECT_EQ(p->value("geometry_ppname_g").text(), "default");
    EXPECT_EQ(p->value("tools_drill_ppname_e").text(), "default");
    EXPECT_EQ(p->value("tools_solderpaste_pp").text(), "Paste_1");
}

// Ronda 29: el editor de Gerber lee gerber_editor_* y las herramientas nuevas de Paint e Isolation su propia punta en V.
TEST(GuiAudit, Round29GerberEditorPreferencesAndPaintIsolationVTip) {
    AutoAccept accept;
    App app;
    auto* p = app.preferences();
    p->set("gerber_editor_buff_f", JsonValue::real(2.5));
    p->set("gerber_editor_scale_f", JsonValue::real(1.7));
    p->set("gerber_editor_array_size", JsonValue::integer(7));
    p->set("gerber_editor_newsize", JsonValue::real(0.9));
    p->set("tools_paint_tipdia", JsonValue::real(0.33));
    p->set("tools_paint_tipangle", JsonValue::real(45));
    p->set("tools_iso_tool_vtipdia", JsonValue::real(0.44));
    p->set("tools_iso_tool_vtipangle", JsonValue::real(50));
    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    select(app, logo);
    app.objectToEditor();
    ASSERT_TRUE(app.grbEditor);
    auto* ui = app.grbEditor->panel();
    EXPECT_NEAR(ui->buffer_distance_entry->value(), 2.5, 1e-9);
    EXPECT_NEAR(ui->scale_factor_entry->value(), 1.7, 1e-9);
    EXPECT_EQ(ui->pad_array_size_entry->value(), 7);
    EXPECT_NEAR(ui->apsize_entry->value(), 0.9, 1e-9);
    EXPECT_GE(ui->apcode_entry->value(), 10);
    app.editorToObject(true);

    ASSERT_TRUE(app.paintTool->addTool(0.7));
    ASSERT_TRUE(app.isolationTool->addTool(0.7));
    const auto& pt = app.paintTool->tools().rbegin()->second;
    EXPECT_NEAR(pt.geo.vtipDia, 0.33, 1e-9);
    EXPECT_NEAR(pt.geo.vtipAngle, 45, 1e-9);
    const auto& it = app.isolationTool->tools().rbegin()->second;
    EXPECT_NEAR(it.geo.vtipDia, 0.44, 1e-9);
    EXPECT_NEAR(it.geo.vtipAngle, 50, 1e-9);
}

// Ronda 29: global_autosave, global_allow_edit_in_project_tab y global_hover de Preferencias tienen efecto.
TEST(GuiAudit, Round29AutosaveEditInTreeAndHoverPreferences) {
    AutoAccept accept;
    QTemporaryDir tmp;
    ASSERT_TRUE(tmp.isValid());
    App app;
    auto* p = app.preferences();
    EXPECT_EQ(app.ui()->collection_view->editTriggers(), QAbstractItemView::NoEditTriggers);
    p->set("global_allow_edit_in_project_tab", JsonValue::boolean(true));
    p->set("global_autosave", JsonValue::boolean(true));
    p->set("global_autosave_timeout", JsonValue::integer(5000));
    p->set("global_hover", JsonValue::boolean(true));
    Q_EMIT p->saved();
    EXPECT_EQ(app.ui()->collection_view->editTriggers(), QAbstractItemView::SelectedClicked);

    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    const QString file = tmp.path() + "/auto.FlatPrj";
    ASSERT_TRUE(app.saveProject(file));
    QFile::remove(file);
    app.saveProjectAuto();  // sin cambios: no guarda
    EXPECT_FALSE(QFile::exists(file));
    app.markChanged();
    app.saveProjectAuto();
    EXPECT_TRUE(QFile::exists(file));

    select(app, nullptr);
    const QRectF b = logo->bounds();
    app.onCanvasMove(b.center(), false);
    EXPECT_TRUE(app.ui()->plotCanvas()->hasLayer(App::kHoverLayerId));
    app.onCanvasMove(QPointF(b.right() + 1000, b.bottom() + 1000), false);
    EXPECT_FALSE(app.ui()->plotCanvas()->hasLayer(App::kHoverLayerId));
}

// Ronda 30: el menú Objetos lista los objetos y Seleccionar/Deseleccionar todo actúan; el recuadro de hover no queda
// colgado después de Nuevo proyecto.
TEST(GuiAudit, Round30ObjectsMenuAndHoverAfterNewProject) {
    OriginalBugsScope fixed(false);  // el original repite cada Gerber en el menú
    AutoAccept accept;
    App app;
    app.preferences()->set("global_hover", JsonValue::boolean(true));
    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    FlatCAMObj* pth = app.openByExtension(kLuz + "PTH.drl");
    ASSERT_TRUE(logo && pth);
    auto names = [&] {
        QStringList n;
        for (QAction* a : app.ui()->menuobjects->actions())
            if (a->isCheckable()) n << a->text();
        return n;
    };
    EXPECT_EQ(names(), (QStringList{logo->name(), pth->name()}));
    app.ui()->menuobjects_selall->trigger();
    EXPECT_EQ(app.selectedObjects().size(), 2u);
    for (QAction* a : app.ui()->menuobjects->actions())
        if (a->isCheckable()) EXPECT_TRUE(a->isChecked());
    app.ui()->menuobjects_unselall->trigger();
    EXPECT_EQ(app.selectedObjects().size(), 0u);
    // Tildar un objeto lo elige.
    for (QAction* a : app.ui()->menuobjects->actions())
        if (a->isCheckable() && a->text() == pth->name()) a->trigger();
    EXPECT_EQ(app.selectedObjects().size(), 1u);
    app.ui()->menuobjects_unselall->trigger();
    // Renombrar y borrar actualizan el menú.
    logo->setName("Renamed");
    Q_EMIT app.collection()->objectRenamed(logo, "x");
    EXPECT_TRUE(names().contains("Renamed"));

    const QRectF b = logo->bounds();
    app.onCanvasMove(b.center(), false);
    EXPECT_TRUE(app.ui()->plotCanvas()->hasLayer(App::kHoverLayerId));
    app.onFileNew();
    app.onCanvasMove(QPointF(1000, 1000), false);
    EXPECT_FALSE(app.ui()->plotCanvas()->hasLayer(App::kHoverLayerId));
    EXPECT_TRUE(names().isEmpty());
}

// Ronda 31: Shift+S ejecuta un script, Ctrl+S y Ctrl+C en la pestaña de la base de herramientas actúan sobre la base, y
// "Aplicar parám. a todas" de NCC, Paint, Isolation y Perforación copia los parámetros de la fila actual.
TEST(GuiAudit, Round31ShortcutsOfTheToolsDatabaseRunScriptAndApplyParamToAll) {
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    QTemporaryDir data;
    App app;
    app.setDataPath(data.path());
    ToolsDatabase::ensureFile(data.path());

    app.ui()->inform("");
    auto key = [&](int k, Qt::KeyboardModifiers m) {
        QKeyEvent e(QEvent::KeyPress, k, m);
        QApplication::sendEvent(app.ui(), &e);
    };
    // Shift+S abre el diálogo de "Ejecutar script"; se lo cierra apenas aparece.
    bool dialogSeen = false;
    QTimer closer;
    QObject::connect(&closer, &QTimer::timeout, [&] {
        if (QWidget* w = QApplication::activeModalWidget()) {
            dialogSeen = true;
            w->close();
        }
    });
    closer.start(20);
    key(Qt::Key_S, Qt::ShiftModifier);
    closer.stop();
    EXPECT_TRUE(dialogSeen);

    app.ui()->menuoptions_tools_db->trigger();
    auto* tab = qobject_cast<ToolsDBTab*>(app.ui()->plot_tab_area->currentWidget());
    ASSERT_NE(tab, nullptr);
    tab->addTool();
    EXPECT_TRUE(tab->changed());
    const int before = tab->tree_widget->topLevelItemCount();
    tab->tree_widget->setCurrentItem(tab->tree_widget->topLevelItem(0));
    tab->tree_widget->topLevelItem(0)->setSelected(true);
    key(Qt::Key_C, Qt::ControlModifier);
    EXPECT_EQ(tab->tree_widget->topLevelItemCount(), before + 1);
    key(Qt::Key_S, Qt::ControlModifier);
    EXPECT_FALSE(tab->changed());

    FlatCAMObj* logo = app.openByExtension(kLuz + "Logo.gbr");
    select(app, logo);
    app.ui()->ncc_btn->trigger();
    auto& tools = app.nccTool->tools();
    ASSERT_GE(tools.size(), 1u);
    app.nccTool->new_tooldia_entry->setValue(0.3);
    app.nccTool->add_newtool_button->click();
    ASSERT_GE(app.nccTool->tools().size(), 2u);
    app.nccTool->tools_table->clearSelection();
    app.nccTool->tools_table->selectRow(0);
    app.nccTool->tools_table->setCurrentCell(0, 1, QItemSelectionModel::NoUpdate);
    app.nccTool->ncc_overlap_entry->setValue(33.0);
    app.nccTool->apply_param_to_all->click();
    for (const auto& [id, t] : app.nccTool->tools()) EXPECT_NEAR(t.overlap, 33.0, 1e-9) << id;
}

// Ronda 32: los campos del tipo de puente de Corte, el arreglo circular del editor de Gerber, "Link" del editor de
// Geometría, el tipo de dibujo del CNC Job, la geometría manual y los puentes manuales de Corte.
TEST(GuiAudit, Round32CutoutGapTypeGerberArrayGeometryLinkAndManualCutout) {
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    FlatCAMObj* edge = app.openByExtension(kLuz + "Edge_Cuts.gbr");
    ASSERT_NE(edge, nullptr);
    select(app, edge);
    app.ui()->cutout_btn->trigger();
    CutOutTool* t = app.cutoutTool;
    // Tipo de puente: cada uno muestra sus campos.
    Q_EMIT t->gaptype_radio->activatedCustom("bt");
    EXPECT_FALSE(t->thin_depth_entry->isHidden());
    EXPECT_TRUE(t->mb_dia_entry->isHidden());
    Q_EMIT t->gaptype_radio->activatedCustom("mb");
    EXPECT_TRUE(t->thin_depth_entry->isHidden());
    EXPECT_FALSE(t->mb_dia_entry->isHidden());
    EXPECT_FALSE(t->mb_spacing_entry->isHidden());
    Q_EMIT t->gaptype_radio->activatedCustom("b");
    EXPECT_TRUE(t->mb_dia_entry->isHidden());

    // Geometría manual: el contorno sin puentes.
    t->obj_combo->setValue(edge->name());
    t->dia->setValue(1.2);
    auto* cut = dynamic_cast<GeometryObject*>(t->manualGeo());
    ASSERT_NE(cut, nullptr);
    EXPECT_EQ(cut->name(), edge->name() + "_cutout");
    EXPECT_EQ(cut->tools().size(), 1u);

    // Puentes manuales: un clic abre un hueco en el perímetro y el clic derecho termina.
    t->man_object_combo->setValue(cut->name());
    t->gapsize->setValue(1.0);
    t->gaptype_radio->setValue(QString("b"));
    const BoundingBox bb = *Shape::collection(cut->solidGeometry()).bounds();
    const QPointF onEdge(bb.xmin, (bb.ymin + bb.ymax) / 2);
    const auto lengthOf = [&] {
        double len = 0;
        for (const Shape& s : cut->solidGeometry()) len += s.length();
        return len;
    }();
    t->man_gaps_creation_btn->click();
    ASSERT_TRUE(t->manualActive());
    PlotCanvas* canvas = app.ui()->plotCanvas();
    Q_EMIT canvas->mouseMoved(onEdge);
    EXPECT_TRUE(canvas->hasLayer(-17));
    Q_EMIT canvas->mouseReleased(onEdge, Qt::LeftButton, false);
    double after = 0;
    for (const Shape& s : cut->solidGeometry()) after += s.length();
    EXPECT_LT(after, lengthOf - 0.5);
    Q_EMIT canvas->mouseReleased(onEdge, Qt::RightButton, false);
    EXPECT_FALSE(t->manualActive());
    EXPECT_FALSE(canvas->hasLayer(-17));

    // Escape también corta la elección. Con la casilla, el cursor es grande mientras dura y después se restaura.
    t->big_cursor_cb->setChecked(true);
    ASSERT_FALSE(canvas->cursorBig());
    t->man_gaps_creation_btn->click();
    ASSERT_TRUE(t->manualActive());
    EXPECT_TRUE(canvas->cursorBig());
    t->finishManual(true);
    EXPECT_FALSE(t->manualActive());
    EXPECT_FALSE(canvas->cursorBig());

    // Editor de Gerber: el arreglo circular muestra su dirección y su ángulo.
    FlatCAMObj* cu = app.openByExtension(kLuz + "B_Cu.gbr");
    ASSERT_NE(cu, nullptr);
    select(app, cu);
    app.objectToEditor();
    GrbEditorUIBase* g = app.grbEditor->panel();
    Q_EMIT g->array_type_radio->activatedCustom("circular");
    EXPECT_FALSE(g->pad_direction_radio->isHidden());
    EXPECT_FALSE(g->pad_angle_entry->isHidden());
    EXPECT_TRUE(g->pad_pitch_entry->isHidden());
    Q_EMIT g->array_type_radio->activatedCustom("linear");
    EXPECT_TRUE(g->pad_direction_radio->isHidden());
    EXPECT_FALSE(g->pad_pitch_entry->isHidden());
    app.editorToObject(true);

    // Editor de Geometría: "Link" desactiva los campos Y.
    select(app, cut);
    app.objectToEditor();
    GeoTransformTool* tr = app.geoEditor->transformTool();
    ASSERT_NE(tr, nullptr);
    tr->scale_link_cb->setChecked(false);
    EXPECT_TRUE(tr->scaley_entry->isEnabled());
    tr->scale_link_cb->setChecked(true);
    EXPECT_FALSE(tr->scaley_entry->isEnabled());
    tr->skew_link_cb->setChecked(false);
    EXPECT_TRUE(tr->skewy_entry->isEnabled());
    app.editorToObject(true);

    // Nuevo proyecto a mitad del modo no lo deja trabado.
    t->man_gaps_creation_btn->click();
    ASSERT_TRUE(t->manualActive());
    app.onFileNew();
    EXPECT_FALSE(t->manualActive());
}

// Ronda 34: el clic en el encabezado de las tablas (Excellon, Geometría) elige todo o nada y las tablas de herramientas
// tienen su menú del clic derecho.
TEST(GuiAudit, Round34TableHeaderToggleAndToolTableContextMenus) {
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    FlatCAMObj* drl = app.openByExtension(kLuz + "PTH.drl");
    ASSERT_NE(drl, nullptr);
    select(app, drl);
    auto* eui = static_cast<ExcellonObjectUI*>(drl->propertiesUi());
    eui->tools_table->clearSelection();
    Q_EMIT eui->tools_table->horizontalHeader()->sectionClicked(0);
    std::set<int> rows;
    for (const QModelIndex& i : eui->tools_table->selectionModel()->selectedIndexes()) rows.insert(i.row());
    EXPECT_EQ(static_cast<int>(rows.size()), eui->tools_table->rowCount() - 2);
    Q_EMIT eui->tools_table->horizontalHeader()->sectionClicked(0);
    EXPECT_TRUE(eui->tools_table->selectedItems().isEmpty());

    auto* geo = static_cast<GeometryObject*>(app.newGeometryObject());
    select(app, geo);
    auto* gui = static_cast<GeometryObjectUI*>(geo->propertiesUi());
    gui->geo_tools_table->clearSelection();
    Q_EMIT gui->geo_tools_table->horizontalHeader()->sectionClicked(0);
    EXPECT_FALSE(gui->geo_tools_table->selectedItems().isEmpty());
    EXPECT_TRUE(gui->tool_data_label->text().contains(tr_("Multiple Tools"))) << gui->tool_data_label->text().toStdString();
    Q_EMIT gui->geo_tools_table->horizontalHeader()->sectionClicked(0);
    EXPECT_TRUE(gui->geo_tools_table->selectedItems().isEmpty());
    EXPECT_TRUE(gui->tool_data_label->text().contains(tr_("No Tool Selected")));

    // Menú del clic derecho: Pick from DB, Copy y Delete; Copy duplica la herramienta elegida.
    EXPECT_EQ(gui->geo_tools_table->contextMenuPolicy(), Qt::ActionsContextMenu);
    ASSERT_EQ(gui->geo_tools_table->actions().size(), 3);
    const size_t before = geo->tools().size();
    gui->geo_tools_table->selectRow(0);
    gui->geo_tools_table->actions().at(1)->trigger();
    EXPECT_EQ(geo->tools().size(), before + 1);
    gui->geo_tools_table->selectRow(0);
    gui->geo_tools_table->actions().at(2)->trigger();
    EXPECT_EQ(geo->tools().size(), before);
    EXPECT_EQ(app.nccTool->tools_table->actions().size(), 3);
    EXPECT_EQ(app.paintTool->tools_table->actions().size(), 3);
    EXPECT_EQ(app.isolationTool->tools_table->actions().size(), 3);
    EXPECT_EQ(app.solderPasteTool->tools_table->actions().size(), 2);
}

// Ronda 35: los atajos del editor de Gerber son los del original y los de su menú (Ctrl+E borrador, Alt+A marcar área,
// Alt+N poligonizar, Shift+M distancia mínima, K ajuste a esquinas); los Shift+E/A/N no existen.
TEST(GuiAudit, Round35GerberEditorShortcutsMatchTheOriginal) {
    AutoAccept accept;
    App app;
    FlatCAMObj* cu = app.openByExtension(kLuz + "B_Cu.gbr");
    ASSERT_NE(cu, nullptr);
    select(app, cu);
    app.objectToEditor();
    GrbEditor* ed = app.grbEditor;
    auto tool = [&](int key, Qt::KeyboardModifiers m) {
        ed->selectTool("select");
        const bool handled = ed->handleKey(key, m);
        return std::make_pair(handled, ed->activeToolName());
    };
    EXPECT_EQ(tool(Qt::Key_E, Qt::ControlModifier), std::make_pair(true, QString("eraser")));
    EXPECT_EQ(tool(Qt::Key_A, Qt::AltModifier), std::make_pair(true, QString("markarea")));
    EXPECT_TRUE(tool(Qt::Key_N, Qt::AltModifier).first);  // poligonizar actúa de una vez y vuelve a "select"
    EXPECT_FALSE(tool(Qt::Key_E, Qt::ShiftModifier).first);
    EXPECT_FALSE(tool(Qt::Key_A, Qt::ShiftModifier).first);
    EXPECT_FALSE(tool(Qt::Key_N, Qt::ShiftModifier).first);
    EXPECT_TRUE(tool(Qt::Key_M, Qt::ShiftModifier).first);
    app.editorToObject(true);
}

// Ronda 38: Pasta de soldar y Corte con diámetro 0 avisan sin agregar nada; cambiar el postprocesador de la Geometría entre
// dos que no son hpgl no apaga la profundidad múltiple ni el cambio de herramienta.
TEST(GuiAudit, Round38ZeroDiameterToolsAndGeometryPostprocessorChange) {
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    FlatCAMObj* cu = app.openByExtension(kLuz + "B_Cu.gbr");
    ASSERT_NE(cu, nullptr);
    app.solderPasteTool->setToolUi();
    const int rows = app.solderPasteTool->tools_table->rowCount();
    app.solderPasteTool->addtool_entry->setValue(0.0);
    app.solderPasteTool->addTool(0.0);
    EXPECT_EQ(app.solderPasteTool->tools_table->rowCount(), rows);

    FlatCAMObj* edge = app.openByExtension(kLuz + "Edge_Cuts.gbr");
    ASSERT_NE(edge, nullptr);
    select(app, edge);
    app.ui()->cutout_btn->trigger();
    app.cutoutTool->dia->setValue(0.0);
    const int objs = app.collection()->objects().size();
    app.cutoutTool->add_newtool_button->click();
    EXPECT_EQ(app.collection()->objects().size(), objs);

    app.cutoutTool->dia->setValue(1.2);
    auto* geo = dynamic_cast<GeometryObject*>(app.cutoutTool->freeformCutout());
    ASSERT_NE(geo, nullptr);
    app.ui()->collection_view->setCurrentIndex(app.collection()->indexOf(geo));
    auto* ui = qobject_cast<GeometryObjectUI*>(app.ui()->properties_scroll_area->widget());
    ASSERT_NE(ui, nullptr);
    ui->mpass_cb->setChecked(true);
    ui->toolchangeg_cb->setChecked(true);
    ui->pp_geometry_name_cb->setValue("GRBL_11_no_M6");
    ui->pp_geometry_name_cb->setValue("Marlin");
    EXPECT_TRUE(ui->mpass_cb->isChecked());
    EXPECT_TRUE(ui->toolchangeg_cb->isChecked());
    ui->pp_geometry_name_cb->setValue("hpgl");
    EXPECT_FALSE(ui->mpass_cb->isChecked());
    ui->pp_geometry_name_cb->setValue("default");
    EXPECT_TRUE(ui->mpass_cb->isChecked());
    EXPECT_TRUE(ui->toolchangeg_cb->isChecked());
}

// Ronda 40: los mensajes propios del port que antes salían en inglés en los demás idiomas están traducidos.
// Ronda 43: textos del original con dos traducciones pegadas ("Eliminar todosEliminar taladro") y la frase del cuadro
// "Aplicar idioma" con el verbo al final (alemán, turco: lleva %1).
TEST(GuiAudit, Round43GluedTranslationsAreFixedAndLanguageQuestionHasPlaceholder) {
    struct Restore {
        ~Restore() { setLanguage("es"); }
    } restore;
    ASSERT_TRUE(setLanguage("es"));
    EXPECT_EQ(trUi_("Delete All"), QString("Eliminar todos"));
    EXPECT_EQ(trUi_("Extension:"), QString("Extensión:"));
    EXPECT_EQ(trUi_("Around"), QString("Alrededor"));
    ASSERT_TRUE(setLanguage("de"));
    EXPECT_EQ(trUi_("<b>Alignment Type:</b>"), QString("<b>Ausrichtungstyp:</b>"));
    EXPECT_EQ(tr_("Alignment Type"), QString("Ausrichtungstyp"));
    EXPECT_EQ(trUi_("Laser_lines"), QString("Laserlinien"));
    EXPECT_EQ(trUi_("Normal"), QString("Normal"));
    for (const char* lang : {"de", "tr"}) {
        ASSERT_TRUE(setLanguage(lang)) << lang;
        EXPECT_TRUE(tr_("Are you sure do you want to change the current language to").contains("%1")) << lang;
    }
    ASSERT_TRUE(setLanguage("it"));
    EXPECT_EQ(tr_("Region"), QString("Regione"));
    ASSERT_TRUE(setLanguage("pt_BR"));
    EXPECT_EQ(trUi_("Calculate Bounds Values"), QString("Calcular valores de limites"));
}

TEST(GuiAudit, Round40PortMessagesAreTranslatedInEveryLanguage) {
    struct Restore {
        ~Restore() { setLanguage("es"); }
    } restore;
    for (const char* lang : {"es", "de", "fr", "it", "pt_BR", "ro", "ru", "tr"}) {
        ASSERT_TRUE(setLanguage(lang)) << lang;
        for (const char* k : {"There is no CNCJob object.", "Paint Done.", "Incomplete command",
                              "There are no tools selected in the Tool Table.", "No shape selected."})
            EXPECT_NE(tr_(k), QString(k)) << lang << ": " << k;
    }
}

// Fiduciales automáticos con un margen negativo que se come toda la placa: no se crea nada (el original falla al desempacar
// los límites vacíos); antes salían fiduciales en el origen.
TEST(GuiAudit, Round43AutoFiducialsWithAMarginLargerThanTheBoardCreateNothing) {
    OriginalBugsScope fixed(false);
    AutoAccept accept;
    App app;
    FlatCAMObj* cu = app.openByExtension(kLuz + "B_Cu.gbr");
    select(app, cu);
    app.ui()->fiducials_btn->trigger();
    app.fiducialsTool->mode_radio->setValue(QString("auto"));
    app.fiducialsTool->margin_entry->setValue(-5000.0);
    const std::size_t before = app.collection()->objects().size();
    const double area = static_cast<GerberObject*>(cu)->gerber().solidGeometry().size();
    app.fiducialsTool->addFiducials();
    EXPECT_EQ(app.collection()->objects().size(), before);
    EXPECT_EQ(static_cast<GerberObject*>(cu)->gerber().solidGeometry().size(), static_cast<std::size_t>(area));
    EXPECT_FALSE(app.fiducialsTool->isPicking());
}
