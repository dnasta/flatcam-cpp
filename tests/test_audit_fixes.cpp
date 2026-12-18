// Errores del original encontrados en la auditoría de la 1.0.0 (sección 14): cada test los prueba con el interruptor
// apagado (la aplicación) y, donde se puede comparar, que con el interruptor encendido siga como el original.
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <limits>

#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include <set>
#include "tools/Calibration.h"
#include <map>
#include "cam/Autolevel.h"
#include "cam/CncJob.h"
#include "parsers/ApertureMacro.h"
#include "cam/PathOptimizer.h"
#include "core/OriginalBugs.h"
#include "core/Shape.h"
#include "io/FileExport.h"
#include "io/SvgExport.h"
#include "io/ProjectFile.h"
#include "parsers/DxfImport.h"
#include "parsers/Hpgl2.h"
#include "parsers/PdfImport.h"
#include "parsers/SvgImport.h"
#include "parsers/Excellon.h"
#include "tools/Film.h"
#include "tools/CopperThieving.h"
#include "tools/SolderPaste.h"
#include "tools/CutOut.h"
#include "tools/QrCode.h"
#include "tools/Fiducials.h"
#include "tools/CornerMarkers.h"
#include "editors/GeoEditorModel.h"
#include "editors/GrbEditorModel.h"
#include "tools/PunchGerber.h"
#include "tools/EtchCompensation.h"
#include "tools/Paint.h"
#include "tools/Panelize.h"
#include "cam/EndpointStorage.h"
#include "editors/ExcEditorModel.h"
#include "core/GeometryError.h"
#include "tools/Subtract.h"
#include "parsers/Gerber.h"
#include "golden_drill.h"

using namespace flatcam;

namespace {

/// Las Z de las bajadas `G01 Z...` de un G-code.
std::vector<std::string> plungeDepths(const std::string& gcode) {
    std::vector<std::string> out;
    std::istringstream in(gcode);
    std::string line;
    static const std::regex re(R"(^G01 Z(-[0-9.]+)$)");
    std::smatch m;
    while (std::getline(in, line))
        if (std::regex_match(line, m, re)) out.push_back(m[1]);
    return out;
}

/// Taladra dos agujeros con profundidad múltiple.
std::string drill(double cutZ, double perPass) {
    ExcellonOptions opt;
    opt.zeros = "T";
    opt.excellonUnits = "METRIC";
    Excellon ex(opt);
    EXPECT_TRUE(ex.parseLines({"M48", "METRIC", "T1C1.0", "%", "T1", "X10.0Y10.0", "X20.0Y10.0", "M30"}));
    DrillJobSettings s;
    s.order = DrillOrder::FileOrder;
    DrillToolSettings t;
    t.cutZ = PyNumber(cutZ);
    t.feedrateZ = PyNumber(100.0);
    t.feedrateRapid = PyNumber(1000.0);
    t.travelZ = PyNumber(2.0);
    t.depthPerPass = PyNumber(perPass);
    t.offsetZ = PyNumber(0.0);
    t.multidepth = true;
    t.toolchangeZ = PyNumber(15.0);
    t.endZ = PyNumber(10.0);
    t.spindleSpeed = PyNumber(1000.0);
    s.tools[1] = t;
    CncJob job(s);
    EXPECT_TRUE(job.generateFromExcellon(ex)) << job.lastError();
    return job.gcode();
}

/// Un trazado abierto y uno cerrado con profundidad múltiple (-1 en pasadas de 0,4) y el postprocesador dado.
std::string geometry(const std::string& pp, double perPass = 0.4) {
    GeometryJobSettings js;
    js.preprocessor = pp;
    js.order = DrillOrder::FileOrder;
    auto& t = js.toolSettings;
    t.toolDia = 1;
    t.cutZ = -1.0;
    t.multidepth = true;
    t.depthPerPass = perPass;
    t.travelZ = 2;
    t.feedrate = 100;
    t.feedrateZ = 50;
    t.feedrateRapid = 1000;
    t.spindleSpeed = 1000;
    t.endZ = 10;
    t.toolchangeZ = 15;
    const ShapeList g{Shape::lineString({{0, 0}, {10, 0}, {10, 10}}),
                      Shape::lineString({{20, 0}, {30, 0}, {30, 10}, {20, 10}, {20, 0}})};
    CncJob job;
    EXPECT_TRUE(job.generateFromGeometry(g, js)) << job.lastError();
    return job.gcode();
}

}  // namespace

TEST(DrillMultiDepthFixed, LastPassIsTheCutDepthWhenItIsAMultipleOfTheStep) {
    // El original resta en coma flotante: -2,1 en pasadas de 0,7 llega a -2,0999... y hace otra pasada a -2,8.
    {
        OriginalBugsScope scope(true);
        const auto z = plungeDepths(drill(-2.1, 0.7));
        ASSERT_EQ(z.size(), 8u);
        EXPECT_EQ(z[3], "-2.8000");
    }
    OriginalBugsScope scope(false);
    for (const auto& [cut, step, expected] : std::vector<std::tuple<double, double, std::vector<std::string>>>{
             {-2.1, 0.7, {"-0.7000", "-1.4000", "-2.1000"}},
             {-1.8, 0.6, {"-0.6000", "-1.2000", "-1.8000"}},
             {-1.7, 0.6, {"-0.6000", "-1.2000", "-1.7000"}},
             {-3.6, 1.2, {"-1.2000", "-2.4000", "-3.6000"}}}) {
        const auto z = plungeDepths(drill(cut, step));
        ASSERT_EQ(z.size(), 2 * expected.size()) << cut << " / " << step;
        for (std::size_t i = 0; i < expected.size(); ++i) EXPECT_EQ(z[i], expected[i]) << cut << " / " << step;
    }
}

TEST(DrillMultiDepthFixed, ZeroStepIsASinglePassInsteadOfAnEndlessLoop) {
    // El original queda en un bucle infinito (z -= 0); en los dos modos es una sola pasada.
    for (bool original : {true, false}) {
        OriginalBugsScope scope(original);
        const auto z = plungeDepths(drill(-1.5, 0.0));
        ASSERT_EQ(z.size(), 2u);
        EXPECT_EQ(z[0], "-1.5000");
    }
}

TEST(GeometryMultiDepthFixed, FinalLiftIsWhereTheToolIs) {
    // line_xyz sube con X,Y: el original usaba las del trazado anterior (un rápido en diagonal con la fresa abajo).
    // Cuenta las subidas desde la profundidad final con X,Y distintas de las del último corte.
    auto diagonalLifts = [](const std::string& g) {
        static const std::regex xy(R"(X(-?[0-9.]+) Y(-?[0-9.]+))");
        std::istringstream in(g);
        std::string line, prev;
        int lifts = 0, diagonal = 0;
        std::smatch a, b;
        while (std::getline(in, line)) {
            if (line.rfind("G00", 0) == 0 && line.find("Z2.0000") != std::string::npos &&
                prev.find("Z-1.0000") != std::string::npos && std::regex_search(prev, a, xy) &&
                std::regex_search(line, b, xy)) {
                ++lifts;
                if (a[0] != b[0]) ++diagonal;
            }
            prev = line;
        }
        return std::pair{lifts, diagonal};
    };
    {
        OriginalBugsScope scope(true);
        const auto [lifts, diagonal] = diagonalLifts(geometry("line_xyz"));
        EXPECT_GT(lifts, 0);
        EXPECT_EQ(diagonal, 2);  // una por trazado
    }
    OriginalBugsScope scope(false);
    const auto [lifts, diagonal] = diagonalLifts(geometry("line_xyz"));
    EXPECT_GE(lifts, 2);
    EXPECT_EQ(diagonal, 0);
}

TEST(GeometryMultiDepthFixed, ZeroStepCutsAtTheCutDepth) {
    // Con 0 por pasada el original corta una sola vez en Z 0 (sobre la pieza).
    {
        OriginalBugsScope scope(true);
        EXPECT_NE(geometry("default", 0.0).find("G01 Z0.0000"), std::string::npos);
    }
    OriginalBugsScope scope(false);
    const std::string g = geometry("default", 0.0);
    EXPECT_EQ(g.find("G01 Z0.0000"), std::string::npos);
    EXPECT_NE(g.find("G01 Z-1.0000"), std::string::npos);
}

TEST(RolandFixed, InchCoordinatesAreConvertedToMachineUnits) {
    // La Roland trabaja en unidades de 0,025 mm: el original dividía las pulgadas por 25,4 en vez de multiplicarlas.
    GeometryJobSettings js;
    js.units = "IN";
    js.preprocessor = "Roland_MDX_20";
    js.order = DrillOrder::FileOrder;
    auto& t = js.toolSettings;
    t.toolDia = 0.04;
    t.cutZ = -0.02;
    t.travelZ = 0.1;
    t.feedrate = 10;  // pulgadas/min = 254 mm/min = 4,2 mm/s
    t.feedrateZ = 10;
    t.feedrateRapid = 100;
    t.spindleSpeed = 1000;
    t.endZ = 1;
    t.toolchangeZ = 1;
    const ShapeList g{Shape::lineString({{0, 0}, {1, 0}})};
    auto run = [&] {
        CncJob job;
        EXPECT_TRUE(job.generateFromGeometry(g, js)) << job.lastError();
        return job.gcode();
    };
    {
        OriginalBugsScope scope(true);
        EXPECT_NE(run().find("Z1.6,0.0,"), std::string::npos);  // 1" / 25,4 * 40
    }
    OriginalBugsScope scope(false);
    const std::string g2 = run();
    EXPECT_NE(g2.find("Z1016.0,0.0,-20.32"), std::string::npos) << g2;  // 1" = 25,4 mm = 1016 unidades
    EXPECT_NE(g2.find("V4.2;"), std::string::npos) << g2;
}

TEST(ZChecksFixed, TravelZeroFailsAndSignsAreCorrected) {
    // El original controla las Z antes de leerlas de la herramienta (no tiene efecto): rápidos a la Z 0 de la pieza.
    OriginalBugsScope scope(false);
    GeometryJobSettings js;
    js.order = DrillOrder::FileOrder;
    auto& t = js.toolSettings;
    t.toolDia = 1;
    t.cutZ = -1.0;
    t.travelZ = 0;
    t.feedrate = 100;
    t.feedrateZ = 50;
    t.feedrateRapid = 1000;
    t.endZ = 10;
    t.toolchangeZ = 15;
    const ShapeList g{Shape::lineString({{0, 0}, {10, 0}}), Shape::lineString({{20, 0}, {30, 0}})};
    {
        CncJob job;
        EXPECT_FALSE(job.generateFromGeometry(g, js));
        EXPECT_NE(job.lastError().find("Z Travel parameter is zero"), std::string::npos);
    }
    t.travelZ = -2;
    t.cutZ = 1;
    {
        CncJob job;
        ASSERT_TRUE(job.generateFromGeometry(g, js)) << job.lastError();
        EXPECT_NE(job.gcode().find("G01 Z-1.0000"), std::string::npos);
        EXPECT_NE(job.gcode().find("G00 Z2.0000"), std::string::npos);
        EXPECT_EQ(job.gcode().find("Z-2.0000"), std::string::npos);
    }
    // Con "machinist" se respeta lo pedido.
    js.machinist = true;
    CncJob job;
    ASSERT_TRUE(job.generateFromGeometry(g, js)) << job.lastError();
    EXPECT_NE(job.gcode().find("G00 Z-2.0000"), std::string::npos);
    // Taladrado: la Z de viaje 0 falla.
    ExcellonOptions opt;
    Excellon ex(opt);
    ASSERT_TRUE(ex.parseLines({"M48", "METRIC", "T1C1.0", "%", "T1", "X10.0Y10.0", "M30"}));
    DrillJobSettings ds;
    DrillToolSettings dt;
    dt.cutZ = PyNumber(-1.5);
    dt.travelZ = PyNumber(0.0);
    dt.feedrateZ = PyNumber(100.0);
    dt.feedrateRapid = PyNumber(1000.0);
    dt.toolchangeZ = PyNumber(15.0);
    dt.endZ = PyNumber(10.0);
    ds.tools[1] = dt;
    CncJob drillJob(ds);
    EXPECT_FALSE(drillJob.generateFromExcellon(ex));
    EXPECT_NE(drillJob.lastError().find("Z Travel parameter is zero"), std::string::npos);
}

TEST(GerberTrailingZerosFixed, NegativeNumbersCountOnlyTheirDigits) {
    // Formato 2.4 con ceros finales omitidos: "1" es 10 y "-1" tiene que ser -10 (el original contaba el signo).
    {
        OriginalBugsScope scope(true);
        EXPECT_DOUBLE_EQ(Gerber::parseGerberNumber("-1", 2, 4, 'T'), -1.0);
    }
    OriginalBugsScope scope(false);
    EXPECT_DOUBLE_EQ(Gerber::parseGerberNumber("1", 2, 4, 'T'), 10.0);
    EXPECT_DOUBLE_EQ(Gerber::parseGerberNumber("-1", 2, 4, 'T'), -10.0);
    EXPECT_DOUBLE_EQ(Gerber::parseGerberNumber("-15", 2, 4, 'T'), -15.0);
    EXPECT_NEAR(Gerber::parseGerberNumber("-123456", 2, 4, 'T'), -12.3456, 1e-12);
    EXPECT_NEAR(Gerber::parseGerberNumber("+123456", 2, 4, 'T'), 12.3456, 1e-12);
    EXPECT_NEAR(Gerber::parseGerberNumber("-123456", 2, 4, 'L'), -12.3456, 1e-12);
}

TEST(AutolevelFixed, LinuxCncNoteIsAComment) {
    // El original escribe el aviso de LinuxCNC sin paréntesis (texto que el controlador rechaza).
    ProbingGcodeParams p;
    p.controller = "LinuxCNC";
    const std::vector<Point2D> pts{{0, 0}, {10, 0}};
    {
        OriginalBugsScope scope(true);
        EXPECT_NE(autolevelProbingGcode(pts, p).find("\nThe file with"), std::string::npos);
    }
    OriginalBugsScope scope(false);
    const std::string g = autolevelProbingGcode(pts, p);
    std::istringstream in(g);
    std::string line;
    while (std::getline(in, line))
        if (line.find("probing points") != std::string::npos || line.find("LinuxCNC") != std::string::npos ||
            line.find("name of the file") != std::string::npos)
            EXPECT_TRUE(line.front() == '(' && line.back() == ')') << line;
}

TEST(GerberStepRepeatFixed, BlocksAreRepeatedWithTheirPolarity) {
    // %SR no está en el original: deja una sola copia.
    const std::vector<std::string> lines{"%FSLAX24Y24*%", "%MOMM*%", "%ADD10C,0.5*%", "%ADD11R,4X4*%", "D11*",
                                         "X0Y0D03*", "%SRX3Y2I10J5*%", "X0Y200000D03*", "%SR*%", "M02*"};
    auto box = [](const Gerber& g) {
        BoundingBox b{1e9, 1e9, -1e9, -1e9};
        for (const Shape& s : g.solidGeometry())
            if (auto sb = s.bounds()) b = b.merged(*sb);
        return b;
    };
    {
        OriginalBugsScope scope(true);
        Gerber g;
        ASSERT_TRUE(g.parseLines(lines));
        EXPECT_NEAR(box(g).xmax, 2.0, 1e-6);
    }
    OriginalBugsScope scope(false);
    Gerber g;
    ASSERT_TRUE(g.parseLines(lines));
    const BoundingBox b = box(g);
    EXPECT_NEAR(b.xmin, -2.0, 1e-6);
    EXPECT_NEAR(b.xmax, 22.0, 1e-6);  // 3 columnas cada 10
    EXPECT_NEAR(b.ymax, 27.0, 1e-6);  // 2 filas cada 5
    double area = 0;
    for (const Shape& s : g.solidGeometry()) area += s.area();
    EXPECT_NEAR(area, 7 * 16.0, 1e-4);  // el pad del origen y las 6 copias
    EXPECT_EQ(g.apertures().at("11").geometry.size(), 7u);
    EXPECT_EQ(g.followGeometry().size(), 7u);

    // Polaridad clara dentro del bloque: cada copia borra su parte (sin cerrar el bloque: se cierra al final).
    Gerber h;
    ASSERT_TRUE(h.parseLines({"%FSLAX24Y24*%", "%MOMM*%", "%ADD10C,1*%", "%ADD11R,30X4*%", "D11*", "X100000Y0D03*",
                              "%SRX3Y1I10J0*%", "%LPC*%", "D10*", "X0Y0D03*", "%LPD*%", "M02*"}));
    double ha = 0;
    for (const Shape& s : h.solidGeometry()) ha += s.area();
    EXPECT_NEAR(ha, 120.0 - 3 * 0.785, 0.01);  // el rectángulo menos tres círculos de diámetro 1
}

