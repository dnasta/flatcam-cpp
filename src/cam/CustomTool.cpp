#include "cam/CustomTool.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#include <unordered_map>

#include "io/ProjectFile.h"

namespace flatcam {

namespace {

constexpr int kFormatVersion = 1;

/// Minúsculas de ASCII y de las letras comunes de dos bytes en UTF-8 (latín con acentos, griego, cirílico, latín extendido A).
std::string lower(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            out += static_cast<char>(std::tolower(c));
            continue;
        }
        if ((c & 0xE0) == 0xC0 && i + 1 < s.size() && (static_cast<unsigned char>(s[i + 1]) & 0xC0) == 0x80) {
            unsigned cp = ((c & 0x1Fu) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3Fu);
            if ((cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) || (cp >= 0x391 && cp <= 0x3A9) || (cp >= 0x410 && cp <= 0x42F)) cp += 0x20;
            else if (cp >= 0x400 && cp <= 0x40F) cp += 0x50;
            else if (cp >= 0x100 && cp <= 0x137 && cp % 2 == 0) cp += 1;
            else if (cp >= 0x139 && cp <= 0x148 && cp % 2 == 1) cp += 1;
            else if (cp >= 0x14A && cp <= 0x177 && cp % 2 == 0) cp += 1;
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
            ++i;
            continue;
        }
        out += static_cast<char>(c);
    }
    return out;
}

/// Si el texto es UTF-8 válido y sin caracteres de control (salvo salto de línea, retorno y tabulación).
bool cleanText(const std::string& s) {
    std::size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            if ((c < 0x20 && c != '\n' && c != '\r' && c != '\t') || c == 0x7F) return false;
            ++i;
            continue;
        }
        std::size_t extra;
        if (c >= 0xC2 && c <= 0xDF) extra = 1;
        else if (c >= 0xE0 && c <= 0xEF) extra = 2;
        else if (c >= 0xF0 && c <= 0xF4) extra = 3;
        else return false;
        if (i + extra >= s.size()) return false;
        for (std::size_t k = 1; k <= extra; ++k)
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
        i += extra + 1;
    }
    return true;
}

std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::string newId() {
    static std::mt19937_64 rng{std::random_device{}()};
    std::ostringstream o;
    o << std::hex << std::setfill('0') << std::setw(16) << rng() << std::setw(16) << rng();
    return o.str();
}

double num(const JsonValue& o, const char* key, double def) {
    const JsonValue* v = o.find(key);
    return v && v->isNumber() ? v->toDouble(def) : def;
}

std::string str(const JsonValue& o, const char* key) {
    const JsonValue* v = o.find(key);
    return v && v->isString() ? v->text() : std::string();
}

}  // namespace

const char* toolProcessName(ToolProcess p) {
    switch (p) {
        case ToolProcess::Cut: return "cut";
        case ToolProcess::Burn: return "burn";
        case ToolProcess::Draw: return "draw";
        case ToolProcess::Engrave: return "engrave";
        case ToolProcess::Paste: return "paste";
        case ToolProcess::Punch: return "punch";
        case ToolProcess::Other: return "other";
    }
    return "other";
}

std::optional<ToolProcess> toolProcessFromName(const std::string& s) {
    const std::string l = lower(s);
    for (ToolProcess p : {ToolProcess::Cut, ToolProcess::Burn, ToolProcess::Draw, ToolProcess::Engrave, ToolProcess::Paste,
                          ToolProcess::Punch, ToolProcess::Other})
        if (l == toolProcessName(p)) return p;
    return std::nullopt;
}

const char* toolGeometryName(ToolGeometry g) {
    switch (g) {
        case ToolGeometry::Flat: return "flat";
        case ToolGeometry::Round: return "round";
        case ToolGeometry::VBit: return "vbit";
        case ToolGeometry::Conical: return "conical";
        case ToolGeometry::Drill: return "drill";
        case ToolGeometry::Beam: return "beam";
    }
    return "flat";
}

