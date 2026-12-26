/**
 * @file FCTable.h
 * @brief Tabla de FlatCAM (port de `FCTable` de `appGUI/GUIElements.py`).
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/appGUI/GUIElements.py`, clase `FCTable` (`QtWidgets.QTableWidget` con `getHeight`, `getWidth`, `lost_focus`, `setupContextMenu`, `addContextMenu` y el modo `drag_drop` con `dropEvent` / `drop_on`).
 *
 * ### Qué hace
 * La tabla de herramientas de NCC, Paint, Isolation, Perforación, Geometría, Excellon y Pasta de soldar: la selección se ve
 * igual con o sin foco, un clic fuera de las filas deselecciona, avisa al perder el foco, tiene el menú del clic derecho
 * (`addContextMenu`) y, con `setDragDrop(true)`, las filas elegidas se mueven arrastrándolas (`moveSelectedRows`: copia las
 * celdas, recrea los combos y casillas y emite `dragDropped`).
 *
 * ### Unidades
 * No aplica.
 *
 * ### Verificación
 * `GuiFixed.DraggedGeometryToolsRebuildTheTableAndSignalsStayOn` y `GuiDrillRenumber.*` (la numeración tras reordenar), `GuiAudit.Round34*` (los menús del clic derecho de las tablas de herramientas).
 *
 * ### Desvíos conscientes
 * En `dropEvent` no se llama después al de `QTableWidget` (Qt movería las celdas otra vez). Cualquier widget de celda que no sea un combo o una casilla se pierde al mover una fila, como en el original (AGENTS.md 11.12 ac).
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Corregidos detrás de `reproduceOriginalBugs()`: `dragEnterEvent` bloquea las señales hasta soltar (acá solo mientras se mueven las filas); en la Geometría la tabla no se rehace después de arrastrar y las filas apuntan a otras herramientas.
 */
#pragma once

#include <QTableWidget>

#include <functional>

namespace flatcam::gui {

/**
 * @brief `QTableWidget` de las tablas de herramientas: la selección se ve igual con o sin foco, un clic fuera de las filas
 * deselecciona y avisa cuando pierde el foco.
 */
class FCTable : public QTableWidget {
    Q_OBJECT
public:
    /** @brief Crea la tabla. @param parent Widget padre. */
    explicit FCTable(QWidget* parent = nullptr);

private:
    /** @brief Arma la paleta propia (selección igual con o sin foco) sobre la de la aplicación; se rehace al cambiar de tema. */
    void applyPalette();

public:

    /** @brief Ancho preferido de 70 píxeles (`EDIT_SIZE_HINT`). @return El tamaño. */
    QSize sizeHint() const override;

    /** @brief Alto de la cabecera más todas las filas (`getHeight`). @return Píxeles. */
    int contentHeight() const;

    /** @brief Ancho de la cabecera vertical más todas las columnas (`getWidth`). @return Píxeles. */
    int contentWidth() const;

    /**
     * @brief `FCTable(drag_drop=True)`: las filas elegidas se mueven arrastrándolas dentro de la tabla.
     * @param on Activarlo.
     */
    void setDragDrop(bool on);
    /**
     * @brief `setupContextMenu` + `addContextMenu`: agrega una entrada al menú del clic derecho de la tabla.
     * @param text Texto de la entrada. @param fn Qué hace. @param iconPath Ruta del ícono (recurso), o vacía.
     */
    void addContextMenu(const QString& text, std::function<void()> fn, const QString& iconPath = QString());
    /** @brief Si está activo el arrastre de filas. @return `true` si lo está. */
    bool dragDrop() const { return dragDrop_; }
    /**
     * @brief La parte de `dropEvent` que mueve las filas elegidas antes de @p dropRow (`drop_on`): copia las celdas (los
     * combos y casillas se vuelven a crear; cualquier otro widget de celda se pierde, como en el original), quita las
     * filas, las inserta y las deja elegidas; emite @ref dragDropped.
     * @param dropRow Fila delante de la que se sueltan (`rowCount()` al final).
     */
    void moveSelectedRows(int dropRow);
    /** @brief `drop_on`: la fila delante de la que se suelta en @p pos. @param pos Punto del viewport. @return La fila. */
    int dropOn(const QPoint& pos) const;

Q_SIGNALS:
    /** @brief La tabla perdió el foco (`lost_focus`). */
    void lostFocus();
    /**
     * @brief Se soltaron filas (`drag_drop_sig`).
     * @param rowsDragged Las filas elegidas al apretar el mouse (`rows_dragged`). @param dropRow Dónde quedaron.
     */
    void dragDropped(const QList<int>& rowsDragged, int dropRow);

protected:
    /** @brief Solo acepta arrastres desde la propia tabla (y bloquea sus señales hasta soltar). @param e Evento. */
    void dragEnterEvent(QDragEnterEvent* e) override;
    /** @brief Mueve las filas (@ref moveSelectedRows). @param e Evento. */
    void dropEvent(QDropEvent* e) override;
    /** @brief Clic fuera de las filas: deselecciona. @param ev Evento. */
    void mousePressEvent(QMouseEvent* ev) override;
    /** @brief Avisa al perder el foco. @param ev Evento. */
    void focusOutEvent(QFocusEvent* ev) override;

private:
    bool dragDrop_{false};
    QList<int> rowsDragged_;
};

}  // namespace flatcam::gui
