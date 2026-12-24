// Simulador de CNC: intérprete de G-code y línea de tiempo (cuentas conocidas y los .nc reales del usuario).
#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <fstream>
#include <sstream>

#include "cam/GcodeSimulation.h"

using namespace flatcam;

namespace {

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

GcodeSimulation sim(const std::string& text, SimSettings s = SimSettings()) {
    GcodeSimulation g;
    g.load(text, s);
    return g;
}

}  // namespace

TEST(GcodeSimulation, SquareAtKnownFeedTakesLengthOverFeed) {
    // 4 lados de 10 mm con la fresa abajo a 60 mm/min: 40 s.
    const auto g = sim("G21\nG90\nG0 X0 Y0\nG1 Z-1 F60\nG1 X10\nG1 Y10\nG1 X0\nG1 Y0\n");
    // La bajada de 1 mm a 60 mm/min dura 1 s.
    EXPECT_NEAR(g.totalTime(), 41.0, 1e-9);
    EXPECT_NEAR(g.cuttingDistance(), 41.0, 1e-9);  // la bajada a Z -1 también es corte
    const SimState s = g.stateAt(1.0 + 5.0);  // a mitad del primer lado
    EXPECT_NEAR(s.position.x, 5.0, 1e-9);
    EXPECT_NEAR(s.position.y, 0.0, 1e-9);
    EXPECT_NEAR(s.position.z, -1.0, 1e-9);
    EXPECT_TRUE(s.cutting);
    EXPECT_EQ(s.line, 5);
}

TEST(GcodeSimulation, RapidsUseTheConfiguredSpeed) {
    SimSettings st;
    st.rapidSpeed = 600;  // 10 mm/s
    const auto g = sim("G0 X30 Y40\n", st);
    EXPECT_NEAR(g.totalTime(), 5.0, 1e-9);
    EXPECT_EQ(g.rapidSource(), GcodeSimulation::RapidSource::Settings);
    EXPECT_FALSE(g.segments()[0].cutting);
}

TEST(GcodeSimulation, RapidSpeedComesFromTheHeaderOrTheFallback) {
    const auto h = sim("(Feedrate rapids 3000.0 mm/min)\n(Units: MM)\nG0 X50\n");
    EXPECT_EQ(h.rapidSource(), GcodeSimulation::RapidSource::Header);
    EXPECT_NEAR(h.rapidSpeed(), 3000.0, 1e-9);
    EXPECT_NEAR(h.totalTime(), 1.0, 1e-9);
    const auto f = sim("G0 X50\n");
    EXPECT_EQ(f.rapidSource(), GcodeSimulation::RapidSource::Fallback);
    EXPECT_NEAR(f.rapidSpeed(), 1500.0, 1e-9);
    const auto inch = sim("(Units: INCH)\n(Feedrate rapids: 100.0 mm/min)\nG0 X1\n");
    EXPECT_NEAR(inch.rapidSpeed(), 2540.0, 1e-9);
}

TEST(GcodeSimulation, QuarterArcCounterClockwise) {
    // De (10, 0) a (0, 10) alrededor del origen, sentido antihorario: 5*pi mm.
    const auto g = sim("G21\nG90\nG0 X10 Y0\nG1 Z-1 F60\nG3 X0 Y10 I-10 J0\n");
    const double arc = 5.0 * M_PI;
    EXPECT_NEAR(g.cuttingDistance(), 1.0 + arc, arc * 1e-3);
    const SimState end = g.stateAt(g.totalTime());
    EXPECT_NEAR(end.position.x, 0.0, 1e-9);
    EXPECT_NEAR(end.position.y, 10.0, 1e-9);
    // A mitad del arco la herramienta está a 45 grados sobre la circunferencia.
    double tArc = 0;  // el rápido hasta (10, 0) también tarda: el arco empieza después de la bajada
    for (const SimSegment& sg : g.segments()) {
        if (sg.kind == SimKind::Arc) {
            tArc = sg.t0;
            break;
        }
    }
    const SimState mid = g.stateAt(tArc + arc / 2.0);
    EXPECT_NEAR(std::hypot(mid.position.x, mid.position.y), 10.0, 0.01);
    EXPECT_NEAR(mid.position.x, 10.0 * std::cos(M_PI / 4), 0.05);
    EXPECT_EQ(mid.kind, SimKind::Arc);
}

