// Ayudas del editor de código G (ver GcodeAssist.h).
#include "gui/GcodeAssist.h"

#include <QApplication>
#include <QCursor>
#include <QEvent>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QScreen>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTimer>
#include <QToolTip>

#include "cam/GcodeDictionary.h"
#include "gui/AppTextEditor.h"
#include "gui/ThemeManager.h"
#include "gui/Translation.h"

namespace flatcam::gui {

namespace {

const GcodeDictionary& dict() { return GcodeDictionary::instance(); }

QString T(const std::string& s) { return tr_(QString::fromStdString(s)); }

QString esc(const QString& s) { return s.toHtmlEscaped(); }

/// ¿Es el grupo de un comando de movimiento? (para el color).
enum class Cat { Motion, Modes, Tools, Dialect };
Cat categoryOf(const GcodeCommand& c) {
    const std::string& g = c.group;
    if (g == "Motion") return Cat::Motion;
    if (g == "Units and modes" || g == "Coordinate systems" || g == "Probing") return Cat::Modes;
    if (g == "HPGL" || g == "Roland" || g == "ISEL") return Cat::Dialect;
    return Cat::Tools;
}

bool isAxis(QChar c) { return QString("XYZIJKRABC").contains(c.toUpper()); }

/// El comando de la línea `block` que gobierna la posición `col`, mirando hacia atrás si la línea solo trae parámetros.
const GcodeCommand* governing(const QTextBlock& block) {
    for (const GcodeToken& t : GcodeDictionary::tokenize(block.text().toStdString()))
        if (t.kind == GcodeToken::Kind::Command && t.command && t.command->id != "T" && t.command->id != "F" &&
            t.command->id != "S")
            return t.command;
    std::vector<std::string> lines;
    int n = 0;
    for (QTextBlock b = block; b.isValid() && n < 2000; b = b.previous(), ++n) lines.insert(lines.begin(), b.text().toStdString());
    return dict().governingCommand(lines, static_cast<int>(lines.size()) - 1);
}

}  // namespace

// ---------------------------------------------------------------- Coloreado

GcodeHighlighter::GcodeHighlighter(QTextDocument* doc) : QSyntaxHighlighter(doc) { themeChanged(); }

void GcodeHighlighter::themeChanged() {
    const ThemeChoice th = ThemeManager::instance().current();
    const bool dark = th.variant == ThemeVariant::Dark;
    auto make = [&](const char* light, const char* darkc, bool bold, bool italic) {
        QTextCharFormat f;
        QColor c(dark ? darkc : light);
        if (th.mode == ThemeMode::Grayscale) {
            const int g = qGray(c.rgb());
            c = QColor(g, g, g);
        }
        if (th.mode != ThemeMode::Monochrome) f.setForeground(c);
        if (bold) f.setFontWeight(QFont::Bold);
        f.setFontItalic(italic);
        return f;
    };
    motion_ = make("#1F5FD0", "#6CB0FF", true, false);
    modes_ = make("#8E44AD", "#C792EA", true, false);
    tools_ = make("#1B8A4B", "#52D68F", true, false);
    dialect_ = make("#B8590A", "#FFA64D", true, false);
    unknown_ = make("#C0392B", "#FF8080", false, false);
    axis_ = make("#C2570C", "#FFB86B", false, false);
    other_ = make("#0E7C86", "#4DD0E1", false, false);
    comment_ = make("#7A8499", "#8A94AD", false, true);
    if (th.mode == ThemeMode::Monochrome) {  // sin colores: solo el trazo distingue
        axis_.setFontUnderline(false);
        other_.setFontWeight(QFont::DemiBold);
        unknown_.setFontUnderline(true);
    }
    rehighlight();
}

void GcodeHighlighter::highlightBlock(const QString& text) {
    for (const GcodeToken& t : GcodeDictionary::tokenize(text.toStdString())) {
        const int start = t.start, len = t.length;
        switch (t.kind) {
            case GcodeToken::Kind::Comment: setFormat(start, len, comment_); break;
            case GcodeToken::Kind::Command: {
                QTextCharFormat f = unknown_;
                if (t.command) {
                    switch (categoryOf(*t.command)) {
                        case Cat::Motion: f = motion_; break;
                        case Cat::Modes: f = modes_; break;
                        case Cat::Tools: f = tools_; break;
                        case Cat::Dialect: f = dialect_; break;
                    }
                }
                setFormat(start, len, f);
                break;
            }
            case GcodeToken::Kind::Param:
                // La letra con su color; el valor, con el del texto.
                setFormat(start, 1, isAxis(text.at(start)) ? axis_ : other_);
                break;
            default: break;
        }
    }
}

// ---------------------------------------------------------------- Textos

QString GcodeAssist::commandHtml(const QString& id) {
    const GcodeCommand* c = dict().findById(id.toStdString());
    if (!c) return {};
    QString h = "<table width='440'><tr><td>";
    h += "<b>" + esc(QString::fromStdString(c->spellings.front())) + "</b> &mdash; <b>" + esc(T(c->title)) + "</b><br>";
    h += esc(T(c->detail));
    h += "<br><br><i>" + esc(tr_("Syntax")) + ":</i> <tt>" + esc(QString::fromStdString(c->syntax)) + "</tt>";
    h += "<br><i>" + esc(tr_("Example")) + ":</i> <tt>" + esc(QString::fromStdString(c->example)) + "</tt>";
    if (!c->params.empty()) {
        h += "<br><br><b>" + esc(tr_("Parameters")) + "</b><ul style='margin:2px 0 0 -20px'>";
        for (const GcodeParam& p : c->params)
            h += "<li><b>" + esc(QString::fromStdString(p.letter)) + "</b> " + esc(T(p.name)) + (p.optional ? "" : " *") + ": " +
                 esc(T(p.desc)) + "</li>";
        h += "</ul>";
    }
    h += "<br><i>" + esc(tr_("Written by")) + ":</i> ";
    if (c->postprocessors.empty()) h += esc(tr_("none of the FlatCAM postprocessors (understood by the editor and the simulator)"));
    else {
        QStringList l;
        for (const std::string& s : c->postprocessors) l << QString::fromStdString(s);
        h += esc(l.join(", "));
    }
    h += "</td></tr></table>";
    return h;
}

QString GcodeAssist::paramHtml(const QString& id, QChar letter) {
    const GcodeCommand* c = dict().findById(id.toStdString());
    if (!c) return {};
    const GcodeParam* p = GcodeDictionary::param(*c, letter.toLatin1());
    QString h = "<table width='380'><tr><td>";
    if (!p) {
        h += "<b>" + esc(QString(letter.toUpper())) + "</b>: " + esc(tr_("This is not a parameter of")) + " <b>" +
             esc(QString::fromStdString(c->spellings.front())) + "</b>.";
    } else {
        h += "<b>" + esc(QString::fromStdString(p->letter)) + "</b> &mdash; <b>" + esc(T(p->name)) + "</b> (" +
             esc(p->optional ? tr_("optional") : tr_("required")) + ")<br>" + esc(T(p->desc));
        h += "<br><i>" + esc(tr_("Command")) + ":</i> " + esc(QString::fromStdString(c->spellings.front())) + " &mdash; " +
             esc(T(c->title));
        if (!p->example.empty()) h += "<br><i>" + esc(tr_("Example")) + ":</i> <tt>" + esc(QString::fromStdString(p->letter + p->example)) + "</tt>";
    }
    h += "</td></tr></table>";
    return h;
}

// ---------------------------------------------------------------- Armado

GcodeAssist::GcodeAssist(AppTextEditor* editor, bool editable)
    : QObject(editor), ed_(editor), plain_(editor->plainEditor()), editable_(editable) {
    hl_ = new GcodeHighlighter(plain_->document());
    connect(&ThemeManager::instance(), &ThemeManager::changed, this, [this] { hl_->themeChanged(); });

    auto makeList = [&](QWidget* parent) {
        auto* l = new QListWidget(parent);
        l->setWindowFlags(Qt::ToolTip | Qt::FramelessWindowHint);
        l->setFocusPolicy(Qt::NoFocus);
        l->setSelectionMode(QAbstractItemView::SingleSelection);
        l->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        l->hide();
        return l;
    };
    list_ = makeList(plain_);
    findList_ = makeList(ed_);
    plain_->installEventFilter(this);
    plain_->viewport()->installEventFilter(this);
    ed_->entryFind->installEventFilter(this);
    connect(list_, &QListWidget::itemClicked, this, [this] { acceptCommand(); });
    connect(findList_, &QListWidget::itemClicked, this, [this](QListWidgetItem*) { pickFound(findList_->currentRow()); });
    connect(ed_->entryFind, &QLineEdit::textChanged, this, [this] { refreshFindList(); });
    connect(plain_, &QPlainTextEdit::cursorPositionChanged, this, [this] {
        if (busy_ || tplBlock_ < 0) return;
        if (plain_->textCursor().blockNumber() != tplBlock_) finishTemplate();
    });
}

// ---------------------------------------------------------------- Eventos

bool GcodeAssist::eventFilter(QObject* o, QEvent* e) {
    if (!list_ || !findList_) return false;  // el editor se está destruyendo
    if (o == plain_->viewport() && e->type() == QEvent::ToolTip) {
        auto* he = static_cast<QHelpEvent*>(e);
        if (showHoverTip(he->pos(), he->globalPos())) return true;
        QToolTip::hideText();
        return false;
    }
    if (o == plain_) {
        if (e->type() == QEvent::KeyPress) return handleEditorKey(static_cast<QKeyEvent*>(e));
        if (e->type() == QEvent::FocusOut) {
            list_->hide();
            finishTemplate();
        }
        return false;
    }
    if (o == ed_->entryFind) {
        if (e->type() == QEvent::FocusIn) showFindList();
        else if (e->type() == QEvent::FocusOut) findList_->hide();
        else if (e->type() == QEvent::KeyPress) return handleFindKey(static_cast<QKeyEvent*>(e));
    }
    return QObject::eventFilter(o, e);
}

bool GcodeAssist::showHoverTip(const QPoint& pos, const QPoint& globalPos) {
    QTextCursor cur = plain_->cursorForPosition(pos);
    int col = cur.positionInBlock();
    if (pos.x() < plain_->cursorRect(cur).left() && col > 0) --col;  // el carácter bajo el mouse
    const QTextBlock block = cur.block();
    for (const GcodeToken& t : GcodeDictionary::tokenize(block.text().toStdString())) {
        if (col < t.start || col >= t.start + t.length) continue;
        QString html;
        if (t.kind == GcodeToken::Kind::Command && t.command) html = commandHtml(QString::fromStdString(t.command->id));
        else if (t.kind == GcodeToken::Kind::Comment) html = commandHtml(block.text().trimmed().startsWith(';') ? ";" : "(");
        else if (t.kind == GcodeToken::Kind::Param) {
            if (const GcodeCommand* c = governing(block)) html = paramHtml(QString::fromStdString(c->id), block.text().at(t.start));
        }
        if (html.isEmpty()) return false;
        QToolTip::showText(globalPos, html, plain_->viewport(), QRect(), 60000);
        return true;
    }
    return false;
}

bool GcodeAssist::handleEditorKey(QKeyEvent* e) {
    const int k = e->key();
    const bool ctrl = e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier);
    if (list_->isVisible()) {
        if (k == Qt::Key_Down || k == Qt::Key_Up) {
            moveSelection(list_, k == Qt::Key_Down ? 1 : -1);
            return true;
        }
        if (k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Tab) {
            acceptCommand();
            return true;
        }
        if (k == Qt::Key_Escape) {
            list_->hide();
            return true;
        }
        if (k == Qt::Key_Left || k == Qt::Key_Right || k == Qt::Key_Home || k == Qt::Key_End || k == Qt::Key_Space) list_->hide();
    }
    if (!editable_) return false;
    if (tplBlock_ >= 0) {
        if (k == Qt::Key_Tab && !ctrl) {
            nextParam();
            return true;
        }
        if (k == Qt::Key_Escape) {
            finishTemplate();
            return true;
        }
        if (k == Qt::Key_Return || k == Qt::Key_Enter) finishTemplate();
    }
    if (k == Qt::Key_Space && (e->modifiers() & Qt::ControlModifier)) {
        showCommandList();
        return true;
    }
    if (!ctrl) QTimer::singleShot(0, this, [this, k] { afterKey(k); });
    return false;
}

