#include "gui/help/ManualWindow.h"

#include <QApplication>
#include <QDesktopServices>
#include <QFile>
#include <QHBoxLayout>
#include <QHelpContentWidget>
#include <QHelpEngine>
#include <QHelpIndexWidget>
#include <QHelpLink>
#include <QHelpSearchEngine>
#include <QHelpSearchQueryWidget>
#include <QHelpSearchResultWidget>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QStyle>
#include <QTabWidget>
#include <QTextBrowser>
#include <QToolButton>
#include <QVBoxLayout>

#include "gui/Translation.h"

/** Registra el recurso del manual (la biblioteca es estática: el `.qrc` no se enlaza solo). Va fuera de los espacios de nombres. */
static void initManualResources() { Q_INIT_RESOURCE(manual); }

namespace flatcam::gui {

/** @brief El navegador de las páginas: las saca del `.qch` y les resuelve las marcas. */
class ManualBrowser : public QTextBrowser {
public:
    ManualBrowser(QHelpEngine* engine, std::function<QString(const QString&, const QUrl&)> render, QWidget* parent)
        : QTextBrowser(parent), engine_(engine), render_(std::move(render)) {
        setOpenLinks(false);
        document()->setDefaultStyleSheet(
            "h1 { color: #1d3d6b; } h2 { color: #1d3d6b; margin-top: 16px; } h3 { color: #2a5599; } "
            "code, pre { font-family: Menlo, Consolas, monospace; background: #f3f3f3; } "
            "pre { padding: 6px; } .note { background: #fff6d6; } .warn { background: #ffe0e0; } "
            "th { text-align: left; }");
    }

protected:
    QVariant loadResource(int type, const QUrl& name) override {
        if (name.scheme() == "qthelp") {
            const QByteArray data = engine_->fileData(name);
            if (type == QTextDocument::HtmlResource) return render_(QString::fromUtf8(data), name).toUtf8();
            return data;
        }
        return QTextBrowser::loadResource(type, name);
    }

private:
    QHelpEngine* engine_;
    std::function<QString(const QString&, const QUrl&)> render_;
};

ManualWindow::ManualWindow(const QString& language, std::function<HelpResolver()> makeResolver, QWidget* parent)
    : QWidget(parent, Qt::Window), makeResolver_(std::move(makeResolver)) {
    initManualResources();
    setWindowTitle(tr_("User Manual"));
    resize(1100, 760);
    if (!dir_.isValid()) { qWarning("MANUAL dir"); return; }
    // El .qch viene dentro del programa; QHelpEngine lo necesita como archivo.
    QString code = language;
    if (!QFile::exists(":/manual/flatcam_manual_" + code + ".qch")) code = "en";
    const QString qch = dir_.filePath("flatcam_manual.qch");
    const QString qhc = dir_.filePath("flatcam_manual.qhc");
    if (!QFile::copy(":/manual/flatcam_manual_" + code + ".qch", qch) || !QFile::copy(":/manual/flatcam_manual_" + code + ".qhc", qhc)) return;
    QFile::setPermissions(qch, QFile::ReadOwner | QFile::WriteOwner);
    QFile::setPermissions(qhc, QFile::ReadOwner | QFile::WriteOwner);
    engine_ = new QHelpEngine(qhc, this);
    if (!engine_->setupData() || engine_->registeredDocumentations().isEmpty()) return;
    namespace_ = QHelpEngineCore::namespaceName(qch);

    auto* lay = new QVBoxLayout(this);
    auto* split = new QSplitter(Qt::Horizontal);
    lay->addWidget(split, 1);

    auto* tabs = new QTabWidget();
    tabs->addTab(engine_->contentWidget(), tr_("Contents"));
    tabs->addTab(engine_->indexWidget(), tr_("Index"));
    auto* searchBox = new QWidget();
    auto* sl = new QVBoxLayout(searchBox);
    sl->setContentsMargins(2, 2, 2, 2);
    QHelpSearchEngine* se = engine_->searchEngine();
    sl->addWidget(se->queryWidget());
    sl->addWidget(se->resultWidget(), 1);
    tabs->addTab(searchBox, tr_("Search"));
    split->addWidget(tabs);

    auto* right = new QWidget();
    auto* rl = new QVBoxLayout(right);
    rl->setContentsMargins(0, 0, 0, 0);
    auto* bar = new QHBoxLayout();
    browser_ = new ManualBrowser(
        engine_,
        [this](const QString& html, const QUrl& url) {
            return renderManualTemplate(html, [r = makeResolver_ ? makeResolver_() : HelpResolver(), id = pageIdOf(url)](
                                                  QChar k, const QString& n) { return r ? r(id, k, n) : std::nullopt; });
        },
        right);
    auto mk = [&](const QString& text, QStyle::StandardPixmap icon) {
        auto* b = new QToolButton();
        b->setText(text);
        b->setToolTip(text);
        b->setIcon(style()->standardIcon(icon));
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        bar->addWidget(b);
        return b;
    };
    auto* back = mk(tr_("Back"), QStyle::SP_ArrowBack);
    auto* fwd = mk(tr_("Forward"), QStyle::SP_ArrowForward);
    auto* home = mk(tr_("Home"), QStyle::SP_DirHomeIcon);
    bar->addStretch(1);
    auto* zin = mk(tr_("Zoom in"), QStyle::SP_TitleBarMaxButton);
    auto* zout = mk(tr_("Zoom out"), QStyle::SP_TitleBarMinButton);
    rl->addLayout(bar);
    rl->addWidget(browser_, 1);
    split->addWidget(right);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({300, 800});

    auto* bottom = new QHBoxLayout();
    bottom->addStretch(1);
    auto* exitBtn = new QPushButton(tr_("Close"));
    bottom->addWidget(exitBtn);
    lay->addLayout(bottom);

    connect(exitBtn, &QPushButton::clicked, this, &QWidget::close);
    connect(back, &QToolButton::clicked, browser_, &QTextBrowser::backward);
    connect(fwd, &QToolButton::clicked, browser_, &QTextBrowser::forward);
    connect(home, &QToolButton::clicked, this, [this] { showPage(QString()); });
    connect(zin, &QToolButton::clicked, browser_, [this] { browser_->zoomIn(1); });
    connect(zout, &QToolButton::clicked, browser_, [this] { browser_->zoomOut(1); });
    connect(browser_, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
        if (url.scheme() == "qthelp" || url.scheme().isEmpty()) browser_->setSource(browser_->source().resolved(url));
        else QDesktopServices::openUrl(url);
    });
    connect(engine_->contentWidget(), &QHelpContentWidget::linkActivated, this,
            [this](const QUrl& url) { browser_->setSource(url); });
    connect(engine_->indexWidget(), &QHelpIndexWidget::documentActivated, this,
            [this](const QHelpLink& link, const QString&) { browser_->setSource(link.url); });
    connect(se->queryWidget(), &QHelpSearchQueryWidget::search, this,
            [se] { se->search(se->queryWidget()->searchInput()); });
    connect(se->resultWidget(), &QHelpSearchResultWidget::requestShowLink, this,
            [this](const QUrl& url) { browser_->setSource(url); });
    connect(engine_->contentModel(), &QHelpContentModel::contentsCreated, this,
            [this] { engine_->contentWidget()->expandToDepth(0); });
    se->reindexDocumentation();

