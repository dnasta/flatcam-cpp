// Tests de la lectura y escritura de proyectos de FlatCAM (.FlatPrj).
#include <gtest/gtest.h>

#include <cstdio>
#include <filesystem>

#include <lzma.h>

#include <fstream>
#include <sstream>
#include <cstdint>

#include "core/Shape.h"
#include "io/ProjectFile.h"

using namespace flatcam;

namespace {

const std::string kProject = std::string(FLATCAM_TEST_DATA_DIR) + "/luz_de_noche/luz_de_noche_reducido.FlatPrj";

/// El JSON tal como lo escribió Python, descomprimido directamente con liblzma.
std::string pythonText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string packed = ss.str();
    std::string out(16u << 20, '\0');
    std::size_t inPos = 0, outPos = 0;
    uint64_t memlimit = UINT64_MAX;
    if (lzma_stream_buffer_decode(&memlimit, 0, nullptr, reinterpret_cast<const uint8_t*>(packed.data()), &inPos,
                                  packed.size(), reinterpret_cast<uint8_t*>(out.data()), &outPos, out.size()) != LZMA_OK)
        return {};
    out.resize(outPos);
    return out;
}

}  // namespace

TEST(ProjectFile, ParsesValuesLikePython) {
    JsonValue v;
    std::string err;
    // El texto va en una variable: el preprocesador tradicional de MSVC no acepta un literal crudo dentro de un macro.
    const std::string json =
        R"({"a": [1, -3.400000000000001, 2e-05, true, false, null, NaN, -Infinity], "s": "\u00e1\"\\\n\ud83d\ude00", "o": {}})";
    ASSERT_TRUE(ProjectFile::parse(json, v, err)) << err;
    const JsonValue& a = v["a"];
    ASSERT_EQ(a.items().size(), 8u);
    EXPECT_TRUE(a.items()[0].isInteger());
    EXPECT_FALSE(a.items()[1].isInteger());
    EXPECT_EQ(a.items()[1].text(), "-3.400000000000001");
    EXPECT_DOUBLE_EQ(a.items()[1].toDouble(), -3.400000000000001);
    EXPECT_DOUBLE_EQ(a.items()[2].toDouble(), 2e-05);
    EXPECT_TRUE(a.items()[3].toBool());
    EXPECT_TRUE(a.items()[5].isNull());
    EXPECT_TRUE(std::isnan(a.items()[6].toDouble()));
    EXPECT_TRUE(std::isinf(a.items()[7].toDouble()));
    EXPECT_EQ(v["s"].text(), "\xC3\xA1\"\\\n\xF0\x9F\x98\x80");
    EXPECT_TRUE(v["o"].isObject());
    EXPECT_FALSE(ProjectFile::parse("{\"a\": [1, 2}", v, err));
    EXPECT_NE(err.find("JSON"), std::string::npos);
}

TEST(ProjectFile, DumpsLikePythonJsonDumpsIndent2SortKeys) {
    // json.dumps({"b": [1, 2.5, {"z": None, "a": "ñ"}], "a": {}, "c": [], "d": True}, indent=2, sort_keys=True)
    JsonValue v = JsonValue::object();
    JsonValue b = JsonValue::array();
    b.push(JsonValue::integer(1));
    b.push(JsonValue::real(2.5));
    JsonValue inner = JsonValue::object();
    inner.set("z", JsonValue());
    inner.set("a", JsonValue::string("\xC3\xB1"));
    b.push(inner);
    v.set("b", b);
    v.set("a", JsonValue::object());
    v.set("c", JsonValue::array());
    v.set("d", JsonValue::boolean(true));
    EXPECT_EQ(ProjectFile::dump(v),
              "{\n  \"a\": {},\n  \"b\": [\n    1,\n    2.5,\n    {\n      \"a\": \"\\u00f1\",\n      \"z\": null\n    }\n"
              "  ],\n  \"c\": [],\n  \"d\": true\n}");
}

