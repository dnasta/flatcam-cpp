// Mapa de alturas aplicado al G-code (AGENTS.md 15.1): cuentas conocidas, sin original contra el cual comparar.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "cam/GcodeSimulation.h"
#include "cam/HeightMap.h"

using namespace flatcam;

namespace {

// Plano h = 0,01 x + 0,02 y en una grilla de 2 x 2 de 0 a 10.
HeightMap plane(HeightInterpolation m = HeightInterpolation::Bilinear) {
    std::vector<HeightSample> s;
    for (double y : {0.0, 10.0})
        for (double x : {0.0, 10.0}) s.push_back({{x, y}, 0.01 * x + 0.02 * y});
    return HeightMap(s, m);
}

std::vector<std::string> lines(const std::string& t) {
    std::vector<std::string> v;
    std::stringstream ss(t);
    std::string l;
    while (std::getline(ss, l)) v.push_back(l);
    return v;
}

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

}  // namespace

TEST(HeightMap, BilinearIsExactOnAPlaneAndClampsOutside) {
    const HeightMap m = plane();
    EXPECT_TRUE(m.isGrid());
    EXPECT_NEAR(m.at(5, 5), 0.15, 1e-12);
    EXPECT_NEAR(m.at(2.5, 7.5), 0.025 + 0.15, 1e-12);
    EXPECT_NEAR(m.at(10, 10), 0.3, 1e-12);
    EXPECT_NEAR(m.at(-50, -50), 0.0, 1e-12);   // no extrapola: el borde más cercano
    EXPECT_NEAR(m.at(100, 100), 0.3, 1e-12);
}

TEST(HeightMap, NearestTakesTheClosestPointAndNonGridFallsBackToInverseDistance) {
    const HeightMap n = plane(HeightInterpolation::Nearest);
    EXPECT_NEAR(n.at(1, 1), 0.0, 1e-12);
    EXPECT_NEAR(n.at(9, 9), 0.3, 1e-12);
    std::vector<HeightSample> s = {{{0, 0}, 0.0}, {{10, 0}, 1.0}, {{5, 8}, 0.5}};  // 3 puntos: no es una grilla
    const HeightMap irr(s, HeightInterpolation::Bilinear);
    EXPECT_FALSE(irr.isGrid());
    EXPECT_NEAR(irr.at(10, 0), 1.0, 1e-12);          // sobre un punto: su altura
    EXPECT_GT(irr.at(7, 2), 0.0);
    EXPECT_LT(irr.at(7, 2), 1.0);
    EXPECT_NEAR(HeightMap().at(1, 1), 0.0, 1e-12);   // vacío
}

TEST(HeightMap, LongCutIsSplitAndEachSegmentCarriesItsHeight) {
    const std::string g = "G21\nG90\nG00 Z2.0\nG00 X0 Y0\nG01 Z-0.1 F100\nG01 X10.0 Y0.0\n";
    const HeightMap m = plane();  // h(x, 0) = 0,01 x
    const auto r = applyHeightMap(g, m, 1.0);
    const auto v = lines(r.text);
    // G00 Z2.0 en (0,0 desconocido): sin posición X,Y no se compensa; el resto sí.
    EXPECT_EQ(v[2], "G00 Z2.0");
    EXPECT_EQ(v[3], "G00 X0 Y0");
    EXPECT_EQ(v[4], "G01 Z-0.1000 F100");           // h(0,0) = 0
    ASSERT_EQ(v.size(), 6u + 9u);                    // el último G01 pasa a 10 tramos
    for (int k = 1; k <= 10; ++k) {
        char want[64];
        std::snprintf(want, sizeof want, "G01 X%.4f Y0.0000 Z%.4f", double(k), std::fabs(-0.1 + 0.01 * k) < 1e-9 ? 0.0 : -0.1 + 0.01 * k);
        EXPECT_EQ(v[5 + k - 1], want) << k;
    }
    EXPECT_EQ(r.segmentsAdded, 9);
    EXPECT_EQ(r.arcsSkipped, 0);
}

TEST(HeightMap, RapidsWithZGetTheHeightAtTheTargetAndXyOnlyRapidsAreUntouched) {
    const std::string g = "G00 X5 Y5\nG00 Z2.0\nG00 X10 Y10\nG00 X0 Y0 Z3.0\n";
    const auto v = lines(applyHeightMap(g, plane(), 1.0).text);
    EXPECT_EQ(v[0], "G00 X5 Y5");
    EXPECT_EQ(v[1], "G00 Z2.1500");                  // h(5,5) = 0,15
    EXPECT_EQ(v[2], "G00 X10 Y10");
    EXPECT_EQ(v[3], "G00 X0.0000 Y0.0000 Z3.0000");  // h(0,0) = 0
}

TEST(HeightMap, ModalLinesCommentsCrLfAndForeignLinesAreKept) {
    const std::string g = "(header)\r\nM3 S300\r\nG01 X0 Y0 Z-1 F50 (down)\r\nX4 Y0\r\nG04 P1\r\nG43 Z5\r\nM5\r\n";
    const auto r = applyHeightMap(g, plane(), 2.0);
    const auto v = lines(r.text);
    EXPECT_EQ(v[0], "(header)\r");
    EXPECT_EQ(v[1], "M3 S300\r");
    EXPECT_EQ(v[2], "G01 X0.0000 Y0.0000 Z-1.0000 F50 (down)\r");
    EXPECT_EQ(v[3], "G01 X2.0000 Y0.0000 Z-0.9800\r");   // la línea modal "X4 Y0" se parte en 2 tramos
    EXPECT_EQ(v[4], "G01 X4.0000 Y0.0000 Z-0.9600\r");
    EXPECT_EQ(v[5], "G04 P1\r");
    EXPECT_EQ(v[6], "G43 Z5\r");                         // G43 no es un movimiento
    EXPECT_EQ(v[7], "M5\r");
}

