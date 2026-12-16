/**
 * @file ExcEditorModel.h
 * @brief El modelo del editor de Excellon (port de lo que no es interfaz de `appEditors/AppExcEditor.py`): cada
 * agujero es una cruz (`MultiLineString`) y cada ranura un polígono, guardados por diámetro; las figuras de agregar
 * agujeros, ranuras y sus grillas, cambiar el diámetro y volver a armar las herramientas al guardar.
 *
 * Origen en el original (`reference/FlatCAM_2024_4/FlatCAM/appEditors/AppExcEditor.py`): `edit_fcexcellon`,
 * `DrillAdd.util_shape`, `SlotAdd.util_shape`, `SlotArray.util_shape`, `DrillArray`, `circular_util_shape`,
 * `SelectEditorExc.click_release`, `draw_selection_area_handler`, `ResizeEditorExc.make`, `on_tool_edit`,
 * `on_tool_delete` y `update_fcexcellon`. La interfaz (tabla de herramientas, paneles, mouse) está en
 * `src/gui/editors/ExcEditor.*`.
 *
 * Modelo de datos: cada diámetro tiene su propio `EditorStorage`; un agujero se dibuja como una cruz de lados
 * iguales al diámetro (dos líneas) y una ranura como el polígono (cápsula) que cubre su recorrido. Las unidades son
 * las del Excellon editado (mm de uso habitual) y los diámetros se usan como claves exactas de `double`: al cargar
 * se redondean con `app.decimals`.
 *
 * Desvíos conscientes y errores del original (sección 14 de `AGENTS.md`, "Editor de Excellon"): con
 * `reproduceOriginalBugs()` apagado (la aplicación) se corrigen: una herramienta sin agujeros ya no impide elegir
 * con un clic; cambiar el diámetro con herramientas sin agujeros ni ranuras no cancela lo elegido; una herramienta
 * con ranuras no se borra al quedarse sin agujeros; la caja del clic de una cruz está centrada (el original la
 * corre hacia arriba). Cambiar el diámetro de varias herramientas a la vez las recorre en orden creciente (el
 * original, en el orden de un `set` de Python).
 *
 * Verificado contra el original con `tests/tools/oracle_exc_editor.py` (`edit_fcexcellon`, elegir con un clic,
 * `ResizeEditorExc.make` y `update_fcexcellon` sobre el taladro de "luz de noche" y un Excellon con ranuras, más las
 * figuras de agujeros, ranuras y grillas) y por las pruebas `ExcEditorFixed.*`.
 */
#pragma once

#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "core/Shape.h"
#include "editors/EditorStorage.h"
#include "parsers/Excellon.h"