TEST(ExportUnits, ObjectsInInchesAreScaledLikeTheOriginal) {
    // Con la aplicación en pulgadas los objetos están en pulgadas: el original multiplica por 25,4 al exportar en mm
    // (el port suponía siempre mm). Vale en los dos modos (era un error del port).
    ExcellonOptions opt;
    Excellon ex(opt);
    ASSERT_TRUE(ex.parseLines({"M48", "METRIC", "T1C1.0", "%", "T1", "X1.0Y2.0", "M30"}));  // tomado como pulgadas
    ExcellonExportFormat f;
    f.units = "METRIC";
    f.appUnits = "IN";
    f.format = "dec";
    const std::string text = exportExcellon(ex, f, {});
    EXPECT_NE(text.find("X25.4000Y50.8000"), std::string::npos) << text;
    f.units = "INCH";
    EXPECT_NE(exportExcellon(ex, f, {}).find("X1.0000Y2.0000"), std::string::npos);
    Gerber g;
    ASSERT_TRUE(g.parseLines({"%FSLAX24Y24*%", "%MOIN*%", "%ADD10C,0.1*%", "D10*", "X10000Y20000D03*", "M02*"}));
    GerberExportFormat gf;
    gf.units = "MM";
    gf.appUnits = "IN";
    const std::string gt = exportGerber(g, gf, {});
    EXPECT_NE(gt.find("X254000Y508000D03"), std::string::npos) << gt;
}

TEST(ExportFixed, NegativeCoordinatesWithLeadingZeros) {
    // Excellon LZ (ceros a la izquierda) y Gerber con ceros finales omitidos ("T"): el signo no es un dígito.
    ExcellonOptions opt;
    Excellon ex(opt);
    ASSERT_TRUE(ex.parseLines({"M48", "METRIC", "T1C1.0", "%", "T1", "X-1.5Y2.25", "M30"}));
    ExcellonExportFormat f;
    f.units = "METRIC";
    f.format = "ndec";
    f.zeros = "LZ";
    f.whole = 3;
    f.fract = 3;
    {
        OriginalBugsScope scope(true);
        EXPECT_NE(exportExcellon(ex, f, {}).find("X0-1500"), std::string::npos);
    }
    OriginalBugsScope scope(false);
    const std::string text = exportExcellon(ex, f, {});
    EXPECT_NE(text.find("X-001500Y002250"), std::string::npos) << text;
    // Y se vuelve a leer igual.
    Excellon back(opt);
    ASSERT_TRUE(back.parseLines([&] {
        std::vector<std::string> v;
        std::istringstream in(text);
        for (std::string l; std::getline(in, l);) v.push_back(l);
        return v;
    }()));
    ASSERT_FALSE(back.drillTools().empty());
    const auto& d = back.drillTools().begin()->second.drills;
    ASSERT_EQ(d.size(), 1u);
    EXPECT_NEAR(d[0].x, -1.5, 1e-9);
    EXPECT_NEAR(d[0].y, 2.25, 1e-9);
}

TEST(FilmFixed, MirrorAndSkewUseTheBoxAsReference) {
    // Un cuadrado chico en una esquina de la caja: reflejado en X tiene que ir a la otra esquina de la caja, no
    // quedarse en su lugar (el original lo refleja alrededor de su propio centro).
    const ShapeList obj{Shape::box(1, 1, 2, 2)};
    const ShapeList box{Shape::box(0, 0, 10, 10)};
    FilmOptions o;
    o.negative = false;
    o.mirror = "y";
    auto svgOf = [&] { return filmSvg(obj, box, BoundingBox{0, 0, 10, 10}, "mm", o).svg; };
    {
        OriginalBugsScope scope(true);
        EXPECT_EQ(svgOf().find("9.0,"), std::string::npos);
    }
    OriginalBugsScope scope(false);
    const std::string s = svgOf();
    EXPECT_NE(s.find("9.0,"), std::string::npos) << s;
    EXPECT_NE(s.find("8.0,"), std::string::npos) << s;
}

TEST(CncSvgFixed, EveryToolKeepsItsStrokeWidth) {
    CncSvgTool a, b;
    a.cuts = {Shape::lineString({{0, 0}, {10, 0}})};
    a.stroke = 0.25;
    b.cuts = {Shape::lineString({{0, 5}, {10, 5}})};
    b.travels = {Shape::lineString({{10, 0}, {0, 5}})};
    b.stroke = 0.6;
    const std::string s = exportCncSvg({a, b}, BoundingBox{0, 0, 10, 5}, "mm");
    // Shapely escribe stroke-width = 2 * factor.
    EXPECT_NE(s.find("stroke-width=\"0.5\""), std::string::npos) << s;
    EXPECT_NE(s.find("stroke-width=\"1.2\""), std::string::npos) << s;
    // Los viajes van debajo de todos los cortes.
    EXPECT_LT(s.find("#F0E24D"), s.find("#5E6CFF"));
}

TEST(PathOptimizerRobust, NanCoordinatesDoNotCrash) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const std::vector<Point2D> pts{{1, 1}, {nan, 2}, {3, nan}, {0, 0}};
    const auto o = PathOptimizer::order(pts, {0, 0});
    ASSERT_EQ(o.size(), pts.size());
    std::vector<std::size_t> sorted = o;
    std::sort(sorted.begin(), sorted.end());
    for (std::size_t i = 0; i < sorted.size(); ++i) EXPECT_EQ(sorted[i], i);
    EXPECT_EQ(PathOptimizer::order(pts, {nan, nan}).size(), pts.size());
}

TEST(GeosRegression, BufferOfACollectionWithAMultiPolygonKeepsEveryPart) {
    // GEOS 3.15.0: el buffer de una colección con una figura múltiple dentro se quedaba con la primera parte (un Gerber
    // con una macro de dos círculos o un térmico perdía cobre).
    const Shape a = Shape::point({0, 0}).buffer(0.5), b = Shape::point({3, 0}).buffer(0.5);
    const Shape gc = Shape::collection({Shape::collection({a, b})});
    EXPECT_NEAR(gc.buffer(1e-8).area(), a.area() + b.area(), 1e-6);
    Gerber g;
    ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%AMTWO*1,1,1.0,0,0*1,1,1.0,3,0*%", "%ADD10TWO*%", "D10*",
                              "X0Y0D03*", "M02*"}));
    double area = 0;
    for (const Shape& s : g.solidGeometry()) area += s.area();
    EXPECT_NEAR(area, a.area() + b.area(), 1e-3);
}

TEST(LineEndings, CarriageReturnOnlyFilesAreRead) {
    // Python (open en modo texto) lee los archivos con "\r" solo; std::getline no los cortaba.
    const std::string dir = ::testing::TempDir();
    {
        std::ofstream f(dir + "/cr.gbr", std::ios::binary);
        f << "%FSLAX24Y24*%\r%MOMM*%\r%ADD10C,2.0*%\rD10*\rX10000Y20000D03*\rM02*\r";
    }
    Gerber g;
    ASSERT_TRUE(g.parseFile(dir + "/cr.gbr")) << g.lastError();
    double area = 0;
    for (const Shape& s : g.solidGeometry()) area += s.area();
    EXPECT_NEAR(area, 3.14159, 0.01);
    {
        std::ofstream f(dir + "/cr.drl", std::ios::binary);
        f << "M48\rMETRIC\rT1C0.8\r%\rT1\rX10.0Y10.0\rM30\r";
    }
    ExcellonOptions opt;
    Excellon e(opt);
    ASSERT_TRUE(e.parseFile(dir + "/cr.drl")) << e.lastError();
    ASSERT_EQ(e.drillTools().count(1), 1u);
    EXPECT_NEAR(e.drillTools().at(1).tooldia, 0.8, 1e-9);
    EXPECT_EQ(e.drillTools().at(1).drills.size(), 1u);
}

TEST(DeepInputs, NestingIsAnErrorInsteadOfAStackOverflow) {
    // El original da RecursionError (una excepción); el port se caía entero al desbordar la pila.
    JsonValue root;
    std::string error;
    EXPECT_FALSE(ProjectFile::parse(std::string(200000, '[') + std::string(200000, ']'), root, error));
    EXPECT_FALSE(error.empty());
    EXPECT_TRUE(ProjectFile::parse("[[[[1]]]]", root, error)) << error;

    std::string deep = "<svg width=\"10\" height=\"10\">";
    for (int i = 0; i < 100000; ++i) deep += "<g>";
    for (int i = 0; i < 100000; ++i) deep += "</g>";
    EXPECT_FALSE(importSvgAsGeometry(deep + "</svg>").ok);
    const SvgImportResult self = importSvgAsGeometry(
        "<svg xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"10\" height=\"10\"><g id=\"a\"><rect width=\"1\" "
        "height=\"1\"/><use xlink:href=\"#a\"/></g></svg>");
    EXPECT_FALSE(self.ok);

    const std::string block = "0\nSECTION\n2\nBLOCKS\n0\nBLOCK\n8\n0\n2\nB\n70\n0\n10\n0\n20\n0\n30\n0\n0\nINSERT\n8\n0\n2\n"
                              "B\n10\n0\n20\n0\n30\n0\n0\nENDBLK\n0\nENDSEC\n";
    const DxfImportResult d = importDxfAsGeometry(block + "0\nSECTION\n2\nENTITIES\n0\nINSERT\n8\n0\n2\nB\n10\n0\n20\n0\n30"
                                                          "\n0\n0\nENDSEC\n0\nEOF\n");
    EXPECT_FALSE(d.ok);

    Gerber g;
    std::string expr(100000, '(');
    expr += "1" + std::string(100000, ')');
    EXPECT_NO_FATAL_FAILURE((void)g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%AMDEEP*1,1," + expr + ",0,0*%",
                                                "%ADD10DEEP*%", "D10*", "X0Y0D03*", "M02*"}));
    Gerber m;
    EXPECT_NO_FATAL_FAILURE((void)m.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%AMNEG*1,1," + std::string(100000, '-') +
                                                "1,0,0*%", "%ADD10NEG*%", "D10*", "X0Y0D03*", "M02*"}));
}

TEST(DeepInputs, VeryLongLinesDoNotOverflowTheStack) {
    // std::regex de libstdc++ (Linux) es recursivo por carácter: una línea de 200.000 caracteres desbordaba la pila
    // (lo encontró el CI). Los comentarios largos se leen; otra línea así es un error de lectura.
    const std::string longText(200000, 'a');
    Gerber g;
    EXPECT_TRUE(g.parseLines({"G04 " + longText + "*", "%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "D10*",
                              "X0Y0D03*", "M02*"}))
        << g.lastError();
    EXPECT_NEAR(Shape::unaryUnion(g.solidGeometry()).area(), 0.785, 0.01);
    // Justo debajo del límite sí pasan por std::regex (el CI de Linux comprueba que el límite alcanza).
    const std::string nearLimit(4090, 'b');
    Gerber nearG;
    EXPECT_TRUE(nearG.parseLines({"G04 " + nearLimit + "*", "%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "D10*",
                                  "X0Y0D03*", "M02*"}));
    Excellon nearE;
    EXPECT_TRUE(nearE.parseLines({"M48", ";" + nearLimit, "METRIC", "T1C1.0", "%", "T1", "X1.0Y1.0", "M30"}));
    std::string nearPdf = "1 0 0 RG\n";
    nearPdf += std::string(4090, ' ') + "\n0 0 m\n10 0 l\nS\n";
    EXPECT_NO_FATAL_FAILURE((void)parsePdf(nearPdf, "MM"));

    // Un contorno (primitiva 4) de 300 vértices es una sola orden de más de 4096 caracteres: se lee igual, en una línea
    // o repartido en varias como KiCad (el original da 6,282725 con estos dos destellos).
    std::string outline = "4,1,300";
    for (int i = 0; i <= 300; ++i) {
        const double a = 2 * M_PI * (i % 300) / 300;
        outline += "," + std::to_string(std::cos(a)) + "," + std::to_string(std::sin(a));
    }
    outline += ",0";
    ASSERT_GT(outline.size(), 4096u);
    const std::vector<std::string> tail{"%ADD10POLY1*%", "D10*", "X0Y0D03*", "X5000000Y0D03*", "M02*"};
    std::vector<std::string> oneLine{"%FSLAX46Y46*%", "%MOMM*%", "%AMPOLY1*" + outline + "*%"};
    std::vector<std::string> multiLine{"%FSLAX46Y46*%", "%MOMM*%", "%AMPOLY1*", outline + "*", "%"};
    for (auto* lines : {&oneLine, &multiLine}) {
        lines->insert(lines->end(), tail.begin(), tail.end());
        Gerber pg;
        ASSERT_TRUE(pg.parseLines(*lines)) << pg.lastError();
        EXPECT_NEAR(Shape::unaryUnion(pg.solidGeometry()).area(), 6.282725, 1e-4);
    }

    Gerber bad;
    EXPECT_FALSE(bad.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C," + longText + "*%", "M02*"}));
    EXPECT_NE(bad.lastError().find("line too long"), std::string::npos);
    EXPECT_LT(bad.lastError().size(), 400u);

    Excellon e;
    EXPECT_TRUE(e.parseLines({"M48", ";" + longText, "METRIC", "T1C1.0", "%", "T1", "X1.0Y1.0", "M30"}));
    ASSERT_EQ(e.drillTools().size(), 1u);
    EXPECT_EQ(e.drillTools().at(1).drills.size(), 1u);
    Excellon eb;
    EXPECT_FALSE(eb.parseLines({"M48", "METRIC", "T1C" + std::string(200000, '1'), "%", "M30"}));

    // HPGL2: un PA con 20.000 pares en una sola orden (lo escriben así otros programas).
    std::string pa = "IN;SP1;PU0,0;PD";
    for (int i = 1; i <= 20000; ++i) pa += std::to_string(i % 2 ? 4000 : 0) + "," + std::to_string(i) + (i < 20000 ? "," : "");
    pa += ";PU;";
    const Hpgl2Result h = parseHpgl2(pa);
    EXPECT_TRUE(h.ok) << h.error;
    EXPECT_FALSE(h.solidGeometry.empty());

    // PDF: una línea enorme no se lee (ninguna orden ocupa tanto), las demás sí.
    const std::string pdf = "1 0 0 RG\n" + longText + "\n0 0 m\n10 0 l\nS\n";
    for (bool original : {true, false}) {
        OriginalBugsScope scope(original);
        EXPECT_NO_FATAL_FAILURE((void)parsePdf(pdf, "MM"));
    }
}

namespace {
double reexportedArea(const Gerber& g, std::string* text = nullptr) {
    GerberExportFormat f;
    f.units = "MM";
    f.appUnits = "MM";
    f.whole = 3;
    f.fract = 6;
    const std::string out = exportGerber(g, f, {});
    if (text) *text = out;
    std::vector<std::string> lines;
    std::istringstream in(out);
    for (std::string l; std::getline(in, l);) lines.push_back(l);
    Gerber back;
    if (!back.parseLines(lines)) return -1;
    return Shape::unaryUnion(back.solidGeometry()).area();
}
}  // namespace

TEST(ExportFixed, RegionHolesMacrosAndPolygonApertures) {
    OriginalBugsScope fixed(false);
    // Una isla dibujada antes que la región que la rodea: el agujero de la región (en polaridad clara) la borraba.
    Gerber islands;
    ASSERT_TRUE(islands.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "G36*", "X0Y0D02*", "X10000000Y0D01*", "X10000000Y10000000D01*", "X0Y10000000D01*",
                                    "X0Y0D01*", "G37*", "%LPC*%", "G36*", "X2000000Y2000000D02*", "X8000000Y2000000D01*",
                                    "X8000000Y8000000D01*", "X2000000Y8000000D01*", "X2000000Y2000000D01*", "G37*",
                                    "%LPD*%", "G36*", "X4000000Y4000000D02*", "X6000000Y4000000D01*",
                                    "X6000000Y6000000D01*", "X4000000Y6000000D01*", "X4000000Y4000000D01*", "G37*",
                                    "M02*"}));
    const double area = Shape::unaryUnion(islands.solidGeometry()).area();
    EXPECT_NEAR(area, 100 - 36 + 4, 1e-4);
    EXPECT_NEAR(reexportedArea(islands), area, 1e-4);
    // Macros y aperturas P: antes no se declaraban y el archivo exportado no se podía volver a abrir.
    Gerber pads;
    ASSERT_TRUE(pads.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%AMTWO*1,1,1.0,0,0*1,1,1.0,3,0*%", "%ADD10TWO*%",
                                 "%ADD11P,2.0X6X15*%", "D10*", "X0Y0D03*", "D11*", "X10000000Y0D03*", "M02*"}));
    const double padArea = Shape::unaryUnion(pads.solidGeometry()).area();
    std::string text;
    EXPECT_NEAR(reexportedArea(pads, &text), padArea, 1e-3) << text;
    EXPECT_NE(text.find("%ADD11P,2.0X6X15"), std::string::npos) << text;
}

