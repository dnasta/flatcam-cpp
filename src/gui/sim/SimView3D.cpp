#include "gui/sim/SimView3D.h"

#include <QMouseEvent>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace flatcam::gui {

namespace {

const QColor kBackground("#F4F4F7");
const QColor kCutDone("#0000FF");
const QColor kTravelDone("#E08A00");
const QColor kCutRemaining("#A9A9C8");
const QColor kTravelRemaining("#DADAB8");
const QColor kToolColor("#C8C8D2");
const QColor kBeamColor("#FF0000");

void push(std::vector<float>& v, const QVector3D& p) {
    v.push_back(p.x());
    v.push_back(p.y());
    v.push_back(p.z());
}

}  // namespace

SimView3D::SimView3D(QWidget* parent)
    : QOpenGLWidget(parent), cutVbo_(QOpenGLBuffer::VertexBuffer), travelVbo_(QOpenGLBuffer::VertexBuffer),
      frameVbo_(QOpenGLBuffer::VertexBuffer), dynVbo_(QOpenGLBuffer::VertexBuffer) {
    QSurfaceFormat f = format();
    f.setDepthBufferSize(24);
    setFormat(f);
    setMouseTracking(false);
    setMinimumSize(320, 240);
}

SimView3D::~SimView3D() {
    if (glReady_) {
        makeCurrent();
        tools_.clear();
        cutVbo_.destroy();
        travelVbo_.destroy();
        frameVbo_.destroy();
        dynVbo_.destroy();
        doneCurrent();
    }
}

QVector3D SimView3D::boundsLo() const {
    if (!sim_ || sim_->empty()) return {0, 0, 0};
    const SimPoint3 p = sim_->boundsMin();
    return QVector3D(static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z));
}
QVector3D SimView3D::boundsHi() const {
    if (!sim_ || sim_->empty()) return {1, 1, 1};
    const SimPoint3 p = sim_->boundsMax();
    return QVector3D(static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z));
}

void SimView3D::setSimulation(const GcodeSimulation* sim, ToolProvider provider) {
    sim_ = sim;
    provider_ = std::move(provider);
    cutPos_.clear();
    travelPos_.clear();
    cutSeg_.clear();
    travelSeg_.clear();
    framePos_.clear();
    frameColor_.clear();
    tools_.clear();
    dirty_ = true;
    time_ = 0.0;
    state_ = SimState();
    if (sim_ && !sim_->empty()) {
        const auto& segs = sim_->segments();
        for (std::size_t i = 0; i < segs.size(); ++i) {
            const SimSegment& s = segs[i];
            if (s.a.x == s.b.x && s.a.y == s.b.y && s.a.z == s.b.z) continue;
            auto& pos = s.cutting ? cutPos_ : travelPos_;
            auto& idx = s.cutting ? cutSeg_ : travelSeg_;
            push(pos, QVector3D(static_cast<float>(s.a.x), static_cast<float>(s.a.y), static_cast<float>(s.a.z)));
            push(pos, QVector3D(static_cast<float>(s.b.x), static_cast<float>(s.b.y), static_cast<float>(s.b.z)));
            idx.push_back(i);
        }
        // La placa (el rectángulo del recorrido en Z = 0) y los ejes desde el origen: X rojo, Y verde, Z azul.
        const QVector3D lo = boundsLo();
        const QVector3D hi = boundsHi();
        const QVector3D c[4] = {{lo.x(), lo.y(), 0}, {hi.x(), lo.y(), 0}, {hi.x(), hi.y(), 0}, {lo.x(), hi.y(), 0}};
        for (int i = 0; i < 4; ++i) {
            push(framePos_, c[i]);
            push(framePos_, c[(i + 1) % 4]);
        }
        const float ax = std::max(10.0f, 0.15f * (hi - lo).length());
        push(framePos_, {0, 0, 0});
        push(framePos_, {ax, 0, 0});
        push(framePos_, {0, 0, 0});
        push(framePos_, {0, ax, 0});
        push(framePos_, {0, 0, 0});
        push(framePos_, {0, 0, ax});
        state_ = sim_->stateAt(0.0);
        if (provider_) toolShape_ = provider_(state_.tool);
    }
    camera_.reset(boundsLo(), boundsHi());
    update();
}

void SimView3D::setTime(double t) {
    time_ = t;
    if (sim_ && !sim_->empty()) {
        state_ = sim_->stateAt(t);
        if (provider_) toolShape_ = provider_(state_.tool);
    }
    update();
}

std::size_t SimView3D::doneCutSegments() const {
    return static_cast<std::size_t>(std::lower_bound(cutSeg_.begin(), cutSeg_.end(), state_.segment) - cutSeg_.begin());
}
std::size_t SimView3D::doneTravelSegments() const {
    return static_cast<std::size_t>(std::lower_bound(travelSeg_.begin(), travelSeg_.end(), state_.segment) -
                                    travelSeg_.begin());
}