void GcodeAssist::afterKey(int key) {
    if (!editable_ || !plain_->hasFocus()) return;
    const QString line = plain_->textCursor().block().text();
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        if (line.trimmed().isEmpty()) showCommandList();
        else list_->hide();
        return;
    }
    const bool typing = key == Qt::Key_Backspace || (key >= Qt::Key_A && key <= Qt::Key_Z) || (key >= Qt::Key_0 && key <= Qt::Key_9) ||
                        key == Qt::Key_Period || key == Qt::Key_Underscore || key == Qt::Key_At || key == Qt::Key_Exclam;
    if (!typing) return;
    if (list_->isVisible() || line.size() == 1) refreshCommandList();
}

// ---------------------------------------------------------------- Lista de comandos de la línea

void GcodeAssist::moveSelection(QListWidget* l, int delta) {
    if (l->count() == 0) return;
    const int row = qBound(0, l->currentRow() + delta, l->count() - 1);
    l->setCurrentRow(row);
}

void GcodeAssist::placePopup(QListWidget* l, const QRect& anchor, bool above) {
    const int rows = qMin(l->count(), 9);
    const int h = rows * l->sizeHintForRow(0) + 6;
    l->resize(qMax(360, l->sizeHintForColumn(0) + 24), h);
    QPoint p = above ? QPoint(anchor.left(), anchor.top() - h - 2) : QPoint(anchor.left(), anchor.bottom() + 2);
    const QRect scr = l->screen() ? l->screen()->availableGeometry() : QRect(0, 0, 1920, 1080);
    p.setX(qBound(scr.left(), p.x(), scr.right() - l->width()));
    p.setY(qBound(scr.top(), p.y(), scr.bottom() - h));
    l->move(p);
    l->show();
    l->raise();
}

