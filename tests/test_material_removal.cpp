// Simulador de CNC (S4): el material que se corta (mapa de alturas 2,5D) con cuentas conocidas y los .nc reales.
#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <fstream>
#include <sstream>

#include "cam/MaterialRemoval.h"

using namespace flatcam;

namespace {

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

SimToolShape flat(double dia) {
    SimToolShape s;
    s.diameter = dia;
    return s;
}

MaterialSimulation::ToolProvider always(SimToolShape s) {
    return [s](int) { return s; };
}

}  // namespace

TEST(MaterialRemoval, FlatToolCutsAStripOfItsDiameter) {
    MaterialMap m;
    MaterialSettings st;
    st.minCell = 0.05;
    m.init(-2, -2, 12, 2, st);
    m.applyCut({0, 0, -0.5}, {10, 0, -0.5}, flat(1.0), 0.05);
    EXPECT_NEAR(m.heightAt(5, 0), -0.5, 1e-6);
    EXPECT_NEAR(m.heightAt(5, 0.4), -0.5, 1e-6);
    EXPECT_NEAR(m.heightAt(5, -0.4), -0.5, 1e-6);
    EXPECT_EQ(m.heightAt(5, 0.7), 0.0);   // fuera de la fresa
    EXPECT_EQ(m.heightAt(-0.7, 0), 0.0);  // antes del comienzo (más allá del radio)
    EXPECT_NEAR(m.heightAt(10.3, 0), -0.5, 1e-6);  // la punta redonda del final: dentro del radio
    EXPECT_EQ(m.throughCells(), 0u);
    // Una pasada más superficial no sube el fondo.
    m.applyCut({0, 0, -0.2}, {10, 0, -0.2}, flat(1.0), 0.05);
    EXPECT_NEAR(m.heightAt(5, 0), -0.5, 1e-6);
}

TEST(MaterialRemoval, VBitMakesAVGrooveWithTheRightWalls) {
    MaterialMap m;
    m.init(-2, -2, 12, 2);
    SimToolShape v;
    v.kind = SimToolKind::VBit;
    v.diameter = 1.0;
    v.tipDiameter = 0.1;
    v.tipAngle = 60.0;
    m.applyCut({0, 0, -0.6}, {10, 0, -0.6}, v, 0.05);
    EXPECT_NEAR(m.heightAt(5, 0.0), -0.6, 1e-6);
    // En el centro de una celda a 0,225 mm del eje la pared sube (d - 0,05) / tan(30 grados) sobre la punta.
    const double expect = -0.6 + (0.225 - 0.05) / std::tan(30.0 * M_PI / 180.0);
    EXPECT_NEAR(m.heightAt(5, 0.225), expect, 2e-3);
    EXPECT_LT(m.heightAt(5, 0.225), -0.2);
    // Más allá de lo que alcanza el cono a esa profundidad no se toca: la superficie sigue en 0.
    EXPECT_EQ(m.heightAt(5, 0.475), 0.0);
}

TEST(MaterialRemoval, DrillGoesThroughAndFillsTheCountOfThroughCells) {
    MaterialMap m;
    MaterialSettings st;
    st.thickness = 1.6;
    m.init(-3, -3, 3, 3, st);
    SimToolShape d;
    d.kind = SimToolKind::Drill;
    d.diameter = 1.0;
    m.applyCut({0, 0, 2}, {0, 0, -2.4}, d, 0.05);  // la bajada del taladro
    EXPECT_NEAR(m.heightAt(0, 0), -1.6, 1e-6);
    EXPECT_GT(m.throughCells(), 20u);
    // El área atravesada es la del agujero (pi * 0,5^2 = 0,785 mm2), con la punta cónica un poco menos.
    const double area = static_cast<double>(m.throughCells()) * m.cell() * m.cell();
    EXPECT_GT(area, 0.3);
    EXPECT_LT(area, 0.9);
    EXPECT_EQ(m.heightAt(2, 2), 0.0);
}

