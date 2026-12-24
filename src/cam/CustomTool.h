/**
 * @file CustomTool.h
 * @brief Herramientas personalizadas (sin Qt): qué hacen (cortar, quemar, dibujar...) y todos sus parámetros, y la biblioteca
 * que las guarda, valida, importa y exporta como JSON.
 *
 * Es un agregado del port (`AGENTS.md`, sección 15.5; el FlatCAM original solo conoce fresas). Todas las medidas están en
 * milímetros y los avances en mm/min, sea cual sea la unidad de la aplicación (la interfaz convierte al mostrar).
 */
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "cam/SimTool.h"
#include "io/JsonValue.h"

namespace flatcam {

/// @brief Qué hace la herramienta con el material.
enum class ToolProcess {
    Cut,      ///< Corta: fresa, chorro de agua, plasma, cuchilla... (saca material).
    Burn,     ///< Quema: láser, plasma, agua... (marca o corta con un haz del ancho de corte).
    Draw,     ///< Dibuja: marcador, lápiz, láser de marcado... (traza una línea sin sacar material).
    Engrave,  ///< Graba: punta de grabado o diamante (una ranura fina y poco profunda).
    Paste,    ///< Pega o dosifica: pasta de soldar, adhesivo.
    Punch,    ///< Punzona: perfora de un golpe, sin avance lateral.
    Other     ///< Otra operación (la describen sus códigos y notas).
};

/// @brief Forma de la parte activa.
enum class ToolGeometry {
    Flat,     ///< Cilindro de punta plana.
    Round,    ///< Punta redonda (bola).
    VBit,     ///< Cono con punta de diámetro y ángulo.
    Conical,  ///< Cono (como una V, para grabado).
    Drill,    ///< Broca (punta de 118 grados).
    Beam      ///< Haz sin cuerpo: láser, plasma, agua, lápiz (el ancho es el del trazo).
};

/// @brief Una herramienta definida por el usuario.
struct CustomTool {
    std::string id;           ///< Identificador estable (se asigna al agregarla a una biblioteca).
    std::string name;         ///< Nombre, único en la biblioteca.
    ToolProcess process{ToolProcess::Cut};          ///< Qué hace.
    ToolGeometry geometry{ToolGeometry::Flat};      ///< Forma.
    std::string technology;   ///< Texto libre: "fresado", "plasma", "chorro de agua", "láser de diodo"...
    double diameter{1.0};     ///< Diámetro o ancho de corte (*kerf*) en mm.
    double tipDiameter{0.1};  ///< Diámetro de la punta de una V o un cono, en mm.
    double tipAngle{30.0};    ///< Ángulo de la punta de una V o un cono, en grados.
    double feedCut{100.0};    ///< Avance de corte, en mm/min.
    double feedPlunge{50.0};  ///< Avance de bajada (en Z), en mm/min.
    double feedRapid{0.0};    ///< Rápidos en mm/min (0: los del postprocesador o del G-code).
    double spindle{0.0};      ///< Velocidad del husillo (rpm) o potencia (0 a 1000, como `S` de GRBL).
    double cutZ{-0.1};        ///< Z de corte, en mm (negativa: dentro del material).
    double travelZ{2.0};      ///< Z de viaje, en mm.
    double depthPerPass{0.0}; ///< Profundidad por pasada, en mm (0: una sola pasada).
    int passes{1};            ///< Cantidad de pasadas con el mismo recorrido (por ejemplo, un láser).
    double pierceHeight{0.0}; ///< Altura de perforación (plasma, agua), en mm.
    double pierceDelay{0.0};  ///< Espera después de encender, en segundos.
    double leadIn{0.0};       ///< Entrada al corte, en mm.
    double leadOut{0.0};      ///< Salida del corte, en mm.
    double kerfOffset{0.0};   ///< Compensación extra del ancho de corte, en mm (se suma al radio).
    std::string onCode;       ///< Código G o M que enciende la herramienta (antorcha, bomba, láser, lápiz abajo).
    std::string offCode;      ///< Código que la apaga.
    std::string notes;        ///< Notas del usuario.

