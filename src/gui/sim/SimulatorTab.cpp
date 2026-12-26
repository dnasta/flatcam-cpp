#include "gui/sim/SimulatorTab.h"

#include <QComboBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QSplitter>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QTextBlock>
#include <QVBoxLayout>
#include <cmath>

#include "gui/App.h"
#include "gui/AppTextEditor.h"
#include "gui/PlotCanvas.h"
#include "gui/sim/SimView3D.h"
#include "gui/Preferences.h"
#include "gui/Translation.h"
#include "gui/objects/CNCJobObject.h"

namespace flatcam::gui {

/** @brief Indicador vertical de la Z: la franja del recorrido, la Z de corte (cero) y la actual. */
class SimZGauge : public QWidget {
public:
    /** @brief Crea el indicador. @param parent Padre. */
    explicit SimZGauge(QWidget* parent = nullptr) : QWidget(parent) { setFixedWidth(46); }
    /** @brief Fija el rango de Z. @param lo Mínima. @param hi Máxima. */
    void setRange(double lo, double hi) {
        lo_ = lo;
        hi_ = hi > lo ? hi : lo + 1.0;
        update();
    }
    /** @brief Fija la Z actual. @param z Valor. */
    void setValue(double z) {
        z_ = z;
        update();
    }

protected:
    /** @brief Dibuja la barra. @param e Evento. */
    void paintEvent(QPaintEvent* e) override {
        Q_UNUSED(e);
        QPainter p(this);
        const QRectF bar(14, 8, 18, height() - 16);
        p.setPen(Qt::gray);
        p.setBrush(QColor("#F0F0F0"));
        p.drawRect(bar);
        auto yOf = [&](double z) { return bar.bottom() - (z - lo_) / (hi_ - lo_) * bar.height(); };
        if (lo_ < 0.0 && hi_ > 0.0) {
            p.setPen(QPen(QColor("#0000FF"), 1, Qt::DashLine));
            p.drawLine(QPointF(bar.left() - 4, yOf(0.0)), QPointF(bar.right() + 4, yOf(0.0)));
        }
        const double y = std::clamp(yOf(z_), bar.top(), bar.bottom());
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#FF0000"));
        p.drawRect(QRectF(bar.left(), y - 2, bar.width(), 4));
        p.setPen(Qt::black);
        QFont f = font();
        f.setPointSizeF(f.pointSizeF() * 0.8);
        p.setFont(f);
        p.drawText(QRectF(0, 0, width(), 8 + 4), Qt::AlignCenter, "Z");
    }

private:
    double lo_{-1.0};
    double hi_{1.0};
    double z_{0.0};
};

namespace {

QString clockText(double s) {
    if (!(s >= 0.0)) s = 0.0;
    const long long t = static_cast<long long>(std::llround(s));
    const int h = static_cast<int>(t / 3600);
    const int m = static_cast<int>((t / 60) % 60);
    const int sec = static_cast<int>(t % 60);
    if (h > 0) return QString("%1:%2:%3").arg(h).arg(m, 2, 10, QChar('0')).arg(sec, 2, 10, QChar('0'));
    return QString("%1:%2").arg(m, 2, 10, QChar('0')).arg(sec, 2, 10, QChar('0'));
}

}  // namespace

SimulatorTab::SimulatorTab(App* app, CNCJobObject* job, SimPlayer::Clock clock)
    : QWidget(nullptr), app_(app), job_(job), player_(std::move(clock)) {
    build();
    camTimer_ = new QTimer(this);
    camTimer_->setSingleShot(true);
    camTimer_->setInterval(700);
    connect(camTimer_, &QTimer::timeout, this, [this] { saveViewPrefs(); });
    connect(view3d_, &SimView3D::cameraChanged, this, [this] { scheduleCameraSave(); });
    refreshJobs();
    loadJob();
    // La vista con que se abre sale de las Preferencias (sim_view_3d); el reproductor no se toca.
    restoring_ = true;
    setView3D(defBool("sim_view_3d"));
    restoring_ = false;
}

SimulatorTab::~SimulatorTab() = default;

void SimulatorTab::scheduleCameraSave() {
    if (!restoring_ && camTimer_) camTimer_->start();
}

// Guarda en las Preferencias (en memoria y en current_defaults.FlatConfig) lo que el usuario deja armado en el simulador:
// vista, proyección, material y la cámara 3D (ángulos y zoom respecto del encuadre).
void SimulatorTab::saveViewPrefs() {
    Preferences* pr = app_ ? app_->preferences() : nullptr;
    if (!pr || restoring_) return;
    const SimCameraState& c = view3d_->camera().state();
    pr->set("sim_view_3d", JsonValue::boolean(is3d_));
    pr->set("sim_ortho", JsonValue::boolean(c.orthographic));
    pr->set("sim_show_material", JsonValue::boolean(showMaterial_));
    pr->set("sim_material_thickness", JsonValue::real(matSettings_.thickness));
    if (!sim_.empty()) {
        pr->set("sim_cam_azimuth", JsonValue::real(c.azimuth));
        pr->set("sim_cam_elevation", JsonValue::real(c.elevation));
        pr->set("sim_cam_zoom", JsonValue::real(view3d_->cameraZoom()));
    }
    pr->saveDefaults(true);
}

double SimulatorTab::toDisplay(double mm) const { return appUnitsKind() == Units::Inches ? mm / 25.4 : mm; }
QString SimulatorTab::unitsText() const { return appUnitsKind() == Units::Inches ? "in" : "mm"; }

void SimulatorTab::build() {
    setObjectName("simulator_tab");
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);