TEST(GcodeSimulation, ClockwiseArcAndRadiusFormMatchTheCenterForm) {
    const auto ij = sim("G0 X0 Y10\nG1 Z-1 F60\nG2 X10 Y0 I0 J-10\n");
    const auto r = sim("G0 X0 Y10\nG1 Z-1 F60\nG2 X10 Y0 R10\n");
    EXPECT_NEAR(ij.totalTime(), r.totalTime(), 1e-6);
    EXPECT_NEAR(ij.cuttingDistance(), 1.0 + 5.0 * M_PI, 0.02);
    // Horario desde (0, 10): pasa por el primer cuadrante.
    double tArc = 0;
    for (const SimSegment& sg : r.segments()) {
        if (sg.kind == SimKind::Arc) {
            tArc = sg.t0;
            break;
        }
    }
    const SimState mid = r.stateAt(tArc + 5.0 * M_PI / 2.0);
    EXPECT_GT(mid.position.x, 0.0);
    EXPECT_GT(mid.position.y, 0.0);
    // Con R negativo es el arco largo (3/4 de circunferencia).
    const auto big = sim("G0 X0 Y10\nG1 Z-1 F60\nG2 X10 Y0 R-10\n");
    EXPECT_NEAR(big.cuttingDistance(), 1.0 + 15.0 * M_PI, 0.05);
}

TEST(GcodeSimulation, FullCircleAndHelix) {
    const auto c = sim("G0 X10 Y0\nG1 Z-1 F60\nG2 X10 Y0 I-10 J0\n");
    EXPECT_NEAR(c.cuttingDistance(), 1.0 + 20.0 * M_PI, 0.05);
    // Hélice: una vuelta de radio 10 bajando 2 mm.
    const auto h = sim("G0 X10 Y0\nG1 F60\nG3 X10 Y0 Z-2 I-10 J0\n");
    EXPECT_NEAR(h.stateAt(h.totalTime()).position.z, -2.0, 1e-9);
    EXPECT_NEAR(h.cuttingDistance(), std::hypot(20.0 * M_PI, 2.0), 0.05);
}

TEST(GcodeSimulation, ArcsInOtherPlanes) {
    // G18 (plano ZX, el eje Z primero): de (X 10, Z 0) a (X 0, Z 10), horario, con el centro en el origen; K es el offset en Z.
    const auto g = sim("G18\nG0 X10 Z0\nG1 F60\nG2 X0 Z10 I-10 K0\n");
    const SimState end = g.stateAt(g.totalTime());
    EXPECT_NEAR(end.position.x, 0.0, 1e-9);
    EXPECT_NEAR(end.position.z, 10.0, 1e-9);
    EXPECT_NEAR(g.travelDistance() - 10.0, 5.0 * M_PI, 0.02);  // sin los 10 mm del rápido; en el aire (Z >= 0)
}

TEST(GcodeSimulation, DwellInSecondsAndInMarlinMilliseconds) {
    EXPECT_NEAR(sim("G4 P2.5\n").totalTime(), 2.5, 1e-9);
    SimSettings st;
    st.dialect = "Marlin";
    EXPECT_NEAR(sim("G4 P2500\n", st).totalTime(), 2.5, 1e-9);
    EXPECT_NEAR(sim("G4 S3\n", st).totalTime(), 3.0, 1e-9);
    // En un G4 de Mach3, S no es la espera ni cambia la velocidad del husillo.
    const auto g = sim("M3 S1000\nG4 P1 S5\n");
    EXPECT_NEAR(g.totalTime(), 1.0, 1e-9);
    EXPECT_NEAR(g.stateAt(0.5).spindle, 1000.0, 1e-9);
}