void GcodeAssist::showCommandList() {
    if (!editable_) return;
    refreshCommandList();
}

void GcodeAssist::refreshCommandList() {
    const QTextCursor cur = plain_->textCursor();
    const QString line = cur.block().text();
    const QString prefix = line.trimmed();
    static const QRegularExpression plainWord("^[A-Za-z@!^_][A-Za-z0-9._]*$|^$");
    if (!plainWord.match(prefix).hasMatch() || cur.positionInBlock() < line.size()) {
        list_->hide();
        return;
    }
    const auto cmds = dict().withPrefix(prefix.toStdString());
    if (cmds.empty()) {
        list_->hide();
        return;
    }
    list_->clear();
    for (const GcodeCommand* c : cmds) {
        auto* it = new QListWidgetItem(QString::fromStdString(c->spellings.front()).leftJustified(8) + T(c->title), list_);
        it->setData(Qt::UserRole, QString::fromStdString(c->id));
        it->setToolTip(commandHtml(QString::fromStdString(c->id)));
    }
    list_->setCurrentRow(0);
    const QRect r = plain_->cursorRect();
    placePopup(list_, QRect(plain_->viewport()->mapToGlobal(r.topLeft()), r.size()), false);
}

void GcodeAssist::acceptCommand() {
    if (!list_->currentItem()) return;
    const QString id = list_->currentItem()->data(Qt::UserRole).toString();
    list_->hide();
    insertTemplate(id);
}