    // Arriba: el CNC Job que se simula.
    auto* top = new QHBoxLayout();
    top->addWidget(new QLabel("<b>" + tr_("CNC Job") + ":</b>"));
    jobCombo_ = new QComboBox();
    jobCombo_->setMinimumWidth(220);
    top->addWidget(jobCombo_);
    infoLabel_ = new QLabel();
    infoLabel_->setWordWrap(true);
    top->addWidget(infoLabel_, 1);
    root->addLayout(top);

    // Centro: la vista plana con el indicador de Z, y a la derecha los datos y el G-code.
    auto* split = new QSplitter(Qt::Horizontal);
    auto* left = new QWidget();
    auto* leftBox = new QVBoxLayout(left);
    leftBox->setContentsMargins(0, 0, 0, 0);
    // Selector de vista (plana o 3D) y, en 3D, las vistas rápidas.
    auto* viewBar = new QHBoxLayout();
    btn2d_ = new QPushButton(tr_("Flat view"));
    btn3d_ = new QPushButton(tr_("3D view"));
    for (QPushButton* b : {btn2d_, btn3d_}) {
        b->setCheckable(true);
        b->setAutoExclusive(true);
        b->setFocusPolicy(Qt::NoFocus);
        viewBar->addWidget(b);
    }
    btn2d_->setChecked(true);
    view3dBar_ = new QWidget();
    auto* presetLay = new QHBoxLayout(view3dBar_);
    presetLay->setContentsMargins(0, 0, 0, 0);
    auto preset = [&](const QString& text, SimViewPreset p) {
        auto* b = new QPushButton(text);
        b->setFocusPolicy(Qt::NoFocus);
        presetLay->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, p] { view3d_->viewPreset(p); });
    };
    preset(tr_("Top view"), SimViewPreset::Top);
    preset(tr_("Front view"), SimViewPreset::Front);
    preset(tr_("Side view"), SimViewPreset::Side);
    preset(tr_("Isometric view"), SimViewPreset::Isometric);
    auto* bReset = new QPushButton(tr_("Reset view"));
    bReset->setFocusPolicy(Qt::NoFocus);
    bReset->setToolTip(tr_("Reset camera"));
    presetLay->addWidget(bReset);
    auto* ortho = new QCheckBox(tr_("Ortho"));
    orthoBox_ = ortho;
    ortho->setChecked(defBool("sim_ortho"));
    ortho->setFocusPolicy(Qt::NoFocus);
    ortho->setToolTip(tr_("Orthographic projection"));
    presetLay->addWidget(ortho);
    auto* matBox = new QCheckBox(tr_("Material"));
    matBox->setFocusPolicy(Qt::NoFocus);
    matBox_ = matBox;
    showMaterial_ = defBool("sim_show_material");
    matBox->setChecked(showMaterial_);
    matBox->setToolTip(tr_("Show the material being cut"));
    presetLay->addWidget(matBox);
    auto* thick = new QDoubleSpinBox();
    thick->setRange(0.01, 100.0);
    thick->setDecimals(2);
    thick->setSingleStep(0.1);
    thickSpin_ = thick;
    matSettings_.thickness = std::max(0.01, defNum("sim_material_thickness", 1.6));
    thick->setValue(matSettings_.thickness);
    thick->setSuffix(" mm");
    thick->setToolTip(tr_("Thickness of the board"));
    thick->setFocusPolicy(Qt::ClickFocus);
    presetLay->addWidget(thick);
    viewBar->addStretch(1);
    view3dBar_->hide();
    leftBox->addLayout(viewBar);
    // Las vistas rápidas en su propia fila: junto a "Vista plana / Vista 3D" los botones quedaban cortados ("uperic", "Fronta").
    leftBox->addWidget(view3dBar_);
    auto* viewRow = new QHBoxLayout();
    stack_ = new QStackedWidget();
    canvas_ = new PlotCanvas();
    canvas_->setMinimumSize(320, 240);
    view3d_ = new SimView3D();
    stack_->addWidget(canvas_);
    stack_->addWidget(view3d_);
    viewRow->addWidget(stack_, 1);
    zGauge_ = new SimZGauge();
    viewRow->addWidget(zGauge_);
    leftBox->addLayout(viewRow, 1);
    connect(btn2d_, &QPushButton::clicked, this, [this] { setView3D(false); });
    connect(btn3d_, &QPushButton::clicked, this, [this] { setView3D(true); });
    connect(bReset, &QPushButton::clicked, this, [this] { view3d_->resetCamera(); });
    connect(ortho, &QCheckBox::toggled, this, [this](bool on) { view3d_->setOrthographic(on); });
    view3d_->camera().setOrthographic(ortho->isChecked());
    connect(matBox, &QCheckBox::toggled, this, [this](bool on) { setMaterialShown(on); scheduleCameraSave(); });
    connect(thick, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) { setMaterialThickness(v); scheduleCameraSave(); });
    split->addWidget(left);

    auto* right = new QWidget();
    auto* rightLay = new QVBoxLayout(right);
    rightLay->setContentsMargins(0, 0, 0, 0);
    liveLabel_ = new QLabel();
    liveLabel_->setTextFormat(Qt::PlainText);
    liveLabel_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    liveLabel_->setMinimumHeight(liveLabel_->fontMetrics().height() * 9);
    rightLay->addWidget(liveLabel_);
    text_ = new AppTextEditor(app_, true);
    text_->setCompleterEnabled(false);
    text_->buttonRun->hide();
    text_->buttonSave->hide();
    text_->buttonOpen->hide();
    text_->buttonReplace->hide();
    text_->sel_all_cb->hide();
    text_->entryReplace->hide();
    text_->plainEditor()->setReadOnly(true);
    text_->enableGcodeAssist(false);
    rightLay->addWidget(text_, 1);
    split->addWidget(right);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    root->addWidget(split, 1);

    // Abajo: el reproductor.
    auto* bar = new QHBoxLayout();
    auto mk = [&](QStyle::StandardPixmap icon, const QString& tip) {
        auto* b = new QPushButton();
        b->setIcon(style()->standardIcon(icon));
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);
        bar->addWidget(b);
        return b;
    };
    auto* bStart = mk(QStyle::SP_MediaSkipBackward, tr_("Go to the start"));
    auto* bBack = mk(QStyle::SP_MediaSeekBackward, tr_("Previous G-code line"));
    playButton_ = mk(QStyle::SP_MediaPlay, tr_("Play / Pause (Space)"));
    auto* bFwd = mk(QStyle::SP_MediaSeekForward, tr_("Next G-code line"));
    auto* bEnd = mk(QStyle::SP_MediaSkipForward, tr_("Go to the end"));
    auto* bStop = mk(QStyle::SP_MediaStop, tr_("Stop and go to the start"));
    slider_ = new QSlider(Qt::Horizontal);
    slider_->setRange(0, 10000);
    bar->addWidget(slider_, 1);
    timeLabel_ = new QLabel();
    timeLabel_->setMinimumWidth(110);
    timeLabel_->setToolTip(tr_("Estimated time (rapids at a fixed speed, no acceleration)."));
    bar->addWidget(timeLabel_);
    bar->addWidget(new QLabel(tr_("Speed") + ":"));
    speedCombo_ = new QComboBox();
    speedCombo_->setEditable(true);
    for (const char* s : {"0.25x", "0.5x", "1x", "2x", "5x", "10x", "50x", "100x"}) speedCombo_->addItem(s);
    speedCombo_->setCurrentText("1x");
    speedCombo_->setMaximumWidth(90);
    bar->addWidget(speedCombo_);
    root->addLayout(bar);

    connect(bStart, &QPushButton::clicked, &player_, &SimPlayer::toStart);
    connect(bBack, &QPushButton::clicked, &player_, &SimPlayer::stepBack);
    connect(playButton_, &QPushButton::clicked, &player_, &SimPlayer::toggle);
    connect(bFwd, &QPushButton::clicked, &player_, &SimPlayer::stepForward);
    connect(bEnd, &QPushButton::clicked, &player_, &SimPlayer::toEnd);
    connect(bStop, &QPushButton::clicked, &player_, &SimPlayer::stop);
    connect(&player_, &SimPlayer::timeChanged, this, [this](double t) { onTime(t); });
    connect(&player_, &SimPlayer::playingChanged, this, [this](bool on) { onPlaying(on); });
    connect(slider_, &QSlider::sliderPressed, this, [this] {
        resumeAfterDrag_ = player_.playing();
        player_.pause();
    });
    connect(slider_, &QSlider::sliderMoved, this, [this](int v) {
        player_.seek(player_.total() * v / 10000.0);
    });
    connect(slider_, &QSlider::sliderReleased, this, [this] {
        if (resumeAfterDrag_) player_.play();
        resumeAfterDrag_ = false;
    });
    connect(speedCombo_, &QComboBox::activated, this, [this] { setSpeedText(speedCombo_->currentText()); });
    connect(speedCombo_->lineEdit(), &QLineEdit::editingFinished, this, [this] { setSpeedText(speedCombo_->currentText()); });
    connect(jobCombo_, &QComboBox::activated, this, [this](int i) {
        auto* j = qobject_cast<CNCJobObject*>(jobCombo_->itemData(i).value<QObject*>());
        if (j) setJob(j);
    });
    connect(text_->plainEditor(), &QPlainTextEdit::cursorPositionChanged, this, [this] { onCursorMoved(); });
    // Espacio: reproducir o pausar (con el foco en cualquier parte de la pestaña, salvo en un campo de texto).
    setFocusPolicy(Qt::StrongFocus);
}

