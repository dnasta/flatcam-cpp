#!/usr/bin/env python3
"""Arma el manual del usuario (Qt Help): un .qch por idioma.

Entradas:
  docs/manual/<idioma>/<id>.html   páginas escritas a mano (un fragmento HTML; la primera línea es `<!--title: ...-->`).
                                   Si falta en un idioma se usa la de inglés.
  docs/manual/toc.json             el orden del índice general.
  docs/manual/images/*.png         capturas de pantalla.
  tools/gui_dump/panels/*.json     los paneles del original (cada campo con su ayuda): de ahí sale la REFERENCIA de
                                   cada herramienta, objeto, editor y de Preferencias, en los 9 idiomas, con los textos
                                   traducidos del propio catálogo de la aplicación (src/gui/resources/i18n/*.json).
  tools/gui_dump/main_gui.json     los menús.

Las páginas llevan marcas que la aplicación resuelve al mostrarlas, para que el manual siga lo que el usuario cambia:
  {{w:miembro}}            estado actual del control `miembro` del panel de la página (casilla, botón de opción, combo,
                           número o texto).
  {{p:clave}}              valor actual de la opción `clave` de Preferencias.
  {{if w:miembro=valor}} ... {{endif}}   y   {{ifnot w:miembro=valor}} ... {{endif}}   (también con `p:`).
Uso: build_manual.py --out <carpeta> [--qhelpgenerator <ruta>] [--langs es,en]
"""
import argparse, html, json, os, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
PANELS = os.path.join(ROOT, "tools", "gui_dump", "panels")
I18N = os.path.join(ROOT, "src", "gui", "resources", "i18n")
DOCS = os.path.join(ROOT, "docs", "manual")
LANGS = ["en", "es", "de", "fr", "it", "pt_BR", "ro", "ru", "tr"]
# Modo web (tools/manual/build_site.py): las tablas de referencia no llevan la columna "Estado actual", que solo tiene sentido
# dentro de la aplicación (lee el estado de los paneles).
WEB = False

