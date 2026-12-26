// Diccionario de comandos de código G: búsqueda, partido de líneas y que cubra todo lo que escriben los postprocesadores.
#include <gtest/gtest.h>

#include <set>

#include "cam/GcodeDictionary.h"
#include "cam/generated/GcodeUsage.h"

using namespace flatcam;
using Kind = GcodeToken::Kind;

namespace {
const GcodeDictionary& dict() { return GcodeDictionary::instance(); }

std::vector<std::pair<Kind, std::string>> kinds(const std::string& line) {
    std::vector<std::pair<Kind, std::string>> r;
    for (const GcodeToken& t : GcodeDictionary::tokenize(line)) r.emplace_back(t.kind, t.text);
    return r;
}
}  // namespace

TEST(GcodeDictionary, FindsACommandByAnySpelling) {
    for (const char* w : {"G01", "G1", "g1", "G001", "g01"}) {
        ASSERT_NE(dict().find(w), nullptr) << w;
        EXPECT_EQ(dict().find(w)->id, "G1");
    }
    EXPECT_EQ(dict().find("M03")->id, "M3");
    EXPECT_EQ(dict().find("M5")->id, "M5");
    EXPECT_EQ(dict().find("G91.1")->id, "G91.1");
    EXPECT_EQ(dict().find("PU;")->id, "PU");
    EXPECT_EQ(dict().find("!MC1")->id, "!MC");
    EXPECT_EQ(dict().find(";;^IN;")->id, "^IN");
    EXPECT_EQ(dict().find("T12")->id, "T");
    EXPECT_EQ(dict().find("Z60.0,-90.0,80.0;")->id, "RZ");
    EXPECT_EQ(dict().find("G9999"), nullptr);
    EXPECT_EQ(dict().find(""), nullptr);
}

TEST(GcodeDictionary, TheExampleOfTheRequestIsDescribed) {
    const GcodeCommand* g1 = dict().find("G01");
    ASSERT_NE(g1, nullptr);
    EXPECT_NE(g1->detail.find("absolute or relative"), std::string::npos);
    EXPECT_NE(g1->detail.find("G90 or G91"), std::string::npos);
    for (char l : {'X', 'Y', 'Z', 'F'}) EXPECT_NE(GcodeDictionary::param(*g1, l), nullptr) << l;
    EXPECT_EQ(GcodeDictionary::param(*g1, 'Q'), nullptr);
    EXPECT_NE(GcodeDictionary::param(*g1, 'x'), nullptr);  // sin distinguir mayúsculas
}

TEST(GcodeDictionary, TokenizesLines) {
    const auto t = kinds("G01 X1.6201 Y-2.9507 F500.00");
    ASSERT_EQ(t.size(), 4u);
    EXPECT_EQ(t[0], (std::pair<Kind, std::string>{Kind::Command, "G01"}));
    EXPECT_EQ(t[1], (std::pair<Kind, std::string>{Kind::Param, "X1.6201"}));
    EXPECT_EQ(t[2], (std::pair<Kind, std::string>{Kind::Param, "Y-2.9507"}));
    EXPECT_EQ(t[3], (std::pair<Kind, std::string>{Kind::Param, "F500.00"}));

    EXPECT_EQ(kinds("(TOOL DIAMETER: 1.2 mm)").at(0).first, Kind::Comment);
    EXPECT_EQ(kinds(";TOOL DIAMETER").at(0).first, Kind::Comment);
    const auto c = kinds("G01 X1 ; move to X1");
    ASSERT_EQ(c.size(), 3u);
    EXPECT_EQ(c[2].first, Kind::Comment);

    // HPGL y Roland: el ';' termina la orden, no abre un comentario.
    EXPECT_EQ(kinds("PU;"), (std::vector<std::pair<Kind, std::string>>{{Kind::Command, "PU;"}}));
    EXPECT_EQ(kinds("PA60.0000,-90.0000;").at(0).first, Kind::Command);
    EXPECT_EQ(kinds("V15.0;"), (std::vector<std::pair<Kind, std::string>>{{Kind::Command, "V15.0;"}}));
    EXPECT_EQ(kinds("Z60.0,-90.0,80.0;").at(0).first, Kind::Command);
    EXPECT_EQ(kinds(";;^IN;"), (std::vector<std::pair<Kind, std::string>>{{Kind::Command, ";;^IN;"}}));
    EXPECT_EQ(kinds("^PA;").at(0).first, Kind::Command);
    EXPECT_EQ(kinds("!MC1").at(0).first, Kind::Command);

    // ISEL.
    const auto w = kinds("WAIT 1000000");
    ASSERT_EQ(w.size(), 2u);
    EXPECT_EQ(w[0].first, Kind::Command);
    EXPECT_EQ(w[1].first, Kind::Number);
    const auto s = kinds("SPINDLE CW RPM1000");
    ASSERT_EQ(s.size(), 3u);
    EXPECT_EQ(s[0].first, Kind::Command);
    EXPECT_EQ(s[1].first, Kind::Param);
    EXPECT_EQ(kinds("FASTABS X1500 Y-2250").size(), 3u);

    // T, F y S solos son comandos; con un G o M son parámetros... salvo la T, que sigue siendo comando.
    EXPECT_EQ(kinds("T1").at(0).first, Kind::Command);
    EXPECT_EQ(kinds("F75.00").at(0).first, Kind::Command);
    EXPECT_EQ(kinds("M03 S1000.0").at(1).first, Kind::Param);
    EXPECT_EQ(kinds("T1 M06").at(0).first, Kind::Command);
    EXPECT_EQ(kinds("X1 Y2").at(0).first, Kind::Param);
    EXPECT_EQ(kinds("@pause Change tool").at(0).first, Kind::Command);
    EXPECT_TRUE(GcodeDictionary::tokenize("").empty());
    EXPECT_TRUE(GcodeDictionary::tokenize("   ").empty());
}