TEST(GcodeSimulation, InchesAndIncrementalMoves) {
    const auto g = sim("G20\nG91\nG1 X1 F60\nG1 Y1\n");  // F60 pulgadas/min = 1524 mm/min
    EXPECT_NEAR(g.stateAt(g.totalTime()).position.x, 25.4, 1e-9);
    EXPECT_NEAR(g.stateAt(g.totalTime()).position.y, 25.4, 1e-9);
    EXPECT_NEAR(g.totalTime(), 2.0 * 25.4 / 1524.0 * 60.0, 1e-9);
    const auto r = sim("G21\nG90\nG1 X5 Y5 F60\nG91\nG1 X1\nG1 X1\nG90\nG1 X0\n");
    EXPECT_NEAR(r.stateAt(r.totalTime()).position.x, 0.0, 1e-9);
    EXPECT_NEAR(r.segments()[2].b.x, 7.0, 1e-9);
}

TEST(GcodeSimulation, SpindleToolAndLaserState) {
    const std::string gcode =
        "(Preprocessor Geometry: GRBL_laser)\n"
        "G21\nG90\nG0 X0 Y0\n"
        "M5\n"
        "G0 X10 Y0\n"
        "M03 S300\n"
        "G1 X20 Y0 F600\n"
        "M5\n"
        "G0 X30\n";
    const auto g = sim(gcode);
    EXPECT_TRUE(g.isLaser());
    EXPECT_EQ(g.dialect(), "GRBL_laser");
    // El láser corta solo mientras está encendido.
    double cut = 0;
    for (const SimSegment& s : g.segments()) {
        if (s.kind == SimKind::Feed) {
            EXPECT_TRUE(s.cutting);
            EXPECT_TRUE(s.spindleOn);
            EXPECT_NEAR(s.spindle, 300.0, 1e-9);
        }
        if (s.kind == SimKind::Rapid) EXPECT_FALSE(s.cutting);
        if (s.cutting) cut += std::hypot(s.b.x - s.a.x, s.b.y - s.a.y);
    }
    EXPECT_NEAR(cut, 10.0, 1e-9);
    EXPECT_NEAR(g.cuttingDistance(), 10.0, 1e-9);

    const auto t = sim("T2\nM6\nG0 X1\nT3\nM6\nG0 X2\n");
    EXPECT_EQ(t.segments().front().tool, 2);
    EXPECT_EQ(t.stateAt(t.totalTime()).tool, 3);
    SimSettings st;
    st.toolChangeTime = 12.0;
    EXPECT_NEAR(sim("T1\nM6\n", st).totalTime(), 12.0, 1e-9);
}

TEST(GcodeSimulation, StateAtIsClampedAndLinesMapToTimes) {
    const std::string gcode =
        "(comentario)\n"            // 1
        "G21 G90\n"                 // 2
        "G1 X10 F600\n"             // 3: 1 s
        "; solo comentario\n"       // 4
        "N20 G1 X20\n"              // 5: 1 s
        "\n"                        // 6
        "G1 X30\n";                 // 7: 1 s
    const auto g = sim(gcode);
    EXPECT_NEAR(g.totalTime(), 3.0, 1e-9);
    EXPECT_NEAR(g.timeOfLine(3), 0.0, 1e-9);
    EXPECT_NEAR(g.timeOfLine(5), 1.0, 1e-9);
    EXPECT_NEAR(g.timeOfLine(4), 1.0, 1e-9);  // una línea sin acción lleva a la siguiente
    EXPECT_NEAR(g.timeOfLine(7), 2.0, 1e-9);
    EXPECT_NEAR(g.timeOfLine(99), 3.0, 1e-9);
    EXPECT_EQ(g.lineCount(), 7);
    EXPECT_EQ(g.stateAt(-5.0).position.x, 0.0);
    EXPECT_NEAR(g.stateAt(100.0).position.x, 30.0, 1e-9);
    // Ida y vuelta: el estado en el segundo de una línea está en esa línea.
    for (int ln : {3, 5, 7}) EXPECT_EQ(g.stateAt(g.timeOfLine(ln) + 0.5).line, ln);
}

TEST(GcodeSimulation, LineEndingsAndUnsupportedCommands) {
    const auto g = sim("G21\r\nG1 X10 F600\rG1 X20\r\nG28\nM999\n");
    EXPECT_EQ(g.lineCount(), 5);
    EXPECT_NEAR(g.totalTime(), 2.0, 1e-9);
    EXPECT_GE(g.warnings().size(), 2u);
    EXPECT_TRUE(sim("").empty());
    EXPECT_EQ(sim("").stateAt(1.0).line, 0);
}

