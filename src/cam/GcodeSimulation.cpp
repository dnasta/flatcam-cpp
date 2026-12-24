#include "cam/GcodeSimulation.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace flatcam {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kInch = 25.4;

/// Una palabra del G-code: una letra y su número.
struct Word {
    char letter;
    double value;
    bool hasValue;
};

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

/// Número que sigue a `pos` (se saltean espacios); false si no hay.
bool readNumber(const std::string& s, std::size_t& pos, double& out) {
    std::size_t i = pos;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    char* end = nullptr;
    if (i >= s.size()) return false;
    const char c = s[i];
    if (!(std::isdigit(static_cast<unsigned char>(c)) || c == '-' || c == '+' || c == '.')) return false;
    // `strtod` acepta "inf" y "nan"; acá solo dígitos, signo y punto (con exponente que no entra en G-code).
    std::size_t j = i;
    if (s[j] == '-' || s[j] == '+') ++j;
    bool digits = false;
    while (j < s.size() && (std::isdigit(static_cast<unsigned char>(s[j])) || s[j] == '.')) {
        digits = digits || std::isdigit(static_cast<unsigned char>(s[j]));
        ++j;
    }
    if (!digits) return false;
    const std::string token = s.substr(i, j - i);
    out = std::strtod(token.c_str(), &end);
    pos = j;
    return true;
}

/// Parte una línea (sin comentarios) en palabras.
std::vector<Word> splitWords(const std::string& line) {
    std::vector<Word> words;
    std::size_t i = 0;
    while (i < line.size()) {
        const char c = line[i];
        if (std::isalpha(static_cast<unsigned char>(c))) {
            Word w{static_cast<char>(std::toupper(static_cast<unsigned char>(c))), 0.0, false};
            ++i;
            std::size_t pos = i;
            double v = 0.0;
            if (readNumber(line, pos, v)) {
                w.value = v;
                w.hasValue = true;
                i = pos;
            }
            words.push_back(w);
        } else {
            ++i;
        }
    }
    return words;
}

/// Saca los comentarios `( ... )` y `; ...`; devuelve el texto de los de paréntesis aparte.
std::string stripComments(const std::string& line, std::string* comments) {
    std::string out;
    int depth = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (c == ';' && depth == 0) break;
        if (c == '(') {
            ++depth;
            continue;
        }
        if (c == ')' && depth > 0) {
            --depth;
            if (comments) *comments += ' ';
            continue;
        }
        if (depth > 0) {
            if (comments) *comments += c;
        } else {
            out += c;
        }
    }
    return out;
}

/// Los números que siguen a `key` (sin distinguir mayúsculas) en `text`, a partir de ':' o de espacios; NaN si no está.
double numberAfter(const std::string& text, const std::string& key) {
    const std::string t = lower(text);
    const std::size_t at = t.find(lower(key));
    if (at == std::string::npos) return std::numeric_limits<double>::quiet_NaN();
    std::size_t pos = at + key.size();
    while (pos < text.size() && (text[pos] == ':' || text[pos] == ' ' || text[pos] == '\t' || text[pos] == '=')) ++pos;
    double v = 0.0;
    if (!readNumber(text, pos, v)) return std::numeric_limits<double>::quiet_NaN();
    return v;
}

bool isLaserDialect(const std::string& d) {
    const std::string l = lower(d);
    return l == "grbl_laser" || l == "z_laser" || l == "generic_custom" || l.rfind("marlin_laser", 0) == 0;
}

bool dwellInMilliseconds(const std::string& d) {
    const std::string l = lower(d);
    return l.rfind("marlin", 0) == 0 || l == "repetier";
}

/// Coordenada `k` (0 X, 1 Y, 2 Z) de un punto.
double& at(SimPoint3& p, int k) { return k == 0 ? p.x : (k == 1 ? p.y : p.z); }
double at(const SimPoint3& p, int k) { return k == 0 ? p.x : (k == 1 ? p.y : p.z); }

