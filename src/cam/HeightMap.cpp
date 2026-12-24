#include "cam/HeightMap.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace flatcam {

namespace {

bool nearlyEqual(double a, double b) { return std::fabs(a - b) <= 1e-9 * std::max(1.0, std::max(std::fabs(a), std::fabs(b))); }

void uniqueSorted(std::vector<double>& v) {
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end(), [](double a, double b) { return nearlyEqual(a, b); }), v.end());
}

std::size_t indexOf(const std::vector<double>& v, double x) {
    auto it = std::lower_bound(v.begin(), v.end(), x - 1e-9 * std::max(1.0, std::fabs(x)));
    return static_cast<std::size_t>(it - v.begin());
}

}  // namespace

HeightMap::HeightMap(std::vector<HeightSample> samples, HeightInterpolation method) : method_(method) {
    for (const auto& s : samples)
        if (std::isfinite(s.point.x) && std::isfinite(s.point.y) && std::isfinite(s.height)) samples_.push_back(s);
    if (method_ != HeightInterpolation::Bilinear || samples_.size() < 4) return;
    for (const auto& s : samples_) {
        xs_.push_back(s.point.x);
        ys_.push_back(s.point.y);
    }
    uniqueSorted(xs_);
    uniqueSorted(ys_);
    if (xs_.size() < 2 || ys_.size() < 2 || xs_.size() * ys_.size() != samples_.size()) return;
    std::vector<double> h(samples_.size(), std::numeric_limits<double>::quiet_NaN());
    for (const auto& s : samples_) {
        const std::size_t ix = indexOf(xs_, s.point.x), iy = indexOf(ys_, s.point.y);
        if (ix >= xs_.size() || iy >= ys_.size()) return;
        double& slot = h[iy * xs_.size() + ix];
        if (!std::isnan(slot)) return;  // dos puntos en la misma posición: no es una grilla
        slot = s.height;
    }
    gridH_ = std::move(h);
    grid_ = true;
}

double HeightMap::at(double x, double y) const {
    if (samples_.empty()) return 0.0;
    if (grid_) {
        auto locate = [](const std::vector<double>& v, double c, std::size_t& i0, double& t) {
            if (c <= v.front()) { i0 = 0; t = 0.0; return; }
            if (c >= v.back()) { i0 = v.size() - 2; t = 1.0; return; }
            i0 = static_cast<std::size_t>(std::upper_bound(v.begin(), v.end(), c) - v.begin()) - 1;
            t = (c - v[i0]) / (v[i0 + 1] - v[i0]);
        };
        std::size_t ix, iy;
        double tx, ty;
        locate(xs_, x, ix, tx);
        locate(ys_, y, iy, ty);
        const std::size_t nx = xs_.size();
        const double h00 = gridH_[iy * nx + ix], h10 = gridH_[iy * nx + ix + 1];
        const double h01 = gridH_[(iy + 1) * nx + ix], h11 = gridH_[(iy + 1) * nx + ix + 1];
        return (h00 * (1 - tx) + h10 * tx) * (1 - ty) + (h01 * (1 - tx) + h11 * tx) * ty;
    }
    if (method_ == HeightInterpolation::Bilinear && samples_.size() > 1) {  // distancia inversa al cuadrado
        double num = 0.0, den = 0.0;
        for (const auto& s : samples_) {
            const double d2 = (s.point.x - x) * (s.point.x - x) + (s.point.y - y) * (s.point.y - y);
            if (d2 < 1e-18) return s.height;
            num += s.height / d2;
            den += 1.0 / d2;
        }
        return num / den;
    }
    double best = std::numeric_limits<double>::infinity();
    double h = 0.0;
    for (const auto& s : samples_) {
        const double d2 = (s.point.x - x) * (s.point.x - x) + (s.point.y - y) * (s.point.y - y);
        if (d2 < best) {
            best = d2;
            h = s.height;
        }
    }
    return h;
}

