/**
 * @file SimToolMesh.h
 * @brief La forma de la herramienta del simulador 3D (agregado del port): fresa en V (cono con su punta y ángulo),
 * fresa de punta plana o redonda (cilindro), broca (cilindro con punta de 118 grados) y láser (cilindro delgado).
 *
 * La malla es de triángulos con la punta en el origen y el eje hacia +Z; no depende de OpenGL.
 */
#pragma once

#include <vector>

#include "gui/objects/CNCJobObject.h"

namespace flatcam::gui {

/** @brief Qué clase de herramienta se dibuja. */
enum class SimToolKind {
    Flat,   ///< Fresa de punta plana o redonda (C1, C2...): cilindro del diámetro de la herramienta.
    VBit,   ///< Fresa en V: cono con su diámetro de punta y su ángulo.
    Drill,  ///< Broca: cilindro con la punta cónica de 118 grados.
    Laser   ///< Láser: cilindro delgado (y un haz cuando está encendido).
};

/** @brief Forma de la herramienta vigente. */
struct SimToolShape {
    SimToolKind kind{SimToolKind::Flat};  ///< Clase.
    double diameter{1.0};                 ///< Diámetro mayor, en mm.
    double tipDiameter{0.1};              ///< Diámetro de la punta de una fresa en V, en mm.
    double tipAngle{30.0};                ///< Ángulo de la punta de una fresa en V, en grados.
};

/**
 * @brief La forma de una herramienta del CNC Job.
 * @param row La herramienta del trabajo (`tooltype`, diámetro, `vtipdia` y `vtipangle` de su `data`); nula: una por defecto.
 * @param drilling Si el trabajo es de taladrado.
 * @param laser Si el postprocesador es de láser.
 * @return La forma.
 */
SimToolShape toolShapeFor(const CncToolRow* row, bool drilling, bool laser);

/**
 * @brief Largo de la parte que se dibuja de la herramienta (la punta y su vástago).
 * @param shape La forma.
 * @return Milímetros.
 */
double toolMeshLength(const SimToolShape& shape);

/**
 * @brief Altura de la parte cónica de la punta (0 si no tiene).
 * @param shape La forma.
 * @return Milímetros.
 */
double toolTipHeight(const SimToolShape& shape);

/**
 * @brief Arma la malla de la herramienta: triángulos con seis números por vértice (posición y normal).
 * @param shape La forma.
 * @param sides Lados del cilindro (se acota a 8 como mínimo).
 * @return Los vértices, de a tres por triángulo.
 */
std::vector<float> buildToolMesh(const SimToolShape& shape, int sides = 32);

}  // namespace flatcam::gui