TEST(ExportFixed, UserBottomCopperKeepsItsArea) {
    OriginalBugsScope fixed(false);
    Gerber g;
    ASSERT_TRUE(g.parseFile(std::string(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz de noche Pascual-B_Cu.gbr"));
    const double area = Shape::unaryUnion(g.solidGeometry()).area();
    EXPECT_NEAR(reexportedArea(g), area, area * 1e-4);
}

TEST(ExportFixed, DispenserBottomCopperKeepsItsArea) {
    OriginalBugsScope fixed(false);
    Gerber g;
    ASSERT_TRUE(g.parseFile(std::string(FLATCAM_TEST_DATA_DIR) + "/PCB principal-B_Cu.gbl"));
    const double area = Shape::unaryUnion(g.solidGeometry()).area();
    EXPECT_NEAR(reexportedArea(g), area, area * 1e-4);
}

TEST(AuditIoFixed, ExcellonRoutingThermalRotationUseOffsetAndDiameters) {
    OriginalBugsScope fixed(false);
    // Después de una ranura ruteada (G00/M15/G01/M16) los agujeros se perdían.
    ExcellonOptions opt;
    Excellon e(opt);
    ASSERT_TRUE(e.parseLines({"M48", "METRIC", "T1C0.762", "%", "T1", "G00X1.0Y1.0", "M15", "G01X5.0Y1.0", "M16", "G05",
                              "X10.0Y10.0", "X20.0Y20.0", "M30"}));
    ASSERT_EQ(e.drillTools().count(1), 1u);
    EXPECT_EQ(e.drillTools().at(1).slots.size(), 1u);
    EXPECT_EQ(e.drillTools().at(1).drills.size(), 2u);
    {
        OriginalBugsScope original(true);
        Excellon o(opt);
        ASSERT_TRUE(o.parseLines({"M48", "METRIC", "T1C0.762", "%", "T1", "G00X1.0Y1.0", "M15", "G01X5.0Y1.0", "M16",
                                  "G05", "X10.0Y10.0", "M30"}));
        EXPECT_TRUE(o.drillTools().at(1).drills.empty());
    }
    // Diámetros METRIC con 4 decimales (antes 0,76).
    ExcellonExportFormat f;
    f.units = "METRIC";
    f.format = "dec";
    EXPECT_NE(exportExcellon(e, f, {}).find("C0.7620"), std::string::npos);

    // Térmico girado 45 grados: los cortes van en diagonal, así que el punto (1, 0) del anillo queda con cobre.
    auto thermal = [](const std::string& rot) {
        Gerber g;
        EXPECT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%AMTH*7,0,0,2.5,1.5,0.3," + rot + "*%", "%ADD10TH*%", "D10*",
                                  "X0Y0D03*", "M02*"}));
        return Shape::unaryUnion(g.solidGeometry());
    };
    EXPECT_FALSE(thermal("0").contains(Shape::point({1.0, 0.0})));
    EXPECT_TRUE(thermal("45").contains(Shape::point({1.0, 0.0})));
    EXPECT_FALSE(thermal("45").contains(Shape::point({0.7071, 0.7071})));

    // <use x="10">: el contenido corrido 10 unidades.
    const SvgImportResult r = importSvgAsGeometry(
        "<svg xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"100\" height=\"100\"><defs><rect id=\"r\" width=\"2\" "
        "height=\"2\"/></defs><use xlink:href=\"#r\" x=\"10\" y=\"0\"/></svg>");
    ASSERT_TRUE(r.ok) << r.error;
    ASSERT_FALSE(r.geometry.empty());
    const auto b = Shape::unaryUnion(r.geometry).bounds();
    ASSERT_TRUE(b);
    EXPECT_NEAR(b->xmax - b->xmin, 2.0, 1e-6);
    EXPECT_NEAR(b->xmin, 10.0, 1e-6);
}

// ======================================================================== ronda 4

namespace {

/// Los G00 que desplazan X,Y con la herramienta por debajo de Z 0 (siguiendo la posición de cada línea).
int rapidsBelowZero(const std::string& gcode) {
    std::istringstream in(gcode);
    std::string line;
    double x = 0, y = 0, z = 1.0;
    int bad = 0;
    static const std::regex zRe(R"(Z\s*(-?[0-9.]+))"), xRe(R"(X\s*(-?[0-9.]+))"), yRe(R"(Y\s*(-?[0-9.]+))");
    while (std::getline(in, line)) {
        const bool rapid = line.rfind("G00", 0) == 0 || line.rfind("G0 ", 0) == 0;
        std::smatch m;
        double nx = x, ny = y, nz = z;
        if (std::regex_search(line, m, xRe)) nx = std::stod(m[1]);
        if (std::regex_search(line, m, yRe)) ny = std::stod(m[1]);
        if (std::regex_search(line, m, zRe)) nz = std::stod(m[1]);
        const bool moves = std::abs(nx - x) > 1e-9 || std::abs(ny - y) > 1e-9;
        if (rapid && moves && std::min(z, nz) < 0) ++bad;
        x = nx, y = ny, z = nz;
    }
    return bad;
}

GeometryJobSettings multiDepthJob(const std::string& pp, const std::string& strategy) {
    GeometryJobSettings js;
    js.preprocessor = pp;
    GeometryToolSettings& t = js.toolSettings;
    t.toolDia = 1;
    t.cutZ = -2;
    t.multidepth = true;
    t.depthPerPass = 0.7;
    t.travelZ = 2;
    t.feedrate = 100;
    t.feedrateZ = 50;
    t.feedrateRapid = 1000;
    t.toolchangeZ = 15;
    t.endZ = 15;
    js.order = DrillOrder::FileOrder;
    ExclusionArea a;
    a.shape = Shape::box(14, -1, 16, 1);
    a.strategy = strategy;
    a.overZ = 5;
    js.exclusionAreas.push_back(a);
    return js;
}

}  // namespace

TEST(AuditFixed, MultiDepthPassesWithExclusionAreasDoNotRapidAtDepth) {
    // Entre las pasadas de la profundidad múltiple el viaje se calculaba desde el final del trazado anterior y, con un
    // área de exclusión en el medio, la rodeaba con G00 sin haber subido la fresa.
    const ShapeList g{Shape::lineString({{10, 30}, {0, 0}}), Shape::lineString({{10, 0}, {20, 0}}),
                      Shape::linearRing({{30, 0}, {40, 0}, {40, 10}, {30, 10}, {30, 0}})};
    for (const std::string pp : {"default", "grbl_11", "Marlin", "line_xyz", "Toolchange_Manual", "Roland_MDX_20"}) {
        for (const std::string strategy : {"around", "over"}) {
            for (bool extracut : {false, true}) {
                GeometryJobSettings js = multiDepthJob(pp, strategy);
                js.toolSettings.extracut = extracut;
                {
                    OriginalBugsScope fixed(false);
                    CncJob job;
                    ASSERT_TRUE(job.generateFromGeometry(g, js)) << job.lastError();
                    EXPECT_EQ(rapidsBelowZero(job.gcode()), 0) << pp << " " << strategy << "\n" << job.gcode();
                }
                if (pp == "default" && strategy == "around" && !extracut) {
                    CncJob job;  // el original sí lo hace
                    ASSERT_TRUE(job.generateFromGeometry(g, js));
                    EXPECT_GT(rapidsBelowZero(job.gcode()), 0);
                }
            }
        }
    }
    // Sin áreas el texto no cambia con la corrección.
    GeometryJobSettings js = multiDepthJob("default", "around");
    js.exclusionAreas.clear();
    CncJob orig, fix;
    ASSERT_TRUE(orig.generateFromGeometry(g, js));
    {
        OriginalBugsScope fixed(false);
        ASSERT_TRUE(fix.generateFromGeometry(g, js));
    }
    EXPECT_EQ(rapidsBelowZero(fix.gcode()), 0);
}

// Ronda 40: el rápido al comienzo del corte extra es plano en el original (sin `travel_coordinates`): en modo original no
// debe aparecer la subida a la Z del área de exclusión que antes se agregaba (partiendo de un punto obsoleto).
TEST(AuditFixed, Round40ExtraCutRapidIsFlatInOriginalMode) {
    const ShapeList g{Shape::lineString({{-3.875, -2.174}, {-8.018, 3.239}}),
                      Shape::fromWkt("LINEARRING (-0.7 -10.3543, -7.2095 -2.65, -12.91 -10.35, -7.2 -13.7647, -0.7 -10.3543)")};
    GeometryJobSettings js;
    js.preprocessor = "default";
    GeometryToolSettings& t = js.toolSettings;
    t.toolDia = 1;
    t.cutZ = -1.5;
    t.travelZ = 2;
    t.startZ = 0.7;
    t.feedrate = 100;
    t.feedrateZ = 50;
    t.feedrateRapid = 1000;
    t.toolchangeZ = 15;
    t.endZ = 15;
    t.extracut = true;
    t.extracutLength = 2.73;
    js.order = DrillOrder::FileOrder;
    ExclusionArea a;
    a.shape = Shape::fromWkt("POLYGON ((-6.6 -1.3697, -12.53 6.3056, -17.8079 -1.4, -12.5316 -5.1, -6.6 -1.3697))");
    a.strategy = "over";
    a.overZ = 4.3;
    js.exclusionAreas.push_back(a);
    CncJob withArea, without;
    ASSERT_TRUE(withArea.generateFromGeometry(g, js)) << withArea.lastError();
    GeometryJobSettings plain = js;
    plain.exclusionAreas.clear();
    ASSERT_TRUE(without.generateFromGeometry(g, plain));
    auto count = [](const std::string& s, const std::string& k) {
        std::size_t n = 0;
        for (auto pos = s.find(k); pos != std::string::npos; pos = s.find(k, pos + 1)) ++n;
        return n;
    };
    // El área solo cruza el rápido al corte extra: en el original no hay ninguna subida a su Z.
    EXPECT_EQ(count(without.gcode(), "Z4.3000"), 0u);
    EXPECT_EQ(count(withArea.gcode(), "G00 Z4.3000"), count(without.gcode(), "G00 Z4.3000"));
}

TEST(AuditFixed, TinyDepthPerPassIsAnErrorInsteadOfHanging) {
    // Una profundidad por pasada ínfima (Tcl -dpp, un proyecto) colgaba el programa o escribía gigas de G-code; con
    // menos de un nanómetro el taladrado no terminaba nunca. Más de 10000 pasadas es un error (en los dos modos).
    for (bool original : {true, false}) {
        OriginalBugsScope scope(original);
        for (double dpp : {1e-17, 1e-10, 1e-7, std::nan("")}) {
            ExcellonOptions opt;
            opt.zeros = "T";
            opt.excellonUnits = "METRIC";
            Excellon ex(opt);
            ASSERT_TRUE(ex.parseLines({"M48", "METRIC", "T1C1.0", "%", "T1", "X10.0Y10.0", "M30"}));
            DrillJobSettings s;
            s.order = DrillOrder::FileOrder;
            DrillToolSettings t;
            t.cutZ = PyNumber(-2.0);
            t.feedrateZ = PyNumber(100.0);
            t.feedrateRapid = PyNumber(1000.0);
            t.travelZ = PyNumber(2.0);
            t.depthPerPass = PyNumber(dpp);
            t.offsetZ = PyNumber(0.0);
            t.multidepth = true;
            t.toolchangeZ = PyNumber(15.0);
            t.endZ = PyNumber(10.0);
            s.tools[1] = t;
            CncJob drillJob(s);
            EXPECT_FALSE(drillJob.generateFromExcellon(ex)) << dpp;
            EXPECT_NE(drillJob.lastError().find("more than 10000 passes"), std::string::npos);

            GeometryJobSettings js = multiDepthJob("default", "around");
            js.exclusionAreas.clear();
            js.toolSettings.depthPerPass = dpp;
            CncJob geoJob;
            EXPECT_FALSE(geoJob.generateFromGeometry({Shape::lineString({{0, 0}, {10, 0}})}, js)) << dpp;
        }
    }
    // 10000 pasadas justas todavía valen; menos de un nanómetro sin multidepth no importa.
    GeometryJobSettings js = multiDepthJob("default", "around");
    js.exclusionAreas.clear();
    js.toolSettings.cutZ = -1;
    js.toolSettings.depthPerPass = 0.001;
    CncJob ok;
    EXPECT_TRUE(ok.generateFromGeometry({Shape::lineString({{0, 0}, {1, 0}})}, js)) << ok.lastError();
    EXPECT_EQ(plungeDepths(ok.gcode()).size(), 1000u);
}

TEST(ExportFixed, ClearFlashesAndStrokesKeepTheirSizeAndOrder) {
    // Lo borrado (LPC) de un archivo se exportaba como un trazo oscuro más el contorno borrado con la apertura (un
    // agujero de radio r quedaba de radio 2r), y lo borrado de una apertura declarada antes se perdía.
    OriginalBugsScope fixed(false);
    auto check = [](const std::vector<std::string>& body) {
        std::vector<std::string> lines{"%FSLAX46Y46*%", "%MOMM*%"};
        lines.insert(lines.end(), body.begin(), body.end());
        lines.push_back("M02*");
        Gerber g;
        ASSERT_TRUE(g.parseLines(lines));
        const double area = Shape::unaryUnion(g.solidGeometry()).area();
        std::string text;
        EXPECT_NEAR(reexportedArea(g, &text), area, 1e-4) << text;
    };
    // un destello borrado dentro de un pad
    check({"%ADD11R,1.0X0.5*%", "%ADD10C,0.15*%", "D11*", "X0Y0D03*", "%LPC*%", "D10*", "X0Y0D03*"});
    // un trazo borrado
    check({"%ADD11R,4.0X4.0*%", "%ADD10C,0.5*%", "D11*", "X0Y0D03*", "%LPC*%", "D10*", "X-1000000Y0D02*",
           "X1000000Y0D01*"});
    // la apertura que borra declarada antes que la del cobre
    check({"%ADD10C,0.5*%", "%ADD11R,4.0X4.0*%", "D11*", "X0Y0D03*", "%LPC*%", "D10*", "X0Y0D03*"});
    // cobre, borrado y un pad oscuro encima del borrado (el pad no tiene que desaparecer)
    check({"%ADD10C,2.0*%", "%ADD11R,6.0X6.0*%", "%ADD12C,0.5*%", "D11*", "X0Y0D03*", "%LPC*%", "D10*", "X0Y0D03*",
           "%LPD*%", "D12*", "X0Y0D03*", "X2500000Y0D03*"});
    // con paso y repetición
    check({"%ADD10C,0.5*%", "%ADD11R,2.0X2.0*%", "%SRX3Y1I5.0J0*%", "D11*", "X0Y0D03*", "%LPC*%", "D10*", "X0Y0D03*",
           "%LPD*%", "%SR*%"});
    // El original: el agujero sale del doble de radio.
    Gerber g;
    ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD11R,1.0X0.5*%", "%ADD10C,0.15*%", "D11*", "X0Y0D03*",
                              "%LPC*%", "D10*", "X0Y0D03*", "M02*"}));
    const double area = Shape::unaryUnion(g.solidGeometry()).area();
    OriginalBugsScope original(true);
    EXPECT_GT(std::abs(reexportedArea(g) - area), 0.01);
}

TEST(ExportFixed, PanelizedGerberKeepsTheClearOrder) {
    // Ronda 5: Panelizar no copiaba ApertureGeometry::seq y el panel exportado escribía lo borrado (LPC) de la
    // apertura declarada antes que el cobre: al volver a leerlo, los agujeros desaparecían.
    OriginalBugsScope fixed(false);
    Gerber g;
    ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,0.5*%", "%ADD11R,4.0X4.0*%", "D11*", "X0Y0D03*",
                              "%LPC*%", "D10*", "X0Y0D03*", "M02*"}));
    for (int columns : {1, 2}) {
        PanelLayout l;
        l.columns = columns;
        l.rows = 1;
        l.stepX = 6.0;
        ShapeList solid;
        std::map<std::string, Aperture> aps;
        panelizeGerber(g, l, solid, aps);
        Gerber p;
        p.restore(solid, {}, aps, 3, 6, std::string());
        const double area = Shape::unaryUnion(solid).area();
        EXPECT_NEAR(area, columns * (16.0 - 0.25 * 0.25 * M_PI), 0.01);
        std::string text;
        EXPECT_NEAR(reexportedArea(p, &text), area, 1e-3) << text;
    }
}

TEST(ExportFixed, CoordinatesWiderThanTheDeclaredIntegerDigits) {
    // Con 2 dígitos enteros, -120,123 se escribía X-120123 y se volvía a leer como -12,0123.
    OriginalBugsScope fixed(false);
    auto lines = [](const std::string& text) {
        std::vector<std::string> v;
        std::istringstream in(text);
        for (std::string l; std::getline(in, l);) v.push_back(l);
        return v;
    };
    ExcellonOptions opt;
    Excellon ex(opt);
    ASSERT_TRUE(ex.parseLines({"M48", "METRIC", "T1C1.0", "%", "T1", "X-120.123Y250.0", "X1.5Y2.25", "M30"}));
    ExcellonExportFormat f;
    f.units = "METRIC";
    f.format = "ndec";
    f.zeros = "LZ";
    f.whole = 2;
    f.fract = 3;
    const std::string text = exportExcellon(ex, f, {});
    EXPECT_NE(text.find(";FILE_FORMAT=3:3"), std::string::npos) << text;
    Excellon back(opt);
    ASSERT_TRUE(back.parseLines(lines(text)));
    const auto& d = back.drillTools().begin()->second.drills;
    ASSERT_EQ(d.size(), 2u);
    EXPECT_NEAR(d[0].x, -120.123, 1e-9);
    EXPECT_NEAR(d[0].y, 250.0, 1e-9);
    EXPECT_NEAR(d[1].x, 1.5, 1e-9);

    Gerber g;
    ASSERT_TRUE(g.parseLines({"%FSLAX36Y36*%", "%MOMM*%", "%ADD10C,0.5*%", "D10*", "X150000000Y-120000000D03*", "M02*"}));
    GerberExportFormat gf;
    gf.units = "MM";
    gf.zeros = "T";
    gf.whole = 2;
    gf.fract = 4;
    const std::string gt = exportGerber(g, gf, {});
    Gerber gback;
    ASSERT_TRUE(gback.parseLines(lines(gt))) << gt;
    const BoundingBox b = gback.bounds();
    EXPECT_NEAR(b.xmax, 150.25, 1e-6) << gt;
    EXPECT_NEAR(b.ymin, -120.25, 1e-6);
}