# Páginas de referencia generadas: panel -> (id de la página, grupo)
REFERENCE = [
    ("GerberObjectUI", "obj_gerber"), ("ExcellonObjectUI", "obj_excellon"), ("GeometryObjectUI", "obj_geometry"),
    ("CNCObjectUI", "obj_cncjob"), ("ScriptObjectUI", "obj_script"), ("DocumentObjectUI", "obj_document"),
    ("NccToolUI", "tool_ncc"), ("PaintToolUI", "tool_paint"), ("IsolationToolUI", "tool_isolation"),
    ("DrillingToolUI", "tool_drilling"), ("CutOutToolUI", "tool_cutout"), ("DblSidedToolUI", "tool_dblsided"),
    ("TransformToolUI", "tool_transform"), ("DistanceToolUI", "tool_distance"), ("DistanceMinToolUI", "tool_distancemin"),
    ("PropertiesToolUI", "tool_properties"), ("PanelizeToolUI", "tool_panelize"), ("InvertToolUI", "tool_invert"),
    ("CalculatorsToolUI", "tool_calculators"), ("CornersToolUI", "tool_corners"),
    ("ExtractDrillsToolUI", "tool_extractdrills"), ("PunchToolUI", "tool_punch"), ("SubToolUI", "tool_sub"),
    ("OptimalToolUI", "tool_optimal"), ("EtchToolUI", "tool_etch"), ("AlignToolUI", "tool_align"),
    ("FiducialsToolUI", "tool_fiducials"), ("QRCodeToolUI", "tool_qrcode"), ("ThievingToolUI", "tool_thieving"),
    ("RulesToolUI", "tool_rules"), ("SolderPasteToolUI", "tool_solderpaste"), ("CalibrationToolUI", "tool_calibration"),
    ("PcbWizardToolUI", "tool_pcbwizard"), ("FilmToolUI", "tool_film"), ("ImageToolUI", "tool_image"),
    ("ToolsDB2UI", "tool_database"), ("GeoEditorUI", "ed_geometry"), ("GeoPaintToolUI", "ed_geo_paint"),
    ("GeoTransformToolUI", "ed_geo_transform"), ("GeoTextToolUI", "ed_geo_text"), ("ExcEditorUI", "ed_excellon"),
    ("GrbEditorUI", "ed_gerber"), ("GrbTransformToolUI", "ed_grb_transform"), ("GCodeEditorUI", "ed_gcode"),
    ("PreferencesTabUI", "prefs"),
]
# Textos de las páginas generadas (el resto sale de los catálogos de la aplicación).
GEN = {
    "field": {"en": "Field", "es": "Campo", "de": "Feld", "fr": "Champ", "it": "Campo", "pt_BR": "Campo", "ro": "Câmp", "ru": "Поле", "tr": "Alan"},
    "kind": {"en": "Control", "es": "Control", "de": "Steuerelement", "fr": "Contrôle", "it": "Controllo", "pt_BR": "Controle", "ro": "Control", "ru": "Элемент", "tr": "Denetim"},
    "what": {"en": "What it does", "es": "Qué hace", "de": "Funktion", "fr": "Rôle", "it": "Funzione", "pt_BR": "O que faz", "ro": "Ce face", "ru": "Назначение", "tr": "Ne yapar"},
    "now": {"en": "Current state", "es": "Estado actual", "de": "Aktueller Zustand", "fr": "État actuel", "it": "Stato attuale", "pt_BR": "Estado atual", "ro": "Stare curentă", "ru": "Текущее состояние", "tr": "Geçerli durum"},
    "reference": {"en": "Reference of every field", "es": "Referencia de cada campo", "de": "Referenz aller Felder", "fr": "Référence de chaque champ", "it": "Riferimento di ogni campo", "pt_BR": "Referência de cada campo", "ro": "Referința fiecărui câmp", "ru": "Справочник по каждому полю", "tr": "Her alanın başvurusu"},
    "reference_note": {
        "en": "This table is generated from the application's own panel: the labels and explanations are the ones you see in the program, in your language. The <b>Current state</b> column shows what the control has right now and changes as you change the panel.",
        "es": "Esta tabla sale del propio panel de la aplicación: los rótulos y las explicaciones son los que ves en el programa, en tu idioma. La columna <b>Estado actual</b> muestra lo que tiene el control en este momento y cambia a medida que cambiás el panel.",
        "de": "Diese Tabelle wird aus dem Bedienfeld des Programms selbst erzeugt: Beschriftungen und Erklärungen sind die im Programm sichtbaren, in Ihrer Sprache. Die Spalte <b>Aktueller Zustand</b> zeigt, was das Steuerelement gerade hat, und ändert sich mit dem Bedienfeld.",
        "fr": "Ce tableau est généré à partir du panneau du programme lui-même : les libellés et les explications sont ceux que vous voyez dans l'application, dans votre langue. La colonne <b>État actuel</b> montre ce que le contrôle contient en ce moment et change avec le panneau.",
        "it": "Questa tabella è generata dal pannello stesso del programma: etichette e spiegazioni sono quelle che vedi nell'applicazione, nella tua lingua. La colonna <b>Stato attuale</b> mostra ciò che il controllo ha adesso e cambia con il pannello.",
        "pt_BR": "Esta tabela é gerada a partir do próprio painel do programa: os rótulos e as explicações são os que você vê no aplicativo, no seu idioma. A coluna <b>Estado atual</b> mostra o que o controle tem agora e muda conforme você muda o painel.",
        "ro": "Acest tabel este generat din panoul aplicației: etichetele și explicațiile sunt cele din program, în limba dumneavoastră. Coloana <b>Stare curentă</b> arată ce are controlul acum și se schimbă odată cu panoul.",
        "ru": "Эта таблица создана из самой панели программы: подписи и пояснения те же, что вы видите в программе, на вашем языке. Столбец <b>Текущее состояние</b> показывает, что сейчас выбрано в элементе, и меняется вместе с панелью.",
        "tr": "Bu tablo programın kendi panelinden üretilir: etiketler ve açıklamalar programda gördüklerinizdir, kendi dilinizde. <b>Geçerli durum</b> sütunu denetimin şu anki değerini gösterir ve panel değiştikçe değişir."},
    "prefs_note": {
        "en": "The <b>Current state</b> column shows the <i>applied</i> value of each option (what the program uses now). Change it in <b>Edit -> Preferences</b> and press <b>Apply</b> or <b>Save</b>.",
        "es": "La columna <b>Estado actual</b> muestra el valor <i>aplicado</i> de cada opción (el que usa el programa ahora). Cambialo en <b>Editar -> Preferencias</b> y apretá <b>Aplicar</b> o <b>Guardar</b>.",
        "de": "Die Spalte <b>Aktueller Zustand</b> zeigt den <i>angewendeten</i> Wert jeder Option. Ändern unter <b>Bearbeiten -> Einstellungen</b>, dann <b>Anwenden</b> oder <b>Speichern</b>.",
        "fr": "La colonne <b>État actuel</b> montre la valeur <i>appliquée</i> de chaque option. Modifiez-la dans <b>Édition -> Préférences</b> puis <b>Appliquer</b> ou <b>Enregistrer</b>.",
        "it": "La colonna <b>Stato attuale</b> mostra il valore <i>applicato</i> di ogni opzione. Modificalo in <b>Modifica -> Preferenze</b> e premi <b>Applica</b> o <b>Salva</b>.",
        "pt_BR": "A coluna <b>Estado atual</b> mostra o valor <i>aplicado</i> de cada opção. Altere em <b>Editar -> Preferências</b> e pressione <b>Aplicar</b> ou <b>Salvar</b>.",
        "ro": "Coloana <b>Stare curentă</b> arată valoarea <i>aplicată</i> a fiecărei opțiuni. Schimbați-o în <b>Editare -> Preferințe</b> și apăsați <b>Aplică</b> sau <b>Salvează</b>.",
        "ru": "Столбец <b>Текущее состояние</b> показывает <i>применённое</i> значение каждой опции. Измените его в <b>Правка -> Настройки</b> и нажмите <b>Применить</b> или <b>Сохранить</b>.",
        "tr": "<b>Geçerli durum</b> sütunu her seçeneğin <i>uygulanmış</i> değerini gösterir. <b>Düzenle -> Tercihler</b> bölümünde değiştirip <b>Uygula</b> veya <b>Kaydet</b> düğmesine basın."},
    "kinds": {
        "check": {"en": "checkbox", "es": "casilla", "de": "Kontrollkästchen", "fr": "case à cocher", "it": "casella", "pt_BR": "caixa de seleção", "ro": "casetă", "ru": "флажок", "tr": "onay kutusu"},
        "radio": {"en": "radio buttons", "es": "botones de opción", "de": "Optionsfelder", "fr": "boutons radio", "it": "pulsanti di opzione", "pt_BR": "botões de opção", "ro": "butoane radio", "ru": "переключатель", "tr": "seçenek düğmeleri"},
        "combo": {"en": "drop-down list", "es": "lista desplegable", "de": "Dropdown-Liste", "fr": "liste déroulante", "it": "elenco a discesa", "pt_BR": "lista suspensa", "ro": "listă derulantă", "ru": "выпадающий список", "tr": "açılır liste"},
        "number": {"en": "number", "es": "número", "de": "Zahl", "fr": "nombre", "it": "numero", "pt_BR": "número", "ro": "număr", "ru": "число", "tr": "sayı"},
        "text": {"en": "text", "es": "texto", "de": "Text", "fr": "texte", "it": "testo", "pt_BR": "texto", "ro": "text", "ru": "текст", "tr": "metin"},
        "button": {"en": "button", "es": "botón", "de": "Schaltfläche", "fr": "bouton", "it": "pulsante", "pt_BR": "botão", "ro": "buton", "ru": "кнопка", "tr": "düğme"},
        "color": {"en": "color", "es": "color", "de": "Farbe", "fr": "couleur", "it": "colore", "pt_BR": "cor", "ro": "culoare", "ru": "цвет", "tr": "renk"},
        "table": {"en": "table", "es": "tabla", "de": "Tabelle", "fr": "tableau", "it": "tabella", "pt_BR": "tabela", "ro": "tabel", "ru": "таблица", "tr": "tablo"},
    },
    "options": {"en": "Options", "es": "Opciones", "de": "Optionen", "fr": "Options", "it": "Opzioni", "pt_BR": "Opções", "ro": "Opțiuni", "ru": "Варианты", "tr": "Seçenekler"},
    "menus": {"en": "Menus and shortcuts", "es": "Menús y atajos", "de": "Menüs und Tastenkürzel", "fr": "Menus et raccourcis", "it": "Menu e scorciatoie", "pt_BR": "Menus e atalhos", "ro": "Meniuri și comenzi rapide", "ru": "Меню и сочетания клавиш", "tr": "Menüler ve kısayollar"},
    "menus_note": {
        "en": "Every menu of the main window, with the explanation each entry shows as a tooltip and its keyboard shortcut.",
        "es": "Todos los menús de la ventana principal, con la explicación que cada entrada muestra como ayuda emergente y su atajo de teclado.",
        "de": "Alle Menüs des Hauptfensters mit der Erklärung jedes Eintrags (Kurzinfo) und seinem Tastenkürzel.",
        "fr": "Tous les menus de la fenêtre principale, avec l'explication de chaque entrée (info-bulle) et son raccourci clavier.",
        "it": "Tutti i menu della finestra principale, con la spiegazione di ogni voce (suggerimento) e la sua scorciatoia.",
        "pt_BR": "Todos os menus da janela principal, com a explicação de cada item (dica) e seu atalho de teclado.",
        "ro": "Toate meniurile ferestrei principale, cu explicația fiecărei intrări (indiciu) și comanda rapidă de la tastatură.",
        "ru": "Все меню главного окна с пояснением каждого пункта (подсказка) и его сочетанием клавиш.",
        "tr": "Ana pencerenin tüm menüleri, her girişin açıklaması (ipucu) ve klavye kısayolu ile."},
    "shortcut": {"en": "Shortcut", "es": "Atajo", "de": "Kürzel", "fr": "Raccourci", "it": "Scorciatoia", "pt_BR": "Atalho", "ro": "Comandă rapidă", "ru": "Клавиши", "tr": "Kısayol"},
    "entry": {"en": "Entry", "es": "Entrada", "de": "Eintrag", "fr": "Entrée", "it": "Voce", "pt_BR": "Item", "ro": "Intrare", "ru": "Пункт", "tr": "Giriş"},
}


