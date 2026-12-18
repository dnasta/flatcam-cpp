#!/usr/bin/env python3
"""Aplica translation_fixes.json a src/gui/resources/i18n/<idioma>.json (mismo formato que build_translations.py)."""
import json, os
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "src", "gui", "resources", "i18n")


def apply(data, fixes):
    """Cambia en `ui` y `msg` las claves de `fixes` (las que ya existen) y agrega a `msg` las que faltan."""
    for k, v in fixes.items():
        hit = False
        for sec in ("ui", "msg"):
            if k in data[sec]:
                data[sec][k] = v
                hit = True
        if not hit:
            data["msg"][k] = v
    data["msg"] = dict(sorted(data["msg"].items()))
    return data


def main():
    with open(os.path.join(HERE, "translation_fixes.json"), encoding="utf-8") as fh:
        fixes = {k: v for k, v in json.load(fh).items() if not k.startswith("_")}
    for lang, fx in fixes.items():
        path = os.path.join(OUT, lang + ".json")
        with open(path, encoding="utf-8") as fh:
            data = json.load(fh)
        apply(data, fx)
        with open(path, "w", encoding="utf-8") as fh:
            json.dump(data, fh, ensure_ascii=False, indent=0)
        print(lang, "corregido")


if __name__ == "__main__":
    main()