TEST(DeepInputs, HugeCountsAndOneLineGerbersDoNotHang) {
    auto writeFile = [](const std::string& name, const std::string& text) {
        const std::string path = testing::TempDir() + name;
        std::ofstream(path, std::ios::binary) << text;
        return path;
    };
    for (bool original : {true, false}) {
        OriginalBugsScope scope(original);
        // Una apertura P de 2.000 millones de vértices y una macro de polígono igual: archivo dañado (la norma: 3 a 12).
        Gerber p;
        EXPECT_FALSE(p.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10P,1.0X2000000000*%", "D10*", "X0Y0D03*", "M02*"}));
        Gerber m;
        EXPECT_FALSE(m.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%AMP5*5,1,2000000000,0,0,1,0*%", "%ADD10P5*%", "D10*",
                                   "X0Y0D03*", "M02*"}));
    }
    OriginalBugsScope fixed(false);
    // Paso y repetición de 10^10 copias.
    Gerber sr;
    EXPECT_FALSE(sr.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,0.1*%", "%SRX100000Y100000I0.2J0.2*%", "D10*",
                                "X0Y0D03*", "%SR*%", "M02*"}));
    // Un Gerber entero en una sola línea (la norma no exige saltos de línea).
    Gerber one;
    ASSERT_TRUE(one.parseFile(writeFile("oneline.gbr", "%FSLAX46Y46*%%MOMM*%%ADD10C,1.0*%D10*X0Y0D03*X5000000Y0D03*M02*")));
    EXPECT_NEAR(Shape::unaryUnion(one.solidGeometry()).area(), 2 * M_PI * 0.25, 1e-2);
    // 3,2 MB sin saltos de línea: era cuadrático (24 s); ahora lineal.
    std::string big = "%FSLAX46Y46*%%MOMM*%%ADD10C,1.0*%D10*";
    for (int i = 0; i < 400000; ++i) big += "G04 abc*";
    big += "X0Y0D03*M02*";
    const auto t0 = std::chrono::steady_clock::now();
    Gerber bigG;
    EXPECT_TRUE(bigG.parseFile(writeFile("big_oneline.gbr", big)));
    EXPECT_LT(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), 5.0);
    // Un arco de HPGL2 de 90000° repetía 250 veces el mismo círculo.
    const auto t1 = std::chrono::steady_clock::now();
    (void)parseHpgl2("IN;SP1;PU;PA1000,1000;PD;AA1000,2000,90000;PU;", 64, true);
    EXPECT_LT(std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count(), 2.0);
}

TEST(DeepInputs, Round6ArcsInsertsFillsAndLaserLinesDoNotHang) {
    // Ronda 6: entradas que no terminaban nunca (en los dos modos) o que daban basura.
    auto seconds = [](auto f) {
        const auto t0 = std::chrono::steady_clock::now();
        f();
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    };
    for (bool original : {true, false}) {
        OriginalBugsScope scope(original);
        auto arc = [](const std::string& a0, const std::string& a1) {
            return importDxfAsGeometry("0\nSECTION\n2\nENTITIES\n0\nARC\n8\n0\n10\n0\n20\n0\n30\n0\n40\n1\n50\n" +
                                       a0 + "\n51\n" + a1 + "\n0\nENDSEC\n0\nEOF\n");
        };
        EXPECT_LT(seconds([&] { (void)arc("0", "inf"); }), 2.0);
        EXPECT_LT(seconds([&] { (void)arc("1e16", "10000000000000002"); }), 2.0);
        const std::string block = "0\nSECTION\n2\nBLOCKS\n0\nBLOCK\n8\n0\n2\nB\n70\n0\n10\n0\n20\n0\n30\n0\n0\nLINE\n8\n0\n"
                                  "10\n0\n20\n0\n30\n0\n11\n1\n21\n0\n31\n0\n0\nENDBLK\n0\nENDSEC\n";
        EXPECT_LT(seconds([&] {
                      EXPECT_FALSE(importDxfAsGeometry(block + "0\nSECTION\n2\nENTITIES\n0\nINSERT\n8\n0\n2\nB\n10\n0\n"
                                                               "20\n0\n30\n0\n70\n100000\n71\n100000\n0\nENDSEC\n0\nEOF\n")
                                       .ok);
                  }),
                  2.0);
        // Robo de cobre con tamaño y espaciado 0 (los campos de la interfaz no tienen mínimo).
        Gerber g;
        ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "D10*", "X0Y0D03*", "X10000000Y10000000D03*",
                                  "M02*"}));
        for (ThievingFill fill : {ThievingFill::Dot, ThievingFill::Square, ThievingFill::Line}) {
            ThievingParams p;
            p.fill = fill;
            p.dotDia = p.dotSpacing = p.squareSize = p.squareSpacing = p.lineSize = p.lineSpacing = 0.0;
            ShapeList flat;
            ThievingResult r;
            EXPECT_LT(seconds([&] { r = copperThieving(g, p, {}, {}, flat); }), 5.0);
            EXPECT_FALSE(r.error.empty());
        }
        // "Líneas láser" con el solape del 100 % y del 99,9999 %.
        const Shape trace = Shape::lineString({{0, 0}, {10, 0}});
        for (double overlap : {1.0, 0.999999})
            EXPECT_LT(seconds([&] { EXPECT_FALSE(Paint::fillWithLines(trace, 0.25, 0.1, 64, overlap, true, true)); }),
                      2.0);
    }
    // HPGL2: el radio de CI en unidades del plotter (40 por mm), uno de un dígito y uno sin radio.
    const Hpgl2Result h = parseHpgl2("IN;\nSP1;\nPA400,400;\nCI400;\n", 64, true);
    ASSERT_TRUE(h.ok) << h.error;
    const auto b = Shape::collection(h.solidGeometry).bounds();
    ASSERT_TRUE(b.has_value());
    EXPECT_NEAR(b->xmin, 0.0, 1e-6);
    EXPECT_NEAR(b->xmax, 20.0, 1e-6);
    const Hpgl2Result one = parseHpgl2("IN;\nSP1;\nPA400,400;\nCI8;\nPA800,800;\nCI;\nCI40;\n", 64, true);
    ASSERT_TRUE(one.ok) << one.error;
    EXPECT_EQ(one.tools.at(1).size(), 2u);
    // JSON: una mitad alta sin la baja es un error (antes, bytes basura y el carácter siguiente perdido).
    JsonValue root;
    std::string error;
    EXPECT_FALSE(ProjectFile::parse("[\"\\ud800\\u0041\"]", root, error));
    EXPECT_TRUE(ProjectFile::parse("[\"\\ud83d\\ude00\"]", root, error)) << error;
}

TEST(ExportFixed, Round7PolarityChangeAndClearsOfApertureZero) {
    OriginalBugsScope fixed(false);
    // (1) Un trazo oscuro seguido de %LPC*% sin D02 quedaba como borrado en su apertura y al exportar se perdía.
    Gerber g;
    ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "D10*", "X0Y5000000D02*", "X20000000Y5000000D01*",
                              "%LPC*%", "G36*", "X4000000Y4000000D02*", "X6000000Y4000000D01*", "X6000000Y6000000D01*",
                              "X4000000Y6000000D01*", "X4000000Y4000000D01*", "G37*", "%LPD*%", "M02*"}));
    const Aperture& ap = g.apertures().at("10");
    ASSERT_EQ(ap.geometry.size(), 1u);
    EXPECT_TRUE(ap.geometry[0].solid.has_value());
    EXPECT_FALSE(ap.geometry[0].clear.has_value());
    const double area = Shape::unaryUnion(g.solidGeometry()).area();
    std::string text;
    EXPECT_NEAR(reexportedArea(g, &text), area, 1e-3) << text;

    // (2) Lo borrado de la apertura "0" agregado después (la máscara del código QR) se escribía antes que el cobre
    // de las otras aperturas, y el cobre volvía a taparlo.
    Gerber t;
    ASSERT_TRUE(t.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "D10*", "X0Y5000000D02*", "X20000000Y5000000D01*",
                              "M02*"}));
    std::map<std::string, Aperture> aps = t.apertures();
    Aperture zero;
    zero.type = "REG";
    zero.size = 0.0;
    zero.hasGeometry = true;
    ApertureGeometry mask;
    mask.clear = Shape::box(8, 3, 12, 7);  // seq -1: agregado después
    zero.geometry.push_back(mask);
    aps["0"] = zero;
    const Shape cut = Shape::unaryUnion(t.solidGeometry()).difference(Shape::box(8, 3, 12, 7));
    Gerber q;
    q.restore(cut.parts().empty() ? ShapeList{cut} : cut.parts(), {}, aps, 3, 6, std::string());
    EXPECT_NEAR(reexportedArea(q, &text), cut.area(), 1e-3) << text;

    // (3) Corte libre: los puentes, centrados (con margen grande se perdían los de un lado).
    CutoutOptions o;
    o.toolDia = 1.0;
    o.margin = 3.0;
    o.gapSize = 1.0;
    o.gaps = CutoutGaps::TwoTB;
    o.kind = CutoutKind::Single;
    CutoutResult r;
    std::string error;
    ASSERT_TRUE(CutOut::freeform({Shape::box(0, 0, 10, 10)}, true, o, r, error)) << error;
    EXPECT_EQ(r.solidGeometry.parts().size(), 4u);  // dos puentes arriba y dos abajo: cuatro tramos
    const auto b = r.solidGeometry.bounds();
    ASSERT_TRUE(b.has_value());
    EXPECT_NEAR(b->xmin + b->xmax, 10.0, 1e-6);  // simétrico respecto del centro
}

TEST(ExportFixed, Round8DeferredClearsKeepLaterCopperAndTheQrCode) {
    OriginalBugsScope fixed(false);
    std::string text;
    // Una región oscura de la "0" dibujada después de un borrado que se escribe con las aperturas comunes.
    Gerber a;
    ASSERT_TRUE(a.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "D10*", "X0Y5000000D02*", "X20000000Y5000000D01*",
                              "%LPC*%", "G36*", "X4000000Y4000000D02*", "X6000000Y4000000D01*", "X6000000Y6000000D01*",
                              "X4000000Y6000000D01*", "X4000000Y4000000D01*", "G37*", "%LPD*%", "G36*",
                              "X4500000Y4000000D02*", "X5500000Y4000000D01*", "X5500000Y6000000D01*",
                              "X4500000Y6000000D01*", "X4500000Y4000000D01*", "G37*", "M02*"}));
    const double areaA = Shape::unaryUnion(a.solidGeometry()).area();
    EXPECT_NEAR(reexportedArea(a, &text), areaA, 1e-3) << text;
    // Lo mismo con un destello de una macro.
    Gerber b;
    ASSERT_TRUE(b.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "%AMSQ*21,1,1.0,1.0,0,0,0*%", "%ADD11SQ*%",
                              "D10*", "X0Y5000000D02*", "X20000000Y5000000D01*", "%LPC*%", "G36*", "X4000000Y4000000D02*",
                              "X6000000Y4000000D01*", "X6000000Y6000000D01*", "X4000000Y6000000D01*",
                              "X4000000Y4000000D01*", "G37*", "%LPD*%", "D11*", "X5000000Y5000000D03*", "M02*"}));
    const double areaB = Shape::unaryUnion(b.solidGeometry()).area();
    EXPECT_NEAR(reexportedArea(b, &text), areaB, 1e-3) << text;
    // Un código QR sobre una pista: la máscara va antes que los módulos (antes los borraba a todos).
    Gerber t;
    ASSERT_TRUE(t.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "D10*", "X0Y0D02*", "X40000000Y0D01*", "M02*"}));
    const QrGerber q = qrInsert(t, qrGeometry(qrMake("HELLO", 1, QrErrorCorrection::L), 3, 4), {5, -7}, 3, 4,
                                      false, false);
    Gerber withQr;
    withQr.restore(q.solid, {}, q.apertures, 3, 6, std::string());
    EXPECT_NEAR(reexportedArea(withQr, &text), Shape::unaryUnion(q.solid).area(), 1e-3);
}

TEST(ExportFixed, Round9NegativeQrAndToolCopperUnderTheMask) {
    OriginalBugsScope fixed(false);
    std::string text;
    Gerber t;
    ASSERT_TRUE(t.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "D10*", "X0Y0D02*", "X40000000Y0D01*", "M02*"}));
    const QrGeometry geo = qrGeometry(qrMake("HELLO", 1, QrErrorCorrection::L), 3, 4);
    // Un código QR negativo: el Gerber exportado lleva el negativo (antes, los módulos en positivo).
    const QrGerber neg = qrInsert(t, geo, {5, -7}, 3, 4, false, true);
    Gerber n;
    n.restore(neg.solid, {}, neg.apertures, 3, 6, std::string());
    EXPECT_NEAR(reexportedArea(n, &text), Shape::unaryUnion(neg.solid).area(), 1e-3) << text;
    // Un fiducial agregado antes y tapado por el código: no reaparece debajo de la máscara.
    const auto fid = addFiducials(t, {{6, 10}}, 1.0, FiducialType::Circular, 0.25);
    ASSERT_TRUE(fid.has_value());
    Gerber f;
    f.restore(fid->solid, fid->follow, fid->apertures, 3, 6, std::string());
    const QrGerber pos = qrInsert(f, geo, {5, 4}, 3, 4, false, false);
    f.replaceGeometry(pos.solid, pos.apertures, {pos.newAperture, "0"});
    EXPECT_NEAR(reexportedArea(f, &text), Shape::unaryUnion(pos.solid).area(), 1e-3) << text;
}

namespace {
/// Una pista C1.0, dos pads R2.0 y un destello LPC C1.0 sobre el primer pad (el archivo de la ronda 10).
Gerber round10Base() {
    Gerber g;
    EXPECT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "%ADD11R,2.0X2.0*%", "D10*",
                              "X0Y0D02*", "X30000000Y0D01*", "D11*", "X20000000Y10000000D03*",
                              "X-5000000Y5000000D03*", "%LPC*%", "D10*", "X20000000Y10000000D03*", "%LPD*%",
                              "M02*"}));
    return g;
}
double unionArea(const ShapeList& s) { return Shape::unaryUnion(s).area(); }
}  // namespace

TEST(ExportFixed, Round10ElementsWhoseShapeIsNoLongerTheAperture) {
    OriginalBugsScope fixed(false);
    std::string text;
    const Gerber base = round10Base();
    // Restar: lo que no se tocó se perdía al exportar (sin trazo).
    Gerber line;
    ASSERT_TRUE(line.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,0.2*%", "D10*", "X20000000Y-2000000D02*",
                                 "X20000000Y2000000D01*", "M02*"}));
    const SubtractGerberResult sub = subtractGerber(base, line);
    ASSERT_FALSE(sub.failed);
    Gerber s;
    s.restore(sub.solid, {}, sub.apertures, 3, 6, std::string());
    EXPECT_NEAR(reexportedArea(s, &text), unionArea(sub.solid), 0.02) << text;
    // Editor de Gerber: guardar sin cambios conserva el agujero; engrosar un pad se exporta engrosado.
    GrbEditorModel m;
    m.load(base);
    {
        const GrbEditorModel::Out o = m.result();
        Gerber e;
        e.restore(o.solid, o.follow, {}, 3, 6, std::string());
        e.replaceGeometry(e.solidGeometry(), o.apertures, o.order);
        EXPECT_NEAR(reexportedArea(e, &text), unionArea(o.solid), 0.02) << text;
    }
    m.selected = m.aperture("11")->geometry;
    m.buffer({"11"}, 0.5, 2);
    {
        const GrbEditorModel::Out o = m.result();
        Gerber e;
        e.restore(o.solid, o.follow, {}, 3, 6, std::string());
        e.replaceGeometry(e.solidGeometry(), o.apertures, o.order);
        // Los dos pads pasan de 2x2 a 3x3; el destello LPC (que sigue en su apertura) vuelve a borrar el agujero.
        EXPECT_NEAR(reexportedArea(e, &text), unionArea(base.solidGeometry()) + 10.0, 0.02) << text;
    }
    // Fiduciales de tablero: la apertura del cuadrado (era size x size).
    const auto fid = addFiducials(base, {{40, 10}, {-15, 5}}, 1.0, FiducialType::Chess, 0.25);
    ASSERT_TRUE(fid.has_value());
    Gerber f;
    f.restore(fid->solid, fid->follow, fid->apertures, 3, 6, std::string());
    EXPECT_NEAR(reexportedArea(f, &text), unionArea(fid->solid), 0.02) << text;
    // Compensación de grabado: el agujero LPC sale más chico, no más grande.
    const EtchResult etch = etchCompensate(base, 0.05);
    Gerber c;
    c.restore(etch.solid, etch.follow, etch.apertures, 3, 6, std::string());
    EXPECT_NEAR(reexportedArea(c, &text), unionArea(etch.solid), 0.02) << text;
}

