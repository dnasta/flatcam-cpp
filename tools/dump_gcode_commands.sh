#!/bin/sh
# Regenera docs/manual/gcode_commands.json desde el diccionario de comandos (src/cam/GcodeDictionary.cpp).
set -e
cd "$(dirname "$0")/.."
T="${TMPDIR:-/tmp}/dump_gcode_commands.$$"
c++ -std=c++17 -Isrc tools/dump_gcode_strings.cpp src/cam/GcodeDictionary.cpp -o "$T"
"$T" > docs/manual/gcode_commands.json
rm -f "$T"
echo "docs/manual/gcode_commands.json"