void GcodeAssist::insertTemplate(const QString& id) {
    const GcodeCommand* c = dict().findById(id.toStdString());
    if (!c || c->id == "(" || c->id == ";") return;
    finishTemplate();
    QString text = QString::fromStdString(c->spellings.front());
    QStringList letters;
    for (const GcodeParam& p : c->params)
        if (!p.positional && p.letter.size() == 1) letters << QString::fromStdString(p.letter);
    bool positional = false;
    for (const GcodeParam& p : c->params) positional = positional || p.positional;
    if (!letters.isEmpty()) text += " " + letters.join(' ');
    else if (positional && !text.endsWith(';')) text += " ";
    busy_ = true;
    QTextCursor cur = plain_->textCursor();
    cur.beginEditBlock();
    cur.select(QTextCursor::LineUnderCursor);
    cur.insertText(text);
    cur.endEditBlock();
    const int blockStart = cur.block().position();
    if (!letters.isEmpty()) {
        tplBlock_ = cur.blockNumber();
        tplLetters_.clear();
        for (const QString& l : letters) tplLetters_.insert(l.at(0));
        cur.setPosition(blockStart + QString::fromStdString(c->spellings.front()).size() + 2);
    } else {
        cur.movePosition(QTextCursor::EndOfBlock);
    }
    plain_->setTextCursor(cur);
    busy_ = false;
    if (tplBlock_ >= 0) showParamTip();
}

