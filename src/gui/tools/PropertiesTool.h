/**
 * @file PropertiesTool.h
 * @brief Herramienta "Propiedades" (port de `appTools/ToolProperties.py`): un árbol con los datos de los objetos
 * elegidos (tipo, nombre, dimensiones, unidades, opciones, aperturas o herramientas).
 *
* ### Origen y desvíos
 * `ToolProperties` (`reference/FlatCAM_2024_4/FlatCAM/appTools/ToolProperties.py`, tecla P y "Propiedades" del menú del Proyecto). Las unidades de largo y de
 * área son las de la aplicación y las del objeto (ronda 18 de la auditoría). Un CNC Job muestra su distancia recorrida y
 * su tiempo estimado (11.12 q de AGENTS.md). El botón "Propiedades" de cada panel de objeto usa `addItems` con su propio árbol.
 */
#pragma once

#include "gui/generated/PropertiesToolUIBase.h"
#include "gui/tools/ToolInfo.h"

class QTreeWidgetItem;

namespace flatcam {
class JsonValue;
}

namespace flatcam::gui {

class App;
class FlatCAMObj;

/**
 * @brief Muestra en la pestaña Herramienta las propiedades de cada objeto elegido (`Properties`).
 *
 * Los valores salen del mismo diccionario con que el port guarda el objeto en un proyecto (`to_dict`), escritos como
 * los escribe Python (`str()`), así que las opciones aparecen en el orden de ese diccionario. Las dimensiones
 * (largo, ancho, área de la caja, de la envolvente convexa y del cobre) se calculan como `job_thread` del original,
 * pero en el mismo hilo.
 */
class PropertiesTool : public PropertiesToolUIBase {
    Q_OBJECT
public:
    /** @brief Crea el panel. @param app Aplicación. @param parent Widget padre. */
    explicit PropertiesTool(App* app, QWidget* parent = nullptr);
    /** @brief Nombre y título de la pestaña. @return Los datos. */
    static ToolInfo info();
    /**
     * @brief `run`: abre el panel y lo llena con los objetos elegidos.
     * @param toggle Como el original: con `true` (tecla P) un segundo pedido esconde el panel; el menú usa `false`.
     */
    void run(bool toggle);
    /**
     * @brief Escribe un valor como `str()` de Python (`True`, `None`, `[1, 'a']`, `{'k': 0.1}`).
     * @param v Valor.
     * @param nested Si está dentro de una lista o un diccionario (los textos van entre comillas, como `repr`).
     * @return El texto.
     */
    static QString pyStr(const JsonValue& v, bool nested = false);

    /**
     * @brief add_properties_items: los datos del objeto en un árbol (el de la herramienta o el del botón
     *        "Propiedades" del panel de cada objeto, on_properties).
     * @param obj El objeto. @param tree El árbol, o nullptr para el de la herramienta.
     */
    void addItems(FlatCAMObj* obj, FCTree* tree = nullptr);

private:
    void properties();
    App* app_;
};

}  // namespace flatcam::gui