TEST(MaterialRemoval, LaserBurnsOnlyAThinLayer) {
    MaterialMap m;
    m.init(-1, -1, 11, 1);
    SimToolShape l;
    l.kind = SimToolKind::Laser;
    l.diameter = 0.1;
    m.applyCut({0, 0, 0}, {10, 0, 0}, l, 0.07);
    EXPECT_NEAR(m.heightAt(5, 0), -0.07, 1e-6);
    EXPECT_EQ(m.heightAt(5, 0.3), 0.0);
    EXPECT_EQ(m.throughCells(), 0u);
}

TEST(MaterialRemoval, BeamEffectDependsOnTheProcessOfTheTool) {
    // Plasma o chorro de agua (corta con un haz): atraviesa todo el espesor.
    MaterialMap a;
    a.init(-1, -1, 11, 1);
    SimToolShape beam;
    beam.kind = SimToolKind::Laser;
    beam.diameter = 0.5;
    beam.through = true;
    a.applyCut({0, 0, 0}, {10, 0, 0}, beam, 0.07);
    EXPECT_LT(a.heightAt(5, 0), -1.0);
    EXPECT_GT(a.throughCells(), 0u);
    // Marcador: una traza apenas visible, mucho menos que la quemadura del láser.
    MaterialMap b;
    b.init(-1, -1, 11, 1);
    SimToolShape pen = beam;
    pen.through = false;
    pen.markDepth = 0.01;
    b.applyCut({0, 0, 0}, {10, 0, 0}, pen, 0.07);
    EXPECT_NEAR(b.heightAt(5, 0), -0.01, 1e-6);
    EXPECT_EQ(b.throughCells(), 0u);
    // Dosificar u otra operación que no saca material: no cambia nada.
    MaterialMap c;
    c.init(-1, -1, 11, 1);
    SimToolShape paste = pen;
    paste.markDepth = 0.0;
    c.applyCut({0, 0, 0}, {10, 0, 0}, paste, 0.07);
    EXPECT_EQ(c.heightAt(5, 0), 0.0);
    EXPECT_EQ(c.touchedCells(), 0u);
}

TEST(MaterialRemoval, DirtyRectangleCoversWhatChanged) {
    MaterialMap m;
    m.init(0, 0, 20, 20);
    m.clearDirty();
    EXPECT_TRUE(m.dirty().empty());
    m.applyCut({5, 5, -0.5}, {6, 5, -0.5}, flat(0.5), 0.05);
    const auto r = m.dirty();
    ASSERT_FALSE(r.empty());
    EXPECT_LE(r.i0, static_cast<int>((5 - 0.25 - m.minX()) / m.cell()) + 1);
    EXPECT_GE(r.i1, static_cast<int>((6 + 0.2 - m.minX()) / m.cell()) - 1);
    EXPECT_LT(r.i1 - r.i0, 40);  // no es todo el mapa
    m.clearDirty();
    m.applyCut({5, 5, -0.2}, {6, 5, -0.2}, flat(0.5), 0.05);  // más superficial: no cambia nada
    EXPECT_TRUE(m.dirty().empty());
}

TEST(MaterialSimulation, FollowsTheTimeAndRewinds) {
    GcodeSimulation g;
    g.load("(Preprocessor Geometry: default)\nG21\nG90\nG00 Z2\nG00 X0 Y0\nG01 Z-0.5 F600\nG01 X10 Y0 F60\nG00 Z2\n");
    ASSERT_FALSE(g.empty());
    MaterialSimulation ms;
    ms.setup(&g, always(flat(1.0)));
    ASSERT_TRUE(ms.ready());
    std::size_t k = 0;  // el tramo G01 hasta X10
    for (std::size_t i = 0; i < g.segments().size(); ++i)
        if (g.segments()[i].b.x == 10.0 && g.segments()[i].cutting) k = i;
    ASSERT_GT(k, 0u);
    const double tCut0 = g.segments()[k].t0;
    ASSERT_GT(g.segments()[k].t1 - tCut0, 9.0);
    ms.advanceTo(tCut0 + 5.0);  // a mitad del corte (10 mm a F60: 10 s)
    EXPECT_NEAR(ms.map().heightAt(2.0, 0), -0.5, 1e-6);
    EXPECT_EQ(ms.map().heightAt(8.0, 0), 0.0);
    ms.advanceTo(tCut0 + 7.0);
    EXPECT_NEAR(ms.map().heightAt(6.0, 0), -0.5, 1e-6);
    EXPECT_EQ(ms.map().heightAt(8.0, 0), 0.0);
    ms.advanceTo(g.totalTime());
    EXPECT_NEAR(ms.map().heightAt(9.0, 0), -0.5, 1e-6);
    // Hacia atrás se rehace desde cero.
    ms.advanceTo(tCut0 + 1.0);
    EXPECT_EQ(ms.map().heightAt(6.0, 0), 0.0);
    EXPECT_NEAR(ms.map().heightAt(0.5, 0), -0.5, 1e-6);
    ms.advanceTo(0.0);
    EXPECT_EQ(ms.map().touchedCells(), 0u);
}