void SimView3D::viewPreset(SimViewPreset p) {
    camera_.setPreset(p);
    Q_EMIT cameraChanged();
    update();
}
void SimView3D::resetCamera() {
    camera_.reset(boundsLo(), boundsHi());
    Q_EMIT cameraChanged();
    update();
}
void SimView3D::fit() {
    camera_.fit(boundsLo(), boundsHi());
    Q_EMIT cameraChanged();
    update();
}
void SimView3D::setOrthographic(bool on) {
    camera_.setOrthographic(on);
    Q_EMIT cameraChanged();
    update();
}

void SimView3D::initializeGL() {
    glReady_ = context() && context()->isValid();
    if (!glReady_) return;
    initializeOpenGLFunctions();
    program_ = std::make_unique<QOpenGLShaderProgram>();
    program_->addShaderFromSourceCode(QOpenGLShader::Vertex,
                                      "#version 120\n"
                                      "attribute vec3 pos;\n"
                                      "attribute vec3 nrm;\n"
                                      "uniform mat4 mvp;\n"
                                      "uniform mat4 model;\n"
                                      "varying vec3 n;\n"
                                      "void main() { n = mat3(model) * nrm; gl_Position = mvp * vec4(pos, 1.0); }\n");
    program_->addShaderFromSourceCode(QOpenGLShader::Fragment,
                                      "#version 120\n"
                                      "uniform vec4 color;\n"
                                      "uniform float lit;\n"
                                      "varying vec3 n;\n"
                                      "void main() {\n"
                                      "  float d = 1.0;\n"
                                      "  if (lit > 0.5) d = 0.35 + 0.65 * abs(dot(normalize(n), normalize(vec3(0.4, 0.3, 0.85))));\n"
                                      "  gl_FragColor = vec4(color.rgb * d, color.a);\n"
                                      "}\n");
    program_->bindAttributeLocation("pos", 0);
    program_->bindAttributeLocation("nrm", 1);
    program_->link();
    dirty_ = true;
    tools_.clear();
}

void SimView3D::uploadStatic() {
    auto up = [](QOpenGLBuffer& b, const std::vector<float>& v) {
        if (!b.isCreated()) b.create();
        b.bind();
        b.setUsagePattern(QOpenGLBuffer::StaticDraw);
        b.allocate(v.empty() ? nullptr : v.data(), static_cast<int>(v.size() * sizeof(float)));
        b.release();
    };
    up(cutVbo_, cutPos_);
    up(travelVbo_, travelPos_);
    up(frameVbo_, framePos_);
    if (!dynVbo_.isCreated()) dynVbo_.create();
    dirty_ = false;
}

SimView3D::ToolGl& SimView3D::toolGl(const SimToolShape& shape) {
    const auto key = std::make_pair(static_cast<int>(shape.kind),
                                    std::make_pair(std::llround(shape.diameter * 1e4),
                                                   std::llround((shape.tipDiameter * 1e4) + shape.tipAngle * 1e8)));
    auto it = tools_.find(key);
    if (it != tools_.end()) return it->second;
    ToolGl g;
    g.shape = shape;
    const std::vector<float> mesh = buildToolMesh(shape);
    g.count = static_cast<int>(mesh.size() / 6);
    g.vbo = std::make_unique<QOpenGLBuffer>(QOpenGLBuffer::VertexBuffer);
    g.vbo->create();
    g.vbo->bind();
    g.vbo->allocate(mesh.data(), static_cast<int>(mesh.size() * sizeof(float)));
    g.vbo->release();
    return tools_.emplace(key, std::move(g)).first->second;
}

void SimView3D::drawLines(QOpenGLBuffer& buf, int first, int count, const QColor& c) {
    if (count <= 0 || !buf.isCreated()) return;
    buf.bind();
    program_->enableAttributeArray(0);
    program_->setAttributeBuffer(0, GL_FLOAT, 0, 3, 3 * sizeof(float));
    program_->setUniformValue("color", c);
    program_->setUniformValue("lit", 0.0f);
    glDrawArrays(GL_LINES, first, count);
    program_->disableAttributeArray(0);
    buf.release();
}

