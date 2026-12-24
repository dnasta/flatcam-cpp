/**
 * @file SimView3D.h
 * @brief La vista 3D del simulador (agregado del port): la trayectoria con su Z, lo ya hecho resaltado, la herramienta
 * según el CNC Job y una cámara orbital que el usuario mueve con el mouse.
 *
 * Es un `QOpenGLWidget` propio (GLSL 1.20, como `PlotCanvas`, sin dependencias nuevas). Los tramos van en dos buffers
 * (cortes y viajes) ordenados por tramo: "lo hecho" es un prefijo de cada buffer, así que cada cuadro cuesta dos
 * llamadas de dibujo por buffer sin importar cuántos tramos haya.
 *
 * Mouse: botón izquierdo gira, botón derecho o Shift + izquierdo desplaza, la rueda acerca y aleja, doble clic encuadra.
 */
#pragma once

#include <QOpenGLBuffer>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>
#include <functional>
#include <map>
#include <memory>

#include "cam/GcodeSimulation.h"
#include "cam/MaterialRemoval.h"
#include "gui/sim/SimCamera3D.h"
#include "gui/sim/SimToolMesh.h"

namespace flatcam::gui {

/** @brief Widget OpenGL con la simulación en 3D. */
class SimView3D : public QOpenGLWidget, protected QOpenGLFunctions {
    Q_OBJECT
public:
    /// Dice la forma de la herramienta con un número `T` (la que usa el CNC Job en ese momento).
    using ToolProvider = std::function<SimToolShape(int tool)>;

    /** @brief Crea la vista. @param parent Padre. */
    explicit SimView3D(QWidget* parent = nullptr);
    /** @brief Destructor. */
    ~SimView3D() override;

    /**
     * @brief Cambia la simulación (la cámara se encuadra al recorrido).
     * @param sim La simulación (debe vivir más que la vista) o nula.
     * @param provider Forma de la herramienta por número `T`.
     */
    void setSimulation(const GcodeSimulation* sim, ToolProvider provider);
    /** @brief Pone la simulación en un instante. @param t Segundos. */
    void setTime(double t);

    /**
     * @brief Muestra el material de la plaqueta (superficie con colores por profundidad que se va cortando).
     * @param material El material (debe vivir más que la vista) o nulo para no mostrarlo.
     */
    void setMaterial(MaterialSimulation* material);
    /** @brief Avisa que el material cambió (después de `advanceTo`): se vuelve a cargar lo que cambió. */
    void materialChanged();
    /** @brief Cantidad de columnas y filas de vértices de la malla del material (para los tests). @return Par columnas, filas. */
    std::pair<int, int> materialMeshSize() const { return {matVx_, matVy_}; }
    /** @brief Altura (z) de un vértice de la malla del material, ya calculada en la CPU (para los tests). @param a Columna. @param b Fila. @return Altura. */
    float materialVertexZ(int a, int b) const;
    /** @brief La cámara. @return La cámara. */
    SimCamera3D& camera() { return camera_; }
    /** @brief Una vista rápida. @param p Vista. */
    void viewPreset(SimViewPreset p);
    /** @brief Zoom de la cámara respecto del encuadre (1: encuadra todo el recorrido). @return Cociente de distancias. */
    double cameraZoom() const;
    /**
     * @brief Pone la cámara guardada en las Preferencias: ángulos y zoom respecto del encuadre (no emite `cameraChanged`).
     * @param azimuth Grados. @param elevation Grados. @param zoom Distancia / distancia de encuadre.
     */
    void applyCameraPrefs(double azimuth, double elevation, double zoom);
    /** @brief Restablece la cámara (isométrica y encuadrada). */
    void resetCamera();
    /** @brief Encuadra el recorrido sin cambiar los ángulos. */
    void fit();
    /** @brief Perspectiva u ortográfica. @param on Ortográfica. */
    void setOrthographic(bool on);
    /** @brief La forma de la herramienta que se dibuja ahora (para los tests). @return La forma. */
    const SimToolShape& currentToolShape() const { return toolShape_; }
    /** @brief Cantidad de tramos de corte ya hechos (para los tests). @return Cantidad. */
    std::size_t doneCutSegments() const;
    /** @brief Cantidad de tramos de viaje ya hechos (para los tests). @return Cantidad. */
    std::size_t doneTravelSegments() const;

Q_SIGNALS:
    /** @brief La cámara cambió (por el mouse o por una vista rápida). */
    void cameraChanged();

protected:
    /** @brief Prepara OpenGL. */
    void initializeGL() override;
    /** @brief Dibuja. */
    void paintGL() override;
    /** @brief Zoom con la rueda. @param e Evento. */
    void wheelEvent(QWheelEvent* e) override;
    /** @brief Empieza a girar o desplazar. @param e Evento. */
    void mousePressEvent(QMouseEvent* e) override;
    /** @brief Gira o desplaza. @param e Evento. */
    void mouseMoveEvent(QMouseEvent* e) override;
    /** @brief Termina el arrastre. @param e Evento. */
    void mouseReleaseEvent(QMouseEvent* e) override;
    /** @brief Encuadra. @param e Evento. */
    void mouseDoubleClickEvent(QMouseEvent* e) override;

private:
    struct ToolGl {
        SimToolShape shape;
        std::unique_ptr<QOpenGLBuffer> vbo;
        int count{0};
    };
    void uploadStatic();
    void drawLines(QOpenGLBuffer& buf, int first, int count, const QColor& c);
    ToolGl& toolGl(const SimToolShape& shape);
    void syncMaterial();
    QVector3D boundsLo() const;
    QVector3D boundsHi() const;

    const GcodeSimulation* sim_{nullptr};
    ToolProvider provider_;
    SimCamera3D camera_;
    double time_{0.0};
    SimState state_;
    SimToolShape toolShape_;
    // Datos en la CPU: x, y, z por vértice, dos vértices por tramo, y el índice del tramo de cada uno.
    std::vector<float> cutPos_, travelPos_;
    std::vector<std::size_t> cutSeg_, travelSeg_;
    std::vector<float> framePos_;  ///< La placa y los ejes (se arma con los límites).
    std::vector<float> frameColor_;
    bool glReady_{false};
    bool dirty_{true};
    std::unique_ptr<QOpenGLShaderProgram> program_;
    QOpenGLBuffer cutVbo_, travelVbo_, frameVbo_, dynVbo_;
    std::map<std::pair<int, std::pair<long long, long long>>, ToolGl> tools_;
    // Material: malla de vértices (x, y, z, profundidad) con un vértice por bloque de celdas; el índice es fijo.
    MaterialSimulation* material_{nullptr};
    std::vector<float> matVerts_;
    int matVx_{0}, matVy_{0}, matStep_{1};
    int matIndexCount_{0};
    bool matAll_{true};   ///< Hay que armar y subir toda la malla.
    bool matDirty_{false};
    std::unique_ptr<QOpenGLShaderProgram> matProgram_;
    QOpenGLBuffer matVbo_{QOpenGLBuffer::VertexBuffer};
    QOpenGLBuffer matIbo_{QOpenGLBuffer::IndexBuffer};
    bool dragging_{false};
    bool panMode_{false};
    QPoint last_;
};

}  // namespace flatcam::gui