TEST(HeightMap, ArcsAndIncrementalModeAreCountedAndNotCompensated) {
    const std::string g = "G01 X0 Y0 Z-1\nG02 X5 Y5 I2 J0\nG91\nG01 X1 Y1 Z-0.1\nG90\nG01 X3 Y3 Z-1\n";
    const auto r = applyHeightMap(g, plane(), 1.0);
    const auto v = lines(r.text);
    EXPECT_EQ(r.arcsSkipped, 1);
    EXPECT_TRUE(r.relativeSeen);
    EXPECT_EQ(v[1], "G02 X5 Y5 I2 J0");
    EXPECT_EQ(v[3], "G01 X1 Y1 Z-0.1");
    // Después de G91 se pierde la posición: el primer G01 absoluto no se parte, pero sí se compensa su Z.
    EXPECT_EQ(v.back(), "G01 X3.0000 Y3.0000 Z-0.9100");
}

TEST(HeightMap, EmptyMapOrBadSegmentLeavesTheTextAlone) {
    const std::string g = "G01 X1 Y1 Z-1\n";
    EXPECT_EQ(applyHeightMap(g, HeightMap(), 1.0).text, g);
    EXPECT_EQ(applyHeightMap(g, plane(), 0.0).text, g);
    EXPECT_EQ(applyHeightMap(g, plane(), std::nan("")).text, g);
}

TEST(HeightMap, FlatMapOnTheRealContourShiftsOnlyZ) {
    const std::string dir = std::string(FLATCAM_TEST_DATA_DIR) + "/";
    const std::string src = readFile(dir + "DosCau_PPal-Edge_Cuts.nc");
    ASSERT_FALSE(src.empty());
    std::vector<HeightSample> s;
    for (double y : {-50.0, 50.0})
        for (double x : {-50.0, 50.0}) s.push_back({{x, y}, 0.25});
    const auto r = applyHeightMap(src, HeightMap(s, HeightInterpolation::Bilinear), 1.0);
    EXPECT_GT(r.linesChanged, 0);
    GcodeSimulation a, b;
    a.load(src);
    b.load(r.text);
    ASSERT_FALSE(a.empty());
    ASSERT_FALSE(b.empty());
    EXPECT_NEAR(a.boundsMin().x, b.boundsMin().x, 1e-3);
    EXPECT_NEAR(a.boundsMax().x, b.boundsMax().x, 1e-3);
    EXPECT_NEAR(a.boundsMin().y, b.boundsMin().y, 1e-3);
    EXPECT_NEAR(a.boundsMax().y, b.boundsMax().y, 1e-3);
    EXPECT_NEAR(b.boundsMin().z - a.boundsMin().z, 0.25, 1e-3);
    EXPECT_NEAR(b.boundsMax().z - a.boundsMax().z, 0.25, 1e-3);
    EXPECT_NEAR(b.cuttingDistance(), a.cuttingDistance(), a.cuttingDistance() * 1e-3);
}

TEST(HeightMap, TiltedMapOnTheRealContourKeepsTheXyPathAndAddsTheHeights) {
    const std::string dir = std::string(FLATCAM_TEST_DATA_DIR) + "/";
    const std::string src = readFile(dir + "DosCau_PPal-Edge_Cuts.nc");
    const HeightMap m = [] {
        std::vector<HeightSample> s;
        for (double y : {-50.0, 50.0})
            for (double x : {-50.0, 50.0}) s.push_back({{x, y}, 0.001 * x});  // inclinado 1 micra por mm
        return HeightMap(s, HeightInterpolation::Bilinear);
    }();
    const auto r = applyHeightMap(src, m, 1.0);
    GcodeSimulation a, b;
    a.load(src);
    b.load(r.text);
    // Descontada la altura, la Z de cada tramo de corte queda dentro del rango de Z del original.
    double zmin = 1e9, zmax = -1e9;
    for (const auto& seg : a.segments()) {
        zmin = std::min({zmin, seg.a.z, seg.b.z});
        zmax = std::max({zmax, seg.a.z, seg.b.z});
    }
    const auto& sb = b.segments();
    ASSERT_FALSE(sb.empty());
    int checked = 0;
    double zAtLeft = 1e9, zAtRight = 1e9, xLeft = 0, xRight = 0;
    for (const auto& seg : sb) {
        if (!seg.cutting) continue;
        const double nominal = seg.b.z - m.at(seg.b.x, seg.b.y);
        EXPECT_GE(nominal, zmin - 1e-3);
        EXPECT_LE(nominal, zmax + 1e-3);
        if (seg.b.x < -30 && seg.b.z < zAtLeft) { zAtLeft = seg.b.z; xLeft = seg.b.x; }
        if (seg.b.x > 30 && seg.b.z < zAtRight) { zAtRight = seg.b.z; xRight = seg.b.x; }
        ++checked;
    }
    EXPECT_NEAR(zAtRight - zAtLeft, 0.001 * (xRight - xLeft), 2e-3);  // la inclinación se nota
    EXPECT_GT(checked, 100);
}