TEST(GcodeSimulation, FeedMoveWithoutFUsesTheRapidSpeedAndWarns) {
    const auto g = sim("G1 X15\n");
    EXPECT_NEAR(g.totalTime(), 15.0 / 1500.0 * 60.0, 1e-9);
    EXPECT_EQ(g.warnings().size(), 1u);
}

TEST(GcodeSimulation, RealFilesOfTheDosificadorBoard) {
    const std::string dir = std::string(FLATCAM_TEST_DATA_DIR) + "/";
    {
        const auto g = sim(readFile(dir + "DosCau_PPal-Edge_Cuts.nc"));
        ASSERT_FALSE(g.empty());
        EXPECT_EQ(g.dialect(), "default");
        EXPECT_EQ(g.rapidSource(), GcodeSimulation::RapidSource::Header);
        EXPECT_NEAR(g.rapidSpeed(), 1500.0, 1e-9);
        // Contorno de ~75 x 78 mm cortado a F100: varios minutos, el recorrido de corte supera el perímetro.
        EXPECT_GT(g.cuttingDistance(), 2.0 * (75.3 + 78.3));
        EXPECT_GT(g.totalTime(), 60.0);
        EXPECT_NEAR(g.boundsMin().x, -37.65, 0.2);
        EXPECT_NEAR(g.boundsMax().y, 39.15, 0.2);
        EXPECT_EQ(g.boundsMin().z, -4.5);
        EXPECT_TRUE(g.warnings().empty()) << g.warnings().front();
    }
    {
        const auto g = sim(readFile(dir + "DosCau_PPal-Logo.nc"));
        EXPECT_TRUE(g.isLaser());
        EXPECT_GT(g.cuttingDistance(), 100.0);
        // Con el láser a F500, el tiempo de corte es largo / 500 mm/min.
        EXPECT_NEAR(g.cuttingTime(), g.cuttingDistance() / 500.0 * 60.0, g.cuttingTime() * 0.01);
        EXPECT_TRUE(g.warnings().empty()) << g.warnings().front();
    }
    {
        const auto g = sim(readFile(dir + "DosCau_PPal-Drill.nc"));
        ASSERT_FALSE(g.empty());
        EXPECT_EQ(g.stateAt(g.totalTime()).tool, 4);
        // El taladrado baja a Z -3,5 o -4,5 con las cuatro herramientas.
        EXPECT_LE(g.boundsMin().z, -3.5);
    }
}

TEST(GcodeSimulation, TheBigBCuFileIsFastToBuildAndQuery) {
    const std::string text = readFile(std::string(FLATCAM_TEST_DATA_DIR) + "/DosCau_PPal-B_Cu.nc");
    ASSERT_FALSE(text.empty());
    const auto t0 = std::chrono::steady_clock::now();
    const auto g = sim(text);
    const double buildSecs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    EXPECT_GT(g.segments().size(), 400000u);
    EXPECT_LT(buildSecs, 5.0);  // en el Mac sale en una fracción de segundo; el tope es para máquinas lentas
    const auto t1 = std::chrono::steady_clock::now();
    double sink = 0;
    for (int i = 0; i < 100000; ++i) sink += g.stateAt(g.totalTime() * i / 100000.0).position.x;
    const double querySecs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
    EXPECT_LT(querySecs, 1.0);
    EXPECT_TRUE(std::isfinite(sink));
    // Ida y vuelta por todas las líneas con acción.
    int checked = 0;
    for (int ln = 1; ln <= g.lineCount(); ln += 997) {
        const double t = g.timeOfLine(ln);
        const SimState s = g.stateAt(t);
        EXPECT_GE(s.line, ln);
        ++checked;
    }
    EXPECT_GT(checked, 100);
    // La suma de los tiempos de los tramos es el total.
    EXPECT_NEAR(g.cuttingTime() + g.travelTime(), g.totalTime(), g.totalTime() * 1e-9);
}

// --- Aceleración (S5) -------------------------------------------------------------------------------------------------