void SimulatorTab::refreshJobs() {
    const QSignalBlocker b(jobCombo_);
    jobCombo_->clear();
    for (FlatCAMObj* o : app_->collection()->objects())
        if (auto* j = qobject_cast<CNCJobObject*>(o)) jobCombo_->addItem(j->name(), QVariant::fromValue<QObject*>(j));
    for (int i = 0; i < jobCombo_->count(); ++i)
        if (jobCombo_->itemData(i).value<QObject*>() == job_.data()) jobCombo_->setCurrentIndex(i);
}

void SimulatorTab::setJob(CNCJobObject* job) {
    job_ = job;
    refreshJobs();
    loadJob();
}

void SimulatorTab::loadJob() {
    player_.setSimulation(nullptr);
    view_.reset();
    view3d_->setMaterial(nullptr);
    view3d_->setSimulation(nullptr, {});
    material_ = MaterialSimulation();
    sim_ = GcodeSimulation();
    lastLine_ = -1;
    text_->loadText(QString(), true);
    if (!job_) {
        infoLabel_->setText(QString());
        onTime(0.0);
        return;
    }
    // El QPointer ya está anulado cuando se emite destroyed: si no queda trabajo, era el que se simulaba.
    connect(job_, &QObject::destroyed, this, [this] {
        if (!job_) Q_EMIT jobGone();
        else QTimer::singleShot(0, this, [this] { refreshJobs(); });
    });
    const QString text = QString::fromStdString(
        job_->exportText(job_->prependSnippet().toStdString(), job_->appendSnippet().toStdString()));
    SimSettings st;
    const double rapid = defNum("geometry_feedrate_rapid", 0.0);
    if (rapid > 0.0) st.fallbackRapid = appUnitsKind() == Units::Inches ? rapid * 25.4 : rapid;
    st.rapidSpeed = std::max(0.0, defNum("sim_rapid_speed", 0.0)) * (appUnitsKind() == Units::Inches ? 25.4 : 1.0);
    st.acceleration = std::max(0.0, defNum("sim_acceleration", 0.0));
    st.toolChangeTime = std::max(0.0, defNum("sim_toolchange_time", 0.0));
    sim_.load(text.toStdString(), st);
    text_->loadText(text, true);
    warnings_.clear();
    for (const std::string& w : sim_.warnings()) warnings_ << QString::fromStdString(w);
    QString src;
    switch (sim_.rapidSource()) {
        case GcodeSimulation::RapidSource::Settings: src = tr_("settings"); break;
        case GcodeSimulation::RapidSource::Header: src = tr_("G-code header"); break;
        default: src = tr_("default"); break;
    }
    QString info = tr_("Estimated time") + " — " + tr_("Rapid speed") + ": " +
                   QString::number(toDisplay(sim_.rapidSpeed()), 'f', 1) + " " + unitsText() + "/min (" + src + ")";
    if (st.acceleration > 0.0) info += " — " + tr_("Acceleration") + ": " + QString::number(st.acceleration, 'f', 0) + " mm/s2";
    if (!warnings_.isEmpty()) info += " — " + tr_("Warnings") + ": " + QString::number(warnings_.size());
    infoLabel_->setText(info);
    infoLabel_->setToolTip(warnings_.join("\n"));

    view_ = std::make_unique<SimFlatView>(canvas_);
    double dia = 0.0;
    if (!job_->tools().empty()) dia = job_->tools().front().dia;
    view_->setSimulation(&sim_, dia);
    view_->fit();
    zGauge_->setRange(sim_.boundsMin().z, sim_.boundsMax().z);
    view3d_->setSimulation(&sim_, [this](int tool) { return toolShape(tool); });
    {  // La cámara guardada en las Preferencias (ángulos y zoom respecto del encuadre).
        const bool was = restoring_;
        restoring_ = true;
        view3d_->applyCameraPrefs(defNum("sim_cam_azimuth", -45.0), defNum("sim_cam_elevation", 35.0),
                                  defNum("sim_cam_zoom", 1.0));
        restoring_ = was;
    }
    player_.setSimulation(&sim_);
    setupMaterial();
    onTime(0.0);
}