namespace flatcam {

/**
 * @brief Las figuras de las herramientas de dibujo del editor de Excellon.
 *
 * Funciones puras (sin estado): calculan la geometría de lo que agrega cada herramienta (agujero, ranura, grilla
 * lineal o circular). Los ángulos de entrada están en grados, salvo `CircularItem::rotation`, que va en radianes.
 */
namespace excdraw {

/**
 * @brief `DrillAdd.util_shape`: la cruz de un agujero.
 *
 * Es una colección de dos líneas (una horizontal y una vertical) de largo igual al diámetro, centradas en @p p.
 * @param p Centro.
 * @param dia Diámetro del agujero (mm).
 * @return La figura (`MultiLineString` de dos líneas).
 */
Shape drill(const Point2D& p, double dia);

/**
 * @brief `SlotAdd.util_shape` / `SlotArray.util_shape`: una ranura centrada en @p p.
 *
 * Con `X` el largo va en X y con `Y` en Y; el polígono tiene dos semicírculos en las puntas (`steps` segmentos por
 * vuelta, vía `arc`). Si el largo es menor que el diámetro la cápsula se arma con el lado más corto como radio, como
 * en el original (la rama "alta" o "ancha" depende de cuál medida es mayor).
 * @param p Centro.
 * @param dia Diámetro (ancho de la ranura, mm).
 * @param length Largo total de la ranura (mm).
 * @param axis `X`, `Y` o `A` (con ángulo).
 * @param angle Ángulo en grados (solo con `A`); el polígono se gira `-angle` con `Shape::rotate` sin punto
 * explícito (el centro que use esa función por defecto).
 * @param steps `geometry_circle_steps` (segmentos por vuelta de las puntas).
 * @param fromArray La de la grilla gira con `A` siempre; la suelta, solo si es más larga que ancha (como el original).
 * @return El polígono.
 */
Shape slot(const Point2D& p, double dia, double length, char axis, double angle, int steps, bool fromArray);

/**
 * @brief Las posiciones de una grilla lineal (`DrillArray` / `SlotArray` lineal).
 *
 * La posición i es `p + paso * i` en X, en Y o a lo largo del ángulo (`A`).
 * @param p Inicio (posición 0).
 * @param n Cantidad de elementos.
 * @param axis `X`, `Y` o `A`.
 * @param pitch Paso entre elementos (mm).
 * @param angle Ángulo en grados (`A`), medido desde el eje X.
 * @return Las `n` posiciones.
 */
std::vector<Point2D> linearArray(const Point2D& p, int n, char axis, double pitch, double angle);

/// Un elemento de una grilla circular: su posición y el giro de la ranura (en radianes).
struct CircularItem {
    Point2D p;        ///< Posición del elemento.
    double rotation;  ///< Giro que lleva la ranura (radianes).
};

/**
 * @brief `circular_util_shape`: la grilla circular alrededor de @p origin que empieza en @p destination.
 *
 * El radio es la distancia de @p origin a @p destination (con signo negativo si el destino queda a la izquierda,
 * como en el original, que usa `asin`); cada elemento gira `step` grados más que el anterior, en sentido horario o
 * antihorario.
 * @param origin Centro de la grilla.
 * @param destination Primer elemento (define radio y ángulo inicial).
 * @param n Cantidad de elementos.
 * @param step Ángulo entre elementos, en grados.
 * @param cw Sentido horario.
 * @return Los elementos, o nada si el radio es 0.
 */
std::optional<std::vector<CircularItem>> circularArray(const Point2D& origin, const Point2D& destination, int n,
                                                       double step, bool cw);

}  // namespace excdraw

/**
 * @brief Las figuras del editor de Excellon por diámetro (`storage_dict`) y lo que se hace con ellas.
 *
 * Mantiene un almacén por diámetro, la elección, las cuentas de agujeros y ranuras por diámetro (`points_edit`,
 * `slot_points_edit`, que gobiernan qué herramientas se borran al quedar vacías) y el mapa de diámetros viejos a
 * nuevos (`olddia_newdia`).
 *
 * Invariantes: la clave de `storages` es el diámetro tal cual (comparación exacta); `pointsEdit` y `slotPointsEdit`
 * pueden quedar en 0 sin que la clave desaparezca (como el original); `selected` contiene solo figuras que están
 * en algún almacén.
 *
 * @note Una figura que no es `MultiLineString` ni `Polygon` no tiene sentido en este editor; `resize` la trata
 * como un error (devuelve `nullopt`).
 */
class ExcEditorModel {
public:
    /// Un diámetro con su almacén.
    struct Tool {
        double dia;             ///< Diámetro (la clave del original).
        EditorStorage storage;  ///< Sus figuras (cruces y ranuras).
    };
    std::vector<Tool> storages;            ///< `storage_dict`, en orden de inserción.
    std::vector<EditorShapePtr> selected;  ///< `selected`: las figuras elegidas, en el orden en que se eligieron.
    std::map<double, double> olddiaNewdia; ///< `olddia_newdia`: diámetro viejo -> nuevo (al cargar, cada uno a sí mismo).
    std::map<double, int> pointsEdit;      ///< `points_edit`: cuántos agujeros se cuentan por diámetro.
    std::map<double, int> slotPointsEdit;  ///< `slot_points_edit`: cuántas ranuras se cuentan por diámetro.

    /**
     * @brief El almacén de un diámetro.
     * @param dia Diámetro (comparación exacta).
     * @return El almacén, o nulo si no existe.
     */
    EditorStorage* storage(double dia);

    /**
     * @brief Crea el almacén de un diámetro (`make_storage`), si no existe.
     * @param dia Diámetro.
     * @return El almacén (nuevo o el que ya estaba).
     */
    EditorStorage& ensure(double dia);

    /**
     * @brief Quita el almacén de un diámetro (con todas sus figuras). No toca `selected` ni las cuentas.
     * @param dia Diámetro.
     */
    void drop(double dia);

    /**
     * @brief El diámetro del almacén donde está una figura.
     * @param s La figura.
     * @return El diámetro, o nada si ningún almacén la tiene.
     */
    std::optional<double> diaOf(const EditorShapePtr& s) const;