/// La parte de la corrida que cambia al leer cada línea.
struct Machine {
    SimPoint3 pos;
    bool relative{false};
    double unit{1.0};        ///< mm por unidad del G-code.
    double feed{0.0};        ///< mm/min.
    double spindle{0.0};
    bool spindleOn{false};
    int tool{0};
    int motion{0};           ///< 0, 1, 2 o 3.
    int plane{17};
    double time{0.0};
};

}  // namespace

void GcodeSimulation::load(const std::string& text, const SimSettings& settings) {
    segments_.clear();
    firstSegmentOfLine_.clear();
    warnings_.clear();
    dialect_ = settings.dialect;
    headerUnits_ = "MM";
    min_ = max_ = SimPoint3();
    total_ = cutDistance_ = travelDistance_ = cutTime_ = travelTime_ = 0.0;
    lineCount_ = 0;
    laser_ = false;

    // Primera pasada: líneas, y del encabezado el postprocesador, las unidades y los rápidos.
    std::vector<std::string> lines;
    {
        std::string cur;
        for (std::size_t i = 0; i < text.size(); ++i) {
            const char c = text[i];
            if (c == '\n' || c == '\r') {
                if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
                lines.push_back(cur);
                cur.clear();
            } else {
                cur += c;
            }
        }
        if (!cur.empty()) lines.push_back(cur);
    }
    lineCount_ = static_cast<int>(lines.size());

    double headerRapid = std::numeric_limits<double>::quiet_NaN();
    for (const std::string& raw : lines) {
        std::string comments;
        const std::string code = stripComments(raw, &comments);
        // El encabezado son comentarios; en cuanto hay código se termina (los cuerpos repiten comentarios de otros usos).
        if (code.find_first_not_of(" \t") != std::string::npos) {
            if (code.find_first_not_of(" \t%") != std::string::npos) break;
            continue;
        }
        const std::string l = lower(comments);
        if (dialect_.empty()) {
            std::size_t at = l.find("preprocessor geometry:");
            std::size_t keyLen = 22;
            if (at == std::string::npos) {
                at = l.find("preprocessor excellon:");
                keyLen = 22;
            }
            if (at != std::string::npos) {
                std::size_t b = at + keyLen;
                while (b < comments.size() && comments[b] == ' ') ++b;
                std::size_t e = b;
                while (e < comments.size() && comments[e] != ' ' && comments[e] != '\t') ++e;
                dialect_ = comments.substr(b, e - b);
            }
        }
        if (l.find("units:") != std::string::npos && l.find("units: inch") != std::string::npos) headerUnits_ = "INCH";
        if (std::isnan(headerRapid)) {
            double v = numberAfter(comments, "feedrate rapids");
            if (std::isnan(v)) v = numberAfter(comments, "feedrate_rapids");
            if (!std::isnan(v) && v > 0) headerRapid = v;
        }
    }
    laser_ = isLaserDialect(dialect_);
    const bool dwellMs = dwellInMilliseconds(dialect_);

    if (settings.rapidSpeed > 0) {
        rapid_ = settings.rapidSpeed;
        rapidSource_ = RapidSource::Settings;
    } else if (!std::isnan(headerRapid)) {
        rapid_ = headerRapid * (headerUnits_ == "INCH" ? kInch : 1.0);
        rapidSource_ = RapidSource::Header;
    } else {
        rapid_ = settings.fallbackRapid > 0 ? settings.fallbackRapid : 1500.0;
        rapidSource_ = RapidSource::Fallback;
    }

    Machine m;
    m.feed = settings.defaultFeed > 0 ? settings.defaultFeed : 0.0;
    bool boundsInit = false;
    bool capped = false;

    auto warn = [&](int ln, const std::string& msg) {
        if (warnings_.size() < 200) warnings_.push_back("Line " + std::to_string(ln) + ": " + msg);
    };
    auto extend = [&](const SimPoint3& p) {
        if (!boundsInit) {
            min_ = max_ = p;
            boundsInit = true;
            return;
        }
        min_.x = std::min(min_.x, p.x);
        min_.y = std::min(min_.y, p.y);
        min_.z = std::min(min_.z, p.z);
        max_.x = std::max(max_.x, p.x);
        max_.y = std::max(max_.y, p.y);
        max_.z = std::max(max_.z, p.z);
    };
    auto push = [&](int ln, SimKind kind, const SimPoint3& a, const SimPoint3& b, double speed, double seconds) {
        if (static_cast<int>(segments_.size()) >= settings.maxSegments) {
            if (!capped) {
                warn(ln, "Too many segments: the rest of the G-code is skipped.");
                capped = true;
            }
            return;
        }
        SimSegment s;
        s.line = ln;
        s.kind = kind;
        s.spindleOn = m.spindleOn;
        s.tool = m.tool;
        s.a = a;
        s.b = b;
        s.feed = speed;
        s.spindle = m.spindle;
        const bool motion = kind == SimKind::Rapid || kind == SimKind::Feed || kind == SimKind::Arc;
        if (kind == SimKind::Feed || kind == SimKind::Arc) {
            s.cutting = laser_ ? m.spindleOn : std::min(a.z, b.z) < 0.0;
        }
        s.t0 = m.time;
        m.time += seconds;
        s.t1 = m.time;
        const double len = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
        if (motion) {
            if (s.cutting) {
                cutDistance_ += len;
                cutTime_ += seconds;
            } else {
                travelDistance_ += len;
                travelTime_ += seconds;
            }
            extend(a);
            extend(b);
        } else {
            travelTime_ += seconds;
        }
        segments_.push_back(s);
    };

    for (int idx = 0; idx < lineCount_; ++idx) {
        const int ln = idx + 1;
        const std::string code = stripComments(lines[static_cast<std::size_t>(idx)], nullptr);
        if (lower(dialect_) == "generic_custom") {
            // Los comentarios que escribe `Generic_Custom` marcan cuándo se enciende y se apaga la herramienta.
            // Solo la línea que es exactamente el comentario (así no se pierde un movimiento que lo lleve al final).
            std::string l = lower(lines[static_cast<std::size_t>(idx)]);
            const std::size_t b = l.find_first_not_of(" \t");
            const std::size_t e = l.find_last_not_of(" \t\r");
            l = b == std::string::npos ? std::string() : l.substr(b, e - b + 1);
            const bool on = l == "(tool on)";
            const bool off = l == "(tool off)";
            if (on || off) {
                m.spindleOn = on;
                push(ln, on ? SimKind::SpindleOn : SimKind::SpindleOff, m.pos, m.pos, 0.0, 0.0);
                continue;
            }
        }
        if (code.find_first_not_of(" \t%") == std::string::npos) continue;
        if (capped) break;
        // Plotter hpgl (PU / PD / PA / SP) y Roland RML-1 (V, Z x,y,z, !MC): unidades de 0,025 mm (40 por mm).
        {
            const std::size_t f = code.find_first_not_of(" \t");
            std::string cmd = code.substr(f);
            while (!cmd.empty() && (cmd.back() == ' ' || cmd.back() == '\t' || cmd.back() == '\r')) cmd.pop_back();
            auto up = [](char c) { return static_cast<char>(std::toupper(static_cast<unsigned char>(c))); };
            const char c0 = up(cmd[0]);
            const char c1 = cmd.size() > 1 ? up(cmd[1]) : ' ';
            const bool hpgl = c0 == 'P' && (c1 == 'U' || c1 == 'D' || c1 == 'A');
            const bool hpglOther = (c0 == 'I' && c1 == 'N') || (c0 == 'S' && c1 == 'P');
            const bool rolandCtl = c0 == '^' || c0 == '!';
            const bool rolandV = c0 == 'V' && cmd.size() > 1 && (std::isdigit(static_cast<unsigned char>(c1)) || c1 == '.');
            const bool rolandZ = c0 == 'Z' && cmd.find(',') != std::string::npos;
            if (hpgl || hpglOther || rolandCtl || rolandV || rolandZ) {
                auto numbers = [](const std::string& t) {
                    std::vector<double> v;
                    std::size_t i = 0;
                    while (i < t.size()) {
                        if (std::isdigit(static_cast<unsigned char>(t[i])) || t[i] == '-' || t[i] == '+' || t[i] == '.') {
                            char* end = nullptr;
                            const double d = std::strtod(t.c_str() + i, &end);
                            if (end == t.c_str() + i) break;
                            v.push_back(d);
                            i = static_cast<std::size_t>(end - t.c_str());
                        } else {
                            ++i;
                        }
                    }
                    return v;
                };
                auto moveTo = [&](double x, double y, double z, bool penDownMove) {
                    const SimPoint3 from = m.pos;
                    const SimPoint3 dest{x, y, z};
                    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
                        warn(ln, "Coordinate is not a finite number: skipped.");
                        return;
                    }
                    const double len = std::sqrt((x - from.x) * (x - from.x) + (y - from.y) * (y - from.y) +
                                                 (z - from.z) * (z - from.z));
                    if (!penDownMove) {
                        push(ln, SimKind::Rapid, from, dest, rapid_, len / rapid_ * 60.0);
                    } else {
                        const double fr = m.feed > 0 ? m.feed : rapid_;  // hpgl no trae avance: el de los rápidos
                        push(ln, SimKind::Feed, from, dest, fr, len / fr * 60.0);
                    }
                    m.pos = dest;
                };
                const std::size_t skip = (hpgl || hpglOther) ? 2 : 1;
                const std::vector<double> v = numbers(cmd.size() > skip ? cmd.substr(skip) : std::string());
                if (hpgl || hpglOther) {
                    laser_ = true;  // el corte es "pluma abajo" (como el láser encendido)
                    if (c0 == 'S') {
                        if (!v.empty()) m.tool = static_cast<int>(v[0]);
                    } else if (c0 == 'P' && (c1 == 'U' || c1 == 'D')) {
                        const bool down = c1 == 'D';
                        if (m.spindleOn != down) {  // la pluma cambia antes de moverse (PD x,y dibuja hasta x,y)
                            m.spindleOn = down;
                            push(ln, down ? SimKind::SpindleOn : SimKind::SpindleOff, m.pos, m.pos, 0.0, 0.0);
                        }
                        for (std::size_t k = 0; k + 1 < v.size(); k += 2) moveTo(v[k] / 40.0, v[k + 1] / 40.0, m.pos.z, down);
                    } else if (c0 == 'P' && c1 == 'A') {
                        for (std::size_t k = 0; k + 1 < v.size(); k += 2) moveTo(v[k] / 40.0, v[k + 1] / 40.0, m.pos.z, m.spindleOn);
                    }
                } else if (rolandV) {
                    if (!v.empty() && v[0] > 0) m.feed = v[0] * 60.0;  // mm/s a mm/min
                } else if (rolandZ) {
                    if (v.size() >= 3) moveTo(v[0] / 40.0, v[1] / 40.0, v[2] / 40.0, true);
                    else warn(ln, "Roland Z command without three values: skipped.");
                } else if (cmd.size() >= 3 && cmd[0] == '!' && up(cmd[1]) == 'M' && up(cmd[2]) == 'C') {
                    const bool on = !v.empty() && v[0] != 0;
                    if (m.spindleOn != on) {
                        m.spindleOn = on;
                        push(ln, on ? SimKind::SpindleOn : SimKind::SpindleOff, m.pos, m.pos, 0.0, 0.0);
                    }
                }  // los demás comandos de control (^IN, ^PA...) no mueven nada
                continue;
            }
        }
        const std::vector<Word> words = splitWords(code);
        if (words.empty()) continue;

        // Primero los modales (unidades, modo absoluto, plano, avance, husillo, herramienta), después el movimiento.
        bool hasAxis = false;
        double target[3] = {m.pos.x, m.pos.y, m.pos.z};
        bool axisGiven[3] = {false, false, false};
        double ijk[3] = {0, 0, 0};
        bool ijkGiven[3] = {false, false, false};
        double radius = 0.0;
        bool hasRadius = false;
        double dwellP = std::numeric_limits<double>::quiet_NaN();
        double dwellS = std::numeric_limits<double>::quiet_NaN();
        bool wantsDwell = false;
        bool toolChange = false;
        int spindleCmd = 0;  // 1 enciende, -1 apaga
        int motionNow = -1;

        for (const Word& w : words) {
            const int code10 = static_cast<int>(std::lround(w.value * 10.0));
            switch (w.letter) {
                case 'N':
                    break;
                case 'G':
                    if (!w.hasValue) break;
                    if (code10 == 0) motionNow = 0;
                    else if (code10 == 10) motionNow = 1;
                    else if (code10 == 20) motionNow = 2;
                    else if (code10 == 30) motionNow = 3;
                    else if (code10 >= 380 && code10 <= 385) motionNow = 1;  // G38.x: sondeo, se mueve como un corte
                    else if (code10 == 40) wantsDwell = true;
                    else if (code10 == 170 || code10 == 180 || code10 == 190) m.plane = code10 / 10;
                    else if (code10 == 200) m.unit = kInch;
                    else if (code10 == 210) m.unit = 1.0;
                    else if (code10 == 900) m.relative = false;
                    else if (code10 == 910) m.relative = true;
                    else if (code10 == 940 || (code10 >= 530 && code10 <= 599) || code10 == 400 || code10 == 410 ||
                             code10 == 420 || code10 == 430 || code10 == 490 || code10 == 800 || code10 == 640 ||
                             code10 == 610)
                        break;  // modales sin efecto en la simulación
                    else
                        warn(ln, "G" + std::to_string(code10 / 10) + (code10 % 10 ? "." + std::to_string(code10 % 10) : "") +
                                     " is not supported: skipped.");
                    break;
                case 'M': {
                    if (!w.hasValue) break;
                    const int mc = static_cast<int>(std::lround(w.value));
                    if (mc == 3 || mc == 4 || mc == 106) spindleCmd = 1;
                    else if (mc == 5 || mc == 107) spindleCmd = -1;
                    else if (mc == 6) toolChange = true;
                    else if (mc == 0 || mc == 1 || mc == 2 || mc == 30 || mc == 7 || mc == 8 || mc == 9 || mc == 17 ||
                             mc == 18 || mc == 84)
                        break;
                    else
                        warn(ln, "M" + std::to_string(mc) + " is not supported: skipped.");
                    break;
                }
                case 'T':
                    if (w.hasValue) m.tool = static_cast<int>(std::lround(w.value));
                    break;
                case 'F':
                    if (w.hasValue && w.value > 0) m.feed = w.value * m.unit;
                    break;
                case 'S':
                    if (w.hasValue) dwellS = w.value;  // velocidad del husillo, o los segundos de un `G4 S` de Marlin
                    break;
                case 'X':
                case 'Y':
                case 'Z': {
                    const int k = w.letter - 'X';
                    if (w.hasValue) {
                        target[k] = w.value * m.unit;
                        axisGiven[k] = true;
                        hasAxis = true;
                    }
                    break;
                }
                case 'I':
                case 'J':
                case 'K': {
                    const int k = w.letter - 'I';
                    if (w.hasValue) {
                        ijk[k] = w.value * m.unit;
                        ijkGiven[k] = true;
                    }
                    break;
                }
                case 'R':
                    if (w.hasValue) {
                        radius = w.value * m.unit;
                        hasRadius = true;
                    }
                    break;
                case 'P':
                    if (w.hasValue) dwellP = w.value;
                    break;
                default:
                    break;  // otras letras (A, B, C, E, H, L...) se ignoran
            }
        }
        // Un G0/G1/G2/G3 de la línea fija el modo para las líneas que siguen.
        if (motionNow >= 0) m.motion = motionNow;
        if (!wantsDwell && !std::isnan(dwellS)) m.spindle = dwellS;

        // Cambios de husillo (en el orden en que los da la línea: M3 antes del movimiento de la misma línea).
        if (spindleCmd != 0) {
            m.spindleOn = spindleCmd > 0;
            push(ln, m.spindleOn ? SimKind::SpindleOn : SimKind::SpindleOff, m.pos, m.pos, 0.0, 0.0);
        }
        if (toolChange) push(ln, SimKind::ToolChange, m.pos, m.pos, 0.0, settings.toolChangeTime);
        if (wantsDwell) {
            double seconds = 0.0;
            if (!std::isnan(dwellP)) seconds = dwellMs ? dwellP / 1000.0 : dwellP;
            else if (!std::isnan(dwellS) && dwellMs) seconds = dwellS;
            // En Marlin `G4 S` está en segundos y en los demás `S` es la velocidad del husillo: no la toman como espera.
            push(ln, SimKind::Dwell, m.pos, m.pos, 0.0, std::max(0.0, seconds));
            continue;
        }

        if (!hasAxis) continue;

        // Destino (G91: relativo al punto actual).
        SimPoint3 dest = m.pos;
        for (int k = 0; k < 3; ++k) {
            if (!axisGiven[k]) continue;
            at(dest, k) = m.relative ? at(m.pos, k) + target[k] : target[k];
        }
        if (!std::isfinite(dest.x) || !std::isfinite(dest.y) || !std::isfinite(dest.z)) {
            warn(ln, "Coordinate is not a finite number: skipped.");
            continue;
        }

        const SimPoint3 from = m.pos;
        const double dx = dest.x - from.x, dy = dest.y - from.y, dz = dest.z - from.z;
        const double len = std::sqrt(dx * dx + dy * dy + dz * dz);

        if (m.motion == 0) {
            push(ln, SimKind::Rapid, from, dest, rapid_, len / rapid_ * 60.0);
            m.pos = dest;
        } else if (m.motion == 1) {
            double f = m.feed;
            if (f <= 0) {
                f = rapid_;
                warn(ln, "Feed move without F: the rapid speed is used.");
            }
            push(ln, SimKind::Feed, from, dest, f, len / f * 60.0);
            m.pos = dest;
        } else {
            // Arco: los dos ejes del plano (a1, a2) y el de la hélice (w).
            int a1 = 0, a2 = 1, w = 2;
            int o1 = 0, o2 = 1;  // índice en ijk de cada eje
            if (m.plane == 18) {
                a1 = 2;
                a2 = 0;
                w = 1;
                o1 = 2;
                o2 = 0;
            } else if (m.plane == 19) {
                a1 = 1;
                a2 = 2;
                w = 0;
                o1 = 1;
                o2 = 2;
            }
            const double s1 = at(from, a1), s2 = at(from, a2);
            const double e1 = at(dest, a1), e2 = at(dest, a2);
            const bool cw = m.motion == 2;
            double c1 = 0.0, c2 = 0.0;
            bool ok = true;
            if (hasRadius) {
                const double chordX = e1 - s1, chordY = e2 - s2;
                const double chord = std::sqrt(chordX * chordX + chordY * chordY);
                if (chord < 1e-12) {
                    ok = false;  // un círculo entero con R no se puede dar
                } else {
                    double h2 = radius * radius - chord * chord / 4.0;
                    if (h2 < 0) h2 = 0;
                    const double h = std::sqrt(h2);
                    const double px = -chordY / chord, py = chordX / chord;  // a la izquierda de la cuerda
                    const double sign = (cw ? -1.0 : 1.0) * (radius >= 0 ? 1.0 : -1.0);
                    c1 = (s1 + e1) / 2.0 + sign * px * h;
                    c2 = (s2 + e2) / 2.0 + sign * py * h;
                }
            } else if (ijkGiven[o1] || ijkGiven[o2]) {
                c1 = s1 + ijk[o1];
                c2 = s2 + ijk[o2];
            } else {
                ok = false;
            }
            if (!ok) {
                warn(ln, "Arc without a valid center: drawn as a straight line.");
                double f = m.feed > 0 ? m.feed : rapid_;
                push(ln, SimKind::Feed, from, dest, f, len / f * 60.0);
                m.pos = dest;
                continue;
            }
            const double r0 = std::hypot(s1 - c1, s2 - c2);
            const double r1 = std::hypot(e1 - c1, e2 - c2);
            double ang0 = std::atan2(s2 - c2, s1 - c1);
            double ang1 = std::atan2(e2 - c2, e1 - c1);
            double sweep = cw ? ang0 - ang1 : ang1 - ang0;
            while (sweep <= 0) sweep += 2.0 * kPi;
            while (sweep > 2.0 * kPi) sweep -= 2.0 * kPi;
            if (std::hypot(e1 - s1, e2 - s2) < 1e-9) sweep = 2.0 * kPi;  // mismo inicio y fin: círculo entero
            const double rmax = std::max(r0, r1);
            double step = 0.5;
            if (rmax > settings.arcTolerance && settings.arcTolerance > 0) {
                step = 2.0 * std::acos(std::max(-1.0, 1.0 - settings.arcTolerance / rmax));
            }
            if (!(step > 1e-4)) step = 1e-4;
            int n = static_cast<int>(std::ceil(sweep / step));
            n = std::max(1, std::min(n, 100000));
            double f = m.feed;
            if (f <= 0) {
                f = rapid_;
                warn(ln, "Arc without F: the rapid speed is used.");
            }
            SimPoint3 prev = from;
            for (int i = 1; i <= n; ++i) {
                const double t = static_cast<double>(i) / n;
                const double ang = cw ? ang0 - sweep * t : ang0 + sweep * t;
                const double rr = r0 + (r1 - r0) * t;
                SimPoint3 q;
                at(q, a1) = c1 + rr * std::cos(ang);
                at(q, a2) = c2 + rr * std::sin(ang);
                at(q, w) = at(from, w) + (at(dest, w) - at(from, w)) * t;
                if (i == n) q = dest;
                const double seg = std::sqrt((q.x - prev.x) * (q.x - prev.x) + (q.y - prev.y) * (q.y - prev.y) +
                                             (q.z - prev.z) * (q.z - prev.z));
                push(ln, SimKind::Arc, prev, q, f, seg / f * 60.0);
                prev = q;
            }
            m.pos = dest;
        }
    }
    total_ = m.time;
    if (settings.acceleration > 0.0) applyAcceleration(std::max(settings.acceleration, 1.0));  // piso: una aceleración ínfima daría horas

    // Índice de línea -> primer tramo (si la línea no hizo nada, el de la siguiente que sí).
    firstSegmentOfLine_.assign(static_cast<std::size_t>(lineCount_) + 2, -1);
    for (std::size_t i = segments_.size(); i-- > 0;) {
        const int ln = segments_[i].line;
        if (ln >= 0 && ln < static_cast<int>(firstSegmentOfLine_.size())) firstSegmentOfLine_[static_cast<std::size_t>(ln)] = static_cast<int>(i);
    }
    int next = -1;
    for (std::size_t ln = firstSegmentOfLine_.size(); ln-- > 0;) {
        if (firstSegmentOfLine_[ln] >= 0) next = firstSegmentOfLine_[ln];
        else firstSegmentOfLine_[ln] = next;
    }
}