TEST(GcodeDictionary, TokenPositionsCoverTheirText) {
    const std::string line = "G01 X1.5  Y-2 ; nota";
    for (const GcodeToken& t : GcodeDictionary::tokenize(line)) EXPECT_EQ(line.substr(t.start, t.length), t.text);
}

TEST(GcodeDictionary, ModalCoordinatesBelongToThePreviousMove) {
    const std::vector<std::string> lines = {"G90", "G01 X1 Y1 F100", "X2 Y2", "M05", "X5"};
    EXPECT_EQ(dict().governingCommand(lines, 2)->id, "G1");
    EXPECT_EQ(dict().governingCommand(lines, 1)->id, "G1");
    EXPECT_EQ(dict().governingCommand(lines, 0)->id, "G90");
    EXPECT_EQ(dict().governingCommand(lines, 3)->id, "M5");
    EXPECT_EQ(dict().governingCommand(lines, 4)->id, "G1");  // sigue siendo el último movimiento
    EXPECT_EQ(dict().governingCommand({"X1"}, 0), nullptr);   // no hay movimiento antes
    EXPECT_EQ(dict().governingCommand(lines, 99), nullptr);
}

TEST(GcodeDictionary, PrefixCompletion) {
    const auto g = dict().withPrefix("g");
    ASSERT_FALSE(g.empty());
    for (const GcodeCommand* c : g) EXPECT_EQ(c->id[0], 'G') << c->id;
    const auto m1 = dict().withPrefix("M1");
    std::set<std::string> ids;
    for (const GcodeCommand* c : m1) ids.insert(c->id);
    EXPECT_TRUE(ids.count("M106") && ids.count("M107") && ids.count("M110") && ids.count("M111"));
    EXPECT_TRUE(dict().withPrefix("Q").empty());
    EXPECT_GT(dict().withPrefix("").size(), 40u);
}

TEST(GcodeDictionary, EveryCommandIsFullyDescribed) {
    std::set<std::string> ids, spellings;
    for (const GcodeCommand& c : dict().commands()) {
        EXPECT_TRUE(ids.insert(c.id).second) << "id repetido " << c.id;
        EXPECT_FALSE(c.spellings.empty()) << c.id;
        for (const std::string& s : c.spellings) EXPECT_TRUE(spellings.insert(s).second) << "escritura repetida " << s;
        EXPECT_FALSE(c.group.empty()) << c.id;
        EXPECT_FALSE(c.title.empty()) << c.id;
        EXPECT_FALSE(c.summary.empty()) << c.id;
        EXPECT_GT(c.detail.size(), 40u) << c.id;
        EXPECT_FALSE(c.syntax.empty()) << c.id;
        EXPECT_FALSE(c.example.empty()) << c.id;
        for (const GcodeParam& p : c.params) {
            EXPECT_FALSE(p.name.empty()) << c.id << " " << p.letter;
            EXPECT_GT(p.desc.size(), 10u) << c.id << " " << p.letter;
        }
    }
    const auto groups = dict().groups();
    for (const GcodeCommand& c : dict().commands())
        EXPECT_NE(std::find(groups.begin(), groups.end(), c.group), groups.end()) << c.group;
}

TEST(GcodeDictionary, ExamplesTokenizeIntoTheirOwnCommand) {
    for (const GcodeCommand& c : dict().commands()) {
        if (c.id == "(" || c.id == ";") continue;
        const auto toks = GcodeDictionary::tokenize(c.example);
        ASSERT_FALSE(toks.empty()) << c.id;
        const GcodeToken* cmd = nullptr;
        for (const GcodeToken& t : toks)
            if (t.kind == Kind::Command) {
                cmd = &t;
                break;
            }
        ASSERT_NE(cmd, nullptr) << c.id << ": " << c.example;
        ASSERT_NE(cmd->command, nullptr) << c.id << ": " << c.example;
        // "T1 M06" empieza por la T: alcanza con que el comando propio aparezca en la línea.
        bool found = false;
        for (const GcodeToken& t : toks) found = found || (t.command && t.command->id == c.id);
        EXPECT_TRUE(found) << c.id << ": " << c.example;
    }
}

TEST(GcodeDictionary, EverythingThePostprocessorsWriteIsDescribed) {
    for (const auto& u : gcode_usage::kUsage) {
        if (std::string(u.id) == "Z") continue;  // la Z suelta de line_xyz es una coordenada, no un comando
        EXPECT_NE(dict().findById(u.id), nullptr) << "falta describir " << u.id;
    }
    // Y los postprocesadores que lo escriben quedan anotados en cada comando.
    EXPECT_FALSE(dict().find("G01")->postprocessors.empty());
    ASSERT_EQ(dict().find("FASTABS")->postprocessors.size(), 1u);
    EXPECT_EQ(dict().find("FASTABS")->postprocessors[0], "ISEL_ICP_CNC");
    EXPECT_TRUE(dict().find("G02")->postprocessors.empty());  // FlatCAM no escribe arcos
}