void GcodeAssist::showParamTip() {
    const QTextCursor cur = plain_->textCursor();
    const QString line = cur.block().text();
    const int col = cur.positionInBlock();
    if (col < 1) return;
    const GcodeCommand* c = governing(cur.block());
    if (!c) return;
    const QString html = paramHtml(QString::fromStdString(c->id), line.at(col - 1));
    const QRect r = plain_->cursorRect();
    QToolTip::showText(plain_->viewport()->mapToGlobal(r.bottomLeft()), html, plain_->viewport(), QRect(), 60000);
}

void GcodeAssist::nextParam() {
    if (tplBlock_ < 0) return;
    const QTextCursor cur = plain_->textCursor();
    const QString line = cur.block().text();
    const int col = cur.positionInBlock();
    for (const GcodeToken& t : GcodeDictionary::tokenize(line.toStdString())) {
        if (t.kind != GcodeToken::Kind::Param || t.length != 1 || t.start < col) continue;
        if (!tplLetters_.contains(line.at(t.start).toUpper())) continue;
        QTextCursor c = cur;
        c.setPosition(cur.block().position() + t.start + 1);
        plain_->setTextCursor(c);
        showParamTip();
        return;
    }
    finishTemplate();
    QTextCursor c = plain_->textCursor();
    c.movePosition(QTextCursor::EndOfBlock);
    plain_->setTextCursor(c);
    QToolTip::hideText();
}

void GcodeAssist::finishTemplate() {
    if (tplBlock_ < 0) return;
    const int n = tplBlock_;
    tplBlock_ = -1;
    const QTextBlock block = plain_->document()->findBlockByNumber(n);
    if (!block.isValid()) return;
    const QString line = block.text();
    auto toks = GcodeDictionary::tokenize(line.toStdString());
    busy_ = true;
    QTextCursor c(plain_->document());
    c.beginEditBlock();
    for (auto it = toks.rbegin(); it != toks.rend(); ++it) {
        if (it->kind != GcodeToken::Kind::Param || it->length != 1 || !tplLetters_.contains(line.at(it->start).toUpper())) continue;
        int from = it->start;
        if (from > 0 && line.at(from - 1) == ' ') --from;
        c.setPosition(block.position() + from);
        c.setPosition(block.position() + it->start + 1, QTextCursor::KeepAnchor);
        c.removeSelectedText();
    }
    c.endEditBlock();
    busy_ = false;
    tplLetters_.clear();
}

// ---------------------------------------------------------------- Buscador

