#!/usr/bin/env python3
"""Arma el manual del usuario como un sitio web estático (GitHub Pages): una carpeta por idioma.

Usa las mismas páginas que el manual de la aplicación (`build_manual.py`, en modo web): las marcas `{{w:...}}`, `{{p:...}}` y
`{{if ...}}` se resuelven sin paneles vivos (los controles desconocidos escriben un guion y las condiciones son falsas), y las
tablas de referencia no llevan la columna "Estado actual". Cada página lleva el índice general a la izquierda y los idiomas
arriba. Solo biblioteca estándar de Python.

Uso: build_site.py --out <carpeta> [--langs es,en] [--base-url https://usuario.github.io/repo/]
"""
import argparse, html, json, os, re, shutil, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_manual as bm  # noqa: E402

LANG_NAMES = {"en": "English", "es": "Español", "de": "Deutsch", "fr": "Français", "it": "Italiano",
              "pt_BR": "Português (Brasil)", "ro": "Română", "ru": "Русский", "tr": "Türkçe"}
SITE_TITLE = {"en": "FlatCAM C++ user manual", "es": "Manual del usuario de FlatCAM C++", "de": "FlatCAM C++ Benutzerhandbuch",
              "fr": "Manuel de l'utilisateur de FlatCAM C++", "it": "Manuale utente di FlatCAM C++",
              "pt_BR": "Manual do usuário do FlatCAM C++", "ro": "Manualul utilizatorului FlatCAM C++",
              "ru": "Руководство пользователя FlatCAM C++", "tr": "FlatCAM C++ kullanım kılavuzu"}
REPO = "https://github.com/dnasta/flatcam-cpp"
TAG = re.compile(r"\{\{\s*(ifnot|if|else|endif|([wp]):)\s*([^}]*?)\s*\}\}")

CSS = """
:root{--fg:#1d2733;--muted:#5b6b7c;--line:#d5dde6;--bg:#fff;--side:#f4f7fa;--accent:#1f5fa8}
@media(prefers-color-scheme:dark){:root{--fg:#e3e9ef;--muted:#9aa9b8;--line:#2e3a47;--bg:#14191f;--side:#1a2128;--accent:#6aa7e8}}
*{box-sizing:border-box}body{margin:0;font:16px/1.55 system-ui,-apple-system,Segoe UI,sans-serif;color:var(--fg);background:var(--bg)}
a{color:var(--accent)}header{display:flex;flex-wrap:wrap;gap:.6rem 1.2rem;align-items:center;padding:.6rem 1rem;border-bottom:1px solid var(--line)}
header .t{font-weight:600}header nav{margin-left:auto;display:flex;flex-wrap:wrap;gap:.2rem .8rem;font-size:.9rem}
.wrap{display:flex;align-items:flex-start}aside{width:19rem;flex:none;position:sticky;top:0;max-height:100vh;overflow:auto;padding:1rem;
background:var(--side);border-right:1px solid var(--line);font-size:.92rem}
aside ul{list-style:none;margin:0;padding-left:1rem}aside>ul{padding-left:0}aside li{margin:.15rem 0}aside a{text-decoration:none}
aside a.cur{font-weight:700}main{flex:1;min-width:0;padding:1.2rem 2rem 4rem;max-width:62rem}
table{border-collapse:collapse;width:100%;font-size:.93rem}td,th{border:1px solid var(--line);padding:.35rem .5rem;vertical-align:top;text-align:left}
th{background:var(--side)}img{max-width:100%;height:auto}code,pre{background:var(--side);border-radius:4px}code{padding:.05rem .3rem}pre{padding:.7rem;overflow:auto}
footer{border-top:1px solid var(--line);padding:1rem;font-size:.85rem;color:var(--muted)}
@media(max-width:800px){.wrap{display:block}aside{position:static;width:auto;max-height:none}main{padding:1rem}}
"""


def resolve(text):
    """Resuelve las marcas sin paneles: `{{w:x}}` -> "-" y las condiciones son falsas (como `renderManualTemplate` sin estado)."""
    if "{{" not in text:
        return text
    out, pos, stack = [], 0, []  # cada nivel: [padre visible, condición]

    def shown():
        return not stack or (stack[-1][0] and stack[-1][1])

    for m in TAG.finditer(text):
        if shown():
            out.append(text[pos:m.start()])
        pos = m.end()
        word = m.group(1)
        if m.group(2):
            if shown():
                out.append("-")
        elif word in ("if", "ifnot"):
            stack.append([shown(), False])
        elif word == "else":
            if stack:
                stack[-1][1] = not stack[-1][1]
        elif word == "endif":
            if stack:
                stack.pop()
    if shown():
        out.append(text[pos:])
    return "".join(out)