TEST(ExportFixed, Round11RegionsWithHolesAndEarlierClears) {
    OriginalBugsScope fixed(false);
    std::string text;
    auto editedArea = [&](const GrbEditorModel& m, double* solidArea) {
        const GrbEditorModel::Out o = m.result();
        Gerber e;
        e.restore(o.solid, o.follow, {}, 3, 6, std::string());
        e.replaceGeometry(e.solidGeometry(), o.apertures, o.order);
        if (solidArea) *solidArea = unionArea(o.solid);
        return reexportedArea(e, &text);
    };
    // Un trazo cerrado engrosado (con agujero) escrito como región no borra el pad dibujado antes dentro de él.
    Gerber ring;
    ASSERT_TRUE(ring.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,0.2*%", "%ADD11C,1.0*%", "D11*",
                                 "X0Y0D03*", "D10*", "X-3000000Y-3000000D02*", "X3000000Y-3000000D01*",
                                 "X3000000Y3000000D01*", "X-3000000Y3000000D01*", "X-3000000Y-3000000D01*", "M02*"}));
    GrbEditorModel m;
    m.load(ring);
    m.selected = m.aperture("10")->geometry;
    m.buffer({"10"}, 0.1, 1);
    double solid = 0;
    const double reread = editedArea(m, &solid);  // primero: GCC evalúa los argumentos en otro orden
    EXPECT_NEAR(reread, solid, 0.01) << text;
    // Lo borrado que ya no es su apertura y tiene agujeros: la isla de adentro no se borra.
    Gerber pad;
    ASSERT_TRUE(pad.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10R,10.0X10.0*%", "%ADD11C,0.4*%", "D10*",
                                "X0Y0D03*", "%LPC*%", "D11*", "X-3000000Y-3000000D02*", "X3000000Y-3000000D01*",
                                "X3000000Y3000000D01*", "X-3000000Y3000000D01*", "X-3000000Y-3000000D01*", "%LPD*%",
                                "M02*"}));
    const EtchResult etch = etchCompensate(pad, 0.05);
    Gerber c;
    c.restore(etch.solid, etch.follow, etch.apertures, 3, 6, std::string());
    EXPECT_NEAR(reexportedArea(c, &text), unionArea(etch.solid), 0.01) << text;
    // Lo borrado antes que un pad no le hace un agujero al guardar desde el editor.
    Gerber before;
    ASSERT_TRUE(before.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "%ADD11R,2.0X2.0*%", "%LPC*%",
                                   "D10*", "X0Y0D03*", "%LPD*%", "D11*", "X0Y0D03*", "M02*"}));
    GrbEditorModel m2;
    m2.load(before);
    EXPECT_NEAR(editedArea(m2, &solid), 4.0, 0.01) << text;
    EXPECT_NEAR(solid, 4.0, 0.01);
}

namespace {
/// Diferencia simétrica entre la geometría del Gerber y la del Gerber exportado y vuelto a leer (-1: no se puede leer).
double reexportedSymDiff(const Gerber& g, const ShapeList& solid, std::string* text = nullptr) {
    GerberExportFormat f;
    f.units = "MM";
    f.appUnits = "MM";
    f.whole = 3;
    f.fract = 6;
    const std::string out = exportGerber(g, f, {});
    if (text) *text = out;
    std::vector<std::string> lines;
    std::istringstream in(out);
    for (std::string l; std::getline(in, l);) lines.push_back(l);
    Gerber back;
    if (!back.parseLines(lines)) return -1;
    return Shape::unaryUnion(back.solidGeometry()).symmetricDifference(Shape::unaryUnion(solid)).area();
}
}  // namespace

TEST(ExportFixed, Round12OneStreamManyHolesSliversAndVanishedClears) {
    OriginalBugsScope fixed(false);
    std::string text;
    // Muchos agujeros en un elemento que va como región (antes, a partir de 64 cortes se perdían).
    {
        std::vector<Shape> holes;
        ShapeList hs;
        for (int i = 0; i < 100; ++i) hs.push_back(Shape::box(i * 2 + 0.5, 0.5, i * 2 + 1.5, 1.5));
        const Shape solid = Shape::box(0, 0, 200, 2).difference(Shape::unaryUnion(hs));
        Gerber g;
        Aperture ap;
        ap.type = "C";
        ap.size = 1.0;
        ap.hasGeometry = true;
        ApertureGeometry el;
        el.solid = solid;
        el.follow = Shape::point({100, 1});
        ap.geometry.push_back(el);
        g.restore({solid}, {}, {{"10", ap}}, 3, 6, std::string());
        EXPECT_NEAR(reexportedSymDiff(g, {solid}, &text), 0.0, 1e-3);
    }
    // QR negativo de versión 10 con módulos de 1/10: las astillas de los cortes hacían ilegible el archivo.
    {
        Gerber t;
        ASSERT_TRUE(t.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "D10*", "X0Y0D02*", "X1000000Y0D01*", "M02*"}));
        const QrGeometry geo = qrGeometry(qrMake(std::string(100, 'A'), 10, QrErrorCorrection::L), 1, 4);
        const QrGerber neg = qrInsert(t, geo, {5, 0}, 1, 4, false, true);
        Gerber n;
        n.restore(neg.solid, {}, neg.apertures, 3, 6, std::string());
        const double d = reexportedSymDiff(n, neg.solid, &text);
        EXPECT_GE(d, 0.0) << "no se pudo volver a leer";
        EXPECT_LT(d, 1e-3);
    }
    // Compensación de grabado: un borrado que desaparece no se escribe como cobre.
    {
        Gerber g;
        ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "%ADD11C,0.08*%", "D10*", "X0Y0D03*",
                                  "%LPC*%", "D11*", "X5000000Y0D03*", "%LPD*%", "M02*"}));
        const EtchResult etch = etchCompensate(g, 0.05);
        Gerber c;
        c.restore(etch.solid, etch.follow, etch.apertures, 3, 6, std::string());
        EXPECT_NEAR(reexportedSymDiff(c, etch.solid, &text), 0.0, 1e-3) << text;
    }
    // Restar: un borrado que pasa a la "0" se escribe en su lugar (seq) y con sus agujeros.
    {
        Gerber target;
        ASSERT_TRUE(target.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,2.0*%", "G36*", "X-3000000Y-3000000D02*",
                                       "G01X3000000Y-3000000D01*", "X3000000Y3000000D01*", "X-3000000Y3000000D01*",
                                       "X-3000000Y-3000000D01*", "G37*", "%LPC*%", "D10*", "X0Y0D03*", "%LPD*%", "M02*"}));
        Gerber sub;
        ASSERT_TRUE(sub.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,0.5*%", "%ADD11C,1.0*%", "D11*",
                                    "X20000000Y20000000D03*", "%LPC*%", "D10*", "X0Y0D03*", "%LPD*%", "M02*"}));
        const SubtractGerberResult r = subtractGerber(target, sub);
        ASSERT_FALSE(r.failed);
        Gerber s;
        s.restore(r.solid, {}, r.apertures, 3, 6, std::string());
        EXPECT_NEAR(reexportedSymDiff(s, r.solid, &text), 0.0, 1e-3) << text;
    }
    // Una isla de la "0" posterior a un borrado de una apertura común queda encima.
    {
        Gerber target;
        ASSERT_TRUE(target.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10R,4.0X4.0*%", "%ADD11C,2.0*%",
                                       "%ADD12C,1.0*%", "D10*", "X0Y0D03*", "%LPC*%", "D11*", "X0Y0D03*", "%LPD*%",
                                       "D12*", "X0Y0D03*", "M02*"}));
        Gerber sub;
        ASSERT_TRUE(sub.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10R,0.2X0.2*%", "D10*", "X400000Y0D03*", "M02*"}));
        const SubtractGerberResult r = subtractGerber(target, sub);
        ASSERT_FALSE(r.failed);
        Gerber s;
        s.restore(r.solid, {}, r.apertures, 3, 6, std::string());
        EXPECT_NEAR(reexportedSymDiff(s, r.solid, &text), 0.0, 1e-3) << text;
    }
}

TEST(ExportFixed, Round13ErasedPadsPolygonAperturesAndEtchedPunches) {
    OriginalBugsScope fixed(false);
    std::string text;
    auto editedSymDiff = [&](const GrbEditorModel& m) {
        const GrbEditorModel::Out o = m.result();
        Gerber e;
        e.restore(o.solid, o.follow, {}, 3, 6, std::string());
        e.replaceGeometry(e.solidGeometry(), o.apertures, o.order);
        return reexportedSymDiff(e, o.solid, &text);
    };
    // La goma del editor borra también el pad elegido: no tiene que volver al exportar.
    {
        Gerber g;
        ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,4.0*%", "%ADD11C,1.0*%", "D10*", "X0Y0D03*",
                                  "D11*", "X1000000Y0D03*", "M02*"}));
        GrbEditorModel m;
        m.load(g);
        m.selected = m.aperture("11")->geometry;
        m.erase(0, 0);
        EXPECT_NEAR(editedSymDiff(m), 0.0, 1e-3) << text;
    }
    // Una P agujereada con la goma no se destella entera.
    {
        Gerber g;
        ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10P,4.0X6*%", "%ADD11C,1.0*%", "D10*",
                                  "X0Y0D03*", "D11*", "X8000000Y0D03*", "M02*"}));
        GrbEditorModel m;
        m.load(g);
        m.selected = m.aperture("11")->geometry;
        m.erase(-8, 0);
        EXPECT_NEAR(editedSymDiff(m), 0.0, 1e-3) << text;
    }
    // Compensación de grabado después de Perforar Gerber: los agujeros se achican.
    {
        Gerber g;
        ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,2.0*%", "D10*", "X0Y0D03*",
                                  "X5000000Y0D03*", "M02*"}));
        PunchSettings ps;
        ps.method = PunchSettings::Method::Fixed;
        ps.fixedDia = 0.5;
        const PunchResult pr = punchGerber(g, {"10"}, ps);
        ASSERT_TRUE(pr.ok());
        Gerber pg;
        pg.restore(pr.solid, {}, pr.apertures, 3, 6, std::string());
        const EtchResult etch = etchCompensate(pg, 0.1);
        Gerber c;
        c.restore(etch.solid, etch.follow, etch.apertures, 3, 6, std::string());
        EXPECT_NEAR(reexportedSymDiff(c, etch.solid, &text), 0.0, 2e-3) << text;
    }
}

TEST(ExportFixed, Round14InvalidRegionContoursAndNegativeEtch) {
    OriginalBugsScope fixed(false);
    std::string text;
    // Una región de dos contornos (D02 adentro de G36) con uno en espiga o en moño: no tiene que fallar ni trazarse.
    for (const std::vector<std::string>& contour :
         {std::vector<std::string>{"X1000000Y1000000D01*", "X1000000Y0D01*", "X1000000Y5D01*"},
          std::vector<std::string>{"X1000000Y1000000D01*", "X1000000Y0D01*", "X0Y1000000D01*"}}) {
        std::vector<std::string> lines{"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "D10*", "X5000000Y5000000D03*",
                                       "G36*", "X0Y0D02*", "G01*"};
        lines.insert(lines.end(), contour.begin(), contour.end());
        lines.insert(lines.end(), {"X0Y0D01*", "X3000000Y0D02*", "X4000000Y0D01*", "X4000000Y1000000D01*",
                                   "X3000000Y0D01*", "G37*", "M02*"});
        Gerber g;
        ASSERT_TRUE(g.parseLines(lines));
        double d = -1;
        EXPECT_NO_THROW(d = reexportedSymDiff(g, g.solidGeometry(), &text));
        EXPECT_GE(d, 0.0) << text;
        EXPECT_LT(d, 1e-3) << text;
    }
    // Compensación de grabado con un desplazamiento negativo: las medidas no son negativas y el archivo se lee.
    {
        Gerber g;
        ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,0.2*%", "%ADD11R,2.0X0.1*%", "%ADD12C,3.0*%",
                                  "D10*", "X0Y0D03*", "D11*", "X5000000Y0D03*", "D12*", "X10000000Y0D03*", "M02*"}));
        const EtchResult etch = etchCompensate(g, -0.2);
        for (const auto& [id, ap] : etch.apertures) {
            EXPECT_GE(ap.width, 0.0) << id;
            EXPECT_GE(ap.height, 0.0) << id;
            if (ap.size) EXPECT_GE(*ap.size, 0.0) << id;
        }
        Gerber c;
        c.restore(etch.solid, etch.follow, etch.apertures, 3, 6, std::string());
        const double d = reexportedSymDiff(c, etch.solid, &text);
        EXPECT_GE(d, 0.0) << text;
        EXPECT_LT(d, 2e-3) << text;
    }
}

TEST(AuditFixed, Round15TravelZSolderPasteG91AndThievingCells) {
    OriginalBugsScope fixed(false);
    // cncjob de Tcl (generate_from_geometry_2) con una Z de viaje negativa: las subidas iban a la Z negativa.
    {
        Geometry2Settings s;
        s.toolDia = 1.0;
        s.cutZ = -1.0;
        s.travelZ = -2.0;
        s.feedrate = 100;
        s.feedrateZ = 100;
        s.feedrateRapid = 1000;
        CncJob job;
        std::vector<CncMessage> msgs;
        ASSERT_TRUE(job.generateFromGeometry2({Shape::lineString({{0, 0}, {10, 0}}), Shape::lineString({{20, 0}, {30, 0}})},
                                              s, msgs));
        EXPECT_EQ(job.gcode().find("Z-2.0000"), std::string::npos) << job.gcode();
        EXPECT_NE(job.gcode().find("Z2.0000"), std::string::npos) << job.gcode();
    }
    // drillcncjob (generate_from_excellon_by_tool): la Z de viaje no se controlaba.
    {
        Excellon ex;
        ASSERT_TRUE(ex.parseLines({"M48", "METRIC", "T1C1.0", "%", "T1", "X10.0Y10.0", "X20.0Y10.0", "M30"}));
        ExcellonByToolSettings s;
        s.zCut = PyNumber(-1.7);
        s.zMove = PyNumber(-2.0);
        s.feedrate = PyNumber(100);
        s.zFeedrate = PyNumber(100);
        s.feedrateRapid = PyNumber(1000);
        s.endZ = PyNumber(10.0);
        s.optType = "T";
        CncJob job;
        std::vector<CncMessage> msgs;
        ASSERT_TRUE(job.generateFromExcellonByTool(ex, s, msgs));
        EXPECT_EQ(job.gcode().find("Z-2.0000"), std::string::npos) << job.gcode();
        s.zMove = PyNumber(0.0);
        CncJob zero;
        EXPECT_FALSE(zero.generateFromExcellonByTool(ex, s, msgs));
    }
    // Pasta de soldar con G91: las coordenadas van absolutas (la cabecera de Paste_1 dice G90).
    {
        PreprocessorParams p;
        p.units = "MM";
        p.coordsDecimals = 4;
        p.frDecimals = 2;
        p.tool = 1;
        p.toolC = PyNumber(1.0);
        p.zStart = PyNumber(0.05);
        p.zDispense = PyNumber(0.1);
        p.zStop = PyNumber(0.05);
        p.zTravel = PyNumber(0.1);
        p.zToolchange = PyNumber(1.0);
        p.xyToolchange = std::array<PyNumber, 2>{PyNumber(0.0), PyNumber(0.0)};
        p.xyEnd = std::array<PyNumber, 2>{PyNumber(0.0), PyNumber(0.0)};
        p.frXY = PyNumber(150);
        p.frZ = PyNumber(150);
        p.frZDispense = PyNumber(1.0);
        p.speedFwd = PyNumber(300);
        p.dwellFwd = PyNumber(1);
        p.speedRev = PyNumber(200);
        p.dwellRev = PyNumber(1);
        const ShapeList paths{Shape::lineString({{10, 10}, {12, 10}}), Shape::lineString({{20, 10}, {22, 10}, {22, 12}})};
        EXPECT_EQ(solderPasteGcode(paths, p, false), solderPasteGcode(paths, p, true));
    }
    // Robo de cobre con un paso válido pero ínfimo: avisa en vez de no terminar.
    {
        Gerber g;
        ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.0*%", "D10*", "X0Y0D03*",
                                  "X100000000Y100000000D03*", "M02*"}));
        for (ThievingFill fill : {ThievingFill::Dot, ThievingFill::Square, ThievingFill::Line}) {
            ThievingParams tp;
            tp.fill = fill;
            tp.dotDia = tp.squareSize = tp.lineSize = 0.0001;
            tp.dotSpacing = tp.squareSpacing = tp.lineSpacing = 0.0001;
            ShapeList flat;
            const ThievingResult r = copperThieving(g, tp, {}, {}, flat);
            EXPECT_EQ(r.error, "The fill is too fine: it would have more than a million cells.");
        }
    }
}

