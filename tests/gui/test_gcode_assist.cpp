// Ayudas del editor de código G: coloreado, explicaciones, lista de comandos con plantillas y buscador.
#include <gtest/gtest.h>

#include <QApplication>

#include "gui/Translation.h"
#include <QListWidget>
#include <QPlainTextEdit>
#include <QTextBlock>
#include <QTextLayout>

#include "cam/GcodeDictionary.h"
#include "gui/App.h"
#include "gui/AppTextEditor.h"
#include "gui/GcodeAssist.h"
#include "gui/ThemeManager.h"

using namespace flatcam::gui;

namespace {

struct Fixture {
    App app;
    AppTextEditor ed{&app, true};
    Fixture() {
        ed.enableGcodeAssist(true);
        ed.resize(600, 400);
        ed.show();
        ed.plainEditor()->setFocus();
    }
    QPlainTextEdit* edit() { return ed.plainEditor(); }
    GcodeAssist* assist() { return ed.gcodeAssist(); }
    void setText(const QString& t, bool toEnd = true) {
        edit()->setPlainText(t);
        if (toEnd) {
            QTextCursor c = edit()->textCursor();
            c.movePosition(QTextCursor::End);
            edit()->setTextCursor(c);
        }
    }
    void pick(const QString& id) {
        QListWidget* l = assist()->commandList();
        for (int i = 0; i < l->count(); ++i)
            if (l->item(i)->data(Qt::UserRole).toString() == id) l->setCurrentRow(i);
        assist()->acceptCommand();
    }
    QString line() { return edit()->textCursor().block().text(); }
    void type(const QString& s) { edit()->textCursor().insertText(s); }
};

QColor colorAt(QTextBlock b, int pos) {
    for (const auto& r : b.layout()->formats())
        if (pos >= r.start && pos < r.start + r.length && r.format.foreground().style() != Qt::NoBrush) return r.format.foreground().color();
    return {};
}
bool boldAt(QTextBlock b, int pos) {
    for (const auto& r : b.layout()->formats())
        if (pos >= r.start && pos < r.start + r.length && r.format.fontWeight() == QFont::Bold) return true;
    return false;
}

}  // namespace

TEST(GuiGcodeAssist, OnlyThePlainEditorGetsIt) {
    Fixture f;
    AppTextEditor rich(&f.app, false);
    rich.enableGcodeAssist(true);
    EXPECT_EQ(rich.gcodeAssist(), nullptr);
    EXPECT_NE(f.assist(), nullptr);
}

TEST(GuiGcodeAssist, HighlightsCommandsParametersAndComments) {
    ThemeManager::instance().apply(ThemeChoice{ThemeFamily::Modern, ThemeVariant::Light, ThemeMode::Color});
    Fixture f;
    f.setText("G01 X1.5 F500 (nota)\nM03 S1000\nFOO");
    const QTextBlock b0 = f.edit()->document()->findBlockByNumber(0);
    const QColor cmd = colorAt(b0, 0), axis = colorAt(b0, 4), feed = colorAt(b0, 9), comment = colorAt(b0, 14);
    EXPECT_TRUE(cmd.isValid() && axis.isValid() && feed.isValid() && comment.isValid());
    EXPECT_NE(cmd, axis);
    EXPECT_NE(axis, feed);
    EXPECT_NE(cmd, comment);
    EXPECT_TRUE(boldAt(b0, 0));
    EXPECT_FALSE(colorAt(b0, 6).isValid());  // el valor numérico va con el color del texto
    const QTextBlock b1 = f.edit()->document()->findBlockByNumber(1);
    EXPECT_NE(colorAt(b1, 0), cmd);  // M (husillo) no es de movimiento
    const QTextBlock b2 = f.edit()->document()->findBlockByNumber(2);
    EXPECT_TRUE(colorAt(b2, 0).isValid());  // un comando desconocido también se marca
    ThemeManager::instance().apply(ThemeChoice{});
}

TEST(GuiGcodeAssist, ColorsFollowTheTheme) {
    Fixture f;
    f.setText("G01 X1");
    const QTextBlock b = f.edit()->document()->findBlockByNumber(0);
    ThemeManager::instance().apply(ThemeChoice{ThemeFamily::Modern, ThemeVariant::Light, ThemeMode::Color});
    const QColor light = colorAt(b, 0);
    ThemeManager::instance().apply(ThemeChoice{ThemeFamily::Modern, ThemeVariant::Dark, ThemeMode::Color});
    const QColor dark = colorAt(b, 0);
    EXPECT_LT(light.lightness(), dark.lightness());  // sobre fondo oscuro, colores más claros
    ThemeManager::instance().apply(ThemeChoice{ThemeFamily::Modern, ThemeVariant::Light, ThemeMode::Grayscale});
    EXPECT_EQ(colorAt(b, 0).saturation(), 0);
    ThemeManager::instance().apply(ThemeChoice{ThemeFamily::Modern, ThemeVariant::Light, ThemeMode::Monochrome});
    EXPECT_FALSE(colorAt(b, 0).isValid());  // sin color: solo negrita
    EXPECT_TRUE(boldAt(b, 0));
    ThemeManager::instance().apply(ThemeChoice{});
}