def toc_html(toc, titles, lang, current):
    def node(sec):
        pid = sec["id"]
        cls = ' class="cur"' if pid == current else ""
        s = '<li><a%s href="%s.html">%s</a>' % (cls, pid, html.escape(titles.get(pid, pid)))
        kids = sec.get("children", [])
        if kids:
            s += "<ul>" + "".join(node(k) for k in kids) + "</ul>"
        return s + "</li>"
    return "<ul>" + "".join(node(s) for s in toc) + "</ul>"


def page_html(lang, langs, pid, title, body, toc, titles):
    names = " ".join('<a href="../%s/%s.html">%s</a>' % (l, pid if os.path.exists(os.path.join(OUT, l, pid + ".html")) else "index", LANG_NAMES[l])
                     for l in langs if l != lang)
    return ('<!doctype html><html lang="%s"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">'
            "<title>%s - %s</title><style>%s</style></head><body>"
            '<header><span class="t"><a href="index.html">%s</a></span><nav>%s <a href="%s">GitHub</a></nav></header>'
            '<div class="wrap"><aside>%s</aside><main><h1>%s</h1>%s</main></div>'
            '<footer>FlatCAM C++ - MIT - <a href="%s">%s</a></footer></body></html>') % (
        lang.replace("_", "-"), html.escape(title), html.escape(SITE_TITLE[lang]), CSS, html.escape(SITE_TITLE[lang]), names, REPO,
        toc_html(toc, titles, lang, pid), html.escape(title), body, REPO, REPO)


OUT = ""


def main():
    global OUT
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--langs", default=",".join(bm.LANGS))
    a = ap.parse_args()
    OUT = os.path.abspath(a.out)
    langs = a.langs.split(",")
    bm.WEB = True
    shutil.rmtree(OUT, ignore_errors=True)
    os.makedirs(OUT)
    tmp = tempfile.mkdtemp(prefix="manual_site_")
    built = {}
    for lang in langs:
        stage, toc, titles = bm.build_lang(lang, tmp, None)
        built[lang] = (stage, toc, titles)
        os.makedirs(os.path.join(OUT, lang))
        if os.path.isdir(os.path.join(stage, "images")):
            shutil.copytree(os.path.join(stage, "images"), os.path.join(OUT, lang, "images"))
        for pid in titles:  # primero se copian los nombres para que el selector de idioma sepa qué páginas existen
            open(os.path.join(OUT, lang, pid + ".html"), "w").close()
    for lang in langs:
        stage, toc, titles = built[lang]
        for pid, title in titles.items():
            with open(os.path.join(stage, pid + ".html"), encoding="utf-8") as fh:
                raw = fh.read()
            m = re.search(r"<body><h1>.*?</h1>(.*)</body></html>\s*$", raw, re.S)
            body = resolve(m.group(1) if m else raw)
            with open(os.path.join(OUT, lang, pid + ".html"), "w", encoding="utf-8") as fh:
                fh.write(page_html(lang, langs, pid, title, body, toc, titles))
    # Portada: elige el idioma del navegador y ofrece la lista.
    links = "".join('<li><a href="%s/index.html">%s</a></li>' % (l, LANG_NAMES[l]) for l in langs)
    with open(os.path.join(OUT, "index.html"), "w", encoding="utf-8") as fh:
        fh.write('<!doctype html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">'
                 "<title>FlatCAM C++</title><style>%s</style></head><body><main><h1>FlatCAM C++</h1><ul>%s</ul>"
                 '<p><a href="%s">%s</a></p></main><script>'
                 "var have=%s,l=(navigator.language||'en').replace('-','_'),s=l.split('_')[0];"
                 "var pick=have.indexOf(l)>=0?l:(have.indexOf(s)>=0?s:(l=='pt_PT'?'pt_BR':null));"
                 "if(!pick&&s=='pt')pick='pt_BR';if(pick)location.replace(pick+'/index.html');</script></body></html>" % (
                     CSS, links, REPO, REPO, json.dumps(langs)))
    open(os.path.join(OUT, ".nojekyll"), "w").close()
    shutil.rmtree(tmp, ignore_errors=True)
    print("sitio ->", OUT, "(%d idiomas)" % len(langs))


if __name__ == "__main__":
    main()