def load_lang(lang):
    if lang == "en":
        return {}, {}
    with open(os.path.join(I18N, lang + ".json"), encoding="utf-8") as fh:
        d = json.load(fh)
    return d["ui"], d["msg"]


class Loc:
    def __init__(self, lang):
        self.lang = lang
        self.ui, self.msg = load_lang(lang)

    def __call__(self, text):
        if not text:
            return ""
        return self.ui.get(text) or self.msg.get(text) or text

    def label(self, key):
        """Rótulo de la interfaz para una clave en inglés (menús sin atajo ni &); None si el catálogo no lo tiene."""
        if self.lang == "en":
            return key
        for d in (self.ui, self.msg):
            if key in d:
                return d[key].split("\t")[0].replace("&", "")
        if not hasattr(self, "_tabbed"):
            self._tabbed = {}
            for d in (self.msg, self.ui):
                for k, v in d.items():
                    if "\t" in k:
                        self._tabbed.setdefault(k.split("\t")[0], v.split("\t")[0].replace("&", ""))
        return self._tabbed.get(key)

    def g(self, key, sub=None):
        d = GEN[key] if sub is None else GEN[key][sub]
        return d.get(self.lang) or d["en"]


def esc(t):
    return html.escape(t, quote=False)


def rich(t):
    """Texto de la interfaz -> HTML: si ya trae etiquetas se respeta; si no, se escapa y los saltos pasan a <br>."""
    if re.search(r"<[a-zA-Z/]", t):
        return t.replace("\n", "<br>")
    return esc(t).replace("\n", "<br>")