std::optional<ToolGeometry> toolGeometryFromName(const std::string& s) {
    const std::string l = lower(s);
    for (ToolGeometry g : {ToolGeometry::Flat, ToolGeometry::Round, ToolGeometry::VBit, ToolGeometry::Conical,
                           ToolGeometry::Drill, ToolGeometry::Beam})
        if (l == toolGeometryName(g)) return g;
    return std::nullopt;
}

bool CustomTool::usesGenericPostprocessor() const {
    if (process == ToolProcess::Draw || process == ToolProcess::Paste || process == ToolProcess::Other) return true;
    return geometry == ToolGeometry::Beam && process != ToolProcess::Burn;
}

std::string CustomTool::dbToolType() const {
    return geometry == ToolGeometry::VBit || geometry == ToolGeometry::Conical ? "V" : "C1";
}

SimToolShape CustomTool::simShape() const {
    SimToolShape s;
    s.diameter = diameter;
    s.tipDiameter = tipDiameter;
    s.tipAngle = tipAngle;
    // Un haz o una marca no tienen cuerpo: se dibujan como el láser (marcan la superficie con su ancho).
    //  - corta con un haz (plasma, chorro de agua): atraviesa todo el espesor;
    //  - quema (láser): la marca de siempre;
    //  - dibuja (marcador, lápiz): una traza apenas visible;
    //  - dosifica u otra operación sin sacar material: solo se ve pasar la herramienta (no marca).
    if (process == ToolProcess::Burn || process == ToolProcess::Draw || process == ToolProcess::Paste ||
        process == ToolProcess::Other || geometry == ToolGeometry::Beam) {
        s.kind = SimToolKind::Laser;
        if (process == ToolProcess::Cut && geometry == ToolGeometry::Beam) s.through = true;
        else if (process == ToolProcess::Draw) { s.markDepth = 0.01; s.paint = true; }
        else if (process == ToolProcess::Paste || process == ToolProcess::Other) s.markDepth = 0.0;
        return s;
    }
    switch (geometry) {
        case ToolGeometry::VBit:
        case ToolGeometry::Conical: s.kind = SimToolKind::VBit; break;
        case ToolGeometry::Drill: s.kind = SimToolKind::Drill; break;
        default: s.kind = SimToolKind::Flat; break;
    }
    return s;
}

bool CustomTool::removesMaterial() const {
    return process == ToolProcess::Cut || process == ToolProcess::Engrave || process == ToolProcess::Punch;
}

std::vector<std::string> CustomTool::validate() const {
    std::vector<std::string> e;
    auto finite = [](double v) { return std::isfinite(v); };
    if (trim(name).empty()) e.push_back("The tool needs a name.");
    for (double v : {diameter, tipDiameter, tipAngle, feedCut, feedPlunge, feedRapid, spindle, cutZ, travelZ, depthPerPass,
                     pierceHeight, pierceDelay, leadIn, leadOut, kerfOffset})
        if (!finite(v)) {
            e.push_back("A value is not a number.");
            return e;
        }
    if (!(diameter > 0.0)) e.push_back("The diameter or cutting width must be greater than zero.");
    if (geometry == ToolGeometry::VBit || geometry == ToolGeometry::Conical) {
        if (tipDiameter < 0.0 || tipDiameter > diameter) e.push_back("The tip diameter must be between zero and the diameter.");
        if (!(tipAngle > 0.0 && tipAngle < 180.0)) e.push_back("The tip angle must be between 0 and 180 degrees.");
    }
    if (feedCut < 0.0 || feedPlunge < 0.0 || feedRapid < 0.0) e.push_back("The feed rates cannot be negative.");
    if (!cleanText(name) || !cleanText(technology) || !cleanText(onCode) || !cleanText(offCode) || !cleanText(notes))
        e.push_back("The texts must be valid UTF-8 without control characters.");
    if (!(feedCut > 0.0) || !(feedPlunge > 0.0)) e.push_back("The cutting and plunge feed rates must be greater than zero.");
    if (!trim(onCode).empty() && trim(offCode).empty()) e.push_back("A tool with a turn-on code needs a turn-off code.");
    if (pierceHeight > 0.0 && pierceHeight > travelZ) e.push_back("The pierce height cannot be above the travel Z.");
    if (pierceHeight > 0.0 && pierceHeight < cutZ) e.push_back("The pierce height cannot be below the cutting Z.");
    for (const std::string* code : {&onCode, &offCode}) {
        const std::string l = lower(*code);
        if (l.find("(tool on)") != std::string::npos || l.find("(tool off)") != std::string::npos)
            e.push_back("The codes cannot contain the (Tool on) or (Tool off) markers.");
    }
    for (const std::string* txt : {&name, &technology})
        if (txt->find_first_of("\t\n\r") != std::string::npos) e.push_back("The name and technology must be on a single line.");
    if (spindle < 0.0) e.push_back("The spindle speed or power cannot be negative.");
    if (depthPerPass < 0.0) e.push_back("The depth per pass cannot be negative.");
    if (passes < 1 || passes > 1000) e.push_back("The number of passes must be between 1 and 1000.");
    if (pierceHeight < 0.0 || pierceDelay < 0.0) e.push_back("The pierce height and delay cannot be negative.");
    if (leadIn < 0.0 || leadOut < 0.0) e.push_back("The lead in and lead out cannot be negative.");
    if (travelZ < cutZ) e.push_back("The travel Z must not be below the cutting Z.");
    return e;
}