void SimView3D::paintGL() {
    if (!glReady_) return;
    glClearColor(static_cast<float>(kBackground.redF()), static_cast<float>(kBackground.greenF()),
                 static_cast<float>(kBackground.blueF()), 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!sim_ || sim_->empty()) return;
    if (dirty_) uploadStatic();
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    const double aspect = height() > 0 ? static_cast<double>(width()) / height() : 1.0;
    const QMatrix4x4 vp = camera_.projection(aspect) * camera_.view();
    program_->bind();
    program_->setUniformValue("mvp", vp);
    program_->setUniformValue("model", QMatrix4x4());

    // La placa y los ejes.
    if (!framePos_.empty()) {
        frameVbo_.bind();
        program_->enableAttributeArray(0);
        program_->setAttributeBuffer(0, GL_FLOAT, 0, 3, 3 * sizeof(float));
        program_->setUniformValue("lit", 0.0f);
        program_->setUniformValue("color", QColor("#808090"));
        glDrawArrays(GL_LINES, 0, 8);
        const QColor axes[3] = {QColor("#D03030"), QColor("#30A030"), QColor("#3030D0")};
        for (int i = 0; i < 3; ++i) {
            program_->setUniformValue("color", axes[i]);
            glDrawArrays(GL_LINES, 8 + 2 * i, 2);
        }
        program_->disableAttributeArray(0);
        frameVbo_.release();
    }

    // El recorrido: lo que falta atenuado y lo hecho resaltado (prefijo de cada buffer).
    const int doneCut = static_cast<int>(doneCutSegments()) * 2;
    const int doneTravel = static_cast<int>(doneTravelSegments()) * 2;
    drawLines(travelVbo_, doneTravel, static_cast<int>(travelPos_.size() / 3) - doneTravel, kTravelRemaining);
    drawLines(cutVbo_, doneCut, static_cast<int>(cutPos_.size() / 3) - doneCut, kCutRemaining);
    drawLines(travelVbo_, 0, doneTravel, kTravelDone);
    drawLines(cutVbo_, 0, doneCut, kCutDone);

    // El tramo en curso, hasta donde llegó la herramienta.
    if (state_.segment < sim_->segments().size()) {
        const SimSegment& s = sim_->segments()[state_.segment];
        const float v[6] = {static_cast<float>(s.a.x), static_cast<float>(s.a.y), static_cast<float>(s.a.z),
                            static_cast<float>(state_.position.x), static_cast<float>(state_.position.y),
                            static_cast<float>(state_.position.z)};
        dynVbo_.bind();
        dynVbo_.setUsagePattern(QOpenGLBuffer::DynamicDraw);
        dynVbo_.allocate(v, sizeof(v));
        dynVbo_.release();
        drawLines(dynVbo_, 0, 2, s.cutting ? kCutDone : kTravelDone);
    }

    // La herramienta, con la punta en la posición actual.
    ToolGl& tg = toolGl(toolShape_);
    QMatrix4x4 model;
    model.translate(static_cast<float>(state_.position.x), static_cast<float>(state_.position.y),
                    static_cast<float>(state_.position.z));
    program_->setUniformValue("mvp", vp * model);
    program_->setUniformValue("model", model);
    program_->setUniformValue("lit", 1.0f);
    program_->setUniformValue("color", kToolColor);
    tg.vbo->bind();
    program_->enableAttributeArray(0);
    program_->enableAttributeArray(1);
    program_->setAttributeBuffer(0, GL_FLOAT, 0, 3, 6 * sizeof(float));
    program_->setAttributeBuffer(1, GL_FLOAT, 3 * sizeof(float), 3, 6 * sizeof(float));
    glDrawArrays(GL_TRIANGLES, 0, tg.count);
    program_->disableAttributeArray(0);
    program_->disableAttributeArray(1);
    tg.vbo->release();
    // El haz del láser, hacia abajo desde la punta mientras está encendido.
    if (toolShape_.kind == SimToolKind::Laser && state_.spindleOn) {
        const float L = static_cast<float>(toolMeshLength(toolShape_));
        const float v[6] = {0, 0, L, 0, 0, 0};
        dynVbo_.bind();
        dynVbo_.allocate(v, sizeof(v));
        dynVbo_.release();
        drawLines(dynVbo_, 0, 2, kBeamColor);
    }
    program_->release();
}

void SimView3D::wheelEvent(QWheelEvent* e) {
    const double steps = e->angleDelta().y() / 120.0;
    camera_.zoom(std::pow(1.15, steps));
    Q_EMIT cameraChanged();
    update();
    e->accept();
}

void SimView3D::mousePressEvent(QMouseEvent* e) {
    dragging_ = true;
    panMode_ = (e->button() == Qt::RightButton) || (e->modifiers() & Qt::ShiftModifier);
    last_ = e->pos();
}

void SimView3D::mouseMoveEvent(QMouseEvent* e) {
    if (!dragging_) return;
    const QPoint d = e->pos() - last_;
    last_ = e->pos();
    if (panMode_) {
        camera_.pan(static_cast<double>(d.x()) / std::max(1, width()), -static_cast<double>(d.y()) / std::max(1, height()),
                    static_cast<double>(width()) / std::max(1, height()));
    } else {
        camera_.orbit(-d.x() * 0.4, d.y() * 0.4);
    }
    Q_EMIT cameraChanged();
    update();
}

void SimView3D::mouseReleaseEvent(QMouseEvent* e) {
    Q_UNUSED(e);
    dragging_ = false;
}

void SimView3D::mouseDoubleClickEvent(QMouseEvent* e) {
    Q_UNUSED(e);
    fit();
}

}  // namespace flatcam::gui
