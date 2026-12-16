/**
 * @file JsonValue.h
 * @brief Valor JSON liviano para los proyectos de FlatCAM (`.FlatPrj`).
 *
 * ### Para qué existe
 * El original lee y escribe los proyectos con el módulo `json` de Python (`json.dumps(..., indent=2, sort_keys=True)`).
 * El port necesita un valor JSON propio que conserve lo que Python conserva y un `std::map` o una biblioteca común
 * perderían: el **texto de cada número** (un `2` es un `int` y un `2.0` es un `float`, y al volver a escribir tiene que
 * salir igual) y el **orden de las claves** de cada objeto. Lo usan `ProjectFile` (lector en streaming y escritor) y
 * `gui/ProjectIO` (objetos desde su `from_dict` y hacia su `to_dict`).
 *
 * ### Valores no estándar
 * Como `json` de Python, `NaN`, `Infinity` y `-Infinity` son números válidos (se guardan con ese texto).
 *
 * ### Memoria
 * Un proyecto real pesa más de un gigabyte de JSON. Los textos largos repetidos (formato compacto, ver `ProjectFile`)
 * se comparten con un `shared_ptr` en lugar de copiarse (`sharedString`).
 *
 * ### Errores del original
 * No aplica: es un contenedor de datos.
 */
#pragma once

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace flatcam {

/**
 * @brief Un valor JSON: nulo, booleano, número, texto, lista u objeto.
 *
 * Los números guardan su texto original (por ejemplo `-3.400000000000001` o `2`), para poder distinguir enteros de
 * reales y volver a escribirlos igual que Python. Los objetos conservan el orden de sus claves.
 *
 * @code
 * JsonValue o = JsonValue::object();
 * o.set("units", JsonValue::string("MM"));
 * o.set("count", JsonValue::integer(3));
 * o.set("tol", JsonValue::real(0.00025));      // se escribe "0.00025", como repr de Python
 * double t = o["tol"].toDouble();
 * @endcode
 * @note Los miembros de un objeto se buscan linealmente (`find`): sirve para los objetos chicos de un proyecto, no para
 * diccionarios con miles de claves.
 */
class JsonValue {
public:
    /** @brief Tipo del valor. */
    enum class Type {
        Null,    ///< `null` (`None` de Python).
        Bool,    ///< `true` o `false`.
        Number,  ///< Número, guardado como texto.
        String,  ///< Texto UTF-8.
        Array,   ///< Lista de valores.
        Object   ///< Objeto: miembros (clave, valor) en orden.
    };

    /** @brief Crea un nulo. */
    JsonValue() = default;
    /** @brief Crea un booleano. @param b Valor. @return El valor. */
    static JsonValue boolean(bool b);
    /**
     * @brief Crea un número a partir de su texto (no se valida).
     * @param text Texto (`2`, `-1.5`, `NaN`...).
     * @return El valor.
     */
    static JsonValue number(std::string text);
    /**
     * @brief Crea un número real escrito como `repr` de Python (`pyFloatRepr`; `NaN`, `Infinity` y `-Infinity` como
     * en `json.dumps`).
     * @param v Valor.
     * @return El valor.
     */
    static JsonValue real(double v);
    /** @brief Crea un número entero. @param v Valor. @return El valor (su texto no lleva punto). */
    static JsonValue integer(long long v);
    /** @brief Crea un texto. @param s Texto en UTF-8. @return El valor. */
    static JsonValue string(std::string s);
    /**
     * @brief Crea un texto que comparte su contenido con otros valores (sin copiarlo).
     *
     * Lo usa el lector de proyectos para las cadenas largas repetidas (formato compacto): todas las copias apuntan
     * al mismo texto en memoria. Copiar el valor también comparte el contenido.
     * @param s Contenido (no nulo), inmutable.
     * @return El valor.
     */
    static JsonValue sharedString(std::shared_ptr<const std::string> s);
    /** @brief Crea una lista vacía. @return El valor. */
    static JsonValue array();
    /** @brief Crea un objeto vacío. @return El valor. */
    static JsonValue object();

    /** @brief Tipo. @return El tipo. */
    Type type() const { return type_; }
    /** @brief Si es nulo. @return `true` si lo es. */
    bool isNull() const { return type_ == Type::Null; }
    /** @brief Si es texto. @return `true` si lo es. */
    bool isString() const { return type_ == Type::String; }
    /** @brief Si es número. @return `true` si lo es. */
    bool isNumber() const { return type_ == Type::Number; }
    /** @brief Si es lista. @return `true` si lo es. */
    bool isArray() const { return type_ == Type::Array; }
    /** @brief Si es objeto. @return `true` si lo es. */
    bool isObject() const { return type_ == Type::Object; }
    /** @brief Si es booleano. @return `true` si lo es. */
    bool isBool() const { return type_ == Type::Bool; }
    /**
     * @brief Si el número no tiene punto ni exponente (un `int` de Python).
     * @return `true` si es entero (un `NaN` o un `Infinity` no lo son).
     */
    bool isInteger() const;

    /**
     * @brief Valor booleano (los números distintos de cero también cuentan).
     * @param def Lo que se devuelve si no es booleano ni número.
     * @return El valor.
     */
    bool toBool(bool def = false) const;
    /**
     * @brief Valor numérico, leído siempre con punto decimal (sin depender del idioma del sistema). Un booleano da 1 o
     * 0; `NaN`, `Infinity` y `-Infinity` dan los valores de coma flotante correspondientes.
     * @param def Lo que se devuelve si no es número ni booleano.
     * @return El valor.
     */
    double toDouble(double def = 0.0) const;
    /**
     * @brief Texto (de un texto o de un número, tal como se escribió). Si el valor es compartido, el texto compartido.
     * @return El texto.
     */
    const std::string& text() const { return shared_ ? *shared_ : text_; }

    /** @brief Elementos de una lista. @return Los elementos (vacía si no es lista). */
    const std::vector<JsonValue>& items() const { return items_; }
    /** @brief Elementos de una lista (modificables). @return Los elementos. */
    std::vector<JsonValue>& items() { return items_; }
    /** @brief Miembros de un objeto, en orden. @return Los miembros (vacíos si no es objeto). */
    const std::vector<std::pair<std::string, JsonValue>>& members() const { return members_; }
    /** @brief Miembros de un objeto (modificables). @return Los miembros. */
    std::vector<std::pair<std::string, JsonValue>>& members() { return members_; }

    /**
     * @brief Busca un miembro (búsqueda lineal por la clave exacta).
     * @param key Clave.
     * @return El valor, o `nullptr` si no está (o no es objeto).
     */
    const JsonValue* find(const std::string& key) const;
    /** @brief Busca un miembro (versión modificable). @param key Clave. @return El valor, o `nullptr`. */
    JsonValue* find(const std::string& key);
    /**
     * @brief Un miembro, o un nulo (compartido, de solo lectura) si no está.
     * @param key Clave.
     * @return El valor.
     */
    const JsonValue& operator[](const std::string& key) const;
    /**
     * @brief Pone un miembro (lo reemplaza si ya estaba, en su lugar; si no, lo agrega al final).
     * @param key Clave.
     * @param v Valor.
     * @return Referencia al valor guardado.
     * @note Convierte el valor en objeto si no lo era.
     */
    JsonValue& set(const std::string& key, JsonValue v);
    /** @brief Agrega un elemento a una lista. @param v Valor. */
    void push(JsonValue v) { items_.push_back(std::move(v)); }

private:
    Type type_{Type::Null};
    bool bool_{false};
    std::string text_;  ///< Texto, o el número tal como se escribió.
    std::shared_ptr<const std::string> shared_;  ///< Si no es nulo, el texto compartido (reemplaza a `text_`).
    std::vector<JsonValue> items_;
    std::vector<std::pair<std::string, JsonValue>> members_;
};

}  // namespace flatcam