namespace {

struct Word {
    char letter;
    double value;
    std::string text;  ///< El número tal como estaba escrito.
};

std::string fmt(double v, int dec) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.*f", dec, v);
    std::string s = buf;
    if (s == "-0" || (s.size() > 1 && s[0] == '-' && s.find_first_not_of("-0.") == std::string::npos)) s.erase(0, 1);
    return s;
}

/// Separa una línea en palabras `LetraNúmero`. Devuelve `false` si hay algo que no se entiende (la línea queda igual).
bool parseWords(const std::string& body, std::vector<Word>& out) {
    std::size_t i = 0;
    while (i < body.size()) {
        const char c = body[i];
        if (c == ' ' || c == '\t') { ++i; continue; }
        if (!std::isalpha(static_cast<unsigned char>(c))) return false;
        std::size_t j = i + 1;
        while (j < body.size() && (std::isdigit(static_cast<unsigned char>(body[j])) || body[j] == '.' || body[j] == '-' ||
                                   body[j] == '+'))
            ++j;
        if (j == i + 1) return false;
        const std::string num = body.substr(i + 1, j - i - 1);
        char* end = nullptr;
        const double v = std::strtod(num.c_str(), &end);
        if (end == num.c_str() || *end != '\0' || !std::isfinite(v)) return false;
        out.push_back({static_cast<char>(std::toupper(static_cast<unsigned char>(c))), v, num});
        i = j;
    }
    return true;
}

}  // namespace