TEST(GcodeSimulationAccel, StraightMoveIsTrapezoidal) {
    // 100 mm a F6000 (100 mm/s) con 500 mm/s2: acelera 10 mm en 0,2 s, frena igual y cruza 80 mm en 0,8 s: 1,2 s.
    SimSettings s;
    s.acceleration = 500.0;
    const auto g = sim("G21\nG90\nG01 X100 F6000\n", s);
    EXPECT_NEAR(g.totalTime(), 1.2, 1e-9);
    // Sin aceleración es el cociente simple (1 s).
    EXPECT_NEAR(sim("G21\nG90\nG01 X100 F6000\n").totalTime(), 1.0, 1e-9);
}

TEST(GcodeSimulationAccel, ShortMoveNeverReachesTheFeed) {
    // 1 mm con a = 100 mm/s2 y F6000: perfil triangular, t = 2 sqrt(L / a) = 0,2 s (el pico, 10 mm/s, es menor que 100).
    SimSettings s;
    s.acceleration = 100.0;
    EXPECT_NEAR(sim("G21\nG90\nG01 X1 F6000\n", s).totalTime(), 0.2, 1e-9);
}

TEST(GcodeSimulationAccel, CollinearSegmentsDoNotStopButCornersDo) {
    SimSettings s;
    s.acceleration = 500.0;
    // Dos tramos alineados de 50 mm: como uno de 100 mm.
    EXPECT_NEAR(sim("G21\nG90\nG01 X50 F6000\nG01 X100\n", s).totalTime(), 1.2, 1e-9);
    // Una esquina de 90 grados: frena del todo (la cadena termina quieta) y es más lenta que alineada.
    const double corner = sim("G21\nG90\nG01 X50 F6000\nG01 Y50\n", s).totalTime();
    EXPECT_GT(corner, 1.2);
    // Los tiempos de los tramos siguen siendo contiguos y `timeOfLine` coherente.
    const auto g = sim("G21\nG90\nG01 X50 F6000\nG01 Y50\n", s);
    for (std::size_t i = 1; i < g.segments().size(); ++i) EXPECT_DOUBLE_EQ(g.segments()[i].t0, g.segments()[i - 1].t1);
    EXPECT_NEAR(g.segments().back().t1, g.totalTime(), 1e-12);
}

TEST(GcodeSimulationAccel, RealFileOnlyGetsSlower) {
    const std::string dir = std::string(FLATCAM_TEST_DATA_DIR) + "/";
    const std::string text = readFile(dir + "DosCau_PPal-Edge_Cuts.nc");
    SimSettings a;
    a.acceleration = 200.0;
    const double flat = sim(text).totalTime();
    const double acc = sim(text, a).totalTime();
    EXPECT_GT(acc, flat);
    EXPECT_LT(acc, flat * 3.0);
}

TEST(GcodeSimulation, HpglPlotterPenUpAndDownAndRolandMoves) {
    // 40 unidades por mm: un cuadrado de 10 mm; PU viaja, PD dibuja.
    const auto g = sim("IN;\nPU;\nPA0,0;\nPD;\nPA400,0;\nPA400,400;\nPA0,400;\nPA0,0;\nPU;\nPA800,800;\n");
    ASSERT_FALSE(g.empty());
    EXPECT_NEAR(g.cuttingDistance(), 40.0, 1e-9);        // el cuadrado de 10 mm
    EXPECT_NEAR(g.boundsMax().x, 20.0, 1e-9);            // PA800,800 = 20 mm
    int skipped = 0;
    for (const auto& w : g.warnings())
        if (w.find("Not G-code") != std::string::npos) ++skipped;
    EXPECT_EQ(skipped, 0);
    // Roland: V en mm/s, Z x,y,z en 0,025 mm; baja a z < 0 y corta.
    const auto r = sim(";;^IN;\n^PA;\nV5.0;\nZ0.0,0.0,80.0;\nZ0.0,0.0,-40.0;\nZ400.0,0.0,-40.0;\nZ400.0,0.0,80.0;\n");
    ASSERT_FALSE(r.empty());
    EXPECT_NEAR(r.cuttingDistance(), 16.0, 1e-9);  // la bajada de 3 mm, 10 mm de corte y la subida de 3 mm
    EXPECT_NEAR(r.boundsMin().z, -1.0, 1e-9);
    EXPECT_NEAR(r.boundsMax().z, 2.0, 1e-9);
}