std::size_t GcodeSimulation::segmentIndexAt(double t) const {
    if (segments_.empty()) return 0;
    std::size_t lo = 0, hi = segments_.size();
    // Primer tramo cuyo fin es posterior a t.
    while (lo < hi) {
        const std::size_t mid = lo + (hi - lo) / 2;
        if (segments_[mid].t1 > t) hi = mid;
        else lo = mid + 1;
    }
    return lo >= segments_.size() ? segments_.size() - 1 : lo;
}

// Con aceleración: cada cadena de tramos de movimiento seguidos arranca y termina quieta; en cada empalme la velocidad es
// la menor de las dos por el coseno del giro (0 si gira 90 grados o más), y entre empalmes se acelera y frena con `accel`
// (perfil trapezoidal o triangular). Es una estimación: dentro de un tramo la posición sigue siendo lineal en el tiempo.
void GcodeSimulation::applyAcceleration(double accel) {
    const std::size_t n = segments_.size();
    auto isMotion = [](const SimSegment& s) { return s.kind == SimKind::Rapid || s.kind == SimKind::Feed || s.kind == SimKind::Arc; };
    auto length = [](const SimSegment& s) {
        return std::sqrt((s.b.x - s.a.x) * (s.b.x - s.a.x) + (s.b.y - s.a.y) * (s.b.y - s.a.y) + (s.b.z - s.a.z) * (s.b.z - s.a.z));
    };
    std::vector<double> dur(n);
    for (std::size_t i = 0; i < n; ++i) dur[i] = segments_[i].t1 - segments_[i].t0;
    std::size_t i = 0;
    while (i < n) {
        if (!isMotion(segments_[i]) || length(segments_[i]) <= 0.0 || segments_[i].feed <= 0.0) {
            ++i;
            continue;
        }
        std::size_t j = i;
        while (j + 1 < n && isMotion(segments_[j + 1]) && length(segments_[j + 1]) > 0.0 && segments_[j + 1].feed > 0.0) ++j;
        const std::size_t cnt = j - i + 1;
        std::vector<double> vj(cnt + 1, 0.0);  // velocidad en cada empalme (0 al principio y al final de la cadena)
        auto dir = [&](const SimSegment& s) {
            const double l = length(s);
            return SimPoint3{(s.b.x - s.a.x) / l, (s.b.y - s.a.y) / l, (s.b.z - s.a.z) / l};
        };
        for (std::size_t k = 1; k < cnt; ++k) {
            const SimSegment& p = segments_[i + k - 1];
            const SimSegment& q = segments_[i + k];
            const SimPoint3 d1 = dir(p), d2 = dir(q);
            const double c = std::max(0.0, d1.x * d2.x + d1.y * d2.y + d1.z * d2.z);
            vj[k] = std::min(p.feed, q.feed) / 60.0 * c;
        }
        for (std::size_t k = 0; k < cnt; ++k)
            vj[k + 1] = std::min(vj[k + 1], std::sqrt(vj[k] * vj[k] + 2.0 * accel * length(segments_[i + k])));
        for (std::size_t k = cnt; k-- > 0;)
            vj[k] = std::min(vj[k], std::sqrt(vj[k + 1] * vj[k + 1] + 2.0 * accel * length(segments_[i + k])));
        for (std::size_t k = 0; k < cnt; ++k) {
            const double L = length(segments_[i + k]);
            const double v = segments_[i + k].feed / 60.0;
            const double u = std::min(vj[k], v), w = std::min(vj[k + 1], v);
            const double d1 = (v * v - u * u) / (2.0 * accel), d2 = (v * v - w * w) / (2.0 * accel);
            double t;
            if (d1 + d2 <= L) {
                t = (v - u) / accel + (v - w) / accel + (L - d1 - d2) / v;
            } else {
                const double vp = std::sqrt((2.0 * accel * L + u * u + w * w) / 2.0);
                t = (vp - u) / accel + (vp - w) / accel;
            }
            dur[i + k] = t;
        }
        i = j + 1;
    }
    double t = 0.0;
    cutTime_ = 0.0;
    travelTime_ = 0.0;
    for (std::size_t k = 0; k < n; ++k) {
        segments_[k].t0 = t;
        t += dur[k];
        segments_[k].t1 = t;
        if (isMotion(segments_[k])) (segments_[k].cutting ? cutTime_ : travelTime_) += dur[k];
        else travelTime_ += dur[k];
    }
    total_ = t;
}

