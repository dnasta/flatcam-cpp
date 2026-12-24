// Herramientas personalizadas (sección 15.5 de AGENTS.md): modelo, validación, biblioteca e importación/exportación JSON.
#include <gtest/gtest.h>

#include <cstdio>
#include <fstream>

#include "cam/CustomTool.h"
#include "io/ProjectFile.h"

using namespace flatcam;

namespace {
CustomTool tool(const char* name) {
    CustomTool t;
    t.name = name;
    return t;
}
std::string tmpPath(const char* n) { return std::string(::testing::TempDir()) + n; }
}  // namespace

TEST(CustomTool, ProcessAndShapeNamesRoundTrip) {
    for (ToolProcess p : {ToolProcess::Cut, ToolProcess::Burn, ToolProcess::Draw, ToolProcess::Engrave, ToolProcess::Paste,
                          ToolProcess::Punch, ToolProcess::Other})
        EXPECT_EQ(toolProcessFromName(toolProcessName(p)), p);
    for (ToolGeometry g : {ToolGeometry::Flat, ToolGeometry::Round, ToolGeometry::VBit, ToolGeometry::Conical,
                           ToolGeometry::Drill, ToolGeometry::Beam})
        EXPECT_EQ(toolGeometryFromName(toolGeometryName(g)), g);
    EXPECT_EQ(toolProcessFromName("CUT"), ToolProcess::Cut);  // sin distinguir mayúsculas
    EXPECT_FALSE(toolProcessFromName("weld").has_value());
    EXPECT_FALSE(toolGeometryFromName("").has_value());
}

TEST(CustomTool, ProcessDecidesWhatTheSimulatorDrawsAndWhetherItRemovesMaterial) {
    CustomTool t = tool("x");
    EXPECT_EQ(t.simShape().kind, SimToolKind::Flat);
    EXPECT_TRUE(t.removesMaterial());
    t.geometry = ToolGeometry::VBit;
    t.tipDiameter = 0.2;
    t.tipAngle = 45;
    EXPECT_EQ(t.simShape().kind, SimToolKind::VBit);
    EXPECT_DOUBLE_EQ(t.simShape().tipAngle, 45.0);
    t.geometry = ToolGeometry::Drill;
    EXPECT_EQ(t.simShape().kind, SimToolKind::Drill);
    // Quemar y dibujar marcan la superficie (haz) y no sacan material; un plasma que corta con un haz sí lo saca.
    t.process = ToolProcess::Burn;
    EXPECT_EQ(t.simShape().kind, SimToolKind::Laser);
    EXPECT_FALSE(t.removesMaterial());
    t.process = ToolProcess::Draw;
    EXPECT_EQ(t.simShape().kind, SimToolKind::Laser);
    EXPECT_FALSE(t.removesMaterial());
    t.process = ToolProcess::Cut;
    t.geometry = ToolGeometry::Beam;
    EXPECT_EQ(t.simShape().kind, SimToolKind::Laser);
    EXPECT_TRUE(t.removesMaterial());
    EXPECT_TRUE(t.simShape().through);  // plasma o agua: atraviesa el espesor
    EXPECT_LT(t.simShape().markDepth, 0.0);
    t.process = ToolProcess::Burn;
    t.geometry = ToolGeometry::Beam;
    EXPECT_FALSE(t.simShape().through);  // el láser solo marca
    t.process = ToolProcess::Draw;
    EXPECT_DOUBLE_EQ(t.simShape().markDepth, 0.01);  // un marcador deja apenas una traza
    t.process = ToolProcess::Paste;
    t.geometry = ToolGeometry::Round;
    EXPECT_FALSE(t.removesMaterial());
    EXPECT_EQ(t.simShape().kind, SimToolKind::Laser);  // no corta aunque sea redonda
    EXPECT_DOUBLE_EQ(t.simShape().markDepth, 0.0);
}

