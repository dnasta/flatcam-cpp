// Herramientas personalizadas (sección 15.5 de AGENTS.md): modelo, validación, biblioteca e importación/exportación JSON.
#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <set>
#include <sstream>
#include <string>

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

// ---- Plasma de punta a punta: placa con contorno y agujeros, revisada línea por línea y simulada sobre el material

#include "cam/MaterialRemoval.h"

TEST(GenericCustomPlasma, WholeBoardFollowsTheTorchSafetyRulesAndCutsThroughOnlyAlongThePaths) {
    const CustomTool plasma = ToolLibrary::templates()[4];
    ShapeList paths;
    paths.push_back(Shape::linearRing({{0, 0}, {60, 0}, {60, 40}, {0, 40}}));  // contorno
    for (double x : {10.0, 30.0, 50.0}) paths.push_back(Shape::linearRing({{x - 2, 18}, {x + 2, 18}, {x + 2, 22}, {x - 2, 22}}));
    paths.push_back(Shape::lineString({{5, 5}, {55, 5}}));  // línea abierta
    const std::string g = generate(plasma, paths);

    // Máquina de estados: lee el G-code como lo haría el controlador.
    bool on = false;
    double z = 99, feedZ = 0;
    int pierces = 0, ons = 0, offs = 0;
    double zCut = plasma.cutZ, zTravel = plasma.travelZ;
    std::istringstream in(g);
    std::string line;
    bool body = false;
    while (std::getline(in, line)) {
        if (line.find("(Preprocessor") != std::string::npos) continue;
        if (line == "G90") body = true;
        if (!body) continue;
        if (line.rfind("(Tool on)", 0) == 0) {
            ++ons;
            // Se enciende solo a la altura de perforación, nunca en la Z de viaje ni ya en la de corte.
            EXPECT_NEAR(z, plasma.pierceHeight, 1e-6) << "antorcha encendida fuera de la altura de perforación";
            continue;
        }
        if (line.rfind("(Tool off)", 0) == 0) { ++offs; continue; }
        if (line == "M3") { on = true; ++pierces; continue; }
        if (line == "M5") { on = false; continue; }
        const bool rapid = line.rfind("G00", 0) == 0, lin = line.rfind("G01", 0) == 0;
        if (!rapid && !lin) continue;
        const std::size_t zp = line.find(" Z");
        const bool hasXY = line.find(" X") != std::string::npos || line.find(" Y") != std::string::npos;
        if (zp != std::string::npos) z = std::stod(line.substr(zp + 2));
        if (rapid && hasXY) EXPECT_FALSE(on) << "desplazamiento rápido con la antorcha encendida: " << line;
        if (lin && hasXY && line.find("F") == std::string::npos) {
            EXPECT_TRUE(on) << "corte con la antorcha apagada: " << line;
            EXPECT_NEAR(z, zCut, 1e-6) << "corte fuera de la altura de corte: " << line;
        }
        if (rapid && hasXY) EXPECT_GE(z, zTravel - 1e-6) << "viaje por debajo de la Z de viaje: " << line;
    }
    (void)feedZ;
    EXPECT_FALSE(on) << "terminó con la antorcha encendida";
    EXPECT_EQ(ons, 5);   // una perforación por trazado
    // Apagados: 1 de seguridad al inicio, 1 por trazado (5) y 2 al cierre (después de la última subida y antes de la Z final).
    EXPECT_EQ(offs, 1 + 5 + 2);
    EXPECT_EQ(pierces, 5);

    // Simulación sobre el material: atraviesa a lo largo de los trazados y en ningún otro lado.
    GcodeSimulation sim;
    sim.load(g, SimSettings{});
    MaterialMap map;
    MaterialSettings ms;
    ms.thickness = 1.6;
    ms.minCell = 0.1;
    map.init(-2, -2, 62, 42, ms);
    SimToolShape shape = plasma.simShape();
    for (const SimSegment& s : sim.segments())
        if (s.cutting) map.applyCut(s.a, s.b, shape, 0.05);
    EXPECT_NEAR(map.heightAt(30, 0), -1.6, 1e-3);   // sobre el contorno
    EXPECT_NEAR(map.heightAt(8, 20), -1.6, 1e-3);    // borde de un agujero
    EXPECT_NEAR(map.heightAt(30, 5), -1.6, 1e-3);    // línea abierta
    EXPECT_NEAR(map.heightAt(30, 12), 0.0, 1e-9);    // entre medio no se toca
    EXPECT_NEAR(map.heightAt(20, 30), 0.0, 1e-9);
}

// ---- Correcciones de la auditoría (ronda 50, núcleo)


