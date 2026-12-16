/**
 * @file FlatCAMObj.h
 * @brief Objetos del proyecto: la base común `FlatCAMObj` y los objetos Gerber y Excellon (port de
 * `appObjects/FlatCAMObj.py`, `FlatCAMGerber.py` y `FlatCAMExcellon.py`).
 *
 * ### Origen en el original
 * En `reference/FlatCAM_2024_4/FlatCAM/appObjects/` las clases mezclan lo geométrico y lo de interfaz
 * (`GerberObject(FlatCAMObj, Gerber)`, donde `FlatCAMObj` deriva de `QObject`). En el port el núcleo sin Qt
 * (`parsers/Gerber.*`, `parsers/Excellon.*`) guarda la geometría y estos objetos la envuelven: nombre, tipo, si se
 * dibuja, colores, panel de Propiedades y transformaciones que delegan en el núcleo.
 *
 * ### Qué hace cada clase
 * - `FlatCAMObj`: identidad (`id`, `kind`, `name`), opciones de dibujo ("Sólido", "Multicolor", herramientas ocultas),
 *   interfaz virtual de transformación (`mirror`, `rotate`, `skew`, `scale`, `offset`, `buffer`, `convertUnits`) y
 *   `plotData` / `bounds` / `propertiesUi` que cada tipo implementa.
 * - `GerberObject`: dibuja la geometría sólida (o la de seguimiento con "Seguir") y las aperturas marcadas en la tabla.
 * - `ExcellonObject`: dibuja los agujeros y ranuras de cada herramienta.
 *
 * ### Desvíos conscientes (AGENTS.md 11.12 p, 11.12 s, 11.13)
 * - Un CNC Job no guarda `solid_geometry` en el port (`solidShapes` devuelve vacío en la base) y las transformaciones
 *   de la base devuelven `false` para los tipos que no se transforman; las herramientas avisan.
 * - `projectData` conserva lo que trajo un proyecto y el port todavía no usa, para volver a guardarlo sin pérdidas.
 * - El color de la geometría y el rótulo siguen el tema claro (único del port); el original usa `is_theme_black` sin
 *   llamarla (sección 14 de AGENTS.md, corregido detrás de `reproduceOriginalBugs()`).
 *
 * ### Verificación
 * La geometría de cada objeto se compara contra el original con los oráculos de los parsers y de las transformaciones
 * (`oracle_gerber_ops.py`, `oracle_excellon.py`); el dibujo y los paneles con los tests de `tests/gui/`
 * (`GuiApp.*`, `GuiAppLevel.*`, `GuiProject.*`).
 */
#pragma once

#include <optional>
#include <QColor>
#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QString>
#include <QWidget>
#include <algorithm>
#include <memory>
#include <set>
#include <string>

#include "gui/PlotCanvas.h"
#include "io/JsonValue.h"
#include "parsers/Excellon.h"
#include "parsers/Gerber.h"

namespace flatcam::gui {

/**
 * @brief Tipo de objeto (`kind`), en el orden de los grupos del árbol del proyecto.
 *
 * El orden también es el de los grupos de `ObjectCollection` y el de dibujo entre grupos (los posteriores quedan sobre
 * los anteriores).
 */
enum class ObjectKind { Gerber, Excellon, Geometry, CNCJob, Script, Document };

/**
 * @brief Convierte un color de FlatCAM (`#RRGGBB` o `#RRGGBBAA`, con la transparencia al final) en `QColor`.
 * @param fc Color como lo guarda FlatCAM.
 * @return El color.
 */
QColor colorFromFlatCam(const QString& fc);

/**
 * @brief Base de los objetos del proyecto (`FlatCAMObj`): nombre, tipo, si se dibuja y colores.
 *
 * El núcleo (parsers, herramientas) no depende de Qt; estos objetos lo envuelven para la interfaz, igual que en el
 * original `GerberObject(FlatCAMObj, Gerber)`.
 */
class FlatCAMObj : public QObject {
    Q_OBJECT
public:
    /**
     * @brief Crea el objeto con un número único de sesión y los colores de fábrica.
     * @param kind Tipo. @param name Nombre.
     */
    FlatCAMObj(ObjectKind kind, QString name);

    /** @brief Número único del objeto en la sesión (identifica lo que dibuja en el canvas). @return El número. */
    int id() const { return id_; }

    /** @brief Tipo del objeto (`kind`). @return El tipo. */
    ObjectKind kind() const { return kind_; }

    /** @brief Nombre (`options["name"]`). @return El nombre. */
    const QString& name() const { return name_; }

    /** @brief Cambia el nombre. @param name Nombre nuevo. */
    void setName(const QString& name) { name_ = name; }