JsonValue CustomTool::toJson() const {
    JsonValue o = JsonValue::object();
    o.set("id", JsonValue::string(id));
    o.set("name", JsonValue::string(name));
    o.set("process", JsonValue::string(toolProcessName(process)));
    o.set("geometry", JsonValue::string(toolGeometryName(geometry)));
    o.set("technology", JsonValue::string(technology));
    o.set("diameter", JsonValue::real(diameter));
    o.set("tip_diameter", JsonValue::real(tipDiameter));
    o.set("tip_angle", JsonValue::real(tipAngle));
    o.set("feed_cut", JsonValue::real(feedCut));
    o.set("feed_plunge", JsonValue::real(feedPlunge));
    o.set("feed_rapid", JsonValue::real(feedRapid));
    o.set("spindle", JsonValue::real(spindle));
    o.set("cut_z", JsonValue::real(cutZ));
    o.set("travel_z", JsonValue::real(travelZ));
    o.set("depth_per_pass", JsonValue::real(depthPerPass));
    o.set("passes", JsonValue::integer(passes));
    o.set("pierce_height", JsonValue::real(pierceHeight));
    o.set("pierce_delay", JsonValue::real(pierceDelay));
    o.set("lead_in", JsonValue::real(leadIn));
    o.set("lead_out", JsonValue::real(leadOut));
    o.set("kerf_offset", JsonValue::real(kerfOffset));
    o.set("on_code", JsonValue::string(onCode));
    o.set("off_code", JsonValue::string(offCode));
    o.set("notes", JsonValue::string(notes));
    return o;
}

