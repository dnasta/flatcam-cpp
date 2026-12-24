/**
 * @file SimTool.h
 * @brief La forma de la herramienta del simulador (sin Qt): la usan la malla 3D y el material cortado.
 */
#pragma once

namespace flatcam {

/** @brief Qué clase de herramienta se simula. */
enum class SimToolKind {
    Flat,   ///< Fresa de punta plana o redonda (C1, C2...): cilindro del diámetro de la herramienta.
    VBit,   ///< Fresa en V: cono con su diámetro de punta y su ángulo.
    Drill,  ///< Broca: cilindro con la punta cónica de 118 grados.
    Laser   ///< Láser: haz delgado (quema la capa de arriba, no corta por Z).
};

/** @brief Forma de la herramienta vigente. */
struct SimToolShape {
    SimToolKind kind{SimToolKind::Flat};  ///< Clase.
    double diameter{1.0};                 ///< Diámetro mayor (en el láser, el ancho del haz), en mm.
    double tipDiameter{0.1};              ///< Diámetro de la punta de una fresa en V, en mm.
    double tipAngle{30.0};                ///< Ángulo de la punta de una fresa en V, en grados.
};

}  // namespace flatcam