    /** @brief Si se dibuja (`options["plot"]`). @return El estado. */
    bool plotEnabled() const { return plot_; }

    /** @brief Muestra u oculta el objeto. @param on Dibujar. */
    void setPlotEnabled(bool on) { plot_ = on; }

    /** @brief "Sólido" (`options["solid"]`): relleno o solo contornos. @return El estado. */
    bool plotSolid() const { return solid_; }
    /** @brief Cambia "Sólido". @param on Rellenar. */
    void setPlotSolid(bool on) { solid_ = on; }
    /** @brief "Multicolor" (`options["multicolored"]`): cada figura con un color al azar. @return El estado. */
    bool plotMulticolored() const { return multicolored_; }
    /** @brief Cambia "Multicolor". @param on Multicolor. */
    void setPlotMulticolored(bool on) { multicolored_ = on; }
    /**
     * @brief Si una herramienta está oculta (la casilla de su fila, `on_plot_cb_click_table`).
     * @param tool La herramienta (en un CNC Job, su fila). @return `true` si no se dibuja.
     */
    bool toolHidden(int tool) const { return hiddenTools_.count(tool) > 0; }
    /** @brief Muestra u oculta una herramienta. @param tool La herramienta. @param hidden Ocultarla. */
    void setToolHidden(int tool, bool hidden) {
        if (hidden) hiddenTools_.insert(tool);
        else hiddenTools_.erase(tool);
    }

    /**
     * @brief Lo que trajo el objeto desde un proyecto (`to_dict` del original, sin la geometría ni el G-code), para
     * volver a guardarlo con todo lo que el port todavía no usa. Nulo si el objeto se creó en esta sesión.
     */
    JsonValue projectData;
    /**
     * @brief Convierte los largos de las opciones guardadas en `projectData` (los campos del panel cuando el panel
     * todavía no se armó; si está armado, los convierte su `scaleUnits`).
     * @param keys Claves de largo.
     * @param f Factor.
     */
    void scaleProjectOptions(std::initializer_list<const char*> keys, double f);

    QColor outlineColor;  ///< Color del contorno (`outline_color`).
    QColor fillColor;     ///< Color del relleno (`fill_color`).

    /**
     * @brief Lo que hay que dibujar (`plot`: las figuras que el original agrega a su `ShapeCollection`).
     * @return Triángulos, segmentos y colores.
     */
    virtual PlotLayerData plotData() const = 0;

    /** @brief Límites de la geometría (`bounds`). @return El rectángulo en mm (vacío si no hay geometría). */
    virtual QRectF bounds() const = 0;

    /**
     * @brief Panel de la pestaña Propiedades, ya cargado con este objeto (`set_ui` + `build_ui`).
     *
     * El objeto es dueño del panel; quien lo muestre en la pestaña debe sacarlo (`takeWidget`) antes de destruir el objeto.
     * @return El panel.
     */
    virtual QWidget* propertiesUi() = 0;

    /**
     * @brief Refleja el objeto alrededor de un eje (`mirror`).
     * @param axis `Axis::X` invierte las Y; `Axis::Y` invierte las X.
     * @param point Punto por el que pasa el eje.
     * @return `false` si el tipo de objeto no se puede reflejar (en la base, ninguno).
     */
    virtual bool mirror(Axis axis, const Point2D& point);
    /**
     * @brief La geometría sólida del objeto (`solid_geometry`), como lista de figuras.
     * @return Las figuras (en la base, ninguna: el CNC Job no la guarda en el port).
     */
    virtual ShapeList solidShapes() const { return {}; }
    /** @brief Rota (`rotate`). @param angle Grados (antihorario). @param point Centro. @return `false` si el tipo no se transforma. */
    virtual bool rotate(double angle, const Point2D& point);
    /** @brief Inclina (`skew`). @param ax Grados en X. @param ay Grados en Y. @param point Punto fijo. @return Ídem. */
    virtual bool skew(double ax, double ay, const Point2D& point);
    /** @brief Escala (`scale`). @param fx Factor en X. @param fy Factor en Y. @param point Punto fijo. @return Ídem. */
    virtual bool scale(double fx, double fy, const Point2D& point);
    /** @brief Desplaza (`offset`). @param dx En X. @param dy En Y. @return Ídem. */
    virtual bool offset(double dx, double dy);
    /**
     * @brief Engrosa (`buffer`). @param distance Distancia (o factor). @param join Esquinas. @param factor Si es un factor.
     * @return Ídem.
     */
    virtual bool buffer(double distance, JoinStyle join, bool factor);
    /**
     * @brief `convert_units`: pasa el objeto a otras unidades escalando su geometría desde el origen.
     * @param units Unidades nuevas. @return El factor aplicado (1 si ya estaba en esas unidades o no se convierte).
     */
    virtual double convertUnits(Units units) { (void)units; return 1.0; }
    /**
     * @brief Las unidades de la geometría del objeto (`obj.units`), si las tiene (Gerber, Excellon, Geometría).
     * @return Las unidades, o vacío.
     */
    virtual std::optional<Units> objectUnits() const { return std::nullopt; }
    /**
     * @brief Marca las unidades de la geometría sin convertirla (`from_dict` de un proyecto).
     * @param units Unidades.
     */
    virtual void setObjectUnits(Units units) { (void)units; }