TEST(ProjectFile, ReadsTheUsersProjectAndSkipsWhatIsNotNeeded) {
    // Proyecto real del usuario (FlatCAM 2024.4), reducido: 3 Gerber, el Excellon, la Geometría del corte y 2 CNC Job.
    JsonValue root;
    std::string err;
    ASSERT_TRUE(ProjectFile::read(kProject, root, err)) << err;
    ASSERT_TRUE(root["objs"].isArray());
    ASSERT_EQ(root["objs"].items().size(), 7u);
    EXPECT_EQ(root["version"].text(), "2024.4");
    EXPECT_EQ(root["options"]["units"].text(), "MM");
    const JsonValue& edge = root["objs"].items()[0];
    EXPECT_EQ(edge["kind"].text(), "gerber");
    EXPECT_EQ(edge["options"]["name"].text(), "luz de noche Pascual-Edge_Cuts.gbr");
    const JsonValue& solid = edge["solid_geometry"];
    EXPECT_EQ(solid["__class__"].text(), "Shply");
    const Shape s = Shape::fromWkt(solid["__inst__"].text());
    EXPECT_FALSE(s.isEmpty());
    EXPECT_NEAR(s.bounds()->xmax, 35.025, 1e-3);

    // Salteando el G-code interpretado y la geometría de los CNC Job (solo se guarda lo demás).
    JsonValue lean;
    std::size_t skipped = 0;
    ASSERT_TRUE(ProjectFile::read(kProject, lean, err, [&](const std::vector<std::string>& path, const JsonValue& parent) {
        const bool cnc = parent["kind"].text() == "cncjob";
        const bool skip = path.back() == "gcode_parsed" || (cnc && path.back() == "solid_geometry");
        skipped += skip;
        return skip;
    })) << err;
    EXPECT_GT(skipped, 3u);
    const JsonValue& job = lean["objs"].items()[5];
    EXPECT_EQ(job["kind"].text(), "cncjob");
    EXPECT_TRUE(job["gcode_parsed"].isNull());
    EXPECT_FALSE(root["objs"].items()[5]["gcode_parsed"].isNull());
    EXPECT_EQ(job["gcode"].text(), root["objs"].items()[5]["gcode"].text());
}

TEST(ProjectFile, WritesWhatPythonWritesAndReadsItBack) {
    JsonValue root;
    std::string err;
    ASSERT_TRUE(ProjectFile::read(kProject, root, err)) << err;
    const auto dir = std::filesystem::temp_directory_path();
    const std::string plain = (dir / "flatcam_test_plain.FlatPrj").string();
    const std::string xz = (dir / "flatcam_test_xz.FlatPrj").string();
    ASSERT_TRUE(ProjectFile::write(plain, root, false, 9, err)) << err;
    ASSERT_TRUE(ProjectFile::write(xz, root, true, 6, err)) << err;
    // El texto es el mismo que escribió Python (json.dumps con indent=2 y sort_keys): se lee y se vuelve a escribir igual.
    JsonValue again;
    ASSERT_TRUE(ProjectFile::read(xz, again, err)) << err;
    EXPECT_EQ(ProjectFile::dump(again), ProjectFile::dump(root));
    std::FILE* f = std::fopen(plain.c_str(), "rb");
    ASSERT_NE(f, nullptr);
    std::string text;
    char buf[65536];
    for (std::size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) text.append(buf, n);
    std::fclose(f);
    // Byte por byte igual al JSON que escribió Python (9.426.607 bytes).
    const std::string original = pythonText(kProject);
    ASSERT_EQ(original.size(), 9426607u);
    EXPECT_TRUE(text == original);
    std::filesystem::remove(plain);
    std::filesystem::remove(xz);
}

// ---------------------------------------------------------------------------------------------------------------
// Formato compacto: las cadenas largas repetidas se escriben como {"__ref__": N}.
// ---------------------------------------------------------------------------------------------------------------

namespace {

std::size_t countOf(const std::string& text, const std::string& what) {
    std::size_t n = 0;
    for (std::size_t p = text.find(what); p != std::string::npos; p = text.find(what, p + what.size())) ++n;
    return n;
}

/// Un documento con la misma cadena larga 4 veces en lugares distintos (y otra, dos veces).
JsonValue repeatedDoc(const std::string& big, const std::string& other) {
    JsonValue root = JsonValue::object();
    root.set("a", JsonValue::string(big));
    JsonValue b = JsonValue::object();
    b.set("c", JsonValue::string(big));
    root.set("b", b);
    JsonValue d = JsonValue::array();
    d.push(JsonValue::string(big));
    d.push(JsonValue::string("corta"));
    JsonValue inner = JsonValue::object();
    inner.set("x", JsonValue::string(big));
    d.push(inner);
    root.set("d", d);
    root.set("e", JsonValue::string(other));
    root.set("f", JsonValue::string(other));
    return root;
}

}  // namespace