TEST(CustomTool, ValidationCatchesBadValues) {
    EXPECT_TRUE(tool("ok").validate().empty());
    EXPECT_FALSE(tool("").validate().empty());
    EXPECT_FALSE(tool("   ").validate().empty());
    CustomTool t = tool("a");
    t.diameter = 0.0;
    EXPECT_FALSE(t.validate().empty());
    t = tool("a");
    t.diameter = std::nan("");
    ASSERT_EQ(t.validate().size(), 1u);
    t = tool("a");
    t.geometry = ToolGeometry::VBit;
    t.tipDiameter = 2.0;  // más ancha que el diámetro
    EXPECT_FALSE(t.validate().empty());
    t.tipDiameter = 0.1;
    t.tipAngle = 180.0;
    EXPECT_FALSE(t.validate().empty());
    t.tipAngle = 60.0;
    EXPECT_TRUE(t.validate().empty());
    t = tool("a");
    t.feedCut = -1;
    EXPECT_FALSE(t.validate().empty());
    t = tool("a");
    t.passes = 0;
    EXPECT_FALSE(t.validate().empty());
    t.passes = 1001;
    EXPECT_FALSE(t.validate().empty());
    t = tool("a");
    t.cutZ = 5.0;
    t.travelZ = 2.0;
    EXPECT_FALSE(t.validate().empty());
}

TEST(CustomTool, JsonRoundTripKeepsEveryField) {
    CustomTool t = tool("Plasma \xC3\xB1");
    t.id = "abc";
    t.process = ToolProcess::Cut;
    t.geometry = ToolGeometry::Beam;
    t.technology = "plasma";
    t.diameter = 1.5;
    t.tipDiameter = 0.3;
    t.tipAngle = 22.5;
    t.feedCut = 1500.25;
    t.feedPlunge = 12;
    t.feedRapid = 3000;
    t.spindle = 750;
    t.cutZ = 1.5;
    t.travelZ = 10;
    t.depthPerPass = 0.3;
    t.passes = 3;
    t.pierceHeight = 3.8;
    t.pierceDelay = 0.5;
    t.leadIn = 2;
    t.leadOut = 1;
    t.kerfOffset = 0.05;
    t.onCode = "M3 S1000\nG4 P0.5";
    t.offCode = "M5";
    t.notes = "line1\nline2 \"quoted\"";
    std::string err;
    const auto back = CustomTool::fromJson(t.toJson(), err);
    ASSERT_TRUE(back.has_value()) << err;
    EXPECT_EQ(ProjectFile::dump(back->toJson()), ProjectFile::dump(t.toJson()));
    EXPECT_EQ(back->name, t.name);
    EXPECT_EQ(back->passes, 3);
    EXPECT_DOUBLE_EQ(back->feedCut, 1500.25);
    EXPECT_EQ(back->notes, t.notes);
}

TEST(CustomTool, FromJsonUsesDefaultsAndRejectsBadProcess) {
    JsonValue o = JsonValue::object();
    o.set("name", JsonValue::string("Minimal"));
    std::string err;
    auto t = CustomTool::fromJson(o, err);
    ASSERT_TRUE(t.has_value());
    EXPECT_EQ(t->process, ToolProcess::Cut);
    EXPECT_DOUBLE_EQ(t->diameter, 1.0);
    EXPECT_EQ(t->passes, 1);
    o.set("process", JsonValue::string("weld"));
    EXPECT_FALSE(CustomTool::fromJson(o, err).has_value());
    EXPECT_NE(err.find("weld"), std::string::npos);
    EXPECT_FALSE(CustomTool::fromJson(JsonValue::array(), err).has_value());
}

TEST(ToolLibrary, AddAssignsIdsAndUniqueNames) {
    ToolLibrary lib;
    std::string err;
    const std::string a = lib.add(tool("Mill"), err);
    const std::string b = lib.add(tool("mill"), err);  // el mismo nombre sin distinguir mayúsculas
    const std::string c = lib.add(tool("Mill"), err);
    ASSERT_FALSE(a.empty());
    ASSERT_FALSE(b.empty());
    EXPECT_NE(a, b);
    EXPECT_EQ(lib.findById(a)->name, "Mill");
    EXPECT_EQ(lib.findById(b)->name, "mill (2)");
    EXPECT_EQ(lib.findById(c)->name, "Mill (3)");
    EXPECT_EQ(lib.findByName("MILL (2)")->id, b);
    CustomTool bad = tool("");
    EXPECT_TRUE(lib.add(bad, err).empty());
    EXPECT_FALSE(err.empty());
    EXPECT_EQ(lib.size(), 3u);
}