void SimulatorTab::setupMaterial() {
    material_.setup(&sim_, [this](int tool) { return toolShape(tool); }, matSettings_);
    view3d_->setMaterial(showMaterial_ && material_.ready() ? &material_ : nullptr);
    if (showMaterial_ && material_.ready()) material_.advanceTo(time_);
    view3d_->materialChanged();
}

void SimulatorTab::setMaterialShown(bool on) {
    showMaterial_ = on;
    setupMaterial();
}

void SimulatorTab::setMaterialThickness(double mm) {
    if (!(mm > 0.0)) return;
    matSettings_.thickness = mm;
    setupMaterial();
}

void SimulatorTab::onTime(double t) {
    const double total = player_.total();
    {
        const QSignalBlocker b(slider_);
        if (!slider_->isSliderDown()) slider_->setValue(total > 0 ? static_cast<int>(std::lround(t / total * 10000.0)) : 0);
    }
    timeLabel_->setText(clockText(t) + " / " + clockText(total));
    if (sim_.empty()) {
        liveLabel_->setText(tr_("No G-code movements to simulate."));
        return;
    }
    const SimState st = sim_.stateAt(t);
    time_ = t;
    if (is3d_) {
        if (showMaterial_ && material_.ready()) {
            material_.advanceTo(t);
            view3d_->materialChanged();
        }
        view3d_->setTime(t);
    } else if (view_) {
        // La herramienta se dibuja con el diámetro de la que está en uso.
        if (job_)
            for (const CncToolRow& r : job_->tools())
                if (r.tool == st.tool && r.dia > 0.0) view_->setToolDiameter(r.dia);
        view_->setTime(t);
    }
    zGauge_->setValue(st.position.z);
    const int dec = std::min(appDecimals(), 4);
    const QString u = unitsText();
    auto n = [&](double v) { return QString::number(toDisplay(v), 'f', dec); };
    QString kind;
    switch (st.kind) {
        case SimKind::Rapid: kind = tr_("Rapid"); break;
        case SimKind::Feed: kind = tr_("Feed"); break;
        case SimKind::Arc: kind = tr_("Arc"); break;
        case SimKind::Dwell: kind = tr_("Dwell"); break;
        case SimKind::ToolChange: kind = tr_("Tool change"); break;
        case SimKind::SpindleOn: kind = tr_("Spindle on"); break;
        case SimKind::SpindleOff: kind = tr_("Spindle off"); break;
    }
    const QString pct = total > 0 ? QString::number(t / total * 100.0, 'f', 1) : QString("0.0");
    liveLabel_->setText(QString("X %1 %2\nY %3 %2\nZ %4 %2\n%5: %6 %2/min\n%7: T%8\n%9: %10\n%11: %12\n%13: %14 %")
                            .arg(n(st.position.x), u, n(st.position.y), n(st.position.z))
                            .arg(tr_("Feed rate"), n(st.feed))
                            .arg(tr_("Tool"))
                            .arg(customToolFor(st.tool) ? QString("%1 (%2)").arg(st.tool).arg(QString::fromStdString(customToolFor(st.tool)->name))
                                                        : QString::number(st.tool))
                            .arg(tr_("Spindle / laser"), st.spindleOn ? tr_("on") : tr_("off"))
                            .arg(tr_("Action"), kind + (st.cutting ? " (" + tr_("cutting") + ")" : QString()))
                            .arg(tr_("Done"), pct));
    highlightLine(st.line);
}

