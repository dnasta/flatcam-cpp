// Vuelca el diccionario de comandos (en inglés) a JSON: lo usa el manual (docs/manual/gcode_commands.json) y de ahí
// salen los textos que hay que traducir.
// Uso: tools/dump_gcode_commands.sh   (compila este archivo con GcodeDictionary.cpp y escribe el JSON)
#include <cstdio>
#include <string>

#include "cam/GcodeDictionary.h"

static void esc(const std::string& s) {
    std::putchar('"');
    for (char c : s) {
        if (c == '"' || c == '\\') { std::putchar('\\'); std::putchar(c); }
        else if (c == '\n') std::fputs("\\n", stdout);
        else std::putchar(c);
    }
    std::putchar('"');
}
static void field(const char* k, const std::string& v, bool comma = true) {
    std::printf("      \"%s\": ", k);
    esc(v);
    std::puts(comma ? "," : "");
}

int main() {
    const auto& d = flatcam::GcodeDictionary::instance();
    std::puts("{\n  \"groups\": [");
    const auto groups = d.groups();
    for (size_t i = 0; i < groups.size(); ++i) {
        std::fputs("    ", stdout);
        esc(groups[i]);
        std::puts(i + 1 < groups.size() ? "," : "");
    }
    std::puts("  ],\n  \"commands\": [");
    const auto& cmds = d.commands();
    for (size_t i = 0; i < cmds.size(); ++i) {
        const auto& c = cmds[i];
        std::puts("    {");
        field("id", c.id);
        std::fputs("      \"spellings\": [", stdout);
        for (size_t k = 0; k < c.spellings.size(); ++k) { if (k) std::fputs(", ", stdout); esc(c.spellings[k]); }
        std::puts("],");
        field("group", c.group);
        field("title", c.title);
        field("summary", c.summary);
        field("detail", c.detail);
        field("syntax", c.syntax);
        field("example", c.example);
        std::fputs("      \"postprocessors\": [", stdout);
        for (size_t k = 0; k < c.postprocessors.size(); ++k) { if (k) std::fputs(", ", stdout); esc(c.postprocessors[k]); }
        std::puts("],\n      \"params\": [");
        for (size_t k = 0; k < c.params.size(); ++k) {
            const auto& p = c.params[k];
            std::fputs("        {\"letter\": ", stdout); esc(p.letter);
            std::fputs(", \"name\": ", stdout); esc(p.name);
            std::fputs(", \"desc\": ", stdout); esc(p.desc);
            std::fputs(", \"example\": ", stdout); esc(p.example);
            std::printf(", \"optional\": %s, \"positional\": %s}%s\n", p.optional ? "true" : "false", p.positional ? "true" : "false",
                        k + 1 < c.params.size() ? "," : "");
        }
        std::printf("      ]\n    }%s\n", i + 1 < cmds.size() ? "," : "");
    }
    std::puts("  ]\n}");
}
