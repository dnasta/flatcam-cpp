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
        matVbo_.destroy();
        matIbo_.destroy();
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
    matAll_ = true;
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
double SimView3D::cameraZoom() const {
    const double fitD = SimCamera3D::fitDistanceFor(boundsLo(), boundsHi());
    return fitD > 0.0 ? camera_.state().distance / fitD : 1.0;
}

void SimView3D::applyCameraPrefs(double azimuth, double elevation, double zoom) {
    SimCameraState st = camera_.state();
    st.azimuth = azimuth;
    st.elevation = elevation;
    st.distance = SimCamera3D::fitDistanceFor(boundsLo(), boundsHi()) * std::clamp(zoom, 0.01, 100.0);
    camera_.setState(st);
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

void SimView3D::setMaterial(MaterialSimulation* material) {
    material_ = material;
    matAll_ = true;
    matDirty_ = true;
    update();
}

void SimView3D::materialChanged() {
    matDirty_ = true;
    update();
}

float SimView3D::materialVertexZ(int a, int b) const {
    if (a < 0 || b < 0 || a >= matVx_ || b >= matVy_) return 0.0f;
    return matVerts_[(static_cast<std::size_t>(b) * static_cast<std::size_t>(matVx_) + static_cast<std::size_t>(a)) * 4 + 2];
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
    matProgram_ = std::make_unique<QOpenGLShaderProgram>();
    matProgram_->addShaderFromSourceCode(QOpenGLShader::Vertex,
                                         "#version 120\n"
                                         "attribute vec3 pos;\n"
                                         "attribute float dep;\n"
                                         "uniform mat4 mvp;\n"
                                         "varying vec3 wp;\n"
                                         "varying float dp;\n"
                                         "void main() { wp = pos; dp = dep; gl_Position = mvp * vec4(pos, 1.0); }\n");
    matProgram_->addShaderFromSourceCode(QOpenGLShader::Fragment,
                                         "#version 120\n"
                                         "varying vec3 wp;\n"
                                         "varying float dp;\n"
                                         "void main() {\n"
                                         "  if (dp >= 0.999) discard;  // atravesado de lado a lado\n"
                                         "  vec3 n = normalize(cross(dFdx(wp), dFdy(wp)));\n"
                                         "  float shade = 0.45 + 0.55 * abs(dot(n, normalize(vec3(0.35, 0.25, 0.9))));\n"
                                         "  vec3 top = vec3(0.80, 0.50, 0.27);   // cobre\n"
                                         "  vec3 low = vec3(0.30, 0.38, 0.20);   // lo que queda al sacar la capa\n"
                                         "  float k = clamp(dp * 25.0, 0.0, 1.0);\n"
                                         "  vec3 c = mix(top, low, k) * mix(1.0, 0.75, clamp(dp, 0.0, 1.0));\n"
                                         "  if (dp < 0.0) c = vec3(0.05, 0.06, 0.12);   // tinta de un marcador\n"
                                         "  gl_FragColor = vec4(c * shade, 1.0);\n"
                                         "}\n");
    matProgram_->bindAttributeLocation("pos", 0);
    matProgram_->bindAttributeLocation("dep", 1);
    matProgram_->link();
    dirty_ = true;
    matAll_ = true;
    matDirty_ = true;
    matVx_ = matVy_ = 0;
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

void SimView3D::syncMaterial() {
    if (!material_ || !material_->ready()) return;
    MaterialMap& map = material_->map();
    const int step = std::max(1, (std::max(map.nx(), map.ny()) + 511) / 512);
    const int vx = std::max(2, (map.nx() + step - 1) / step);
    const int vy = std::max(2, (map.ny() + step - 1) / step);
    if (matAll_ || vx != matVx_ || vy != matVy_ || step != matStep_) {
        matStep_ = step;
        matVx_ = vx;
        matVy_ = vy;
        matVerts_.assign(static_cast<std::size_t>(vx) * static_cast<std::size_t>(vy) * 4, 0.0f);
        // El índice es fijo: dos triángulos por cuadro de la malla.
        std::vector<unsigned> idx;
        idx.reserve(static_cast<std::size_t>(vx - 1) * static_cast<std::size_t>(vy - 1) * 6);
        for (int b = 0; b + 1 < vy; ++b)
            for (int a = 0; a + 1 < vx; ++a) {
                const unsigned v00 = static_cast<unsigned>(b * vx + a);
                const unsigned v10 = v00 + 1;
                const unsigned v01 = v00 + static_cast<unsigned>(vx);
                const unsigned v11 = v01 + 1;
                idx.insert(idx.end(), {v00, v10, v11, v00, v11, v01});
            }
        matIndexCount_ = static_cast<int>(idx.size());
        if (!matIbo_.isCreated()) matIbo_.create();
        matIbo_.bind();
        matIbo_.allocate(idx.data(), static_cast<int>(idx.size() * sizeof(unsigned)));
        matIbo_.release();
        if (!matVbo_.isCreated()) matVbo_.create();
        matVbo_.bind();
        matVbo_.setUsagePattern(QOpenGLBuffer::DynamicDraw);
        matVbo_.allocate(static_cast<int>(matVerts_.size() * sizeof(float)));
        matVbo_.release();
        map.clearDirty();
        matAll_ = true;
    }
    MaterialMap::Rect r = map.dirty();
    int b0 = 0, b1 = vy - 1;
    if (!matAll_) {
        if (r.empty()) return;
        b0 = std::max(0, r.j0 / step - 1);
        b1 = std::min(vy - 1, r.j1 / step + 1);
    }
    const double thick = map.thickness();
    for (int b = b0; b <= b1; ++b) {
        const int j0 = b * step;
        const int j1 = std::min(map.ny(), j0 + step);
        for (int a = 0; a < vx; ++a) {
            const int i0 = a * step;
            const int i1 = std::min(map.nx(), i0 + step);
            float zmin = 0.0f;
            bool ink = false;
            for (int j = j0; j < j1; ++j)
                for (int i = i0; i < i1; ++i) {
                    zmin = std::min(zmin, map.z(i, j));
                    ink = ink || map.inked(i, j);
                }
            float* v = &matVerts_[(static_cast<std::size_t>(b) * static_cast<std::size_t>(vx) + static_cast<std::size_t>(a)) * 4];
            v[0] = static_cast<float>(map.minX() + (std::min(i0 + step / 2.0, static_cast<double>(map.nx()))) * map.cell());
            v[1] = static_cast<float>(map.minY() + (std::min(j0 + step / 2.0, static_cast<double>(map.ny()))) * map.cell());
            v[2] = zmin;
            v[3] = (ink && zmin > -0.5f * static_cast<float>(thick)) ? -1.0f : static_cast<float>(-zmin / thick);  // < 0: tinta
        }
    }
    matVbo_.bind();
    const std::size_t first = static_cast<std::size_t>(b0) * static_cast<std::size_t>(vx) * 4;
    const std::size_t count = static_cast<std::size_t>(b1 - b0 + 1) * static_cast<std::size_t>(vx) * 4;
    matVbo_.write(static_cast<int>(first * sizeof(float)), matVerts_.data() + first, static_cast<int>(count * sizeof(float)));
    matVbo_.release();
    map.clearDirty();
    matAll_ = false;
    matDirty_ = false;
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

    // El material: la superficie de la plaqueta con lo ya cortado (si está activo).
    const bool showMat = material_ && material_->ready();
    if (showMat) {
        if (matDirty_ || matAll_) syncMaterial();
        program_->release();
        matProgram_->bind();
        matProgram_->setUniformValue("mvp", vp);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.0f, 1.0f);
        matVbo_.bind();
        matIbo_.bind();
        matProgram_->enableAttributeArray(0);
        matProgram_->enableAttributeArray(1);
        matProgram_->setAttributeBuffer(0, GL_FLOAT, 0, 3, 4 * sizeof(float));
        matProgram_->setAttributeBuffer(1, GL_FLOAT, 3 * sizeof(float), 1, 4 * sizeof(float));
        glDrawElements(GL_TRIANGLES, matIndexCount_, GL_UNSIGNED_INT, nullptr);
        matProgram_->disableAttributeArray(0);
        matProgram_->disableAttributeArray(1);
        matIbo_.release();
        matVbo_.release();
        glDisable(GL_POLYGON_OFFSET_FILL);
        matProgram_->release();
        program_->bind();
    }

    // El recorrido: lo que falta atenuado y lo hecho resaltado (prefijo de cada buffer).
    const int doneCut = static_cast<int>(doneCutSegments()) * 2;
    const int doneTravel = static_cast<int>(doneTravelSegments()) * 2;
    drawLines(travelVbo_, doneTravel, static_cast<int>(travelPos_.size() / 3) - doneTravel, kTravelRemaining);
    drawLines(cutVbo_, doneCut, static_cast<int>(cutPos_.size() / 3) - doneCut, kCutRemaining);
    drawLines(travelVbo_, 0, doneTravel, kTravelDone);
    if (!showMat) drawLines(cutVbo_, 0, doneCut, kCutDone);  // con el material a la vista, el corte hecho se ve en la superficie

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