HeightMapResult applyHeightMap(const std::string& gcode, const HeightMap& map, double maxSegment, int decimals) {
    HeightMapResult r;
    if (map.empty() || !(maxSegment > 0.0) || !std::isfinite(maxSegment)) {
        r.text = gcode;
        return r;
    }
    const double nan = std::numeric_limits<double>::quiet_NaN();
    r.text.reserve(gcode.size() + gcode.size() / 4);
    int mode = -1;  // último movimiento modal: 0 (G0), 1 (G1), 2 (arco) o -1 (ninguno / no se toca)
    bool absolute = true;
    double cx = nan, cy = nan, cz = nan;  // posición nominal (la pedida por el G-code, sin la altura)

    std::size_t pos = 0;
    while (pos <= gcode.size()) {
        const std::size_t nl = gcode.find('\n', pos);
        const bool last = nl == std::string::npos;
        std::string line = gcode.substr(pos, last ? std::string::npos : nl - pos);
        pos = last ? gcode.size() + 1 : nl + 1;
        const bool cr = !line.empty() && line.back() == '\r';
        if (cr) line.pop_back();
        std::string out = line;

        // Comentario al final: "(...)" o ";...".
        std::string body = line, comment;
        const std::size_t cp = line.find_first_of("(;");
        if (cp != std::string::npos) {
            body = line.substr(0, cp);
            comment = line.substr(cp);
        }
        while (!body.empty() && (body.back() == ' ' || body.back() == '\t')) body.pop_back();
        std::size_t lead = 0;
        while (lead < body.size() && (body[lead] == ' ' || body[lead] == '\t')) ++lead;
        std::vector<Word> w;
        if (!body.empty() && parseWords(body.substr(lead), w) && !w.empty()) {
            bool explicitMotion = false, hasXYZ = false, foreignG = false;
            int newMode = mode;
            for (const Word& x : w) {
                if (x.letter == 'G') {
                    const int g = static_cast<int>(std::lround(x.value * 10));
                    if (g == 0 || g == 10 || g == 20 || g == 30) {
                        newMode = g / 10;
                        explicitMotion = true;
                    } else if (g == 900) {
                        absolute = true;
                    } else if (g == 910) {
                        absolute = false;
                        r.relativeSeen = true;
                    } else if ((g >= 380 && g <= 399) || (g >= 800 && g <= 899) || g == 280 || g == 300 || g == 281 || g == 301) {
                        newMode = -1;  // sondeo, ciclos fijos, ir al origen: no se tocan
                        foreignG = true;
                        explicitMotion = true;
                    } else if (g != 200 && g != 210 && g != 170 && g != 180 && g != 190 && g != 930 && g != 940 && g != 950 &&
                               !(g >= 540 && g <= 590)) {
                        foreignG = true;  // G43, G92, G4...: un Z ahí no es un movimiento
                    }
                } else if (x.letter == 'X' || x.letter == 'Y' || x.letter == 'Z') {
                    hasXYZ = true;
                }
            }
            if (explicitMotion) mode = newMode;
            const bool coordsHere = hasXYZ && !foreignG;
            if (coordsHere && mode == 2) {
                ++r.arcsSkipped;  // arco: se sigue la posición pero no se compensa
            }
            if (coordsHere && mode >= 0) {
                double tx = cx, ty = cy, tz = cz;
                bool hx = false, hy = false, hz = false;
                std::string feed, tail;
                for (const Word& x : w) {
                    if (x.letter == 'X') { tx = x.value; hx = true; }
                    else if (x.letter == 'Y') { ty = x.value; hy = true; }
                    else if (x.letter == 'Z') { tz = x.value; hz = true; }
                    else if (x.letter == 'F') feed = " F" + x.text;
                    else if (x.letter == 'S' || x.letter == 'T' || x.letter == 'M') tail += std::string(" ") + x.letter + x.text;
                }
                const bool startKnownXY = !std::isnan(cx) && !std::isnan(cy);
                const bool targetKnownXY = !std::isnan(tx) && !std::isnan(ty);
                const std::string cm = comment.empty() ? std::string() : " " + comment;
                if (!absolute || mode == 2) {
                    // sin compensar
                } else if (mode == 0) {
                    if (hz && targetKnownXY) {
                        std::string s = "G00";
                        if (hx) s += " X" + fmt(tx, decimals);
                        if (hy) s += " Y" + fmt(ty, decimals);
                        s += " Z" + fmt(tz + map.at(tx, ty), decimals);
                        out = line.substr(0, lead) + s + feed + tail + cm;
                        ++r.linesChanged;
                    }
                } else if (targetKnownXY && (hx || hy || hz)) {
                    const bool xyMove = (hx || hy) && startKnownXY;
                    const double dx = tx - (startKnownXY ? cx : tx), dy = ty - (startKnownXY ? cy : ty);
                    const double dist = xyMove ? std::hypot(dx, dy) : 0.0;
                    const int n = std::max(1, static_cast<int>(std::ceil(dist / maxSegment - 1e-9)));
                    const double sz = std::isnan(cz) ? tz : cz;
                    out.clear();
                    for (int k = 1; k <= n; ++k) {
                        const double t = static_cast<double>(k) / n;
                        const double px = xyMove ? cx + dx * t : tx, py = xyMove ? cy + dy * t : ty;
                        const double pz = sz + (tz - sz) * t;
                        std::string s = k == 1 ? line.substr(0, lead) : std::string();
                        s += "G01";
                        if (hx || hy) {
                            s += " X" + fmt(px, decimals);
                            s += " Y" + fmt(py, decimals);
                        }
                        s += " Z" + fmt(pz + map.at(px, py), decimals);
                        if (k == 1) s += feed + tail;
                        if (k == n) s += cm;
                        if (k > 1) out += cr ? "\r\n" : "\n";
                        out += s;
                    }
                    r.segmentsAdded += n - 1;
                    ++r.linesChanged;
                }
                if (absolute) {
                    if (hx) cx = tx;
                    if (hy) cy = ty;
                    if (hz) cz = tz;
                } else {
                    cx = cy = cz = nan;  // incremental: se pierde la posición
                }
            }
        }
        r.text += out;
        if (!last) r.text += cr ? "\r\n" : "\n";
        else if (cr) r.text += "\r";
    }
    return r;
}

}  // namespace flatcam
