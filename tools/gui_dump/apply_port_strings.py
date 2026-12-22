#!/usr/bin/env python3
"""Mezcla `port_strings.json` (textos propios del port) y la traducción de "Close" en el `msg` de cada
src/gui/resources/i18n/<idioma>.json ya generado (mismo formato que build_translations.py). Es idempotente."""
import json, os
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "src", "gui", "resources", "i18n")
# Los botones de salida de una ventana dicen "Salir" (pedido del usuario), no "Cerca".
EXIT = {"en": "Exit", "es": "Salir", "de": "Beenden", "fr": "Quitter", "it": "Esci", "pt_BR": "Sair", "ro": "Ieșire",
        "ru": "Выход", "tr": "Çıkış"}


def main():
    with open(os.path.join(HERE, "port_strings.json"), encoding="utf-8") as fh:
        port = {k: v for k, v in json.load(fh).items() if not k.startswith("_")}
    for lang in EXIT:
        path = os.path.join(OUT, lang + ".json")
        with open(path, encoding="utf-8") as fh:
            data = json.load(fh)
        for k, tr in port.items():
            if tr.get(lang) and tr[lang] != k:
                data["msg"][k] = tr[lang]
        for sec in ("ui", "msg"):
            if "Close" in data[sec] or lang == "en":
                data[sec]["Close"] = EXIT[lang]
        data["msg"]["Close"] = EXIT[lang]
        pats = set(data.get("patterns", []))
        pats.update(k for k, v in port.items() if "%1" in k and v.get("pattern"))
        data["patterns"] = sorted(pats)
        data["msg"] = dict(sorted(data["msg"].items()))
        with open(path, "w", encoding="utf-8") as fh:
            json.dump(data, fh, ensure_ascii=False, indent=0)
        print(lang, "ok")


if __name__ == "__main__":
    main()