void SimulatorTab::setView3D(bool on) {
    is3d_ = on;
    {
        const QSignalBlocker b1(btn2d_);
        const QSignalBlocker b2(btn3d_);
        btn2d_->setChecked(!on);
        btn3d_->setChecked(on);
    }
    stack_->setCurrentWidget(on ? static_cast<QWidget*>(view3d_) : static_cast<QWidget*>(canvas_));
    view3dBar_->setVisible(on);
    scheduleCameraSave();
    // La vista que estaba escondida se pone al día con el instante actual; el reproductor no se toca.
    if (on) {
        if (showMaterial_ && material_.ready()) {
            material_.advanceTo(time_);
            view3d_->materialChanged();
        }
        view3d_->setTime(time_);
    } else if (view_) view_->setTime(time_);
}

SimToolShape SimulatorTab::toolShape(int tool) const {
    const CncToolRow* row = nullptr;
    if (job_) {
        for (const CncToolRow& r : job_->tools())
            if (r.tool == tool) row = &r;
        if (!row && !job_->tools().empty()) row = &job_->tools().front();
    }
    return toolShapeFor(row, job_ && job_->isDrilling(), sim_.isLaser(), customToolFor(tool));
}

const CustomTool* SimulatorTab::customToolFor(int tool) const {
    if (!job_ || !app_) return nullptr;
    for (const CncToolRow& r : job_->tools()) {
        if (r.tool != tool) continue;
        const JsonValue* id = r.data.find("custom_tool_id");
        if (id && id->isString() && !id->text().empty()) return app_->customTools().findById(id->text());
    }
    return nullptr;
}