std::optional<CustomTool> CustomTool::fromJson(const JsonValue& v, std::string& error) {
    if (!v.isObject()) {
        error = "A tool must be a JSON object.";
        return std::nullopt;
    }
    CustomTool t;
    const std::string proc = str(v, "process");
    if (!proc.empty()) {
        auto p = toolProcessFromName(proc);
        if (!p) {
            error = "Unknown process: " + proc;
            return std::nullopt;
        }
        t.process = *p;
    }
    const std::string geo = str(v, "geometry");
    if (!geo.empty()) {
        auto g = toolGeometryFromName(geo);
        if (!g) {
            error = "Unknown shape: " + geo;
            return std::nullopt;
        }
        t.geometry = *g;
    }
    t.id = str(v, "id");
    t.name = str(v, "name");
    t.technology = str(v, "technology");
    t.diameter = num(v, "diameter", t.diameter);
    t.tipDiameter = num(v, "tip_diameter", t.tipDiameter);
    t.tipAngle = num(v, "tip_angle", t.tipAngle);
    t.feedCut = num(v, "feed_cut", t.feedCut);
    t.feedPlunge = num(v, "feed_plunge", t.feedPlunge);
    t.feedRapid = num(v, "feed_rapid", t.feedRapid);
    t.spindle = num(v, "spindle", t.spindle);
    t.cutZ = num(v, "cut_z", t.cutZ);
    t.travelZ = num(v, "travel_z", t.travelZ);
    t.depthPerPass = num(v, "depth_per_pass", t.depthPerPass);
    t.passes = static_cast<int>(std::lround(std::clamp(num(v, "passes", 1.0), -1e6, 1e6)));
    t.pierceHeight = num(v, "pierce_height", t.pierceHeight);
    t.pierceDelay = num(v, "pierce_delay", t.pierceDelay);
    t.leadIn = num(v, "lead_in", t.leadIn);
    t.leadOut = num(v, "lead_out", t.leadOut);
    t.kerfOffset = num(v, "kerf_offset", t.kerfOffset);
    t.onCode = str(v, "on_code");
    t.offCode = str(v, "off_code");
    t.notes = str(v, "notes");
    return t;
}

const CustomTool* ToolLibrary::findById(const std::string& id) const {
    for (const CustomTool& t : tools_)
        if (t.id == id) return &t;
    return nullptr;
}

const CustomTool* ToolLibrary::findByName(const std::string& name) const {
    const std::string l = lower(trim(name));
    for (const CustomTool& t : tools_)
        if (lower(trim(t.name)) == l) return &t;
    return nullptr;
}

std::string ToolLibrary::uniqueName(const std::string& base, const std::string& exceptId) const {
    const std::string b = trim(base);
    auto taken = [&](const std::string& n) {
        const CustomTool* t = findByName(n);
        return t && t->id != exceptId;
    };
    if (!taken(b)) return b;
    for (int i = 2; i < 100000; ++i) {
        const std::string n = b + " (" + std::to_string(i) + ")";
        if (!taken(n)) return n;
    }
    return b;
}

std::string ToolLibrary::add(CustomTool tool, std::string& error) {
    const auto problems = tool.validate();
    if (!problems.empty()) {
        error = problems.front();
        return {};
    }
    tool.id = newId();
    tool.name = uniqueName(tool.name, std::string());
    tools_.push_back(std::move(tool));
    return tools_.back().id;
}

bool ToolLibrary::update(const CustomTool& tool, std::string& error) {
    for (CustomTool& t : tools_) {
        if (t.id != tool.id) continue;
        const auto problems = tool.validate();
        if (!problems.empty()) {
            error = problems.front();
            return false;
        }
        const CustomTool* other = findByName(tool.name);
        if (other && other->id != tool.id) {
            error = "Another tool already has that name.";
            return false;
        }
        const std::string keep = t.id;
        t = tool;
        t.id = keep;
        t.name = trim(t.name);
        return true;
    }
    error = "The tool is not in the library.";
    return false;
}

bool ToolLibrary::remove(const std::string& id) {
    const auto it = std::remove_if(tools_.begin(), tools_.end(), [&](const CustomTool& t) { return t.id == id; });
    if (it == tools_.end()) return false;
    tools_.erase(it, tools_.end());
    return true;
}

std::string ToolLibrary::duplicate(const std::string& id) {
    const CustomTool* t = findById(id);
    if (!t) return {};
    CustomTool c = *t;
    c.name += " (copy)";
    std::string err;
    return add(std::move(c), err);
}

JsonValue ToolLibrary::toJson(const std::vector<std::string>& ids) const {
    JsonValue doc = JsonValue::object();
    doc.set("format", JsonValue::string("flatcam-cpp-tools"));
    doc.set("version", JsonValue::integer(kFormatVersion));
    JsonValue list = JsonValue::array();
    for (const CustomTool& t : tools_)
        if (ids.empty() || std::find(ids.begin(), ids.end(), t.id) != ids.end()) list.push(t.toJson());
    doc.set("tools", std::move(list));
    return doc;
}