    /** @brief Destructor. */
    ~FlatCAMObj() override;

    /** @brief El panel de propiedades si ya se creó (sin volver a cargarlo). @return El panel, o nulo. */
    QWidget* builtUi() const { return ui_.get(); }

protected:
    std::unique_ptr<QWidget> ui_;  ///< Panel de propiedades (se crea al pedirlo por primera vez).

public:
    /** @brief Los polígonos de una figura (ella misma o sus partes). @param s Figura. @return Los polígonos. */
    static ShapeList polygonsOf(const Shape& s);

    /**
     * @brief Agrega una figura a un grupo de dibujo (para quien dibuja fuera de un objeto, como la selección de zonas).
     * @param s Figura.
     * @param group Grupo a completar.
     * @param bounds Límites a agrandar.
     * @param fill Si es `false` solo se dibuja el contorno.
     */
    static void addShapeTo(const Shape& s, PlotGroup& group, QRectF& bounds, bool fill = true) {
        addShape(s, group, bounds, fill);
    }

protected:
    /**
     * @brief Agrega una figura a lo dibujado: relleno (si tiene superficie) y contornos (`add_shape`).
     * @param s Figura.
     * @param out Datos a completar.
     * @param fill Si es `false` solo se dibuja el contorno.
     */
    static void addShape(const Shape& s, PlotLayerData& out, bool fill = true);

    /**
     * @brief Agrega una figura a un grupo con colores propios.
     * @param s Figura.
     * @param group Grupo a completar.
     * @param bounds Límites a agrandar.
     * @param fill Si es `false` solo se dibuja el contorno.
     */
    static void addShape(const Shape& s, PlotGroup& group, QRectF& bounds, bool fill = true);
    /** @brief get_rand_fg_color con el tema claro: cada canal entre 0 y 0,5, opaco. @return El color. */
    static QColor randomFgColor();

private:
    int id_;
    ObjectKind kind_;
    QString name_;
    bool plot_{true};
    bool solid_{true};
    bool multicolored_{false};
    std::set<int> hiddenTools_;
};

/** @brief Objeto Gerber (`GerberObject`): un Gerber leído, dibujado con su relleno y su contorno. */
class GerberObject : public FlatCAMObj {
    Q_OBJECT
public:
    /** @brief Crea el objeto. @param name Nombre. @param gerber Gerber ya leído. */
    GerberObject(QString name, std::unique_ptr<Gerber> gerber);

    /** @brief El Gerber. @return Referencia al Gerber. */
    Gerber& gerber() { return *gerber_; }

    /** @brief Polígonos y líneas de la geometría sólida, rellenos (`options["solid"]` = verdadero). @return Datos. */
    PlotLayerData plotData() const override;

    /** @brief Límites. @return Rectángulo. */
    QRectF bounds() const override;

    /** @brief Panel `GerberObjectUI` cargado. @return El panel. */
    QWidget* propertiesUi() override;
    /** @brief Refleja el Gerber. @param axis Eje. @param point Punto del eje. @return `true`. */
    bool mirror(Axis axis, const Point2D& point) override;
    /** @brief `solid_geometry`. @return Las figuras. */
    ShapeList solidShapes() const override;
    /** @brief Rota la geometría sólida, la de seguimiento y la de cada apertura. @param angle Grados. @param point Centro. @return `true`. */
    bool rotate(double angle, const Point2D& point) override;
    /** @brief Inclina el Gerber (como `Gerber.skew`). @param ax Grados en X. @param ay Grados en Y. @param point Punto fijo. @return `true`. */
    bool skew(double ax, double ay, const Point2D& point) override;
    /** @brief Escala el Gerber (como `Gerber.scale`). @param fx Factor en X. @param fy Factor en Y. @param point Punto fijo. @return `true`. */
    bool scale(double fx, double fy, const Point2D& point) override;
    /** @brief Desplaza el Gerber (como `Gerber.offset`). @param dx En X. @param dy En Y. @return `true`. */
    bool offset(double dx, double dy) override;
    /**
     * @brief Engrosa el Gerber (`Gerber.buffer`); con las correcciones del original activas usa `Gerber::bufferFixed`
     * (sección 14 de AGENTS.md, ronda 26 y 27). @param distance Distancia o factor. @param join Esquinas. @param factor Si es un factor. @return `true`.
     */
    bool buffer(double distance, JoinStyle join, bool factor) override;
    /** @brief `convert_units` del Gerber. @param units Unidades. @return El factor. */
    double convertUnits(Units units) override;
    /** @brief Unidades del Gerber. @return Las unidades. */
    std::optional<Units> objectUnits() const override;
    /** @brief Marca las unidades del Gerber. @param units Unidades. */
    void setObjectUnits(Units units) override;