TEST(ProjectFileCompact, RepeatedLongStringsBecomeReferencesAndComeBack) {
    const std::string big(5000, 'x'), other(4096, 'y');
    const JsonValue root = repeatedDoc(big, other);
    const std::string plain = ProjectFile::dump(root);
    const std::string compact = ProjectFile::dump(root, true, true);
    EXPECT_EQ(countOf(plain, "__ref__"), 0u);
    EXPECT_EQ(countOf(compact, "\"__ref__\": 0"), 3u);  // a es la primera (0); b.c, d[0] y d[2].x son referencias
    EXPECT_EQ(countOf(compact, "\"__ref__\": 1"), 1u);  // f -> e
    EXPECT_LT(compact.size(), plain.size() / 2);
    JsonValue back;
    std::string err;
    ASSERT_TRUE(ProjectFile::parse(compact, back, err)) << err;
    EXPECT_EQ(ProjectFile::dump(back), plain);
    // Comparten la memoria: no hay cuatro copias.
    EXPECT_EQ(&back["a"].text(), &back["b"]["c"].text());
    EXPECT_EQ(&back["a"].text(), &back["d"].items()[0].text());
    EXPECT_EQ(&back["a"].text(), &back["d"].items()[2]["x"].text());
    EXPECT_EQ(&back["e"].text(), &back["f"].text());
    // Un valor compartido se copia sin duplicar el texto.
    const JsonValue copy = back["a"];
    EXPECT_EQ(&copy.text(), &back["a"].text());
}

TEST(ProjectFileCompact, ReferencesToStringsInDiscardedPartsStillResolve) {
    const std::string big(6000, 'q'), other(4500, 'r');
    const JsonValue root = repeatedDoc(big, other);
    const std::string compact = ProjectFile::dump(root, true, true);
    JsonValue lean;
    std::string err;
    // Se descartan la primera aparición ("a") y "e" (la primera de la otra): las referencias de después las necesitan.
    const JsonSkipFn skip = [](const std::vector<std::string>& path, const JsonValue&) {
        return path.size() == 1 && (path[0] == "a" || path[0] == "e");
    };
    ASSERT_TRUE(ProjectFile::parse(compact, lean, err, skip)) << err;
    EXPECT_TRUE(lean["a"].isNull());
    EXPECT_TRUE(lean["e"].isNull());
    EXPECT_EQ(lean["b"]["c"].text(), big);
    EXPECT_EQ(lean["d"].items()[2]["x"].text(), big);
    EXPECT_EQ(lean["f"].text(), other);
    // Y lo que se descarta en el medio no desordena los ordinales.
    const JsonSkipFn skipMiddle = [](const std::vector<std::string>& path, const JsonValue&) {
        return path.size() == 2 && path[0] == "b";
    };
    JsonValue lean2;
    ASSERT_TRUE(ProjectFile::parse(compact, lean2, err, skipMiddle)) << err;
    EXPECT_EQ(lean2["d"].items()[0].text(), big);
    EXPECT_EQ(lean2["f"].text(), other);
}

TEST(ProjectFileCompact, OrdinalsCountTheEscapedLengthWithNonAscii) {
    // 1400 "é" miden 2800 bytes en memoria pero 8400 escritos (\u00e9): entran en el registro; una de 300 no.
    std::string accents, shortAccents;
    for (int i = 0; i < 1400; ++i) accents += "\xC3\xA9";
    for (int i = 0; i < 300; ++i) shortAccents += "\xC3\xA9";
    const std::string big(4096, 'z');
    JsonValue root = JsonValue::object();
    root.set("a", JsonValue::string(accents));
    root.set("b", JsonValue::string(shortAccents));
    root.set("c", JsonValue::string(shortAccents));
    root.set("d", JsonValue::string(big));
    root.set("e", JsonValue::string(accents));
    root.set("f", JsonValue::string(big));
    const std::string compact = ProjectFile::dump(root, true, true);
    EXPECT_EQ(countOf(compact, "__ref__"), 2u);  // e -> a (0) y f -> d (1); b y c son cortas
    JsonValue back;
    std::string err;
    ASSERT_TRUE(ProjectFile::parse(compact, back, err)) << err;
    EXPECT_EQ(ProjectFile::dump(back), ProjectFile::dump(root));
    EXPECT_EQ(back["e"].text(), accents);
    EXPECT_EQ(back["f"].text(), big);
}

TEST(ProjectFileCompact, SmallDocumentsAndOldFilesAreUnchanged) {
    JsonValue root;
    std::string err;
    ASSERT_TRUE(ProjectFile::read(kProject, root, err)) << err;
    // El modo compatible escribe exactamente lo de siempre (9.426.607 bytes, como Python).
    EXPECT_EQ(ProjectFile::dump(root, true, false).size(), 9426607u);
    EXPECT_EQ(ProjectFile::dump(root, true, false), pythonText(kProject));
    // Sin cadenas largas repetidas, el compacto es idéntico.
    JsonValue small = JsonValue::object();
    small.set("k", JsonValue::string("corta"));
    small.set("l", JsonValue::string(std::string(4095, 'a')));
    small.set("m", JsonValue::string(std::string(4095, 'a')));
    EXPECT_EQ(ProjectFile::dump(small, true, true), ProjectFile::dump(small, true, false));
    // El proyecto real guardado compacto y vuelto a leer da el mismo documento, en menos bytes.
    const std::string compact = ProjectFile::dump(root, true, true);
    EXPECT_LE(compact.size(), 9426607u);
    JsonValue back;
    ASSERT_TRUE(ProjectFile::parse(compact, back, err)) << err;
    EXPECT_EQ(ProjectFile::dump(back), ProjectFile::dump(root));
    // Un archivo viejo con una cadena larga repetida (sin referencias) se lee tal cual.
    const std::string old = ProjectFile::dump(repeatedDoc(std::string(5000, 'x'), std::string(4200, 'y')));
    JsonValue oldBack;
    ASSERT_TRUE(ProjectFile::parse(old, oldBack, err)) << err;
    EXPECT_EQ(ProjectFile::dump(oldBack), old);
}