TEST(AuditFixed, Round16ToolchangeAndEndZTinyArcsAndExcellonRepeat) {
    OriginalBugsScope fixed(false);
    // cncjob y drillcncjob de Tcl: la Z de cambio y la final negativas iban con rápidos dentro del material.
    {
        Geometry2Settings s;
        s.toolDia = 1.0;
        s.cutZ = -1.0;
        s.travelZ = 2.0;
        s.feedrate = s.feedrateZ = 100;
        s.feedrateRapid = 1000;
        s.toolchange = true;
        s.toolchangeZ = -5.0;
        s.endZ = -3.0;
        CncJob job;
        std::vector<CncMessage> msgs;
        ASSERT_TRUE(job.generateFromGeometry2({Shape::lineString({{0, 0}, {10, 0}})}, s, msgs));
        EXPECT_EQ(job.gcode().find("Z-5."), std::string::npos) << job.gcode();
        EXPECT_EQ(job.gcode().find("Z-3."), std::string::npos) << job.gcode();
    }
    {
        Excellon ex;
        ASSERT_TRUE(ex.parseLines({"M48", "METRIC", "T1C1.0", "%", "T1", "X10.0Y10.0", "X20.0Y10.0", "M30"}));
        ExcellonByToolSettings s;
        s.zCut = PyNumber(-1.7);
        s.zMove = PyNumber(2.0);
        s.feedrate = s.zFeedrate = PyNumber(100);
        s.feedrateRapid = PyNumber(1000);
        s.toolchange = true;
        s.zToolchange = PyNumber(-5.0);
        s.endZ = PyNumber(-3.0);
        s.optType = "T";
        CncJob job;
        std::vector<CncMessage> msgs;
        ASSERT_TRUE(job.generateFromExcellonByTool(ex, s, msgs));
        EXPECT_EQ(job.gcode().find("Z-5."), std::string::npos) << job.gcode();
        EXPECT_EQ(job.gcode().find("Z-3."), std::string::npos) << job.gcode();
    }
    // Un arco SVG de radio ínfimo es un tramo recto (daba NaN y la importación lanzaba una excepción).
    {
        SvgImportResult r;
        EXPECT_NO_THROW(r = importSvgAsGeometry(
                            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20mm\" height=\"20mm\" viewBox=\"0 0 20 20\">"
                            "<path d=\"M0 0 A1e-300 1e-300 0 1 1 10 10\" stroke=\"black\" fill=\"none\"/></svg>",
                            64, nullptr));
        EXPECT_TRUE(r.ok);
    }
    // Excellon: la repetición R tiene tope (R2000000000 pedía decenas de GB).
    {
        Excellon ex;
        EXPECT_FALSE(ex.parseLines({"M48", "METRIC", "T1C1.0", "%", "T1", "X10Y10R2000000000", "M30"}));
        Excellon ok;
        EXPECT_TRUE(ok.parseLines({"M48", "METRIC", "T1C1.0", "%", "T1", "X10.0Y10.0", "X1Y1R100", "M30"}));
    }
}

TEST(AuditFixed, Round17OverAreasStartZAndZeroDepthPerPass) {
    OriginalBugsScope fixed(false);
    // line_xyz lleva la Z en cada rápido: el cruce de un área "over" bajaba a la Z de viaje sobre el área.
    {
        GeometryJobSettings js = multiDepthJob("line_xyz", "over");
        js.toolSettings.multidepth = false;
        CncJob job;
        ASSERT_TRUE(job.generateFromGeometry({Shape::lineString({{0, 0}, {10, 0}}), Shape::lineString({{20, 0}, {30, 0}})},
                                             js))
            << job.lastError();
        int atOverZ = 0;
        std::istringstream in(job.gcode());
        for (std::string l; std::getline(in, l);)
            if (l.rfind("G00", 0) == 0 && l.find("Z5.0000") != std::string::npos) ++atOverZ;
        EXPECT_GE(atOverZ, 2) << job.gcode();  // la subida y el rápido hasta la salida del área
    }
    // Una Z inicial (y de cambio y final) negativa: rápidos dentro del material.
    {
        GeometryJobSettings js = multiDepthJob("default", "over");
        js.exclusionAreas.clear();
        js.toolchange = true;
        js.toolSettings.startZ = -1.0;
        js.toolSettings.toolchangeZ = -5.0;
        js.toolSettings.endZ = -3.0;
        CncJob job;
        ASSERT_TRUE(job.generateFromGeometry({Shape::lineString({{0, 0}, {10, 0}})}, js)) << job.lastError();
        EXPECT_EQ(rapidsBelowZero(job.gcode()), 0) << job.gcode();
        EXPECT_EQ(job.gcode().find("G00 Z-"), std::string::npos) << job.gcode();
    }
    {
        ExcellonOptions opt;
        Excellon ex(opt);
        ASSERT_TRUE(ex.parseLines({"M48", "METRIC", "T1C1.0", "%", "T1", "X10.0Y10.0", "X20.0Y10.0", "M30"}));
        DrillJobSettings s;
        s.order = DrillOrder::FileOrder;
        s.toolchange = true;
        DrillToolSettings t;
        t.cutZ = PyNumber(-1.7);
        t.feedrateZ = PyNumber(100.0);
        t.feedrateRapid = PyNumber(1000.0);
        t.travelZ = PyNumber(2.0);
        t.depthPerPass = PyNumber(0.5);
        t.offsetZ = PyNumber(0.0);
        t.startZ = PyNumber(-1.0);
        t.toolchangeZ = PyNumber(-5.0);
        t.endZ = PyNumber(-3.0);
        t.spindleSpeed = PyNumber(1000.0);
        s.tools[1] = t;
        CncJob job(s);
        ASSERT_TRUE(job.generateFromExcellon(ex)) << job.lastError();
        EXPECT_EQ(job.gcode().find("G00 Z-"), std::string::npos) << job.gcode();
    }
    // Profundidad múltiple con 0 por pasada: la cabecera hacía ceil(inf) -> long (comportamiento indefinido).
    {
        GeometryJobSettings js = multiDepthJob("default", "over");
        js.exclusionAreas.clear();
        js.toolSettings.depthPerPass = 0;
        CncJob job;
        ASSERT_TRUE(job.generateFromGeometry({Shape::lineString({{0, 0}, {10, 0}})}, js)) << job.lastError();
        EXPECT_NE(job.startGcode().find("<=>1 passes"), std::string::npos) << job.startGcode();
    }
}

TEST(AuditFixed, Round18ArcWithTwoEqualPointsAndNonUtf8SourceInProjects) {
    OriginalBugsScope fixed(false);
    // "12c" con los dos primeros puntos iguales: el arco salía con NaN (G-code con Xnan) y el semidisco del editor de
    // Gerber lanzaba una excepción que cerraba el programa.
    const Point2D a{5, 5}, c{8, 9};
    EXPECT_FALSE(geodraw::arc(geodraw::ArcMode::P12C, a, a, c, ArcDirection::Clockwise, 64).has_value());
    EXPECT_NO_THROW(EXPECT_FALSE(grbdraw::semiDisc(2, a, a, c, true, 0.2, 64).has_value()));
    // Un texto fuente con un byte de latin-1: se comía los tres caracteres siguientes.
    const std::string dumped = ProjectFile::dump(JsonValue::string("G04 Dise\xF1" "ado por Juan*\x7F"));
    EXPECT_EQ(dumped, "\"G04 Dise\\u00f1ado por Juan*\\u007f\"");
    // UTF-8 válido sigue igual.
    EXPECT_EQ(ProjectFile::dump(JsonValue::string("\xC3\xB1\xF0\x9F\x98\x80")), "\"\\u00f1\\ud83d\\ude00\"");
}

namespace {
/** Si algún rápido en XY del G-code atraviesa el interior de la caja. */
bool rapidCrosses(const std::string& gcode, const Shape& box) {
    std::istringstream is(gcode);
    std::string line;
    Point2D pos{0, 0};
    bool crossed = false;
    while (std::getline(is, line)) {
        const auto px = line.find('X'), py = line.find('Y');
        if (px == std::string::npos || py == std::string::npos) continue;
        const double x = std::stod(line.substr(px + 1)), y = std::stod(line.substr(py + 1));
        if (line.rfind("G00", 0) == 0 && Shape::lineString({pos, {x, y}}).intersects(box)) crossed = true;
        pos = {x, y};
    }
    return crossed;
}
}  // namespace

TEST(AuditFixed, Round19NextToolTravelAvoidsExclusionAreasAndLoneSurrogates) {
    OriginalBugsScope fixed(false);
    // Dos herramientas sin cambio de herramienta: la segunda arrancaba "desde (0, 0)" y el viaje real, desde el final
    // de la primera (20, 0) hasta (20, 20), cruzaba el área de exclusión sin rodearla.
    GeometryJobSettings js;
    js.toolSettings.toolDia = 1;
    js.toolSettings.cutZ = -1;
    js.toolSettings.travelZ = 2;
    js.toolSettings.feedrate = 100;
    js.toolSettings.feedrateZ = 50;
    js.toolSettings.feedrateRapid = 1000;
    js.toolSettings.toolchangeZ = 15;
    js.toolSettings.endZ = 15;
    ExclusionArea a;
    a.strategy = "around";
    a.shape = Shape::box(18, 8, 22, 12);
    js.exclusionAreas = {a};
    GeometryJobSettings js2 = js;
    js2.tool = 2;
    std::vector<GeometryToolJob> tools{{{Shape::lineString({{10, 0}, {20, 0}})}, js},
                                       {{Shape::lineString({{20, 20}, {25, 20}})}, js2}};
    CncJob job(DrillJobSettings{});
    ASSERT_TRUE(job.generateFromGeometryTools(tools)) << job.lastError();
    // Cada rápido en XY después del primer corte no puede atravesar el área.
    std::istringstream is(job.gcode());
    std::string line;
    Point2D pos{0, 0};
    bool crossed = false;
    while (std::getline(is, line)) {
        double x = pos.x, y = pos.y;
        const auto px = line.find('X'), py = line.find('Y');
        if (px == std::string::npos || py == std::string::npos) continue;
        x = std::stod(line.substr(px + 1));
        y = std::stod(line.substr(py + 1));
        if (line.rfind("G00", 0) == 0 &&
            Shape::lineString({pos, {x, y}}).intersects(Shape::box(18.001, 8.001, 21.999, 11.999)))
            crossed = true;
        pos = {x, y};
    }
    EXPECT_FALSE(crossed) << job.gcode();
    // Un sustituto suelto se vuelve a escribir igual (json.dumps), no como tres caracteres de latin-1.
    JsonValue v;
    std::string err;
    ASSERT_TRUE(ProjectFile::parse("\"\\udc00\"", v, err)) << err;
    EXPECT_EQ(ProjectFile::dump(v), "\"\\udc00\"");
}

TEST(AuditFixed, Round20NextToolWithLineXyzAndMacroRotations) {
    OriginalBugsScope fixed(false);
    // line_xyz (la subida lleva X,Y): la segunda herramienta subía en (0, 0) y el viaje se calculaba desde el final de
    // la anterior, así que el rápido real de (0, 0) a (20, 20) cruzaba el área.
    for (bool tc : {false, true}) {
        GeometryJobSettings js;
        js.preprocessor = "line_xyz";
        js.toolchange = tc;
        js.toolSettings.toolDia = 1;
        js.toolSettings.cutZ = -1;
        js.toolSettings.travelZ = 2;
        js.toolSettings.feedrate = 100;
        js.toolSettings.feedrateZ = 50;
        js.toolSettings.feedrateRapid = 1000;
        js.toolSettings.toolchangeZ = 15;
        js.toolSettings.endZ = 15;
        ExclusionArea a;
        a.strategy = "around";
        a.shape = Shape::box(8, 8, 12, 12);
        js.exclusionAreas = {a};
        GeometryJobSettings js2 = js;
        js2.tool = 2;
        std::vector<GeometryToolJob> tools{{{Shape::lineString({{30, 0}, {40, 20}})}, js},
                                           {{Shape::lineString({{20, 20}, {25, 20}})}, js2}};
        CncJob job(DrillJobSettings{});
        ASSERT_TRUE(job.generateFromGeometryTools(tools)) << job.lastError();
        // Sin el cierre (el viaje al X,Y final a la Z final).
        const std::string g = job.gcode().substr(0, job.gcode().rfind("M05"));
        EXPECT_FALSE(rapidCrosses(g, Shape::box(8.001, 8.001, 11.999, 11.999))) << tc << "\n" << job.gcode();
    }
    // Círculo de macro con rotación: gira alrededor del origen de la macro (centro (0, 2), no (2, 0)).
    const auto c = ApertureMacro::makeCircle({1, 1, 2, 0, 90}).geometry.bounds();
    ASSERT_TRUE(c.has_value());
    EXPECT_NEAR(c->xmin, -0.5, 1e-9);
    EXPECT_NEAR(c->ymin, 1.5, 1e-9);
    // Moiré: el largo de la cruz es el total, y gira.
    const auto m = ApertureMacro::makeMoire({0, 0, 1, 0.1, 0.1, 1, 0.1, 4, 0}).geometry.bounds();
    ASSERT_TRUE(m.has_value());
    EXPECT_NEAR(m->xmax, 2.0, 1e-9);
    const auto r = ApertureMacro::makeMoire({0, 0, 1, 0.1, 0.1, 1, 0.1, 4, 45}).geometry.bounds();
    ASSERT_TRUE(r.has_value());
    EXPECT_LT(r->xmax, 1.8);
}

TEST(AuditFixed, Round21TravelsFromInsideTheGrownAreaAndDrillingFromTheToolChangeXY) {
    OriginalBugsScope fixed(false);
    // Un viaje que arranca a 0,3 mm del área (dentro del área agrandada tooldia / 2 + 0,1) la cruzaba en línea recta.
    ExclusionArea a;
    a.strategy = "over";
    a.overZ = 30;
    a.shape = Shape::box(10, -5, 20, 5);
    for (const bool reversed : {false, true}) {
        const Point2D from = reversed ? Point2D{40, 0} : Point2D{9.7, 0};
        const Point2D to = reversed ? Point2D{9.7, 0} : Point2D{40, 0};
        const auto over = ExclusionAreas::travelCoordinates({a}, from, to, 1.0);
        ASSERT_EQ(over.size(), 3u);
        EXPECT_EQ(over[0].z, std::optional<double>(30.0));  // sube antes de pasar por encima
        EXPECT_EQ(over.back().point, to);
    }
    a.strategy = "around";
    const auto around = ExclusionAreas::travelCoordinates({a}, {9.7, 0}, {40, 0}, 1.0);
    ASSERT_GT(around.size(), 2u);
    for (std::size_t i = 0; i + 1 < around.size(); ++i)  // el rodeo no entra en el área
        EXPECT_FALSE(Shape::lineString({around[i].point, around[i + 1].point}).crosses(a.shape));

    // Taladrado: con X,Y de cambio, el primer viaje de la segunda herramienta sale de ese punto (antes, del último
    // agujero de la anterior, y el rápido de (0, 0) a (90, 0) cruzaba el área).
    Excellon ex;
    ex.addDrillTool(1, 0.8, {{100, 50}});
    ex.addDrillTool(2, 1.0, {{90, 0}});
    ex.createGeometry();
    DrillJobSettings s;
    s.order = DrillOrder::FileOrder;
    s.toolchange = true;
    ExclusionArea b;
    b.strategy = "around";
    b.shape = Shape::box(40, -5, 60, 5);
    s.exclusionAreas = {b};
    DrillToolSettings t;
    t.cutZ = PyNumber(-2.0);
    t.feedrateZ = PyNumber(100.0);
    t.feedrateRapid = PyNumber(1000.0);
    t.travelZ = PyNumber(2.0);
    t.depthPerPass = PyNumber(1.0);
    t.offsetZ = PyNumber(0.0);
    t.dwellTime = PyNumber(0.0);
    t.toolchangeZ = PyNumber(15.0);
    t.endZ = PyNumber(15.0);
    t.toolchangeXY = std::array<double, 2>{0, 0};
    s.tools[1] = t;
    s.tools[2] = t;
    CncJob job(s);
    ASSERT_TRUE(job.generateFromExcellon(ex)) << job.lastError();
    const std::string g = job.gcode();
    const std::size_t t2 = g.find("T2");
    ASSERT_NE(t2, std::string::npos);
    const std::string after = g.substr(t2);
    // Después del cambio en (0, 0) hay un rodeo (un rápido a una Y fuera de [-5, 5]) antes de llegar a (90, 0).
    const std::size_t hole = after.find("X90.0000 Y0.0000");
    ASSERT_NE(hole, std::string::npos);
    const std::string travel = after.substr(0, hole);
    EXPECT_TRUE(travel.find("Y-5.") != std::string::npos || travel.find("Y5.") != std::string::npos ||
                travel.find("Y-6.") != std::string::npos || travel.find("Y6.") != std::string::npos)
        << travel;
}