TEST(ToolLibrary, UpdateRemoveAndDuplicate) {
    ToolLibrary lib;
    std::string err;
    const std::string a = lib.add(tool("A"), err);
    const std::string b = lib.add(tool("B"), err);
    CustomTool edit = *lib.findById(a);
    edit.diameter = 2.5;
    EXPECT_TRUE(lib.update(edit, err)) << err;
    EXPECT_DOUBLE_EQ(lib.findById(a)->diameter, 2.5);
    edit.name = "b";  // choca con B
    EXPECT_FALSE(lib.update(edit, err));
    edit.name = "A2";
    edit.diameter = -1;  // inválida
    EXPECT_FALSE(lib.update(edit, err));
    EXPECT_EQ(lib.findById(a)->name, "A");
    CustomTool ghost = tool("ghost");
    ghost.id = "nope";
    EXPECT_FALSE(lib.update(ghost, err));
    const std::string d = lib.duplicate(a);
    ASSERT_FALSE(d.empty());
    EXPECT_EQ(lib.findById(d)->name, "A (copy)");
    EXPECT_DOUBLE_EQ(lib.findById(d)->diameter, 2.5);
    EXPECT_NE(d, a);
    EXPECT_TRUE(lib.remove(b));
    EXPECT_FALSE(lib.remove(b));
    EXPECT_EQ(lib.findById(b), nullptr);
    EXPECT_EQ(lib.size(), 2u);
    EXPECT_TRUE(lib.duplicate("nope").empty());
}

TEST(ToolLibrary, ExportImportBetweenLibraries) {
    ToolLibrary a;
    std::string err;
    for (const CustomTool& t : ToolLibrary::templates()) ASSERT_FALSE(a.add(t, err).empty()) << err;
    ASSERT_EQ(a.size(), 7u);
    ToolLibrary b;
    auto rep = b.importText(a.toText(), err);
    ASSERT_TRUE(rep.has_value()) << err;
    EXPECT_EQ(rep->added, 7);
    EXPECT_EQ(rep->updated + rep->skipped + rep->renamed, 0);
    ASSERT_EQ(b.size(), 7u);
    for (const CustomTool& t : a.tools()) {
        const CustomTool* o = b.findById(t.id);
        ASSERT_NE(o, nullptr);
        EXPECT_EQ(ProjectFile::dump(o->toJson()), ProjectFile::dump(t.toJson()));
    }
    // Volver a importar lo mismo no cambia nada.
    rep = b.importText(a.toText(), err);
    ASSERT_TRUE(rep.has_value());
    EXPECT_EQ(rep->added, 0);
    EXPECT_EQ(rep->skipped, 7);
    // Una herramienta cambiada con el mismo id reemplaza.
    CustomTool changed = *a.tools().begin();
    changed.diameter = 9.0;
    ASSERT_TRUE(a.update(changed, err));
    rep = b.importText(a.toText({changed.id}), err);
    ASSERT_TRUE(rep.has_value());
    EXPECT_EQ(rep->updated, 1);
    EXPECT_DOUBLE_EQ(b.findById(changed.id)->diameter, 9.0);
    // Otro id con un nombre ya usado se agrega renombrada.
    ToolLibrary c;
    c.add(tool("End mill 1 mm"), err);
    rep = c.importText(a.toText({a.tools().front().id}), err);
    ASSERT_TRUE(rep.has_value());
    EXPECT_EQ(rep->added, 1);
    EXPECT_EQ(rep->renamed, 1);
    EXPECT_NE(c.findByName("End mill 1 mm (2)"), nullptr);
}