const std::vector<GcodeAssist::Found>& GcodeAssist::commandsInFile() {
    QTextDocument* doc = plain_->document();
    if (foundRevision_ == doc->revision()) return found_;
    found_.clear();
    std::vector<int> index;  // posición de cada clave en found_ (por orden de clave)
    QHash<QString, int> pos;
    int n = 0;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next(), ++n) {
        for (const GcodeToken& t : GcodeDictionary::tokenize(b.text().toStdString())) {
            if (t.kind != GcodeToken::Kind::Command || !t.command) continue;
            const QString id = QString::fromStdString(t.command->id);
            auto it = pos.find(id);
            if (it == pos.end()) {
                pos.insert(id, static_cast<int>(found_.size()));
                Found f;
                f.id = id;
                f.spelling = QString::fromStdString(t.text).remove(';');
                f.block = n;
                f.start = t.start;
                f.length = t.length;
                f.count = 1;
                found_.push_back(f);
            } else {
                ++found_[*it].count;
            }
        }
    }
    foundRevision_ = doc->revision();
    return found_;
}

void GcodeAssist::showFindList() { refreshFindList(); }

void GcodeAssist::refreshFindList() {
    if (!ed_->entryFind->hasFocus()) return;
    const QString typed = ed_->entryFind->text().trimmed();
    const auto& all = commandsInFile();
    findList_->clear();
    shownFound_.clear();
    for (size_t i = 0; i < all.size(); ++i) {
        const Found& f = all[i];
        if (!typed.isEmpty() && !f.spelling.startsWith(typed, Qt::CaseInsensitive) && !f.id.startsWith(typed, Qt::CaseInsensitive))
            continue;
        const GcodeCommand* c = dict().findById(f.id.toStdString());
        auto* it = new QListWidgetItem(f.spelling.leftJustified(9) + (c ? T(c->title) : QString()) + QString("  (%1)").arg(f.count),
                                       findList_);
        it->setData(Qt::UserRole, static_cast<int>(i));
        shownFound_.push_back(static_cast<int>(i));
    }
    // Escribir un comando completo lleva el cursor al primero que aparece.
    if (!typed.isEmpty())
        if (const GcodeCommand* c = dict().find(typed.toStdString()))
            for (const Found& f : all)
                if (f.id == QString::fromStdString(c->id)) {
                    jumpTo(f);
                    break;
                }
    if (findList_->count() == 0) {
        findList_->hide();
        return;
    }
    findList_->setCurrentRow(0);
    const QRect r = ed_->entryFind->rect();
    placePopup(findList_, QRect(ed_->entryFind->mapToGlobal(r.topLeft()), r.size()), true);
}

void GcodeAssist::jumpTo(const Found& f) {
    const QTextBlock b = plain_->document()->findBlockByNumber(f.block);
    if (!b.isValid()) return;
    QTextCursor c(plain_->document());
    c.setPosition(b.position() + f.start);
    c.setPosition(b.position() + f.start + f.length, QTextCursor::KeepAnchor);
    plain_->setTextCursor(c);
    plain_->centerCursor();
}

void GcodeAssist::pickFound(int row) {
    if (row < 0 || row >= static_cast<int>(shownFound_.size())) return;
    const Found f = commandsInFile()[shownFound_[row]];
    findList_->hide();
    {
        const QSignalBlocker b(ed_->entryFind);
        ed_->entryFind->setText(f.spelling);
    }
    jumpTo(f);
    plain_->setFocus();
}

bool GcodeAssist::handleFindKey(QKeyEvent* e) {
    const int k = e->key();
    if (!findList_->isVisible()) {
        if (k == Qt::Key_Down) {
            refreshFindList();
            return true;
        }
        return false;
    }
    if (k == Qt::Key_Down || k == Qt::Key_Up) {
        moveSelection(findList_, k == Qt::Key_Down ? 1 : -1);
        return true;
    }
    if (k == Qt::Key_Return || k == Qt::Key_Enter) {
        pickFound(findList_->currentRow());
        return true;
    }
    if (k == Qt::Key_Escape) {
        findList_->hide();
        return true;
    }
    return false;
}

}  // namespace flatcam::gui