TEST(AuditFixed, Round22SvgUnitsQrCutoutBridgesFilmPunchLpcAndSvgViewBox) {
    OriginalBugsScope fixed(false);
    // Unidades físicas en los atributos de un SVG sin viewBox (el del código QR): antes se tomaban como px.
    const SvgImportResult svg = importSvgShapes(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"20mm\" height=\"20mm\"><rect x=\"0mm\" y=\"0mm\" "
        "width=\"10mm\" height=\"10mm\"/></svg>",
        16, nullptr);
    ASSERT_TRUE(svg.ok);
    const auto sb = Shape::unaryUnion(svg.geometry).bounds();
    ASSERT_TRUE(sb);
    EXPECT_NEAR(sb->xmax - sb->xmin, 10.0, 1e-9);
    const QrGeometry qr = qrGeometry(qrMake("HELLO", 1, QrErrorCorrection::M), 3, 4, 64);
    const auto mb = qr.modules.front().bounds();
    ASSERT_TRUE(mb);
    EXPECT_NEAR(mb->xmax - mb->xmin, 0.3, 1e-6);  // boxSize / 10, como el original

    // Corte rectangular con un margen de más de medio puente: siguen los cuatro puentes.
    for (const double margin : {0.0, 1.0, 3.0}) {
        CutoutOptions o;
        o.toolDia = 1.0;
        o.margin = margin;
        o.gapSize = 1.0;
        o.gaps = CutoutGaps::Four;
        CutoutResult r;
        std::string err;
        ASSERT_TRUE(CutOut::rectangular({Shape::box(0, 0, 50, 30)}, true, o, r, err)) << err;
        EXPECT_EQ(r.solidGeometry.parts().size(), 4u) << margin;
    }

    // Film perforado con agujeros superpuestos: antes GEOS fallaba ("side location conflict").
    const ShapeList drills{Shape::point({5, 5}).buffer(1), Shape::point({5.5, 5}).buffer(1)};
    const Shape punched = filmPunchExcellon({Shape::box(0, 0, 10, 10)}, drills);
    EXPECT_NEAR(punched.area(), 100.0 - Shape::unaryUnion(drills).area(), 1e-6);
    EXPECT_NEAR(filmPunchExcellon({Shape::box(0, 0, 10, 10), Shape::box(5, 0, 15, 10)}, {Shape::point({20, 20}).buffer(1)})
                    .area(),
                150.0, 1e-6);

    // Perforar Gerber con un Excellon: lo borrado (LPC) no vuelve a ser cobre.
    Gerber g;
    ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1.000000*%", "%ADD11C,4.000000*%", "%LPD*%", "G36*",
                              "X0Y0D02*", "X20000000Y0D01*", "X20000000Y20000000D01*", "X0Y20000000D01*", "X0Y0D01*",
                              "G37*", "%LPC*%", "D11*", "X10000000Y10000000D03*", "%LPD*%", "D10*",
                              "X30000000Y30000000D03*", "M02*"}));
    const double before = Shape::unaryUnion(g.solidGeometry()).area();
    Excellon ex;
    ex.addDrillTool(1, 0.5, {{30, 30}});
    ex.createGeometry();
    std::set<std::string> sel;
    for (const auto& [id, ap] : g.apertures()) sel.insert(id);
    PunchSettings ps;
    ps.method = PunchSettings::Method::Excellon;
    const PunchResult pr = punchGerber(g, sel, ps, &ex);
    EXPECT_NEAR(Shape::unaryUnion(pr.solid).area(), before - M_PI * 0.25 * 0.25, 0.01);

    // SVG exportado: el viewBox contiene el dibujo y se vuelve a importar con la misma forma.
    const std::string out = exportSvg({Shape::box(10, 10, 20, 15)}, "mm", 0.01);
    EXPECT_NE(out.find("viewBox=\"10.0 -15.0 10.0 5.0\""), std::string::npos) << out;
    const SvgImportResult back = importSvgAsGeometry(out, 16, nullptr);
    ASSERT_TRUE(back.ok);
    const auto bb = Shape::unaryUnion(back.geometry).bounds();
    ASSERT_TRUE(bb);
    EXPECT_NEAR(bb->xmax - bb->xmin, 10.0, 1e-6);
    EXPECT_NEAR(bb->ymax - bb->ymin, 5.0, 1e-6);
    EXPECT_NEAR(bb->ymin, 0.0, 1e-6);
}

namespace {
std::optional<BoundingBox> pdfBounds(const std::map<int, PdfApertures>& layers) {
    std::optional<BoundingBox> out;
    for (const auto& [k, aps] : layers)
        for (const auto& [code, ap] : aps)
            for (const ApertureGeometry& e : ap.geometry)
                if (e.solid)
                    if (const auto b = e.solid->bounds()) out = out ? out->merged(*b) : *b;
    return out;
}
}  // namespace

TEST(AuditFixed, Round23RectStrokesPdfNumbersAndQqExcellonMixedCoordsCalibrationFeed) {
    OriginalBugsScope fixed(false);
    // Trazos con apertura rectangular: cada tramo barre el rectángulo (en L y en diagonal).
    auto area = [](std::vector<std::string> body) {
        std::vector<std::string> l = {"%FSLAX46Y46*%", "%MOMM*%", "%ADD10R,1.0X1.0*%", "%LPD*%", "D10*"};
        l.insert(l.end(), body.begin(), body.end());
        l.push_back("M02*");
        Gerber g;
        EXPECT_TRUE(g.parseLines(l));
        return Shape::unaryUnion(g.solidGeometry()).area();
    };
    EXPECT_NEAR(area({"X0Y0D02*", "X10000000Y0D01*", "X10000000Y10000000D01*"}), 21.0, 1e-4);
    EXPECT_NEAR(area({"X0Y0D02*", "X10000000Y10000000D01*"}), 1.0 + 2 * 10 * std::sqrt(0.5) * std::sqrt(2.0), 1e-4);

    // PDF: "Q q" en una línea restaura; números sin cero inicial.
    const double f = 25.4 / 72;
    auto b = pdfBounds(parsePdf("q\n2 0 0 2 0 0 cm\n0 0 1 1 re\nf\nQ q\n0 0 72 72 re\nf\nQ\n", "MM"));
    ASSERT_TRUE(b);
    EXPECT_NEAR(b->xmax, 72 * f, 1e-6);
    b = pdfBounds(parsePdf(".5 0 0 .5 0 0 cm\n0 0 72 72 re\nf\n", "MM"));
    ASSERT_TRUE(b);
    EXPECT_NEAR(b->xmax, 36 * f, 1e-6);
    b = pdfBounds(parsePdf("0 0 m\n72 0 l\n72 72 l\n0 72 l\nh\n.5 w\nS\n", "MM"));
    EXPECT_TRUE(b.has_value());
    b = pdfBounds(parsePdf("0 0 m\n72 -.5 l\n72 72 l\n0 72 l\nh\nf\n", "MM"));
    ASSERT_TRUE(b);
    EXPECT_NEAR(b->ymin, -0.5 * f, 1e-6);

    // Excellon: una coordenada con punto y otra sin punto en la misma línea.
    Excellon e;
    ASSERT_TRUE(e.parseLines({"M48", "METRIC", "T1C0.8", "%", "T1", "X10.0Y10.0", "X-1.5Y-2", "X15Y2.5", "M30"}));
    const auto& d = e.drillTools().at(1).drills;
    ASSERT_EQ(d.size(), 3u);
    EXPECT_NEAR(d[1].x, -1.5, 1e-9);
    EXPECT_NE(d[2].x, 10.0);
    EXPECT_NEAR(d[2].y, 2.5, 1e-9);

    // Calibración: cada G01 con su avance.
    CalibrationGcodeParams p;
    p.zeroZ = true;
    p.feedrateZ = 60;
    const std::string g = calibrationGcode(CalibrationPoints{Point2D{0, 0}, Point2D{50, 0}, Point2D{0, 50}, Point2D{50, 50}}, p);
    std::istringstream lines(g);
    int g01 = 0;
    for (std::string l; std::getline(lines, l);)
        if (l.rfind("G01", 0) == 0) {
            ++g01;
            EXPECT_NE(l.find(" F60.0000"), std::string::npos) << l;
        }
    EXPECT_EQ(g01, 5);
}

TEST(AuditFixed, Round24RectStrokeClosedByRegionPolarityOrArc) {
    OriginalBugsScope fixed(false);
    auto copper = [](std::vector<std::string> tail) {
        std::vector<std::string> l = {"%FSLAX46Y46*%", "%MOMM*%", "%ADD10R,2.0X0.2*%", "%LPD*%", "D10*", "X0Y0D02*",
                                      "X10000000Y0D01*"};
        l.insert(l.end(), tail.begin(), tail.end());
        l.push_back("M02*");
        Gerber g;
        EXPECT_TRUE(g.parseLines(l));
        return Shape::unaryUnion(g.solidGeometry());
    };
    // Solo el trazo: 12 x 0,2.
    EXPECT_NEAR(copper({}).area(), 2.4, 1e-4);
    // Seguido de una región aparte (G36 sin D02): la región de 0,5 x 1 más el trazo.
    EXPECT_NEAR(copper({"G36*", "X0Y5000000D02*", "X500000Y5000000D01*", "X500000Y6000000D01*", "X0Y6000000D01*",
                        "X0Y5000000D01*", "G37*"})
                    .area(),
                2.4 + 0.5, 1e-4);
    // Seguido de un cambio de polaridad y de un arco con D02.
    EXPECT_NEAR(copper({"%LPC*%"}).area(), 2.4, 1e-4);
    EXPECT_NEAR(copper({"G75*", "G02X20000000Y0I5000000J0D02*"}).area(), 2.4, 1e-4);
}

TEST(AuditFixed, Round25ApertureHolesAndPolygonRotationAroundTheFlash) {
    OriginalBugsScope fixed(false);
    auto parse = [](const std::string& ad, Gerber& g) {
        return g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", ad, "D10*", "X0Y0D03*", "M02*"});
    };
    auto copper = [](const Gerber& g) { return Shape::unaryUnion(g.solidGeometry()); };
    // El agujero de las aperturas estándar (el último parámetro).
    {
        Gerber g;
        ASSERT_TRUE(parse("%ADD10C,1X0.5*%", g));
        EXPECT_NEAR(copper(g).area(), M_PI * (0.25 - 0.0625), 0.01);
        // Exportado (como región) y vuelto a leer: el mismo cobre, con el agujero.
        EXPECT_GE(reexportedSymDiff(g, g.solidGeometry()), 0.0);
        EXPECT_LT(reexportedSymDiff(g, g.solidGeometry()), 1e-3);
    }
    {
        Gerber g;
        ASSERT_TRUE(parse("%ADD10R,2X1X0.5*%", g));
        EXPECT_NEAR(copper(g).area(), 2.0 - M_PI * 0.0625, 0.01);
    }
    {
        Gerber g;
        ASSERT_TRUE(parse("%ADD10O,2X1X0.5*%", g));
        EXPECT_NEAR(copper(g).area(), (1.0 + M_PI * 0.25) - M_PI * 0.0625, 0.01);
    }
    {
        Gerber g;
        ASSERT_TRUE(parse("%ADD10P,2X4X0X0.5*%", g));
        EXPECT_NEAR(copper(g).area(), 2.0 - M_PI * 0.0625, 0.01);
        // Escalar también escala el agujero.
        g.scale(2, 2);
        EXPECT_NEAR(g.apertures().at("10").hole.value_or(0), 1.0, 1e-12);
    }
    // El polígono regular gira alrededor del destello.
    {
        Gerber g;
        ASSERT_TRUE(parse("%ADD10P,2X3X90*%", g));
        const auto b = copper(g).bounds();
        ASSERT_TRUE(b);
        EXPECT_NEAR(b->xmin, -std::sqrt(3.0) / 2, 1e-3);
        EXPECT_NEAR(b->xmax, std::sqrt(3.0) / 2, 1e-3);
        EXPECT_NEAR(b->ymin, -0.5, 1e-3);
        EXPECT_NEAR(b->ymax, 1.0, 1e-3);
    }
}

TEST(AuditFixed, Round26GerberBufferKeepsRegionsPadsHolesAndShrinksClears) {
    OriginalBugsScope fixed(false);
    // Con factor: la región, el pad O, el agujero de la C y lo borrado siguen (antes el cobre pasaba de 102 a 0,95).
    {
        Gerber g;
        ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10O,2X1*%", "%ADD11C,1X0.5*%", "%ADD12C,0.4*%",
                                  "D10*", "X20000000Y0D03*", "D11*", "X30000000Y0D03*", "G36*", "X0Y0D02*",
                                  "X10000000Y0D01*", "X10000000Y10000000D01*", "X0Y10000000D01*", "X0Y0D01*", "G37*",
                                  "%LPC*%", "D12*", "X5000000Y5000000D03*", "M02*"}));
        const double before = Shape::unaryUnion(g.solidGeometry()).area();
        g.buffer(1.1, JoinStyle::Round, true);
        const double after = Shape::unaryUnion(g.solidGeometry()).area();
        // Los pads crecen; la región (una zona) no cambia (escalarla tapaba los pads vecinos).
        EXPECT_GT(after, before);
        EXPECT_LT(after, before + 1.5);
        EXPECT_TRUE(Shape::unaryUnion(g.solidGeometry()).contains(Shape::point({0.5, 0.5})));
        EXPECT_FALSE(Shape::unaryUnion(g.solidGeometry()).contains(Shape::point({10.2, 5})));
        // El agujero borrado sigue (el punto 5,5 no es cobre).
        EXPECT_FALSE(Shape::unaryUnion(g.solidGeometry()).contains(Shape::point({5, 5})));
    }
    // Con distancia: lo borrado se achica, y el exportado se vuelve a leer igual que la geometría.
    {
        Gerber g;
        ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,4*%", "%ADD11C,2*%", "D10*", "X0Y0D03*",
                                  "%LPC*%", "D11*", "X0Y0D03*", "M02*"}));
        g.buffer(0.2, JoinStyle::Round, false);
        const double area = Shape::unaryUnion(g.solidGeometry()).area();
        EXPECT_NEAR(area, M_PI * (2.2 * 2.2 - 0.8 * 0.8), 0.05);
        const double sd = reexportedSymDiff(g, g.solidGeometry());
        EXPECT_GE(sd, 0.0);
        EXPECT_LT(sd, 0.05);
    }
}

TEST(AuditFixed, Round27BufferFactorKeepsZonesAndEditsAndNegativeDistanceClears) {
    OriginalBugsScope fixed(false);
    auto parts = [](const Gerber& g) { return Shape::unaryUnion(g.solidGeometry()).parts().size(); };
    // Una zona y un pad a 1 mm: con factor el pad crece y no se tocan (antes la zona escalada tapaba el pad).
    {
        Gerber g;
        ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,1*%", "G36*", "X0Y0D02*", "X40000000Y0D01*",
                                  "X40000000Y20000000D01*", "X0Y20000000D01*", "X0Y0D01*", "G37*", "D10*",
                                  "X41500000Y15000000D03*", "M02*"}));
        ASSERT_EQ(parts(g), 2u);
        g.buffer(1.1, JoinStyle::Round, true);
        EXPECT_EQ(parts(g), 2u);
        EXPECT_GE(reexportedSymDiff(g, g.solidGeometry()), 0.0);
        EXPECT_LT(reexportedSymDiff(g, g.solidGeometry()), 0.01);
    }
    // Una pista cortada (como la deja la goma del editor) no se vuelve a unir.
    {
        Gerber g;
        ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,0.5*%", "D10*", "X5000000Y0D02*",
                                  "X15000000Y0D01*", "M02*"}));
        auto aps = g.apertures();
        for (ApertureGeometry& el : aps.at("10").geometry)
            if (el.solid) el.solid = el.solid->difference(Shape::box(8, -1, 12, 1));
        ShapeList solid;
        for (const ApertureGeometry& el : aps.at("10").geometry)
            if (el.solid) solid.push_back(*el.solid);
        g.restore(solid, g.followGeometry(), aps, 3, 6, "");
        ASSERT_EQ(parts(g), 2u);
        g.buffer(1.1, JoinStyle::Round, true);
        EXPECT_EQ(parts(g), 2u);
    }
    // Con distancia negativa, un borrado que el cobre posterior vuelve a tapar no corta el pad al exportar.
    {
        Gerber g;
        ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10O,1X3*%", "%ADD11C,1*%", "D10*",
                                  "X10000000Y0D03*", "%LPC*%", "D11*", "X10000000Y0D03*", "%LPD*%",
                                  "X10000000Y0D03*", "M02*"}));
        g.buffer(-0.2, JoinStyle::Mitre, false);
        EXPECT_EQ(parts(g), 1u);
        const double sd = reexportedSymDiff(g, g.solidGeometry());
        EXPECT_GE(sd, 0.0);
        EXPECT_LT(sd, 0.02);
    }
}