TEST(GuiGcodeAssist, ExplainsCommandsAndParameters) {
    struct Restore {
        ~Restore() { setLanguage("es"); }
    } restore;
    ASSERT_TRUE(setLanguage("en"));
    const QString g1 = GcodeAssist::commandHtml("G1");
    EXPECT_NE(g1.indexOf("G01"), -1);
    EXPECT_NE(g1.indexOf("G90 or G91"), -1);
    EXPECT_NE(g1.indexOf("Feed rate"), -1);
    EXPECT_NE(GcodeAssist::commandHtml("FASTABS").indexOf("ISEL_ICP_CNC"), -1);
    const QString x = GcodeAssist::paramHtml("G1", 'x');
    EXPECT_NE(x.indexOf("X position"), -1);
    EXPECT_NE(x.indexOf("optional"), -1);
    EXPECT_NE(GcodeAssist::paramHtml("G1", 'Q').indexOf("not a parameter"), -1);
    EXPECT_TRUE(GcodeAssist::commandHtml("NOPE").isEmpty());
    // Cada comando del diccionario tiene su explicación.
    for (const auto& c : flatcam::GcodeDictionary::instance().commands())
        EXPECT_FALSE(GcodeAssist::commandHtml(QString::fromStdString(c.id)).isEmpty()) << c.id;
}

TEST(GuiGcodeAssist, EmptyLineOffersEveryCommandAndLettersFilterThem) {
    Fixture f;
    f.setText("");
    f.assist()->showCommandList();
    ASSERT_TRUE(f.assist()->commandList()->isVisible());
    const int all = f.assist()->commandList()->count();
    EXPECT_GT(all, 40);
    f.setText("g");
    f.assist()->showCommandList();
    ASSERT_TRUE(f.assist()->commandList()->isVisible());
    EXPECT_LT(f.assist()->commandList()->count(), all);
    for (int i = 0; i < f.assist()->commandList()->count(); ++i)
        EXPECT_EQ(f.assist()->commandList()->item(i)->data(Qt::UserRole).toString().at(0), 'G');
    f.setText("zzz");
    f.assist()->showCommandList();
    EXPECT_FALSE(f.assist()->commandList()->isVisible());  // nada empieza así
    f.setText("G01 X1");  // con parámetros en la línea no se ofrece nada
    f.assist()->showCommandList();
    EXPECT_FALSE(f.assist()->commandList()->isVisible());
}

TEST(GuiGcodeAssist, ChoosingACommandFillsItsParametersAndTabWalksThem) {
    Fixture f;
    f.setText("");
    f.assist()->showCommandList();
    f.pick("G1");
    EXPECT_EQ(f.line(), "G01 X Y Z F");
    EXPECT_TRUE(f.assist()->templateActive());
    EXPECT_EQ(f.edit()->textCursor().positionInBlock(), 5);  // justo después de la X
    f.type("1.5");
    f.assist()->nextParam();  // salta la Y
    EXPECT_EQ(f.edit()->textCursor().positionInBlock(), f.line().indexOf('Y') + 1);
    f.assist()->nextParam();  // salta la Z
    f.assist()->nextParam();  // la F
    f.type("500");
    f.assist()->nextParam();  // no hay más: termina y borra los parámetros vacíos
    EXPECT_FALSE(f.assist()->templateActive());
    EXPECT_EQ(f.line(), "G01 X1.5 F500");
    EXPECT_EQ(f.edit()->textCursor().positionInBlock(), f.line().size());
}

TEST(GuiGcodeAssist, CommandsWithoutLettersGoInAlone) {
    Fixture f;
    f.setText("G21\n");
    f.assist()->showCommandList();
    f.pick("M5");
    EXPECT_EQ(f.line(), "M05");
    EXPECT_FALSE(f.assist()->templateActive());
    f.setText("");
    f.assist()->showCommandList();
    f.pick("PU");
    EXPECT_EQ(f.line(), "PU;");
    f.setText("");
    f.assist()->showCommandList();
    f.pick("WAIT");
    EXPECT_EQ(f.line(), "WAIT ");
    f.setText("");
    f.assist()->showCommandList();
    for (int i = 0; i < f.assist()->commandList()->count(); ++i) {  // los comentarios no se ofrecen
        const QString id = f.assist()->commandList()->item(i)->data(Qt::UserRole).toString();
        EXPECT_TRUE(id != "(" && id != ";");
    }
}