TEST(MaterialSimulation, RealEdgeCutsRingGoesThroughAndTheInsideStays) {
    GcodeSimulation g;
    g.load(readFile(std::string(FLATCAM_TEST_DATA_DIR) + "/DosCau_PPal-Edge_Cuts.nc"));
    ASSERT_FALSE(g.empty());
    MaterialSimulation ms;
    MaterialSettings st;
    st.thickness = 1.6;  // el contorno corta a -4,5: atraviesa
    ms.setup(&g, always(flat(1.2)), st);
    ms.advanceTo(g.totalTime());
    EXPECT_GT(ms.map().throughCells(), 1000u);
    EXPECT_EQ(ms.map().heightAt(0.0, 0.0), 0.0);        // el centro de la placa queda entero
    // Cruzando la placa por el medio hay un lado cortado de lado a lado a cada extremo.
    auto crossesRing = [&](double from, double to) {
        for (double x = from; x <= to; x += 0.05)
            if (ms.map().heightAt(x, 0.0) <= -1.6 + 1e-6) return true;
        return false;
    };
    EXPECT_TRUE(crossesRing(-40, -34));
    EXPECT_TRUE(crossesRing(34, 40));
    EXPECT_LE(ms.map().throughCells(), ms.map().touchedCells());
}

TEST(MaterialSimulation, RealLaserFileBurnsFastEnough) {
    GcodeSimulation g;
    g.load(readFile(std::string(FLATCAM_TEST_DATA_DIR) + "/DosCau_PPal-B_Cu.nc"));
    ASSERT_FALSE(g.empty());
    SimToolShape l;
    l.kind = SimToolKind::Laser;
    l.diameter = 0.1;
    MaterialSimulation ms;
    ms.setup(&g, always(l));
    const auto t0 = std::chrono::steady_clock::now();
    ms.advanceTo(g.totalTime());
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    EXPECT_GT(ms.map().touchedCells(), 100000u);
    EXPECT_EQ(ms.map().throughCells(), 0u);
    EXPECT_LT(secs, 8.0) << "500.000 líneas de láser tardaron " << secs << " s";
    // Volver al medio rehace todo: el costo es del mismo orden.
    const auto t1 = std::chrono::steady_clock::now();
    ms.advanceTo(g.totalTime() * 0.5);
    const double back = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
    EXPECT_LT(back, 8.0);
    EXPECT_GT(ms.map().touchedCells(), 10000u);
}

TEST(MaterialInk, AMarkerLeavesInkOnlyWhereItDrewAndKeepsTheSurface) {
    MaterialMap map;
    map.init(0, 0, 20, 10);
    SimToolShape marker;
    marker.kind = SimToolKind::Laser;
    marker.diameter = 0.5;
    marker.markDepth = 0.0;
    marker.paint = true;
    map.applyCut({2, 5, 0}, {18, 5, 0}, marker, 0.05);
    const int i = static_cast<int>((10 - map.minX()) / map.cell());
    EXPECT_TRUE(map.inked(i, static_cast<int>((5 - map.minY()) / map.cell())));
    EXPECT_FALSE(map.inked(i, static_cast<int>((8 - map.minY()) / map.cell())));
    EXPECT_NEAR(map.heightAt(10, 5), 0.0, 1e-9);  // no saca material
    map.reset();
    EXPECT_FALSE(map.inked(i, static_cast<int>((5 - map.minY()) / map.cell())));
}
