/**
 * @file GcodeAssist.h
 * @brief Ayudas del editor de código G: coloreado de sintaxis, explicación de cada comando y parámetro al pasar el mouse,
 *        lista de comandos en una línea vacía y buscador de los comandos del archivo.
 *
 * Es una función propia del port (el original no la tiene). Todo sale del diccionario `GcodeDictionary` (el mismo que
 * muestra la sección «Comandos de código G» de la Ayuda), con los textos traducidos a los 9 idiomas.
 *
 * - **Coloreado:** comentarios, comandos por grupo (movimiento, modos, husillo y herramienta, dialectos), letras de los
 *   parámetros y números; los colores siguen el tema de la interfaz (en Monocromático solo negrita y cursiva).
 * - **Explicación:** al pasar el mouse sobre un comando, su descripción y sus parámetros; sobre un parámetro (`X1.5`), qué
 *   significa en el comando que lo gobierna (una línea solo con coordenadas pertenece al último movimiento).
 * - **Lista de comandos:** al crear una línea vacía con Enter, al escribir la primera letra de una línea o con Ctrl+Espacio
 *   se ofrecen los comandos (flechas para recorrer, escribir filtra por el comienzo, Enter o Tab elige). El comando entra con
 *   sus parámetros (`G01 X Y Z F`) y Tab salta de uno al siguiente; los que se dejan vacíos se borran al terminar.
 * - **Buscador:** al ubicar el cursor en el cuadro de búsqueda se listan los comandos presentes en el archivo (con la
 *   cantidad de veces que aparece cada uno); elegir uno, o escribirlo, lleva el cursor a la primera línea donde está.
 *
 * Solo se activa en el editor de código G (y en el del simulador, donde el texto es de solo lectura y no se ofrecen
 * comandos). Un Script, un Documento o «Ver fuente» no la usan.
 */
#pragma once

#include <QListWidget>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QSyntaxHighlighter>
#include <vector>

class QKeyEvent;
class QPlainTextEdit;

namespace flatcam::gui {

class AppTextEditor;

/** @brief Colorea el código G según el tema. */
class GcodeHighlighter : public QSyntaxHighlighter {
public:
    /** @brief Crea el coloreador de un documento. @param doc Documento. */
    explicit GcodeHighlighter(QTextDocument* doc);
    /** @brief Vuelve a calcular los formatos con el tema actual y repinta todo. */
    void themeChanged();

protected:
    /** @brief Colorea una línea (`highlightBlock`). @param text La línea. */
    void highlightBlock(const QString& text) override;

private:
    QTextCharFormat motion_, modes_, tools_, dialect_, unknown_, axis_, other_, comment_;
};

/** @brief Las ayudas de un editor de código G (ver el archivo). */
class GcodeAssist : public QObject {
    Q_OBJECT
public:
    /**
     * @brief Activa las ayudas en un editor.
     * @param editor El editor (de texto plano). @param editable Si el texto se puede cambiar (si no, no hay lista de
     * comandos ni plantillas).
     */
    GcodeAssist(AppTextEditor* editor, bool editable);

    /** @brief Explicación de un comando como HTML traducido. @param id Clave canónica (`G1`). @return El HTML, o vacío. */
    static QString commandHtml(const QString& id);
    /** @brief Explicación de un parámetro de un comando. @param id Comando. @param letter Letra. @return El HTML, o vacío. */
    static QString paramHtml(const QString& id, QChar letter);

    /** @brief Un comando presente en el archivo. */
    struct Found {
        QString id;        ///< Clave canónica.
        QString spelling;  ///< Cómo está escrito la primera vez (`G01`).
        int block{0};      ///< Línea de la primera aparición (desde 0).
        int start{0};      ///< Columna.
        int length{0};     ///< Largo.
        int count{0};      ///< Cuántas veces aparece.
    };
    /** @brief Los comandos presentes en el texto, en el orden de aparición (con caché por revisión). @return La lista. */
    const std::vector<Found>& commandsInFile();
    /** @brief Lleva el cursor a la primera aparición de un comando y lo elige. @param f El comando. */
    void jumpTo(const Found& f);

    /** @brief La lista de comandos de la línea que se muestra, o nula (para las pruebas). @return La lista. */
    QListWidget* commandList() const { return list_.data(); }
    /** @brief La lista del buscador (para las pruebas). @return La lista. */
    QListWidget* findList() const { return findList_.data(); }
    /** @brief Muestra la lista de comandos de la línea actual (Ctrl+Espacio). */
    void showCommandList();
    /** @brief Pone el comando elegido de la lista en la línea. */
    void acceptCommand();
    /** @brief Salta al siguiente parámetro de la plantilla (Tab); al terminar, borra los que quedaron vacíos. */
    void nextParam();
    /** @brief Si hay una plantilla en curso. @return Verdadero si la hay. */
    bool templateActive() const { return tplBlock_ >= 0; }

protected:
    /** @brief Teclas del editor y del buscador y el aviso emergente. @param o Objeto. @param e Evento. @return Si lo atendió. */
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    bool handleEditorKey(QKeyEvent* e);
    bool handleFindKey(QKeyEvent* e);
    void afterKey(int key);
    void refreshCommandList();
    void insertTemplate(const QString& id);
    void finishTemplate();
    void showParamTip();
    void showFindList();
    void refreshFindList();
    void pickFound(int row);
    void moveSelection(QListWidget* l, int delta);
    void placePopup(QListWidget* l, const QRect& anchor, bool above);
    bool showHoverTip(const QPoint& viewportPos, const QPoint& globalPos);

    AppTextEditor* ed_;
    QPlainTextEdit* plain_;
    bool editable_;
    GcodeHighlighter* hl_;
    QPointer<QListWidget> list_;      ///< Hija del editor: la borra Qt con él.
    QPointer<QListWidget> findList_;  ///< Hija de la pestaña.
    int tplBlock_{-1};
    QSet<QChar> tplLetters_;
    bool busy_{false};
    std::vector<Found> found_;
    int foundRevision_{-1};
    std::vector<int> shownFound_;
};

}  // namespace flatcam::gui