void SimulatorTab::highlightLine(int line) {
    if (line == lastLine_ || line < 1) return;
    lastLine_ = line;
    QPlainTextEdit* ed = text_->plainEditor();
    QTextBlock blk = ed->document()->findBlockByNumber(line - 1);
    if (!blk.isValid()) return;
    updating_ = true;
    QTextCursor c(blk);
    ed->setTextCursor(c);
    ed->centerCursor();
    QTextEdit::ExtraSelection sel;
    sel.format.setBackground(QColor("#FFF2A8"));
    sel.format.setProperty(QTextFormat::FullWidthSelection, true);
    sel.cursor = c;
    sel.cursor.clearSelection();
    ed->setExtraSelections({sel});
    updating_ = false;
}

void SimulatorTab::onCursorMoved() {
    if (updating_ || sim_.empty()) return;
    // Un clic en una línea del texto lleva el reproductor a ese instante.
    const int line = text_->plainEditor()->textCursor().blockNumber() + 1;
    if (line == lastLine_) return;
    player_.seek(sim_.timeOfLine(line));
}

void SimulatorTab::onPlaying(bool on) {
    playButton_->setIcon(style()->standardIcon(on ? QStyle::SP_MediaPause : QStyle::SP_MediaPlay));
}

bool SimulatorTab::setSpeedText(const QString& text) {
    QString t = text.trimmed();
    if (t.endsWith('x', Qt::CaseInsensitive)) t.chop(1);
    t.replace(',', '.');
    bool ok = false;
    const double v = t.toDouble(&ok);
    if (!ok || !(v > 0.0)) return false;
    player_.setSpeed(v);
    return true;
}

QString SimulatorTab::liveText() const { return liveLabel_->text(); }
QString SimulatorTab::timeText() const { return timeLabel_->text(); }

}  // namespace flatcam::gui