TEST(CustomToolAudit, ValidationRejectsDangerousTools) {
    CustomTool t = ToolLibrary::templates()[4];
    EXPECT_TRUE(t.validate().empty());
    CustomTool a = t;
    a.offCode.clear();  // enciende y nunca apaga
    EXPECT_FALSE(a.validate().empty());
    a = t;
    a.pierceHeight = a.travelZ + 10.0;  // perfora más arriba que el viaje
    EXPECT_FALSE(a.validate().empty());
    a = t;
    a.feedCut = 0.0;
    EXPECT_FALSE(a.validate().empty());
    a = t;
    a.feedPlunge = 0.0;
    EXPECT_FALSE(a.validate().empty());
    a = t;
    a.onCode = std::string("M3\0M4", 5);  // NUL
    EXPECT_FALSE(a.validate().empty());
    a = t;
    a.name = "Bad \xff\xfe";  // no es UTF-8
    EXPECT_FALSE(a.validate().empty());
    a = t;
    a.name = "Ñandú ñ";  // UTF-8 válido
    EXPECT_TRUE(a.validate().empty());
    for (const CustomTool& tpl : ToolLibrary::templates()) EXPECT_TRUE(tpl.validate().empty()) << tpl.name;
}

TEST(CustomToolAudit, NamesAreComparedWithoutCaseAlsoForAccentedLetters) {
    ToolLibrary lib;
    CustomTool a = ToolLibrary::templates()[0];
    std::string err;
    a.name = "Fresa É";
    ASSERT_FALSE(lib.add(a, err).empty());
    a.name = "fresa é";
    const std::string id = lib.add(a, err);
    ASSERT_FALSE(id.empty());
    EXPECT_EQ(lib.findById(id)->name, "fresa é (2)");
}

TEST(CustomToolAudit, ImportingThousandsOfRepeatedNamesIsFast) {
    JsonValue tools = JsonValue::array();
    CustomTool base = ToolLibrary::templates()[0];
    for (int i = 0; i < 6000; ++i) {
        CustomTool t = base;
        t.id = "id" + std::to_string(i);
        t.name = "Tool " + std::to_string(i % 20);
        tools.push(t.toJson());
    }
    JsonValue doc = JsonValue::object();
    doc.set("format", JsonValue::string("flatcam-cpp-tools"));
    doc.set("version", JsonValue::integer(1));
    doc.set("tools", tools);
    ToolLibrary lib;
    std::string err;
    const auto t0 = std::chrono::steady_clock::now();
    const auto rep = lib.importJson(doc, err);
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    ASSERT_TRUE(rep);
    EXPECT_EQ(rep->added, 6000);
    EXPECT_LT(secs, 2.0);
    // Todos los nombres quedaron distintos.
    std::set<std::string> names;
    for (const CustomTool& t : lib.tools()) names.insert(t.name);
    EXPECT_EQ(names.size(), 6000u);
}

TEST(CustomToolAudit, LibraryVersionMustBeAPositiveNumber) {
    ToolLibrary lib;
    std::string err;
    for (const char* bad : {R"({"format":"flatcam-cpp-tools","version":"x","tools":[]})",
                            R"({"format":"flatcam-cpp-tools","version":-3,"tools":[]})"})
        EXPECT_FALSE(lib.importText(bad, err)) << bad;
    EXPECT_TRUE(lib.importText(R"({"format":"flatcam-cpp-tools","version":1,"tools":[]})", err));
}

TEST(GenericCustomAudit, MultiDepthAndExtraCutAreIgnoredSoTheTorchPiercesOncePerPath) {
    CustomTool plasma = ToolLibrary::templates()[4];
    GeometryJobSettings s = customJob(plasma);
    s.toolSettings.multidepth = true;
    s.toolSettings.depthPerPass = 1.0;
    s.toolSettings.cutZ = -3.0;
    s.toolSettings.extracut = true;
    CncJob job;
    ASSERT_TRUE(job.generateFromGeometry({Shape::linearRing({{0, 0}, {10, 0}, {10, 10}, {0, 10}})}, s)) << job.lastError();
    const std::string g = job.exportGcode({});
    int ons = 0;
    for (std::size_t p = g.find("(Tool on)"); p != std::string::npos; p = g.find("(Tool on)", p + 1)) ++ons;
    EXPECT_EQ(ons, 1) << g;
    int pierces = 0;
    for (std::size_t p = g.find("G04 P"); p != std::string::npos; p = g.find("G04 P", p + 1)) ++pierces;
    EXPECT_EQ(pierces, 1);
}

TEST(GenericCustomAudit, SimulatorKeepsAMotionThatEndsWithTheToolOnComment) {
    GcodeSimulation sim;
    SimSettings st;
    st.dialect = "Generic_Custom";
    sim.load("G21\nG90\nG01 X1 F100 (Tool on)\n; (Tool on)\nG01 X2 F100\n", st);
    int feeds = 0;
    for (const SimSegment& s : sim.segments())
        if (s.kind == SimKind::Feed) ++feeds;
    EXPECT_EQ(feeds, 2);
}