TEST(GuiGcodeAssist, EmptyPlaceholdersAreDroppedWhenTheCursorLeavesTheLine) {
    Fixture f;
    f.setText("G00 X1\n\n");
    QTextCursor c = f.edit()->textCursor();
    c.movePosition(QTextCursor::End);
    f.edit()->setTextCursor(c);
    f.assist()->showCommandList();
    f.pick("G0");
    EXPECT_EQ(f.line(), "G00 X Y Z F");
    f.type("7");  // X7
    c = f.edit()->textCursor();
    c.movePosition(QTextCursor::Start);  // el cursor se va a otra línea
    f.edit()->setTextCursor(c);
    EXPECT_FALSE(f.assist()->templateActive());
    EXPECT_EQ(f.edit()->document()->findBlockByNumber(2).text(), "G00 X7");
}

TEST(GuiGcodeAssist, ReadOnlyEditorOffersNoCommands) {
    App app;
    AppTextEditor ed(&app, true);
    ed.enableGcodeAssist(false);
    ed.plainEditor()->setReadOnly(true);
    ed.show();
    ed.gcodeAssist()->showCommandList();
    EXPECT_FALSE(ed.gcodeAssist()->commandList()->isVisible());
}

TEST(GuiGcodeAssist, FileCommandsAreListedWithCountsAndJumpToTheFirstOne) {
    Fixture f;
    f.setText("(header)\nG21\nG90\nM03 S1000\nG00 X1 Y1\nG01 X2 Y2 F100\nG1 X3\nM05\nG01 X5\n", false);
    const auto& found = f.assist()->commandsInFile();
    ASSERT_FALSE(found.empty());
    auto find = [&](const QString& id) -> const GcodeAssist::Found* {
        for (const auto& x : found)
            if (x.id == id) return &x;
        return nullptr;
    };
    ASSERT_NE(find("G1"), nullptr);
    EXPECT_EQ(find("G1")->count, 3);  // G01, G1 y G01
    EXPECT_EQ(find("G1")->block, 5);
    EXPECT_EQ(find("G1")->spelling, "G01");
    EXPECT_EQ(find("M3")->block, 3);
    EXPECT_EQ(find("G0")->count, 1);
    EXPECT_EQ(find("M6"), nullptr);  // lo que no está no se lista
    for (size_t i = 1; i < found.size(); ++i) EXPECT_LE(found[i - 1].block, found[i].block);  // orden de aparición
    f.assist()->jumpTo(*find("G1"));
    EXPECT_EQ(f.edit()->textCursor().blockNumber(), 5);
    EXPECT_EQ(f.edit()->textCursor().selectedText(), "G01");
    // La caché sigue al texto.
    f.edit()->appendPlainText("M06");
    EXPECT_NE(f.assist()->commandsInFile().size(), 0u);
    bool m6 = false;
    for (const auto& x : f.assist()->commandsInFile()) m6 = m6 || x.id == "M6";
    EXPECT_TRUE(m6);
}

TEST(GuiGcodeAssist, TypingACommandInTheSearchBoxJumpsToIt) {
    Fixture f;
    f.setText("G21\nG90\nM03 S1000\nG01 X1 F100\n", false);
    f.ed.show();
    f.ed.entryFind->setFocus();
    QApplication::processEvents();
    if (!f.ed.entryFind->hasFocus()) GTEST_SKIP() << "sin foco en esta plataforma";
    f.ed.entryFind->setText("M3");
    EXPECT_EQ(f.edit()->textCursor().blockNumber(), 2);
    EXPECT_EQ(f.edit()->textCursor().selectedText(), "M03");
    f.ed.entryFind->setText("g1");
    EXPECT_EQ(f.edit()->textCursor().blockNumber(), 3);
    f.ed.entryFind->clear();
    EXPECT_GE(f.assist()->findList()->count(), 4);  // vacío: todos los del archivo
    f.ed.entryFind->setText("M");
    for (int i = 0; i < f.assist()->findList()->count(); ++i)
        EXPECT_TRUE(f.assist()->findList()->item(i)->text().startsWith("M"));
}

TEST(GuiGcodeAssist, CurrentLineHighlightFollowsTheThemeWithoutMovingTheCursor) {
    Fixture f;
    f.setText("G21\nG90\nG0", true);
    ThemeManager::instance().apply(ThemeChoice{ThemeFamily::Modern, ThemeVariant::Dark, ThemeMode::Color});
    QApplication::processEvents();
    const auto sels = f.ed.plainEditor()->extraSelections();
    ASSERT_FALSE(sels.isEmpty());
    EXPECT_LT(sels[0].format.background().color().lightness(), 128);
    ThemeManager::instance().apply(ThemeChoice{});
}