    /**
     * @brief `edit_fcexcellon`: los agujeros como cruces y las ranuras engrosadas, por diámetro (con @p decimals).
     *
     * Reemplaza todo el estado anterior. Los diámetros se redondean a @p decimals como `dec_format` (al par en los
     * empates, igual que Python) y las herramientas con el mismo diámetro redondeado se juntan. Cada ranura se carga
     * como la línea entre sus extremos engrosada `dia / 2`. Llena `pointsEdit`, `slotPointsEdit` y `olddiaNewdia`.
     * @param e El Excellon.
     * @param decimals `app.decimals`.
     */
    void load(const Excellon& e, int decimals);

    /**
     * @brief Agrega una figura al almacén de un diámetro (lo crea si no existe). No actualiza `pointsEdit` ni
     * `slotPointsEdit`: eso lo hace quien conoce el tipo de la figura (la interfaz).
     * @param dia Diámetro.
     * @param g La figura.
     * @return La figura agregada (su identidad es la que usa la elección).
     */
    EditorShapePtr add(double dia, const Shape& g);

    /**
     * @brief `delete_shape`: la quita de su almacén y de la elección.
     * @param s La figura.
     */
    void remove(const EditorShapePtr& s);

    /**
     * @brief `SelectEditorExc.click_release`: elige la figura más cercana si el clic cae en su caja agrandada.
     *
     * Toma la figura más cercana de cada almacén y de esas la más cercana al clic; la caja de elección de una cruz
     * es de 1,2 veces su lado alrededor del centro (en el original, corrida hacia arriba: error corregido) y la de
     * una ranura, su caja agrandada 0,7 veces su lado mayor. Un clic fuera de esa caja borra la elección.
     * @param pos El clic (mm).
     * @param toggle Elección múltiple: agrega la figura o la quita si ya estaba.
     */
    void clickSelect(const Point2D& pos, bool toggle);

    /**
     * @brief `draw_selection_area_handler`: elige con un rectángulo.
     * @param a Esquina.
     * @param b Esquina opuesta.
     * @param contains Contenidas (de izquierda a derecha) o que toca (de derecha a izquierda).
     * @param toggle Elección múltiple (agrega o quita; sin ella, reemplaza la elección).
     */
    void areaSelect(const Point2D& a, const Point2D& b, bool contains, bool toggle);

    /**
     * @brief `ResizeEditorExc.make`: cambia el diámetro de las elegidas que están en @p dias.
     *
     * Las cruces se escalan por `nuevo / viejo`; las ranuras se rehacen con la cuerda más larga (ver `on_tool_edit`
     * en el original) engrosada al nuevo diámetro. Mueve las cuentas de agujeros y ranuras y borra los diámetros que
     * quedan sin nada.
     * @param dias Los diámetros elegidos en la tabla.
     * @param newDia El nuevo diámetro.
     * @return Los diámetros que el original borra por quedar sin agujeros (`on_tool_delete`), o nada si se
     * cancela a mitad de camino (entonces lo elegido queda borrado, como en el original).
     */
    std::optional<std::vector<double>> resize(const std::set<double>& dias, double newDia);

    /**
     * @brief `on_tool_edit`: pasa las figuras de un diámetro a otro (las cruces y las ranuras cambian de tamaño) y
     * borra el viejo.
     * @param oldDia Diámetro viejo (si no existe, no hace nada).
     * @param newDia Nuevo diámetro (se crea su almacén si hace falta).
     */
    void changeDia(double oldDia, double newDia);

    /// Una herramienta del Excellon editado.
    struct OutTool {
        double dia;                                       ///< Diámetro (mm).
        std::vector<Point2D> drills;                      ///< Agujeros (centros).
        std::vector<std::pair<Point2D, Point2D>> slots;   ///< Ranuras (extremo inicial y final).
    };

    /**
     * @brief `update_fcexcellon`: las herramientas, numeradas por diámetro creciente.
     *
     * Cada cruz da su centro; cada ranura se reduce al segmento de su diagonal más larga dentro del polígono achicado
     * `dia / 2 - 1e-7`. Las ranuras que desaparecen al achicarse se descartan. Los diámetros salen ordenados de menor
     * a mayor, primero los que tienen agujeros y después los que solo tienen ranuras.
     * @return La lista de herramientas.
     */
    std::vector<OutTool> result() const;
};

}  // namespace flatcam