// Ronda 28: la proporción del viewBox del SVG (xMidYMid meet), los trayectos que se cruzan y el área limitada de Panelizar.
TEST(AuditFixed, Round28SvgAspectRatioSelfCrossingPathAndPanelizeConstraint) {
    OriginalBugsScope fixed(false);
    const std::string ns = " xmlns=\"http://www.w3.org/2000/svg\">";
    auto bounds = [&](const std::string& head, const std::string& body) {
        const SvgImportResult r = importSvgAsGeometry(head + ns + body + "</svg>");
        EXPECT_TRUE(r.ok) << r.error;
        return Shape::unaryUnion(r.geometry).bounds().value();
    };
    const std::string rect = "<rect x=\"0\" y=\"0\" width=\"50\" height=\"50\"/>";
    const BoundingBox a = bounds("<svg width=\"200\" height=\"100\" viewBox=\"0 0 50 50\"", rect);
    EXPECT_NEAR(a.xmin, 50, 1e-6);
    EXPECT_NEAR(a.xmax, 150, 1e-6);
    EXPECT_NEAR(a.ymin, 0, 1e-6);
    EXPECT_NEAR(a.ymax, 100, 1e-6);
    const BoundingBox b = bounds("<svg width=\"100\" height=\"200\" viewBox=\"0 0 50 50\"", rect);
    EXPECT_NEAR(b.xmin, 0, 1e-6);
    EXPECT_NEAR(b.xmax, 100, 1e-6);
    EXPECT_NEAR(b.ymin, 50, 1e-6);
    EXPECT_NEAR(b.ymax, 150, 1e-6);

    // Un moño: queda válido y se puede unir con otra figura.
    const SvgImportResult bow = importSvgAsGeometry(
        "<svg width=\"100\" height=\"100\"" + ns + "<path d=\"M0 0 L20 20 L20 0 L0 20 Z\"/><rect x=\"50\" y=\"50\" width=\"10\" height=\"10\"/></svg>");
    ASSERT_TRUE(bow.ok) << bow.error;
    for (const Shape& s : bow.geometry) EXPECT_TRUE(s.isValid());
    EXPECT_NO_THROW(Shape::unaryUnion(bow.geometry));
    EXPECT_GT(Shape::unaryUnion(bow.geometry).area(), 99.0);

    // Panelizar con paso nulo y un área chica termina.
    PanelizeSettings s;
    s.columns = 3;
    s.spacingColumns = -10;
    s.constrain = true;
    s.constrainX = 5;
    const PanelLayout l = panelLayout(BoundingBox{0, 0, 10, 10}, s);
    EXPECT_GE(l.columns, 0);
    EXPECT_LE(l.columns, 3);
    s.constrainX = -1;
    EXPECT_GE(panelLayout(BoundingBox{0, 0, 10, 10}, s).columns, 0);
}

// Ronda 29: cambiar otra vez el diámetro de una ranura que quedó vacía terminaba el programa (centroid de una figura vacía).
TEST(AuditFixed, Round29EmptySlotResizeAndEmptyCentroidDoNotCrash) {
    ExcEditorModel m;
    m.add(1.0, excdraw::slot({0, 0}, 1.0, 2.0, 'X', 0, 8, false));
    m.changeDia(1.0, 5.0);
    EXPECT_NO_THROW(m.changeDia(5.0, 0.8));
    const Shape empty = Shape::fromWkt("POLYGON EMPTY");
    EXPECT_THROW(empty.centroid(), GeometryError);
    EXPECT_THROW(empty.representativePoint(), GeometryError);
}

// Ronda 37: cambiar el diámetro de una herramienta a 0 y después cambiar esa herramienta dejaba agujeros con NaN
// (factor infinito); el original falla con ZeroDivisionError.
TEST(AuditFixed, Round37ExcEditorChangeDiaFromZeroDoesNotProduceNaN) {
    ExcEditorModel m;
    m.add(1.5, excdraw::drill({2.0, 3.0}, 1.5));
    m.changeDia(1.5, 0.0);
    m.changeDia(0.0, 1.1);
    for (const auto& t : m.result())
        for (const Point2D& p : t.drills) {
            EXPECT_TRUE(std::isfinite(p.x));
            EXPECT_TRUE(std::isfinite(p.y));
        }
}

// Ronda 38: cambiar el diámetro de una herramienta por el mismo valor borraba la herramienta entera (el original, también).
TEST(AuditFixed, Round38ExcEditorChangeDiaToTheSameValueKeepsTheHoles) {
    ExcEditorModel m;
    m.add(0.8, excdraw::drill({2.0, 3.0}, 0.8));
    m.changeDia(0.8, 0.8);
    const auto out = m.result();
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0].drills.size(), 1u);
}

// Ronda 39: una ranura G85 sin X o Y toma la coordenada de la ranura anterior (modal, `slot_current_x/y` del original) y
// una región Gerber degenerada de 3 coordenadas (primera = última) no tumba el archivo (Shapely 1.8 rellena a 4).
TEST(AuditFixed, Round39ModalSlotCoordinatesAndDegenerateRegion) {
    for (bool bugs : {true, false}) {
        OriginalBugsScope scope(bugs);
        ExcellonOptions opt;
        opt.zeros = "T";
        opt.excellonUnits = "METRIC";
        Excellon ex(opt);
        ASSERT_TRUE(ex.parseLines({"M48", "METRIC,TZ", "T1C1.0", "%", "T1", "X1.0Y1.0G85X5.0Y1.0", "Y2.0G85Y3.0",
                                   "X7.0Y7.0G85X8.0", "M30"}))
            << bugs;
        std::size_t slots = 0;
        for (const auto& [id, t] : ex.drillTools()) slots += t.slots.size();
        EXPECT_EQ(slots, 3u) << bugs;

        Gerber g;
        ASSERT_TRUE(g.parseLines({"%FSLAX46Y46*%", "%MOMM*%", "%ADD10C,0.2*%", "D10*", "X0Y0D02*", "X5000000Y0D01*",
                                  "G36*", "X0Y5000000D02*", "X5000000Y5000000D01*", "X0Y5000000D01*", "G37*", "M02*"}))
            << bugs;
    }
}

// Ronda 30: cortar trayectoria con un polígono, un punto y una línea (colección mixta), ids de apertura enormes y un
// punto de consulta lejísimos del almacén de extremos.
TEST(AuditFixed, Round30CutpathMixedToolsHugeApertureIdAndFarNearestQuery) {
    OriginalBugsScope fixed(false);
    GeoEditorModel m;
    auto a = m.add(Shape::polygon({{0, 0}, {10, 0}, {10, 10}, {0, 10}}));
    auto p = m.add(Shape::point({-10, -0.1}));
    auto l = m.add(Shape::lineString({{5, -5}, {5, 15}}));
    m.selected = {a, p, l};
    EXPECT_NO_THROW(m.cutpath());

    std::map<std::string, Aperture> aps;
    aps["2147483647"] = Aperture{};
    const std::string id = Gerber::newApertureId(aps);
    EXPECT_EQ(id, "10");
    EXPECT_FALSE(aps.count(id));

    EndpointStorage es;
    es.insert({{0, 0}, {1e-9, 0}});
    es.insert({{2e-9, 0}, {3e-9, 0}});
    const auto n = es.nearest({1.0, 1.0});
    ASSERT_TRUE(n.has_value());
    EXPECT_LE(n->index, 1u);
}

// Ronda 31: ISEL_ICP_CNC en pulgadas, pasadas de profundidad múltiple en pulgadas y Compensación de grabado.
TEST(AuditFixed, Round31IselIcpInchesAndMultiDepthPassesInInches) {
    OriginalBugsScope fixed(false);
    auto pp = makePreprocessor("ISEL_ICP_CNC");
    ASSERT_NE(pp, nullptr);
    PreprocessorParams p;
    p.units = "IN";
    p.x = 1.0;
    p.y = 2.0;
    p.zCut = PyNumber(-0.1);
    p.zMove = PyNumber(0.1);
    p.feedrate = PyNumber(60.0);
    EXPECT_EQ(pp->positionCode(p), "X25400 Y50800");
    EXPECT_EQ(pp->downCode(p), "MOVEABS Z-2540");
    EXPECT_EQ(pp->liftCode(p), "FASTABS Z2540");
    EXPECT_EQ(pp->feedrateCode(p), "VEL 25400");
    p.units = "MM";
    EXPECT_EQ(pp->positionCode(p), "X1000 Y2000");

    // -1,5 mm en pasadas de 0,5 mm, pasados a pulgadas: tres pasadas, no cuatro.
    GeometryJobSettings js;
    js.preprocessor = "default";
    js.order = DrillOrder::FileOrder;
    js.units = "IN";
    auto& t = js.toolSettings;
    t.toolDia = 0.04;
    t.cutZ = -1.5 / 25.4;
    t.multidepth = true;
    t.depthPerPass = 0.5 / 25.4;
    t.travelZ = 0.1;
    t.feedrate = 4;
    t.feedrateZ = 2;
    t.feedrateRapid = 40;
    t.endZ = 0.4;
    t.toolchangeZ = 0.6;
    CncJob job;
    ASSERT_TRUE(job.generateFromGeometry({Shape::lineString({{0, 0}, {1, 0}})}, js)) << job.lastError();
    const std::string g = job.gcode();
    std::size_t plunges = 0;
    for (std::size_t pos = g.find("G01 Z-"); pos != std::string::npos; pos = g.find("G01 Z-", pos + 1)) ++plunges;
    EXPECT_EQ(plunges, 3u) << g;
}

// Ronda 32: la distancia y el tiempo estimados cuentan las mismas pasadas que el G-code (el recuento en coma flotante
// de -0,7 en pasadas de 0,1 sumaba una de más).
TEST(AuditFixed, Round32MultiDepthEstimateCountsTheSamePassesAsTheGcode) {
    auto travel = [](bool original) {
        OriginalBugsScope scope(original);
        GeometryJobSettings js;
        js.preprocessor = "default";
        js.order = DrillOrder::FileOrder;
        auto& t = js.toolSettings;
        t.toolDia = 1;
        t.cutZ = -0.7;
        t.multidepth = true;
        t.depthPerPass = 0.1;
        t.travelZ = 2;
        t.feedrate = 100;
        t.feedrateZ = 50;
        t.endZ = 10;
        t.toolchangeZ = 15;
        CncJob job;
        EXPECT_TRUE(job.generateFromGeometry({Shape::lineString({{0, 0}, {10, 0}})}, js)) << job.lastError();
        return job.travelDistance();
    };
    EXPECT_NEAR(travel(false), 80.0, 1e-6);  // 7 pasadas de 10 mm + 10 de vuelta
    EXPECT_NEAR(travel(true), 90.0, 1e-6);   // el original cuenta una de más
}

// Ronda 33: un Excellon con BOM UTF-8 perdía casi todos los agujeros (el "M48" no se reconocía).
TEST(AuditFixed, Round33ExcellonWithUtf8BomKeepsItsDrills) {
    const std::string src = std::string(FLATCAM_TEST_DATA_DIR) + "/PCB principal-Drill.drl";
    std::ifstream in(src, std::ios::binary);
    ASSERT_TRUE(in.good());
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::string bom = std::string(testing::TempDir()) + "bom.drl";
    {
        std::ofstream out(bom, std::ios::binary);
        out << "\xEF\xBB\xBF" << text;
    }
    auto area = [&](const std::string& f) {
        flatcam::Excellon e;
        EXPECT_TRUE(e.parseFile(f));
        double a = 0;
        for (const auto& s : e.solidGeometry()) a += s.area();
        return a;
    };
    const double plain = area(src);
    {
        flatcam::OriginalBugsScope fixed(false);
        EXPECT_NEAR(area(bom), plain, plain * 1e-9);
    }
    {
        flatcam::OriginalBugsScope orig(true);
        EXPECT_LT(area(bom), plain * 0.01);  // como el original
    }
}

// Ronda 41: la cabecera y el bloque de cambio de herramienta del taladrado de ToolDrilling.on_cnc_button_click.
namespace {
Excellon loadDrillForRound41() {
    ExcellonOptions opt;
    opt.zeros = "T";
    opt.excellonUnits = "METRIC";
    Excellon ex(opt);
    EXPECT_TRUE(ex.parseFile(std::string(FLATCAM_TEST_DATA_DIR) + "/PCB principal-Drill.drl"));
    ex.mirror(Axis::Y, {0, 0});
    return ex;
}

/// Los ajustes de golden_drill con solo las herramientas elegidas en `tools` (el resto queda en `headerTools`).
DrillJobSettings partialDrillSettings(bool toolchange) {
    DrillJobSettings s = golden_drill::settings();
    s.headerTools = s.tools;
    for (auto it = s.tools.begin(); it != s.tools.end();) {
        if (std::find(golden_drill::kPartialSel.begin(), golden_drill::kPartialSel.end(), it->first) ==
            golden_drill::kPartialSel.end())
            it = s.tools.erase(it);
        else
            ++it;
    }
    s.toolchange = toolchange;
    return s;
}
}  // namespace

// Con una selección parcial el original le pasa TODAS las herramientas del Excellon al generador: la cabecera lista las de
// todas (solo "Tools Offset" lleva las elegidas). Idéntico al original ejecutado (golden_drill, oracle_drill.py).
TEST(AuditFixed, Round41PartialSelectionHeaderListsEveryToolLikeTheOriginal) {
    const Excellon ex = loadDrillForRound41();
    flatcam::OriginalBugsScope orig(true);
    CncJob job(partialDrillSettings(true));
    ASSERT_TRUE(job.generateFromExcellon(ex)) << job.lastError();
    EXPECT_EQ(job.startGcode(), golden_drill::kPartialStart);
    ASSERT_EQ(job.toolGcodes().size(), golden_drill::kPartialTools.size());
    for (std::size_t i = 0; i < job.toolGcodes().size(); ++i)
        EXPECT_EQ(job.toolGcodes()[i], golden_drill::kPartialTools[i]) << i;
    EXPECT_NE(job.startGcode().find("(Tool: 1 -> Dia: 0.8)"), std::string::npos);
    EXPECT_NE(job.startGcode().find("(Tool: 4 -> Z_Move: 2)"), std::string::npos);
}

// Sin cambio de herramienta el original imprime igual "Z Toolchange" y "X,Y Toolchange" en la cabecera y el bloque de cambio
// dice "Total drills for tool T2 = <total de las elegidas>" (una sola fila en `Tools_in_use`).
TEST(AuditFixed, Round41NoToolchangeHeaderAndTotalDrillsLikeTheOriginal) {
    const Excellon ex = loadDrillForRound41();
    {
        flatcam::OriginalBugsScope orig(true);
        CncJob job(partialDrillSettings(false));
        ASSERT_TRUE(job.generateFromExcellon(ex)) << job.lastError();
        EXPECT_EQ(job.startGcode(), golden_drill::kNoToolchangeStart);
        ASSERT_EQ(job.toolGcodes().size(), golden_drill::kNoToolchangeTools.size());
        EXPECT_EQ(job.toolGcodes()[0], golden_drill::kNoToolchangeTools[0]);
        EXPECT_NE(job.startGcode().find("(Z Toolchange: 19.0 mm)"), std::string::npos);
        EXPECT_NE(job.toolGcodes()[0].find("Total drills for tool T2 = 98)"), std::string::npos);
    }
    {
        // Corregido: el total de agujeros vale igual (es lo que se taladra con esa herramienta); la cabecera solo lista las
        // herramientas elegidas y no imprime el cambio de herramienta con la casilla apagada.
        flatcam::OriginalBugsScope fixed(false);
        CncJob job(partialDrillSettings(false));
        ASSERT_TRUE(job.generateFromExcellon(ex)) << job.lastError();
        EXPECT_NE(job.toolGcodes()[0].find("Total drills for tool T2 = 98)"), std::string::npos);
        EXPECT_EQ(job.startGcode().find("Z Toolchange"), std::string::npos);
        EXPECT_EQ(job.startGcode().find("(Tool: 1 -> Dia"), std::string::npos);
        EXPECT_NE(job.startGcode().find("(Tool: 2 -> Dia: 1.0)"), std::string::npos);
    }
}

// Fiduciales automáticos con un margen negativo que se come la caja: el engrosado es vacío, sus límites son `()` y el
// original falla al desempacar `x0, y0, x1, y1`. Antes el port devolvía puntos (la caja sin margen) y creaba fiduciales.
TEST(AuditFixed, Round43FiducialAutoPointsWithAMarginThatEatsTheBoxAreEmpty) {
    const BoundingBox b{0, 0, 10, 4};
    EXPECT_TRUE(fiducialAutoPoints(b, -2.5, "up", 4, 64).empty());      // más que la mitad del alto
    EXPECT_TRUE(fiducialAutoPoints(b, -100.0, "down", 4, 64).empty());
    EXPECT_EQ(fiducialAutoPoints(b, -1.0, "up", 4, 64).size(), 3u);    // un margen razonable sigue andando
}

// Marcas de esquina con grosor o largo 0: el original (add_corners_geo con el export_gerber real) crea igual el Gerber, con
// los trazos de seguimiento y sin cobre nuevo (grosor 0) o con puntos (largo 0); el port hace lo mismo.
TEST(AuditFixed, Round43CornerMarkersDegenerateSizesLikeTheOriginal) {
    Gerber g;
    ASSERT_TRUE(g.parseFile(std::string(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz de noche Pascual-Edge_Cuts.gbr"));
    const CornerSelection all{true, true, true, true};
    struct Case { double thick, length, margin; std::size_t solid; };
    for (const Case& c : {Case{0.0, 3.0, 0.0, 1}, Case{0.1, 0.0, 0.0, 5}, Case{1.0, 1.0, 0.5, 5}}) {
        SCOPED_TRACE(std::to_string(c.thick) + " " + std::to_string(c.length));
        const ShapeList lines = cornerLines(g.bounds(), all, false, c.thick, c.length, c.margin);
        ASSERT_EQ(lines.size(), 8u);
        const CornersGerber r = addCornerMarkers(g, lines, c.thick);
        EXPECT_EQ(r.solid.size(), c.solid);
        EXPECT_EQ(r.follow.size(), g.followGeometry().size() + 8);
    }
    EXPECT_EQ(cornerDrills(g.bounds(), all, 0.0, 0.0).size(), 4u);  // los taladros no dependen del grosor
}