def prop(node, key, default=None):
    p = node.get("props", {}).get(key)
    return p["v"] if isinstance(p, dict) and "v" in p else default


def iter_nodes(obj):
    if isinstance(obj, dict):
        if "py" in obj and "qt" in obj:
            yield obj
        for v in obj.values():
            yield from iter_nodes(v)
    elif isinstance(obj, list):
        for v in obj:
            yield from iter_nodes(v)


CHECK = {"QCheckBox", "FCCheckBox"}
RADIO = {"RadioSet"}
COMBO = {"QComboBox", "FCComboBox", "FCComboBox2"}
NUMBER = {"FCSpinner", "FCDoubleSpinner", "QSpinBox", "QDoubleSpinBox", "NumericalEvalEntry", "NumericalEvalTupleEntry"}
TEXT = {"FCEntry", "QLineEdit", "FCEntry2", "FCTextArea", "QTextEdit", "QPlainTextEdit", "EvalEntry"}
BUTTON = {"QPushButton", "FCButton", "QToolButton"}
COLOR = {"FCColorEntry"}
TABLE = {"FCTable", "QTableWidget"}
LABEL = {"FCLabel", "QLabel"}


def fields_of(panel):
    """Recorre un panel y devuelve [("h", texto) | ("f", {nombre, rótulo, ayuda, tipo, opciones, miembro})]."""
    out = []
    pending = None  # (texto, ayuda, negrita)
    for n in iter_nodes(panel["root"]):
        py = n["py"]
        if py in LABEL:
            text = prop(n, "text", "")
            if not text or not text.strip():
                continue
            font = prop(n, "font", {})
            bold = bool(isinstance(font, dict) and font.get("bold"))
            if pending:
                out.append(("h" if pending[2] and not pending[1] else "p", pending))
            pending = (text, prop(n, "toolTip", ""), bold)
            continue
        kind = None
        opts = []
        if py in CHECK: kind = "check"
        elif py in RADIO:
            kind = "radio"; opts = [c["label"] for c in n.get("choices", [])]
        elif py in COMBO:
            kind = "combo"
            for it in n.get("items", []):
                opts.append(it if isinstance(it, str) else it.get("text", ""))
        elif py in NUMBER: kind = "number"
        elif py in TEXT: kind = "text"
        elif py in BUTTON: kind = "button"
        elif py in COLOR: kind = "color"
        elif py in TABLE: kind = "table"
        if not kind:
            continue
        own_text = prop(n, "text", "") if kind in ("check", "button") else ""
        own_tip = prop(n, "toolTip", "") or ""
        if kind == "button" and not own_text and not own_tip:
            continue
        label = own_text or (pending[0] if pending else "")
        tip = own_tip or (pending[1] if pending and not own_text else "")
        if pending and not own_text:
            pending = None
        elif pending and own_text and kind in ("check", "button"):
            # una etiqueta suelta antes de una casilla es su sección: se muestra como título
            out.append(("h" if pending[2] else "p", pending))
            pending = None
        if not label and not tip:
            continue
        out.append(("f", {"label": label, "tip": tip, "kind": kind, "opts": opts, "member": n.get("name")}))
    if pending:
        out.append(("p", pending))
    return out