    /// @brief Forma que usa el simulador para dibujarla y para el material (el proceso manda sobre la forma).
    /// @return La forma del simulador.
    SimToolShape simShape() const;
    /// @brief Código de forma de la base de herramientas (`tool_type`): `"V"` para la V y el cono, `"C1"` para el resto.
    /// @return El código.
    std::string dbToolType() const;
    /// @brief Si el G-code de la herramienta lo escribe el postprocesador `Generic_Custom` (haz que corta, dibuja, dosifica u
    /// otra operación; el láser que quema sigue con el postprocesador elegido).
    /// @return `true` si sí.
    bool usesGenericPostprocessor() const;
    /// @brief Si saca material al cortar (corta, graba o punzona con una forma sólida).
    /// @return `true` si sí.
    bool removesMaterial() const;
    /// @brief Revisa los valores.
    /// @return Los problemas encontrados (vacío si está bien), en inglés para traducir con `tr_`.
    std::vector<std::string> validate() const;
    /// @brief La herramienta como objeto JSON.
    /// @return El objeto.
    JsonValue toJson() const;
    /// @brief Lee una herramienta de un objeto JSON (lo que falta toma el valor de fábrica).
    /// @param v El objeto. @param error Recibe el motivo si no se pudo leer.
    /// @return La herramienta, o nada si no es un objeto o el proceso o la forma no existen.
    static std::optional<CustomTool> fromJson(const JsonValue& v, std::string& error);
};

/// @brief Nombre de un proceso en el archivo (`"cut"`, `"burn"`...). @param p Proceso. @return El nombre.
const char* toolProcessName(ToolProcess p);
/// @brief Lee el nombre de un proceso. @param s Texto. @return El proceso, o nada si no existe.
std::optional<ToolProcess> toolProcessFromName(const std::string& s);
/// @brief Nombre de una forma en el archivo (`"flat"`, `"vbit"`...). @param g Forma. @return El nombre.
const char* toolGeometryName(ToolGeometry g);
/// @brief Lee el nombre de una forma. @param s Texto. @return La forma, o nada si no existe.
std::optional<ToolGeometry> toolGeometryFromName(const std::string& s);

/// @brief Resultado de importar herramientas a una biblioteca.
struct ToolImportReport {
    int added{0};     ///< Agregadas (nuevas).
    int updated{0};   ///< Reemplazadas (mismo identificador).
    int renamed{0};   ///< Agregadas con otro nombre porque el suyo ya estaba usado por otra herramienta.
    int skipped{0};   ///< Salteadas (inválidas o repetidas sin cambios).
    std::vector<std::string> messages;  ///< Un aviso por herramienta salteada o renombrada.
};

/// @brief Biblioteca de herramientas personalizadas.
class ToolLibrary {
public:
    /// @brief Las herramientas, en el orden en que se agregaron.
    /// @return La lista.
    const std::vector<CustomTool>& tools() const { return tools_; }
    /// @brief Cantidad de herramientas.
    /// @return Cantidad.
    std::size_t size() const { return tools_.size(); }
    /// @brief Busca por identificador. @param id Identificador. @return La herramienta o `nullptr`.
    const CustomTool* findById(const std::string& id) const;
    /// @brief Busca por nombre (sin distinguir mayúsculas). @param name Nombre. @return La herramienta o `nullptr`.
    const CustomTool* findByName(const std::string& name) const;
    /**
     * @brief Agrega una herramienta: le asigna un identificador nuevo y, si el nombre ya está, le agrega " (2)", " (3)"...
     * @param tool La herramienta. @param error Recibe los problemas si no es válida.
     * @return El identificador asignado, o vacío si no se pudo agregar.
     */
    std::string add(CustomTool tool, std::string& error);
    /**
     * @brief Reemplaza la herramienta de ese identificador (el nombre no puede chocar con otra).
     * @param tool La herramienta con su `id`. @param error Recibe el motivo si falla.
     * @return `true` si se reemplazó.
     */
    bool update(const CustomTool& tool, std::string& error);
    /// @brief Quita una herramienta. @param id Identificador. @return `true` si estaba.
    bool remove(const std::string& id);
    /// @brief Duplica una herramienta con el nombre "<nombre> (copia)". @param id Identificador. @return El identificador nuevo, o vacío.
    std::string duplicate(const std::string& id);
    /// @brief Vacía la biblioteca.
    void clear() { tools_.clear(); }

    /// @brief La biblioteca (o una parte) como documento JSON (`format`, `version`, `tools`).
    /// @param ids Identificadores a incluir; vacío: todas.
    /// @return El documento.
    JsonValue toJson(const std::vector<std::string>& ids = {}) const;
    /// @brief El documento como texto con sangría. @param ids Identificadores; vacío: todas. @return El texto.
    std::string toText(const std::vector<std::string>& ids = {}) const;
    /**
     * @brief Suma las herramientas de un documento JSON: el mismo `id` reemplaza; si no, se agrega (renombrando si el nombre
     * ya lo usa otra). Las inválidas se saltean con su aviso.
     * @param doc El documento. @param error Recibe el motivo si el documento no es una biblioteca.
     * @param onlyMissing Si es `true`, una herramienta cuyo `id` ya está no se toca (la usan los proyectos).
     * @return El informe, o nada si el documento no sirve.
     */
    std::optional<ToolImportReport> importJson(const JsonValue& doc, std::string& error, bool onlyMissing = false);
    /// @brief Igual que `importJson` desde un texto. @param text Texto JSON. @param error Motivo. @return El informe.
    std::optional<ToolImportReport> importText(const std::string& text, std::string& error);
    /// @brief Escribe la biblioteca en un archivo. @param path Ruta. @param error Motivo. @return `true` si se escribió.
    bool saveFile(const std::string& path, std::string& error) const;
    /// @brief Lee un archivo y lo suma. @param path Ruta. @param error Motivo. @return El informe, o nada si falló.
    std::optional<ToolImportReport> loadFile(const std::string& path, std::string& error);

    /// @brief Plantillas para empezar (no se guardan en la biblioteca): fresa plana, fresa en V, broca, láser, plasma, chorro
    /// de agua y marcador.
    /// @return Las plantillas (sin `id`).
    static std::vector<CustomTool> templates();

private:
    std::string uniqueName(const std::string& base, const std::string& exceptId) const;
    std::vector<CustomTool> tools_;
};

}  // namespace flatcam