TEST(MaterialAudit, HugeOrNonFiniteBoxesAndPointsDoNotAllocateOrOverflow) {
    MaterialMap map;
    map.init(0, 0, 1.0e12, 1.0, MaterialSettings{});
    EXPECT_LE(static_cast<long long>(map.nx()) * map.ny(), 4500000LL);
    EXPECT_GT(map.nx(), 0);
    MaterialMap m2;
    m2.init(std::nan(""), 0, 1, std::numeric_limits<double>::infinity(), MaterialSettings{});
    EXPECT_TRUE(m2.valid());
    SimToolShape sh;
    sh.diameter = 1.0;
    map.applyCut({std::nan(""), 0, 0}, {1, 1, 0}, sh, 0.05);
    map.applyCut({-1e300, 0, -1}, {1e300, 1, -1}, sh, 0.05);
    EXPECT_EQ(map.heightAt(std::nan(""), 0), 0.0);
    EXPECT_EQ(map.heightAt(1e300, 0), 0.0);
}

// ---- Auditoría (ronda 50, núcleo, segunda pasada)

TEST(CustomToolAudit, IdenticalNamesImportInLinearTimeAndStayDistinct) {
    JsonValue tools = JsonValue::array();
    const CustomTool base = ToolLibrary::templates()[0];
    for (int i = 0; i < 12000; ++i) {
        CustomTool t = base;
        t.id = "same" + std::to_string(i);
        t.name = "x";
        tools.push(t.toJson());
    }
    JsonValue doc = JsonValue::object();
    doc.set("format", JsonValue::string("flatcam-cpp-tools"));
    doc.set("version", JsonValue::integer(1));
    doc.set("tools", tools);
    ToolLibrary lib;
    std::string err;
    const auto t0 = std::chrono::steady_clock::now();
    ASSERT_TRUE(lib.importJson(doc, err));
    EXPECT_LT(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), 1.5);
    std::set<std::string> names;
    for (const CustomTool& t : lib.tools()) names.insert(t.name);
    EXPECT_EQ(names.size(), 12000u);
}

TEST(CustomToolAudit, MoreOddToolsAreRejected) {
    CustomTool t = ToolLibrary::templates()[4];
    CustomTool a = t;
    a.name = "tab\there";
    EXPECT_FALSE(a.validate().empty());
    a = t;
    a.onCode = "M3 (Tool off)";
    EXPECT_FALSE(a.validate().empty());
    a = t;
    a.pierceHeight = a.cutZ - 0.5;
    a.cutZ = 1.5;
    a.pierceHeight = 1.0;  // por debajo de la Z de corte
    EXPECT_FALSE(a.validate().empty());
}

TEST(MaterialAudit, LongDiagonalCutsOnlyTouchTheCellsNearTheLine) {
    MaterialMap map;
    MaterialSettings ms;
    ms.minCell = 0.1;
    map.init(0, 0, 100, 100, ms);
    SimToolShape sh;
    sh.diameter = 3.0;
    sh.kind = SimToolKind::Flat;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 2000; ++i) map.applyCut({0, 0, -1}, {100, 100, -1}, sh, 0.05);
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    EXPECT_LT(secs, 3.0);
    EXPECT_LT(map.heightAt(50, 50), 0.0);   // sobre la diagonal
    EXPECT_NEAR(map.heightAt(10, 90), 0.0, 1e-9);  // lejos
    EXPECT_NEAR(map.heightAt(90, 10), 0.0, 1e-9);
    EXPECT_LT(map.heightAt(50, 51), 0.0);   // dentro del radio
    EXPECT_NEAR(map.heightAt(50, 55), 0.0, 1e-9);  // fuera
}

// El simulador con el código real de los plotters hpgl y de Roland_MDX_20.
namespace {
std::string plotterGcode(const std::string& pp) {
    CustomTool t = ToolLibrary::templates()[0];
    GeometryJobSettings s = customJob(t);
    s.preprocessor = pp;
    s.toolchange = pp == "hpgl";
    s.toolSettings.customToolId.clear();
    s.toolSettings.toolOnCode.clear();
    s.toolSettings.toolOffCode.clear();
    s.toolSettings.cutZ = -0.1;
    s.toolSettings.travelZ = 2.0;
    s.toolSettings.feedrate = 120;
    s.toolSettings.feedrateRapid = 1500;
    CncJob job;
    EXPECT_TRUE(job.generateFromGeometry({Shape::lineString({{0, 0}, {10, 0}, {10, 10}})}, s)) << job.lastError();
    return job.exportGcode({});
}
}  // namespace

TEST(SimulatorPlotters, HpglAndRolandCodeIsSimulatedNotSkipped) {
    for (const char* pp : {"hpgl", "Roland_MDX_20"}) {
        const std::string g = plotterGcode(pp);
        GcodeSimulation sim;
        sim.load(g);
        ASSERT_FALSE(sim.empty()) << pp << "\n" << g;
        for (const auto& w : sim.warnings()) EXPECT_EQ(w.find("Not G-code"), std::string::npos) << pp << ": " << w;
        EXPECT_NEAR(sim.boundsMax().x, 10.0, 0.05) << pp;
        EXPECT_NEAR(sim.boundsMax().y, 10.0, 0.05) << pp;
        EXPECT_GT(sim.cuttingDistance(), 19.0) << pp;   // los dos tramos de 10 mm
        EXPECT_GT(sim.totalTime(), 0.0) << pp;
    }
}
