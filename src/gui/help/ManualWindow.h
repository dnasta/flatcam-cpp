#pragma once

#include <QPointer>
#include <QTemporaryDir>
#include <QTimer>
#include <QWidget>
#include <functional>
#include <memory>
#include <optional>

#include "gui/help/ManualTemplate.h"

class QHelpEngine;
class QTextBrowser;
class QPushButton;

namespace flatcam::gui {

class ManualBrowser;

/** @brief Función que da el estado actual de un control del panel (`w`) o de una opción (`p`) para una página. */
using HelpResolver = std::function<std::optional<HelpValue>(const QString& pageId, QChar kind, const QString& name)>;

/**
 * @brief El manual del usuario: una ventana con el índice, el índice alfabético, la búsqueda y la página (Qt Help).
 *
 * El manual es un `.qch` por idioma embebido en el programa (se arma con `tools/manual/build_manual.py`). Las páginas
 * llevan marcas (@ref renderManualTemplate) que se resuelven al mostrarlas y cada medio segundo mientras la ventana está
 * a la vista, así lo que dice la página sigue lo que el usuario cambia en los paneles y en Preferencias.
 */
class ManualWindow : public QWidget {
    Q_OBJECT
public:
    /**
     * @brief Crea la ventana.
     * @param language Código del idioma (`es`, `pt_BR`...); si no hay manual en ese idioma se usa el de inglés.
     * @param makeResolver Arma la función que da el estado de los controles (una por cada vez que se arma una página).
     * @param parent Ventana principal.
     */
    ManualWindow(const QString& language, std::function<HelpResolver()> makeResolver, QWidget* parent = nullptr);
    ~ManualWindow() override;

    /** @brief ¿Se pudo abrir el manual? @return Falso si falta el `.qch`. */
    bool isReady() const { return ready_; }
    /** @brief Muestra una página. @param pageId Su identificador (`tool_ncc`, `index`...); vacío es la portada. */
    void showPage(const QString& pageId);
    /** @brief La página que se está viendo. @return Su identificador. */
    QString currentPageId() const;
    /** @brief El texto de la página que se está viendo, con las marcas resueltas (para probar). @return HTML. */
    QString renderedHtml() const;
    /** @brief El navegador de la página (para probar). @return El navegador. */
    QTextBrowser* browser() const;

private:
    void refresh();
    QString pageIdOf(const QUrl& url) const;

    bool ready_{false};
    std::function<HelpResolver()> makeResolver_;
    QTemporaryDir dir_;
    QHelpEngine* engine_{nullptr};
    ManualBrowser* browser_{nullptr};
    QTimer timer_;
    QString namespace_;
    QString lastHtml_;
};

}  // namespace flatcam::gui