def panel_title(panel, loc):
    for n in iter_nodes(panel["root"]):
        if n["py"] in LABEL:
            t = prop(n, "text", "")
            if t and t.strip():
                return re.sub(r"<[^>]+>", "", loc(t)).strip()
    return panel.get("class", "")


def reference_html(panel, loc, pref_map=None, with_state=True):
    rows = []
    for kind, item in fields_of(panel):
        if kind == "h":
            rows.append('<tr><td colspan="%d" bgcolor="#e8eef6"><b>%s</b></td></tr>' % (3 if WEB else 4, rich(loc(item[0]))))
        elif kind == "p":
            tip = " " + rich(loc(item[1])) if item[1] else ""
            rows.append('<tr><td colspan="%d">%s%s</td></tr>' % (3 if WEB else 4, rich(loc(item[0])), tip))
        else:
            f = item
            label = re.sub(r"<[^>]+>", "", loc(f["label"])).strip() or "?"
            anchor = ' name="w_%s"' % f["member"] if f["member"] else ""
            tip = rich(loc(f["tip"])) if f["tip"] else "&nbsp;"
            if f["opts"]:
                tip += "<br><i>%s:</i> %s" % (loc.g("options"), " | ".join(esc(re.sub(r"<[^>]+>", "", loc(o))) for o in f["opts"]))
            state = "&nbsp;"
            if with_state and f["kind"] not in ("button", "table"):
                if pref_map is not None:
                    key = pref_map.get(f["member"])
                    if key:
                        state = "{{p:%s}}" % key
                elif f["member"]:
                    state = "{{w:%s}}" % f["member"]
            if WEB:
                rows.append('<tr><td><a%s></a><b>%s</b></td><td>%s</td><td>%s</td></tr>' % (
                    anchor, esc(label), loc.g("kinds", f["kind"]), tip))
            else:
                rows.append('<tr><td><a%s></a><b>%s</b></td><td>%s</td><td>%s</td><td>%s</td></tr>' % (
                    anchor, esc(label), loc.g("kinds", f["kind"]), tip, state))
    if WEB:
        head = '<tr bgcolor="#d0dcec"><th>%s</th><th>%s</th><th>%s</th></tr>' % (loc.g("field"), loc.g("kind"), loc.g("what"))
    else:
        head = '<tr bgcolor="#d0dcec"><th>%s</th><th>%s</th><th>%s</th><th>%s</th></tr>' % (
            loc.g("field"), loc.g("kind"), loc.g("what"), loc.g("now"))
    return '<table border="1" cellspacing="0" cellpadding="4" width="100%%">%s%s</table>' % (head, "".join(rows))


