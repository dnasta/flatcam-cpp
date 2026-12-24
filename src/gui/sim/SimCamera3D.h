/**
 * @file SimCamera3D.h
 * @brief La cámara orbital de la vista 3D del simulador (agregado del port): gira alrededor de un punto, se desplaza,
 * acerca y aleja, tiene vistas rápidas y proyección en perspectiva u ortográfica. Eje Z hacia arriba.
 */
#pragma once

#include <QMatrix4x4>
#include <QVector3D>
#include <algorithm>
#include <cmath>

namespace flatcam::gui {

/** @brief Vistas rápidas. */
enum class SimViewPreset { Top, Front, Side, Isometric };

/** @brief Estado de la cámara (lo que se guarda en las Preferencias en S5). */
struct SimCameraState {
    QVector3D target{0, 0, 0};  ///< Punto que se mira, en mm.
    double azimuth{-45.0};      ///< Grados alrededor de Z (0: el ojo está del lado de +X).
    double elevation{35.0};     ///< Grados sobre el plano XY (acotados a -89,9..89,9).
    double distance{100.0};     ///< Distancia del ojo al punto, en mm.
    bool orthographic{false};   ///< Proyección ortográfica en vez de perspectiva.
};

/** @brief La cámara. */
class SimCamera3D {
public:
    /// Campo de visión vertical de la perspectiva, en grados.
    static constexpr double kFov = 45.0;

    /** @brief El estado actual. @return El estado. */
    const SimCameraState& state() const { return s_; }
    /** @brief Cambia el estado (se acota). @param st Estado. */
    void setState(const SimCameraState& st) {
        s_ = st;
        clamp();
    }

    /** @brief Gira alrededor del punto. @param dAz Grados de acimut. @param dEl Grados de elevación. */
    void orbit(double dAz, double dEl) {
        s_.azimuth = std::fmod(s_.azimuth + dAz, 360.0);
        s_.elevation += dEl;
        clamp();
    }
    /**
     * @brief Desplaza el punto en el plano de la pantalla.
     * @param dx Fracción del ancho de la vista (a la derecha positivo).
     * @param dy Fracción del alto de la vista (hacia arriba positivo).
     * @param aspect Ancho / alto de la vista.
     */
    void pan(double dx, double dy, double aspect) {
        const double halfH = s_.distance * std::tan(kFov * M_PI / 360.0);
        const QVector3D r = right();
        const QVector3D u = upVec();
        s_.target += r * static_cast<float>(-dx * 2.0 * halfH * aspect) + u * static_cast<float>(-dy * 2.0 * halfH);
    }
    /** @brief Acerca (factor > 1) o aleja. @param factor Factor. */
    void zoom(double factor) {
        if (!(factor > 0.0)) return;
        s_.distance = std::clamp(s_.distance / factor, 0.01, 1e6);
    }
    /** @brief Una vista rápida (conserva la distancia y el punto). @param p Vista. */
    void setPreset(SimViewPreset p) {
        switch (p) {
            case SimViewPreset::Top: s_.azimuth = -90.0; s_.elevation = 89.9; break;
            case SimViewPreset::Front: s_.azimuth = -90.0; s_.elevation = 0.0; break;
            case SimViewPreset::Side: s_.azimuth = 0.0; s_.elevation = 0.0; break;
            case SimViewPreset::Isometric: s_.azimuth = -45.0; s_.elevation = 35.0; break;
        }
    }
    /** @brief Distancia a la que la perspectiva encuadra una caja entera. @param lo Esquina mínima. @param hi Esquina máxima. @return mm. */
    static double fitDistanceFor(const QVector3D& lo, const QVector3D& hi) {
        const double radius = std::max(0.5 * static_cast<double>((hi - lo).length()), 1.0);
        return radius / std::sin(kFov * M_PI / 360.0) * 1.05;
    }
    /** @brief Encuadra una caja entera. @param lo Esquina mínima. @param hi Esquina máxima. */
    void fit(const QVector3D& lo, const QVector3D& hi) {
        s_.target = (lo + hi) / 2.0f;
        const double radius = std::max(0.5 * static_cast<double>((hi - lo).length()), 1.0);
        s_.distance = radius / std::sin(kFov * M_PI / 360.0) * 1.05;
    }
    /** @brief Restablece (vista isométrica) y encuadra. @param lo Esquina mínima. @param hi Esquina máxima. */
    void reset(const QVector3D& lo, const QVector3D& hi) {
        s_.azimuth = -45.0;
        s_.elevation = 35.0;
        fit(lo, hi);
    }

    /** @brief La posición del ojo. @return El punto. */
    QVector3D eye() const {
        const double az = s_.azimuth * M_PI / 180.0;
        const double el = s_.elevation * M_PI / 180.0;
        return s_.target + QVector3D(static_cast<float>(std::cos(el) * std::cos(az)),
                                     static_cast<float>(std::cos(el) * std::sin(az)),
                                     static_cast<float>(std::sin(el))) * static_cast<float>(s_.distance);
    }
    /** @brief Matriz de vista. @return La matriz. */
    QMatrix4x4 view() const {
        QMatrix4x4 m;
        m.lookAt(eye(), s_.target, QVector3D(0, 0, 1));
        return m;
    }
    /** @brief Matriz de proyección. @param aspect Ancho / alto. @return La matriz. */
    QMatrix4x4 projection(double aspect) const {
        QMatrix4x4 m;
        const float nearP = static_cast<float>(std::max(s_.distance * 0.01, 0.01));
        const float farP = static_cast<float>(s_.distance * 20.0 + 1000.0);
        if (s_.orthographic) {
            const double halfH = s_.distance * std::tan(kFov * M_PI / 360.0);
            m.ortho(static_cast<float>(-halfH * aspect), static_cast<float>(halfH * aspect), static_cast<float>(-halfH),
                    static_cast<float>(halfH), -farP, farP);
        } else {
            m.perspective(static_cast<float>(kFov), static_cast<float>(aspect), nearP, farP);
        }
        return m;
    }
    /** @brief Pasa entre perspectiva y ortográfica. @param on Ortográfica. */
    void setOrthographic(bool on) { s_.orthographic = on; }

private:
    void clamp() {
        s_.elevation = std::clamp(s_.elevation, -89.9, 89.9);
        s_.distance = std::clamp(s_.distance, 0.01, 1e6);
    }
    QVector3D right() const {
        const QVector3D f = (s_.target - eye()).normalized();
        return QVector3D::crossProduct(f, QVector3D(0, 0, 1)).normalized();
    }
    QVector3D upVec() const {
        const QVector3D f = (s_.target - eye()).normalized();
        return QVector3D::crossProduct(right(), f).normalized();
    }

    SimCameraState s_;
};

}  // namespace flatcam::gui
