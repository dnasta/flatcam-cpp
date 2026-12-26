#!/usr/bin/env python3
"""Genera src/cam/generated/GcodeUsage.h: qué postprocesadores escriben cada comando.

Lee los textos de referencia de los 20 postprocesadores originales (tests/golden_preprocessors.h, que sale del oráculo
con el código de FlatCAM) y anota, para cada comando, los postprocesadores que lo emiten.
Uso: python3 tools/gen_gcode_usage.py
"""
import collections
import pathlib
import re

root = pathlib.Path(__file__).resolve().parent.parent
src = (root / "tests/golden_preprocessors.h").read_text(encoding="utf-8").split("\n")
start = next(i for i, l in enumerate(src) if l.startswith("struct Case"))
txt = "\n".join(src[start:])
usage = collections.defaultdict(set)


def canon(word):
    m = re.match(r"^([GM])0*(\d+)(\.\d+)?$", word)
    if m:
        return f"{m.group(1)}{int(m.group(2))}{m.group(3) or ''}"
    return word


for m in re.finditer(r'\{"([^"]+)",\s*\d+,\s*"([^"]+)",\s*((?:"(?:[^"\\]|\\.)*"\s*)+)\}', txt):
    pp, _meth, lit = m.groups()
    body = "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', lit)).replace("\\n", "\n").replace('\\"', '"')
    for line in body.split("\n"):
        l = line.strip()
        if not l or l.startswith("("):
            continue
        if l.startswith(";;^"):
            usage["^IN"].add(pp)
            continue
        if l.startswith(";"):
            usage[";"].add(pp)
            continue
        if re.match(r"^Z-?[\d.]+,-?[\d.]+,-?[\d.]+;", l):
            usage["RZ"].add(pp)
            continue
        for w in re.findall(r"(?:^|\s)([GM]\d+(?:\.\d+)?)(?=\s|$)", l):
            usage[canon(w)].add(pp)
        first = re.match(r"^(!MC\d|\^PA|@pause|[A-Z_]{2,}|[A-Z])(?=[\d;\s.,-]|$)", l)
        if first:
            k = first.group(1)
            k = "!MC" if k.startswith("!MC") else k
            if k in ("G", "M"):
                continue
            usage[canon(k)].add(pp)
        for w in re.findall(r"(?:^|\s)([TFS])-?\d", l):
            usage[w].add(pp)

# Generic_Custom (agregado del port, no está en el oráculo) escribe como `default` salvo el encendido y apagado de la
# herramienta, cuyos códigos define el usuario: los comandos de `default` son también los suyos.
for k in list(usage):
    if "default" in usage[k]:
        usage[k].add("Generic_Custom")

out = root / "src/cam/generated/GcodeUsage.h"
lines = [
    "// ARCHIVO GENERADO por tools/gen_gcode_usage.py - no editar a mano.",
    "// Postprocesadores que escriben cada comando (a partir de las salidas de referencia del original).",
    "#pragma once",
    "namespace flatcam::gcode_usage {",
    "struct Entry { const char* id; const char* postprocessors; };",
    "inline constexpr Entry kUsage[] = {",
]
for k in sorted(usage):
    lines.append(f'    {{"{k}", "{" ".join(sorted(usage[k]))}"}},')
lines += ["};", "}  // namespace flatcam::gcode_usage", ""]
out.write_text("\n".join(lines), encoding="utf-8")
print(len(usage), "comandos ->", out)