def menus_html(loc):
    with open(os.path.join(ROOT, "tools", "gui_dump", "main_gui.json"), encoding="utf-8") as fh:
        d = json.load(fh)
    acts = d["actions"]
    out = []

    def split_text(t):
        if "\t" in t:
            a, b = t.split("\t", 1)
            return a, b
        return t, ""

    def walk_menu(aid, depth):
        a = acts.get(aid)
        if not a:
            return
        p = a.get("props", {})
        text = p.get("text", {}).get("v", "")
        if a.get("separator") or not text:
            return
        name, sc = split_text(loc(text) if "\t" not in text else loc(text))
        if "\t" in text:
            en_name, en_sc = split_text(text)
            name = loc(en_name + "\t" + en_sc) if (en_name + "\t" + en_sc) in (loc.ui or {}) else loc(en_name)
            name, sc = split_text(name) if "\t" in name else (name, en_sc)
        tip = p.get("toolTip", {}).get("v", "")
        menu = a.get("menu")
        pad = "&nbsp;" * 6 * depth
        if menu:
            out.append('<tr><td colspan="3" bgcolor="#e8eef6">%s<b>%s</b></td></tr>' % (pad, esc(re.sub("&", "", name))))
            for sub in menu.get("items", []):
                walk_menu(sub, depth + 1)
        else:
            tip_en = tip.split("\t")[0].strip()
            tip_l = rich(loc(tip_en)) if tip_en and tip_en != split_text(text)[0].strip() else "&nbsp;"
            out.append("<tr><td>%s%s</td><td>%s</td><td>%s</td></tr>" % (pad, esc(re.sub("&", "", name)), esc(sc) or "&nbsp;", tip_l))

    for aid in d["window"]["menubar"]["items"]:
        walk_menu(aid, 0)
    head = '<tr bgcolor="#d0dcec"><th>%s</th><th>%s</th><th>%s</th></tr>' % (loc.g("entry"), loc.g("shortcut"), loc.g("what"))
    return '<table border="1" cellspacing="0" cellpadding="4" width="100%%">%s%s</table>' % (head, "".join(out))


def gcode_commands_html(loc):
    """La referencia de todos los comandos de código G de los postprocesadores (docs/manual/gcode_commands.json, que sale de
    src/cam/GcodeDictionary.cpp con tools/dump_gcode_commands.sh), con los textos del catálogo en el idioma de la página."""
    with open(os.path.join(DOCS, "gcode_commands.json"), encoding="utf-8") as fh:
        d = json.load(fh)
    out = ["<p>%s</p>" % esc(loc("All the commands written by the FlatCAM postprocessors"))]
    by_group = {}
    for c in d["commands"]:
        by_group.setdefault(c["group"], []).append(c)
    out.append("<ul>")
    for g in d["groups"]:
        out.append('<li><a href="#g_%s">%s</a>: %s</li>' % (re.sub(r"\W", "_", g), esc(loc(g)),
                   ", ".join('<a href="#c_%s">%s</a>' % (re.sub(r"\W", "_", c["id"]), esc(c["spellings"][0])) for c in by_group[g])))
    out.append("</ul>")
    by_pp = {}
    for c in d["commands"]:
        for pp in c["postprocessors"]:
            by_pp.setdefault(pp, []).append(c)
    out.append("<h2>%s</h2><p>%s</p>" % (esc(loc("Commands by postprocessor")),
               esc(loc("Each postprocessor writes its own dialect: this table shows the commands each one emits."))))
    out.append('<table border="1" cellspacing="0" cellpadding="4" width="100%">')
    for pp in sorted(by_pp, key=str.lower):
        out.append("<tr><td><b>%s</b></td><td>%s</td></tr>" % (esc(pp), ", ".join(
            '<a href="#c_%s">%s</a>' % (re.sub(r"\\W", "_", c["id"]), esc(c["spellings"][0])) for c in by_pp[pp])))
    out.append("</table>")
    for g in d["groups"]:
        out.append('<h2><a name="g_%s"></a>%s</h2>' % (re.sub(r"\W", "_", g), esc(loc(g))))
        for c in by_group[g]:
            out.append('<h3><a name="c_%s"></a>%s &mdash; %s</h3>' % (re.sub(r"\W", "_", c["id"]), esc(" / ".join(c["spellings"])), esc(loc(c["title"]))))
            out.append("<p>%s</p>" % esc(loc(c["detail"])))
            out.append("<p><b>%s:</b> <tt>%s</tt><br><b>%s:</b> <tt>%s</tt></p>" % (esc(loc("Syntax")), esc(c["syntax"]), esc(loc("Example")), esc(c["example"])))
            if c["params"]:
                out.append('<table border="1" cellspacing="0" cellpadding="4" width="100%%"><tr bgcolor="#d0dcec"><th>%s</th><th colspan="2">&nbsp;</th></tr>'
                           % esc(loc("Parameters")))
                for p in c["params"]:
                    out.append("<tr><td><tt>%s</tt></td><td><b>%s</b> (%s): %s</td><td><tt>%s</tt></td></tr>" % (
                        esc(p["letter"]), esc(loc(p["name"])), esc(loc("optional") if p["optional"] else loc("required")),
                        esc(loc(p["desc"])), esc(p["letter"] + p["example"]) if p["example"] else "&nbsp;"))
                out.append("</table>")
            pps = ", ".join(c["postprocessors"]) if c["postprocessors"] else loc("none of the FlatCAM postprocessors (understood by the editor and the simulator)")
            out.append("<p><i>%s:</i> %s</p>" % (esc(loc("Written by")), esc(pps)))
    return "\n".join(out)