std::string ToolLibrary::toText(const std::vector<std::string>& ids) const { return ProjectFile::dump(toJson(ids)); }

std::optional<ToolImportReport> ToolLibrary::importJson(const JsonValue& doc, std::string& error, bool onlyMissing) {
    if (!doc.isObject() || str(doc, "format") != "flatcam-cpp-tools") {
        error = "This is not a FlatCAM-cpp tool library.";
        return std::nullopt;
    }
    const JsonValue* ver = doc.find("version");
    if (ver && (!ver->isNumber() || ver->toDouble() < 1.0)) {
        error = "This is not a FlatCAM-cpp tool library.";
        return std::nullopt;
    }
    if (ver && ver->toDouble() > kFormatVersion) {
        error = "This tool library was written by a newer version.";
        return std::nullopt;
    }
    const JsonValue* list = doc.find("tools");
    if (!list || !list->isArray()) {
        error = "The tool library has no list of tools.";
        return std::nullopt;
    }
    ToolImportReport rep;
    int index = 0;
    std::unordered_map<std::string, int> nextSuffix;  // por nombre base: desde dónde seguir probando " (n)"
    // Índices por id y por nombre (sin distinguir mayúsculas) para no recorrer la biblioteca por cada herramienta.
    std::unordered_map<std::string, std::size_t> byId;
    std::unordered_map<std::string, std::string> byName;  // nombre en minúsculas -> id
    for (std::size_t i = 0; i < tools_.size(); ++i) {
        byId[tools_[i].id] = i;
        byName[lower(trim(tools_[i].name))] = tools_[i].id;
    }
    auto uniq = [&](const std::string& base, const std::string& exceptId) {
        const std::string b = trim(base);
        auto taken = [&](const std::string& n) {
            const auto it = byName.find(lower(n));
            return it != byName.end() && it->second != exceptId;
        };
        if (!taken(b)) return b;
        int& start = nextSuffix[lower(b)];
        if (start < 2) start = 2;
        for (int i = start; i < 10000000; ++i) {
            const std::string n = b + " (" + std::to_string(i) + ")";
            if (!taken(n)) {
                start = i + 1;
                return n;
            }
        }
        return b;
    };
    for (const JsonValue& item : list->items()) {
        ++index;
        std::string err;
        auto t = CustomTool::fromJson(item, err);
        if (t) {
            const auto problems = t->validate();
            if (!problems.empty()) err = problems.front();
            else err.clear();
        }
        if (!t || !err.empty()) {
            ++rep.skipped;
            rep.messages.push_back("#" + std::to_string(index) + ": " + err);
            continue;
        }
        if (t->id.empty()) t->id = newId();
        const auto hit = byId.find(t->id);
        if (hit != byId.end()) {
            CustomTool& cur = tools_[hit->second];
            if (onlyMissing) {  // un proyecto no pisa la herramienta que el usuario ya tiene
                ++rep.skipped;
                continue;
            }
            // Mismo identificador: se reemplaza (si el nombre nuevo choca con otra, se renombra).
            const std::string n = uniq(t->name, t->id);
            if (n != trim(t->name)) ++rep.renamed;
            t->name = n;
            if (ProjectFile::dump(cur.toJson()) == ProjectFile::dump(t->toJson())) {
                ++rep.skipped;
                rep.messages.push_back("#" + std::to_string(index) + ": unchanged");
            } else {
                byName.erase(lower(trim(cur.name)));
                cur = *t;
                byName[lower(trim(cur.name))] = cur.id;
                ++rep.updated;
            }
            continue;
        }
        const std::string n = uniq(t->name, std::string());
        if (n != trim(t->name)) {
            ++rep.renamed;
            rep.messages.push_back("#" + std::to_string(index) + ": renamed to " + n);
        }
        t->name = n;
        byId[t->id] = tools_.size();
        byName[lower(trim(t->name))] = t->id;
        tools_.push_back(*t);
        ++rep.added;
    }
    return rep;
}