    // El manual sigue los cambios de los paneles y de Preferencias mientras está a la vista.
    timer_.setInterval(500);
    connect(&timer_, &QTimer::timeout, this, &ManualWindow::refresh);
    timer_.start();
    ready_ = true;
    showPage(QString());
}

ManualWindow::~ManualWindow() = default;

QTextBrowser* ManualWindow::browser() const { return browser_; }

QString ManualWindow::pageIdOf(const QUrl& url) const {
    QString f = url.path().section('/', -1);
    return f.endsWith(".html") ? f.chopped(5) : f;
}

QString ManualWindow::currentPageId() const { return browser_ ? pageIdOf(browser_->source()) : QString(); }

void ManualWindow::showPage(const QString& pageId) {
    if (!ready_) return;
    browser_->setSource(QUrl(QString("qthelp://%1/manual/%2.html").arg(namespace_, pageId.isEmpty() ? "index" : pageId)));
    lastHtml_.clear();
    refresh();
}

QString ManualWindow::renderedHtml() const {
    if (!ready_) return {};
    const QUrl url = browser_->source();
    const QByteArray data = engine_->fileData(url);
    return renderManualTemplate(QString::fromUtf8(data), [r = makeResolver_ ? makeResolver_() : HelpResolver(), id = pageIdOf(url)](
                                                             QChar k, const QString& n) { return r ? r(id, k, n) : std::nullopt; });
}

void ManualWindow::refresh() {
    if (!ready_ || !isVisible() || browser_->source().isEmpty()) return;
    const QString html = renderedHtml();
    if (html == lastHtml_) return;
    const bool first = lastHtml_.isEmpty();
    lastHtml_ = html;
    if (first) return;  // la primera vez la dibuja setSource
    const int y = browser_->verticalScrollBar()->value();
    const QUrl url = browser_->source();
    browser_->document()->setBaseUrl(url);
    browser_->setHtml(html);
    browser_->verticalScrollBar()->setValue(y);
}

}  // namespace flatcam::gui