TEST(ProjectFileCompact, WritesToDiskCompressedAndPlain) {
    const std::string big(20000, 'w');
    const JsonValue root = repeatedDoc(big, std::string(4100, 'v'));
    const auto dir = std::filesystem::temp_directory_path();
    const std::string a = (dir / "flatcam_test_compact_a.FlatPrj").string();
    const std::string b = (dir / "flatcam_test_compact_b.FlatPrj").string();
    std::string err;
    ASSERT_TRUE(ProjectFile::write(a, root, false, 3, err, false)) << err;
    ASSERT_TRUE(ProjectFile::write(b, root, false, 3, err, true)) << err;
    EXPECT_LT(std::filesystem::file_size(b), std::filesystem::file_size(a) / 2);
    ASSERT_TRUE(ProjectFile::write(b, root, true, 3, err, true)) << err;  // comprimido
    JsonValue back;
    ASSERT_TRUE(ProjectFile::read(b, back, err)) << err;
    EXPECT_EQ(ProjectFile::dump(back), ProjectFile::dump(root));
    std::filesystem::remove(a);
    std::filesystem::remove(b);
}

TEST(ProjectFileCompact, BadReferencesAreErrors) {
    JsonValue v;
    std::string err;
    EXPECT_FALSE(ProjectFile::parse("{\"__compact__\": true, \"x\": {\"__ref__\": 5}}", v, err));
    EXPECT_FALSE(ProjectFile::parse("{\"__compact__\": true, \"x\": {\"__ref__\": -1}}", v, err));
    EXPECT_FALSE(ProjectFile::parse("{\"__compact__\": true, \"x\": {\"__ref__\": 99999999999999999999}}", v, err));
    // Un objeto con otros miembros, o con un valor que no es entero, no es una referencia.
    ASSERT_TRUE(ProjectFile::parse("{\"x\": {\"__ref__\": 1, \"y\": 2}, \"z\": {\"__ref__\": \"a\"}}", v, err)) << err;
    EXPECT_TRUE(v["x"].isObject());
    EXPECT_TRUE(v["z"].isObject());
}

// Un valor de usuario con la forma de una referencia no se confunde con una (ronda 36): sin la marca del formato compacto
// es un dato común, y el escritor compacto lo escapa.
TEST(ProjectFileCompact, UserObjectShapedLikeAReferenceIsPreserved) {
    const std::string big(5000, 'a');
    std::string err;
    JsonValue doc = JsonValue::object();
    doc.members().emplace_back("a", JsonValue::string(big));
    doc.members().emplace_back("b", JsonValue::string(big));  // repetida: el compacto la escribe como referencia
    JsonValue user = JsonValue::object();
    user.members().emplace_back("__ref__", JsonValue::number("0"));
    doc.members().emplace_back("user_note", user);
    for (const bool compact : {false, true}) {
        const std::string text = ProjectFile::dump(doc, true, compact);
        JsonValue back;
        ASSERT_TRUE(ProjectFile::parse(text, back, err)) << "compact=" << compact << ": " << err;
        EXPECT_EQ(back["a"].text(), big);
        EXPECT_EQ(back["b"].text(), big);
        ASSERT_TRUE(back["user_note"].isObject()) << "compact=" << compact;  // antes: la cadena de 5000 'a'
        EXPECT_EQ(back["user_note"]["__ref__"].text(), "0");
        EXPECT_EQ(back["__compact__"].isNull(), true);  // la marca no es un dato del documento
        EXPECT_EQ(ProjectFile::dump(back, true, compact), text);  // ida y vuelta estable
    }
    // Sin cadenas largas: el compacto escapa igual el objeto y el archivo compatible lo deja literal.
    JsonValue only = JsonValue::object();
    only.members().emplace_back("user_note", user);
    for (const bool compact : {false, true}) {
        JsonValue back;
        ASSERT_TRUE(ProjectFile::parse(ProjectFile::dump(only, true, compact), back, err)) << err;
        ASSERT_TRUE(back["user_note"].isObject());
        EXPECT_EQ(back["user_note"]["__ref__"].text(), "0");
    }
}