TEST(ToolLibrary, ImportSkipsInvalidToolsAndRejectsOtherDocuments) {
    ToolLibrary lib;
    std::string err;
    EXPECT_FALSE(lib.importText("not json", err).has_value());
    EXPECT_FALSE(lib.importText("{\"format\":\"other\"}", err).has_value());
    EXPECT_FALSE(lib.importText("{\"format\":\"flatcam-cpp-tools\",\"version\":99,\"tools\":[]}", err).has_value());
    EXPECT_FALSE(lib.importText("{\"format\":\"flatcam-cpp-tools\",\"version\":1}", err).has_value());
    const std::string doc =
        "{\"format\":\"flatcam-cpp-tools\",\"version\":1,\"tools\":["
        "{\"name\":\"good\",\"diameter\":0.5},"
        "{\"name\":\"zero\",\"diameter\":0},"
        "{\"name\":\"bad process\",\"process\":\"weld\"},"
        "7,"
        "{\"name\":\"no id\"}]}";
    auto rep = lib.importText(doc, err);
    ASSERT_TRUE(rep.has_value()) << err;
    EXPECT_EQ(rep->added, 2);
    EXPECT_EQ(rep->skipped, 3);
    EXPECT_EQ(rep->messages.size(), 3u);
    EXPECT_FALSE(lib.findByName("good")->id.empty());
    EXPECT_EQ(lib.findByName("zero"), nullptr);
}

TEST(ToolLibrary, FileRoundTripIsAtomic) {
    ToolLibrary a;
    std::string err;
    for (const CustomTool& t : ToolLibrary::templates()) a.add(t, err);
    const std::string path = tmpPath("custom_tools_test.json");
    ASSERT_TRUE(a.saveFile(path, err)) << err;
    std::ifstream tmp(path + ".tmp");
    EXPECT_FALSE(tmp.good());  // no queda el temporal
    ToolLibrary b;
    auto rep = b.loadFile(path, err);
    ASSERT_TRUE(rep.has_value()) << err;
    EXPECT_EQ(rep->added, 7);
    EXPECT_EQ(b.toText(), a.toText());
    EXPECT_FALSE(b.loadFile(tmpPath("missing_tools.json"), err).has_value());
    EXPECT_FALSE(a.saveFile(tmpPath("no_such_dir/x.json"), err));
    std::remove(path.c_str());
}

TEST(ToolLibrary, TemplatesAreValidAndCoverEveryKindOfProcess) {
    const auto t = ToolLibrary::templates();
    ASSERT_GE(t.size(), 7u);
    bool cut = false, burn = false, draw = false, beam = false;
    for (const CustomTool& x : t) {
        EXPECT_TRUE(x.validate().empty()) << x.name;
        EXPECT_TRUE(x.id.empty());
        cut |= x.process == ToolProcess::Cut;
        burn |= x.process == ToolProcess::Burn;
        draw |= x.process == ToolProcess::Draw;
        beam |= x.geometry == ToolGeometry::Beam;
    }
    EXPECT_TRUE(cut && burn && draw && beam);
}

// ---- Postprocesador genérico (Generic_Custom) y el simulador

#include "cam/CncJob.h"
#include "cam/GcodeSimulation.h"
#include "cam/Preprocessor.h"
#include "core/Shape.h"

namespace {
GeometryJobSettings customJob(const CustomTool& t) {
    GeometryJobSettings s;
    s.preprocessor = "Generic_Custom";
    s.toolchange = false;
    GeometryToolSettings& d = s.toolSettings;
    d.toolDia = t.diameter;
    d.cutZ = t.cutZ;
    d.travelZ = t.travelZ;
    d.feedrate = t.feedCut;
    d.feedrateZ = t.feedPlunge;
    d.feedrateRapid = t.feedRapid > 0 ? t.feedRapid : 3000.0;
    d.spindleSpeed = t.spindle;
    d.customToolId = "x";
    d.toolOnCode = t.onCode;
    d.toolOffCode = t.offCode;
    d.pierceHeight = t.pierceHeight;
    d.pierceDelay = t.pierceDelay;
    return s;
}
std::string generate(const CustomTool& t, const ShapeList& paths) {
    CncJob job;
    EXPECT_TRUE(job.generateFromGeometry(paths, customJob(t))) << job.lastError();
    return job.exportGcode({});
}
}  // namespace