SimState GcodeSimulation::stateAt(double t) const {
    SimState st;
    if (segments_.empty()) return st;
    if (!(t > 0)) t = 0;
    if (t > total_) t = total_;
    const std::size_t i = segmentIndexAt(t);
    const SimSegment& s = segments_[i];
    double f = 1.0;
    if (s.t1 > s.t0) f = std::min(1.0, std::max(0.0, (t - s.t0) / (s.t1 - s.t0)));
    else if (t < s.t0) f = 0.0;
    st.position = {s.a.x + (s.b.x - s.a.x) * f, s.a.y + (s.b.y - s.a.y) * f, s.a.z + (s.b.z - s.a.z) * f};
    st.segment = i;
    st.line = s.line;
    st.tool = s.tool;
    st.kind = s.kind;
    st.spindleOn = s.spindleOn;
    st.cutting = s.cutting;
    st.feed = s.feed;
    st.spindle = s.spindle;
    st.time = t;
    return st;
}

double GcodeSimulation::timeOfLine(int line) const {
    if (segments_.empty()) return 0.0;
    if (line < 0) line = 0;
    if (static_cast<std::size_t>(line) >= firstSegmentOfLine_.size()) return total_;
    const int i = firstSegmentOfLine_[static_cast<std::size_t>(line)];
    if (i < 0) return total_;
    return segments_[static_cast<std::size_t>(i)].t0;
}

}  // namespace flatcam