MISSING = set()


def labels(text, loc):
    """`[[Texto de la interfaz]]` -> el rótulo en el idioma de la página (en negrita)."""
    def sub(m):
        key = m.group(1)
        v = loc.label(key)
        if v is None:
            MISSING.add((loc.lang, key))
            v = key
        return "<b>%s</b>" % esc(v)
    return re.sub(r"\[\[(.+?)\]\]", sub, text)


def web_item_in(lang, body):
    """El punto "Versión web" de la portada, en el idioma (si el idioma no tiene su propia página, se usa la de inglés)."""
    p = os.path.join(DOCS, "_web_item.json")
    if not os.path.exists(p):
        return body
    with open(p, encoding="utf-8") as fh:
        items = json.load(fh)
    if lang not in items:
        return body
    return re.sub(r"<li><b>Web version\.</b>.*?</li>", lambda m: items[lang], body, count=1, flags=re.S)


def read_page(lang, pid):
    intros = os.path.join(DOCS, lang if os.path.exists(os.path.join(DOCS, lang, "_intros.json")) else "en", "_intros.json")
    if not os.path.exists(os.path.join(DOCS, lang, pid + ".html")) and os.path.exists(intros):
        with open(intros, encoding="utf-8") as fh:
            d = json.load(fh)
        if pid in d:
            return d[pid]["title"], d[pid]["body"]
    for l in (lang, "en"):
        p = os.path.join(DOCS, l, pid + ".html")
        if os.path.exists(p):
            with open(p, encoding="utf-8") as fh:
                txt = fh.read()
            m = re.match(r"\s*<!--title:\s*(.*?)\s*-->\s*", txt)
            title, body = (m.group(1) if m else pid), txt[m.end():] if m else txt
            if pid == "index" and l == "en" and lang != "en":
                body = web_item_in(lang, body)
            return title, body
    return None, None


def wrap(title, body):
    return ('<html><head><meta http-equiv="Content-Type" content="text/html; charset=utf-8"><title>%s</title></head>'
            '<body><h1>%s</h1>%s</body></html>' % (esc(title), esc(title), body))