    /** @brief Dibujar la geometría de seguimiento (`follow`, casilla "Seguir" del nivel Avanzado). @param on Si se dibuja. */
    void setPlotFollow(bool on) { plotFollow_ = on; }
    /** @brief Si se dibuja la geometría de seguimiento. @return `true` si se dibuja. */
    bool plotFollow() const { return plotFollow_; }
    /**
     * @brief Las aperturas marcadas en la tabla (`on_mark_cb_click_table`): se dibujan encima con el color de la
     *        selección. @param aperture La apertura. @param on Marcarla.
     */
    void setApertureMarked(const std::string& aperture, bool on) {
        if (on) marked_.insert(aperture);
        else marked_.erase(aperture);
    }
    /** @brief Desmarca todas las aperturas (`clear_plot_apertures`). */
    void clearMarkedApertures() { marked_.clear(); }
    /** @brief Las aperturas marcadas. @return El conjunto. */
    const std::set<std::string>& markedApertures() const { return marked_; }

private:
    std::unique_ptr<Gerber> gerber_;
    bool plotFollow_{false};
    std::set<std::string> marked_;
};

/** @brief Objeto Excellon (`ExcellonObject`): taladros y ranuras de cada herramienta. */
class ExcellonObject : public FlatCAMObj {
    Q_OBJECT
public:
    /** @brief Crea el objeto. @param name Nombre. @param excellon Excellon ya leído con su geometría. */
    ExcellonObject(QString name, std::unique_ptr<Excellon> excellon);

    /** @brief El Excellon. @return Referencia. */
    Excellon& excellon() { return *excellon_; }

    /** @brief La geometría de cada herramienta, rellena. @return Datos. */
    PlotLayerData plotData() const override;

    /** @brief Límites. @return Rectángulo. */
    QRectF bounds() const override;

    /** @brief Panel `ExcellonObjectUI` cargado. @return El panel. */
    QWidget* propertiesUi() override;
    /** @brief Refleja agujeros y ranuras. @param axis Eje. @param point Punto del eje. @return `true`. */
    bool mirror(Axis axis, const Point2D& point) override;
    /** @brief `solid_geometry`. @return Las figuras. */
    ShapeList solidShapes() const override;
    /** @brief Rota agujeros y ranuras (`Excellon.rotate`). @param angle Grados. @param point Centro. @return `true`. */
    bool rotate(double angle, const Point2D& point) override;
    /** @brief Inclina agujeros y ranuras (`Excellon.skew`). @param ax Grados en X. @param ay Grados en Y. @param point Punto fijo. @return `true`. */
    bool skew(double ax, double ay, const Point2D& point) override;
    /** @brief Escala agujeros y ranuras (`Excellon.scale`). @param fx Factor en X. @param fy Factor en Y. @param point Punto fijo. @return `true`. */
    bool scale(double fx, double fy, const Point2D& point) override;
    /** @brief Desplaza agujeros y ranuras (`Excellon.offset`). @param dx En X. @param dy En Y. @return `true`. */
    bool offset(double dx, double dy) override;
    /**
     * @brief Engrosa las figuras del Excellon; como el original, cambia también el diámetro de las herramientas
     * (ver Transformaciones, sección 13 de AGENTS.md, ítem 3). @param distance Distancia o factor. @param join Esquinas. @param factor Si es un factor. @return `true`.
     */
    bool buffer(double distance, JoinStyle join, bool factor) override;
    /** @brief `convert_units` del Excellon (también los diámetros). @param units Unidades. @return El factor. */
    double convertUnits(Units units) override;
    /** @brief Unidades del Excellon. @return Las unidades. */
    std::optional<Units> objectUnits() const override;
    /** @brief Marca las unidades del Excellon. @param units Unidades. */
    void setObjectUnits(Units units) override;

private:
    std::unique_ptr<Excellon> excellon_;
};

}  // namespace flatcam::gui