TEST(GenericCustom, ThePostprocessorIsRegisteredAndUsedByBeamsThatCutDrawOrDispense) {
    ASSERT_NE(makePreprocessor("Generic_Custom"), nullptr);
    EXPECT_EQ(makePreprocessor("Generic_Custom")->name(), "Generic_Custom");
    const auto t = ToolLibrary::templates();
    EXPECT_FALSE(t[0].usesGenericPostprocessor());  // fresa
    EXPECT_FALSE(t[2].usesGenericPostprocessor());  // broca
    EXPECT_FALSE(t[3].usesGenericPostprocessor());  // láser: sigue con el postprocesador elegido
    EXPECT_TRUE(t[4].usesGenericPostprocessor());   // plasma
    EXPECT_TRUE(t[5].usesGenericPostprocessor());   // chorro de agua
    EXPECT_TRUE(t[6].usesGenericPostprocessor());   // marcador
}

TEST(GenericCustom, PlasmaPiercesAtItsHeightWaitsAndCutsAtTheCuttingHeight) {
    const CustomTool plasma = ToolLibrary::templates()[4];
    const std::string g = generate(plasma, {Shape::lineString({{0, 0}, {10, 0}, {10, 10}})});
    EXPECT_NE(g.find("(Preprocessor Geometry: Generic_Custom)"), std::string::npos);
    const std::size_t pierce = g.find("G00 Z3.8000");
    const std::size_t on = g.find("(Tool on)\nM3\n");
    const std::size_t wait = g.find("G04 P0.5000");
    const std::size_t cut = g.find("G01 Z1.5000");
    const std::size_t off = g.find("(Tool off)\nM5", cut == std::string::npos ? 0 : cut);
    const std::size_t lift = g.find("G00 Z10.0000", off);
    ASSERT_NE(pierce, std::string::npos) << g;
    ASSERT_NE(on, std::string::npos);
    ASSERT_NE(wait, std::string::npos);
    ASSERT_NE(cut, std::string::npos);
    ASSERT_NE(off, std::string::npos);
    ASSERT_NE(lift, std::string::npos);
    EXPECT_LT(pierce, on);
    EXPECT_LT(on, wait);
    EXPECT_LT(wait, cut);
    EXPECT_LT(cut, off);
    EXPECT_LT(off, lift);
}

TEST(GenericCustom, APlotterWithTheSameCuttingAndTravelZHasNoZMoves) {
    const CustomTool pen = [] {
        CustomTool t = ToolLibrary::templates()[6];
        t.cutZ = 0.0;
        t.travelZ = 0.0;
        return t;
    }();
    const std::string g = generate(pen, {Shape::lineString({{0, 0}, {5, 5}})});
    const std::size_t body = g.find("(Tool on)");
    ASSERT_NE(body, std::string::npos) << g;
    // Entre el primer encendido y el último apagado no hay movimientos en Z (solo la Z final del cierre, después).
    const std::string after = g.substr(body, g.rfind("(Tool off)") - body);
    EXPECT_EQ(after.find("G01 Z"), std::string::npos) << after;
    EXPECT_EQ(after.find("G00 Z"), std::string::npos) << after;
    EXPECT_NE(after.find("M3 S1000"), std::string::npos);
    EXPECT_NE(after.find("(Tool off)\nM5"), std::string::npos);
}

TEST(GenericCustom, TheSimulatorCutsOnlyWhileTheToolIsOnAndUnderstandsAnyOnCode) {
    CustomTool wj = ToolLibrary::templates()[5];  // chorro de agua: M8 / M9, no son M3 / M5
    const std::string g = generate(wj, {Shape::lineString({{0, 0}, {10, 0}})});
    GcodeSimulation sim;
    sim.load(g, SimSettings{});
    ASSERT_FALSE(sim.empty());
    EXPECT_TRUE(sim.isLaser());  // el dialecto marca cuándo corta con el comentario
    int cutting = 0, travel = 0;
    for (const SimSegment& s : sim.segments()) {
        if (s.kind != SimKind::Feed && s.kind != SimKind::Arc) continue;
        (s.cutting ? cutting : travel)++;
    }
    EXPECT_GT(cutting, 0);
    // La entrada a la Z de corte con el agua encendida corta; los viajes con el agua apagada no.
    for (const SimSegment& s : sim.segments())
        if (s.kind == SimKind::Rapid) EXPECT_FALSE(s.cutting);
}