def build_lang(lang, out_root, qhelpgen):
    loc = Loc(lang)
    stage = os.path.join(out_root, "stage_" + lang)
    shutil.rmtree(stage, ignore_errors=True)
    os.makedirs(os.path.join(stage, "images"))
    imgs = os.path.join(DOCS, "images")
    if os.path.isdir(imgs):
        for f in sorted(os.listdir(imgs)):
            shutil.copy(os.path.join(imgs, f), os.path.join(stage, "images", f))
    with open(os.path.join(DOCS, "toc.json"), encoding="utf-8") as fh:
        toc = json.load(fh)
    pref_map = {}
    with open(os.path.join(ROOT, "src", "gui", "resources", "preferences_fields.json"), encoding="utf-8") as fh:
        for key, v in json.load(fh).items():
            pref_map[v["member"]] = key
    panels = {}
    for cls, pid in REFERENCE:
        with open(os.path.join(PANELS, cls + ".json"), encoding="utf-8") as fh:
            panels[pid] = json.load(fh)
    titles, keywords, files = {}, [], []

    def emit(pid, title, body):
        fn = pid + ".html"
        with open(os.path.join(stage, fn), "w", encoding="utf-8") as fh:
            fh.write(wrap(title, body))
        titles[pid] = title
        files.append(fn)
        keywords.append((title, pid, fn))

    def section(sec):
        pid = sec["id"]
        title, body = read_page(lang, pid)
        if body:
            body = labels(body, loc)
        if title:
            title = re.sub(r"<[^>]+>", "", labels(title, loc))
        if pid in panels:
            panel = panels[pid]
            if title is None:
                title = panel_title(panel, loc)
                body = ""
            ref = reference_html(panel, loc, pref_map if pid == "prefs" else None)
            note = loc.g("prefs_note") if pid == "prefs" else loc.g("reference_note")
            if WEB:  # sin la frase de la columna de estado: la web no tiene paneles vivos
                note = "" if pid == "prefs" else re.split(r"(?<=[.。])\s", note)[0]
            body += "<h2>%s</h2><p>%s</p>%s" % (loc.g("reference"), note, ref)
            for k, it in fields_of(panel):
                if k == "f" and it["member"]:
                    lab = re.sub(r"<[^>]+>", "", loc(it["label"])).strip()
                    if lab:
                        keywords.append((lab, "", "%s.html#w_%s" % (pid, it["member"])))
        elif pid == "gcode_commands":
            title = loc("G-code commands")
            body = gcode_commands_html(loc)
        elif pid == "menus":
            title = title or loc.g("menus")
            body = (body or "") + "<p>%s</p>%s" % (loc.g("menus_note"), menus_html(loc))
        elif title is None:
            print("falta la página", pid, file=sys.stderr)
            title, body = pid, ""
        emit(pid, title, body)
        for ch in sec.get("children", []):
            section(ch)

    for sec in toc:
        section(sec)

    if qhelpgen is None:  # modo web: solo las páginas
        return stage, toc, titles

    def toc_xml(sec, ind):
        s = '%s<section title="%s" ref="%s.html">\n' % (ind, html.escape(titles[sec["id"]], quote=True), sec["id"])
        for ch in sec.get("children", []):
            s += toc_xml(ch, ind + "  ")
        return s + ind + "</section>\n"

    qhp = ['<?xml version="1.0" encoding="UTF-8"?>', '<QtHelpProject version="1.0">',
           "<namespace>org.flatcam.cpp.%s</namespace>" % lang.lower().replace("_", ""),
           "<virtualFolder>manual</virtualFolder>", "<filterSection>", "<toc>"]
    qhp += [toc_xml(s, "  ") for s in toc]
    qhp += ["</toc>", "<keywords>"]
    seen = set()
    for name, kid, ref in keywords:
        key = (name, ref)
        if key in seen:
            continue
        seen.add(key)
        qhp.append('  <keyword name="%s"%s ref="%s"/>' % (html.escape(name, quote=True), (' id="%s"' % kid) if kid else "", ref))
    qhp += ["</keywords>", "<files>"]
    qhp += ["  <file>%s</file>" % f for f in files]
    qhp += ["  <file>images/%s</file>" % f for f in sorted(os.listdir(os.path.join(stage, "images")))]
    qhp += ["</files>", "</filterSection>", "</QtHelpProject>"]
    qhp_path = os.path.join(stage, "manual.qhp")
    with open(qhp_path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(qhp))
    qch = os.path.join(out_root, "flatcam_manual_%s.qch" % lang)
    subprocess.check_call([qhelpgen, qhp_path, "-o", qch], stdout=subprocess.DEVNULL)
    # QHelpEngine no puede crear la colección en ejecución con algunas versiones de SQLite: se arma acá (.qhc) y va junto al .qch.
    coll = os.path.join(out_root, "coll_%s" % lang)
    os.makedirs(coll, exist_ok=True)
    shutil.copy(qch, os.path.join(coll, "flatcam_manual.qch"))
    with open(os.path.join(coll, "flatcam_manual.qhcp"), "w", encoding="utf-8") as fh:
        fh.write('<?xml version="1.0" encoding="utf-8"?>\n<QHelpCollectionProject version="1.0"><docFiles><register>'
                 "<file>flatcam_manual.qch</file></register></docFiles></QHelpCollectionProject>\n")
    qhc = os.path.join(out_root, "flatcam_manual_%s.qhc" % lang)
    # La ruta del .qch queda guardada relativa a donde se escribe el .qhc: se arma junto a él y después se copia.
    subprocess.check_call([qhelpgen, os.path.join(coll, "flatcam_manual.qhcp"), "-o", os.path.join(coll, "flatcam_manual.qhc")],
                          stdout=subprocess.DEVNULL)
    shutil.copy(os.path.join(coll, "flatcam_manual.qhc"), qhc)
    print(lang, "->", qch, "(%d páginas)" % len(files))
    if os.environ.get("MANUAL_CHECK") and lang in os.environ["MANUAL_CHECK"].split(","):
        for l, k in sorted(MISSING):
            if l == lang:
                print("  falta en el catálogo (%s): %r" % (l, k))
    return qch


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--qhelpgenerator", default="qhelpgenerator")
    ap.add_argument("--langs", default=",".join(LANGS))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    qchs = [build_lang(l, a.out, a.qhelpgenerator) for l in a.langs.split(",")]
    with open(os.path.join(a.out, "manual.qrc"), "w", encoding="utf-8") as fh:
        fh.write('<RCC><qresource prefix="/manual">\n')
        for q in qchs:
            fh.write('<file alias="%s">%s</file>\n' % (os.path.basename(q), q))
            qhc = q[:-4] + ".qhc"
            fh.write('<file alias="%s">%s</file>\n' % (os.path.basename(qhc), qhc))
        fh.write("</qresource></RCC>\n")


if __name__ == "__main__":
    main()