std::optional<ToolImportReport> ToolLibrary::importText(const std::string& text, std::string& error) {
    JsonValue root;
    std::string perr;
    if (!ProjectFile::parse(text, root, perr)) {
        error = "The file is not valid JSON: " + perr;
        return std::nullopt;
    }
    return importJson(root, error);
}

bool ToolLibrary::saveFile(const std::string& path, std::string& error) const {
    // Se escribe a un archivo temporal y se renombra: un corte a mitad no deja la biblioteca rota.
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "Cannot write " + path;
            return false;
        }
        out << toText();
        if (!out) {
            error = "Cannot write " + path;
            return false;
        }
    }
    if (std::rename(tmp.c_str(), path.c_str()) != 0) {
        std::remove(path.c_str());
        if (std::rename(tmp.c_str(), path.c_str()) != 0) {
            error = "Cannot write " + path;
            return false;
        }
    }
    return true;
}

std::optional<ToolImportReport> ToolLibrary::loadFile(const std::string& path, std::string& error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "Cannot read " + path;
        return std::nullopt;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    return importText(ss.str(), error);
}

std::vector<CustomTool> ToolLibrary::templates() {
    std::vector<CustomTool> v;
    auto mk = [&](const char* name, ToolProcess p, ToolGeometry g, const char* tech, double dia) {
        CustomTool t;
        t.name = name;
        t.process = p;
        t.geometry = g;
        t.technology = tech;
        t.diameter = dia;
        return t;
    };
    CustomTool flat = mk("End mill 1 mm", ToolProcess::Cut, ToolGeometry::Flat, "milling", 1.0);
    flat.spindle = 10000;
    flat.cutZ = -0.1;
    v.push_back(flat);
    CustomTool vb = mk("V-bit 30 deg", ToolProcess::Cut, ToolGeometry::VBit, "milling", 0.8);
    vb.tipDiameter = 0.1;
    vb.tipAngle = 30.0;
    vb.spindle = 10000;
    vb.cutZ = -0.05;
    v.push_back(vb);
    CustomTool dr = mk("Drill 0.8 mm", ToolProcess::Cut, ToolGeometry::Drill, "drilling", 0.8);
    dr.spindle = 10000;
    dr.cutZ = -1.8;
    dr.feedPlunge = 100;
    v.push_back(dr);
    CustomTool la = mk("Laser 0.1 mm", ToolProcess::Burn, ToolGeometry::Beam, "diode laser", 0.1);
    la.spindle = 300;
    la.feedCut = 500;
    la.cutZ = 0.0;
    la.travelZ = 0.0;
    la.onCode = "M3";
    la.offCode = "M5";
    v.push_back(la);
    CustomTool pl = mk("Plasma 1.5 mm", ToolProcess::Cut, ToolGeometry::Beam, "plasma", 1.5);
    pl.feedCut = 1500;
    pl.cutZ = 1.5;
    pl.travelZ = 10.0;
    pl.pierceHeight = 3.8;
    pl.pierceDelay = 0.5;
    pl.leadIn = 2.0;
    pl.onCode = "M3";
    pl.offCode = "M5";
    v.push_back(pl);
    CustomTool wj = mk("Waterjet 1 mm", ToolProcess::Cut, ToolGeometry::Beam, "waterjet", 1.0);
    wj.feedCut = 300;
    wj.cutZ = 2.0;
    wj.travelZ = 10.0;
    wj.pierceDelay = 1.0;
    wj.onCode = "M8";
    wj.offCode = "M9";
    v.push_back(wj);
    CustomTool pen = mk("Marker 0.5 mm", ToolProcess::Draw, ToolGeometry::Beam, "plotter", 0.5);
    pen.feedCut = 1000;
    pen.cutZ = 0.0;
    pen.travelZ = 3.0;
    pen.onCode = "M3 S1000";
    pen.offCode = "M5";
    v.push_back(pen);
    return v;
}

}  // namespace flatcam
