/**
 * @file CustomToolsTab.h
 * @brief La pestaña "Herramientas personalizadas": crear y editar herramientas con todos sus parámetros y administrar la
 * biblioteca (plantillas, duplicar, borrar, importar y exportar JSON).
 *
 * Es un agregado del port (`AGENTS.md`, sección 15.5). Las medidas se escriben siempre en milímetros y los avances en mm/min.
 */
#pragma once

#include <QPointer>
#include <QWidget>
#include <map>
#include <functional>
#include <string>

#include "cam/CustomTool.h"

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

namespace flatcam::gui {

class App;

/** @brief La pestaña de la biblioteca de herramientas personalizadas. */
class CustomToolsTab : public QWidget {
    Q_OBJECT
public:
    /** @brief Crea la pestaña sobre la biblioteca de la aplicación. @param app La aplicación. */
    explicit CustomToolsTab(App* app);

    /** @brief Identificador de la herramienta elegida (vacío si no hay). @return El identificador. */
    std::string currentId() const { return currentId_; }
    /// @brief Qué hacer al cambiar de herramienta con cambios sin guardar: 0 guardar, 1 descartar, 2 quedarse (para las pruebas).
    std::function<int()> askUnsaved;
    /** @brief Elige una herramienta de la lista. @param id Identificador. @return `true` si estaba. */
    bool selectTool(const std::string& id);
    /// @brief Vuelve a leer la biblioteca salvo que el formulario tenga cambios sin guardar (así no se pierden).
    void refreshIfClean();
    /** @brief Vuelve a armar la lista desde la biblioteca (conserva la elección si puede). */
    void refresh();
    /**
     * @brief Agrega una herramienta nueva a partir de una plantilla (o una en blanco).
     * @param templateIndex Posición en `ToolLibrary::templates()`; negativa: una en blanco.
     * @return El identificador de la herramienta nueva (vacío si falló).
     */
    std::string newTool(int templateIndex);
    /** @brief Guarda lo escrito en el formulario en la herramienta elegida. @return `true` si se guardó. */
    bool saveCurrent();
    /** @brief Duplica la herramienta elegida. @return El identificador nuevo. */
    std::string duplicateCurrent();
    /** @brief Borra la herramienta elegida (sin preguntar: la pregunta la hace el botón). @return `true` si estaba. */
    bool deleteCurrent();
    /**
     * @brief Agrega la herramienta elegida a la base de herramientas (para usarla desde los paneles de Corte, Paint, NCC...).
     * @param target Índice del objetivo de la base (0 a 6); negativo: se pregunta.
     * @return `true` si se agregó.
     */
    bool addToDatabase(int target = -1);
    /** @brief Importa un archivo JSON y avisa el resultado. @param path Ruta. @return `true` si se pudo leer. */
    bool importFile(const QString& path);
    /** @brief Exporta a un archivo JSON. @param path Ruta. @param onlyCurrent Solo la elegida (si no, todas). @return `true` si se escribió. */
    bool exportFile(const QString& path, bool onlyCurrent);
    /** @brief La herramienta que muestra el formulario ahora (con lo escrito, sin guardar). @return La herramienta. */
    CustomTool formTool() const;
    /** @brief El último mensaje de estado (para los tests). @return El texto. */
    QString statusText() const;
    /** @brief Pone la lista de widgets del formulario al día con la herramienta elegida (habilita lo que corresponde a la forma). */
    void updateEnabled();

    /** @brief Lista y botones (para los tests). @return La lista. */
    QListWidget* list() const { return list_; }
    /** @brief Campo por nombre de parámetro (`diameter`, `tip_angle`, `name`...) (para los tests). @param key Nombre. @return El widget o nulo. */
    QWidget* field(const QString& key) const;
    /** @brief Combo de proceso. @return El combo. */
    QComboBox* processCombo() const { return process_; }
    /** @brief Combo de forma. @return El combo. */
    QComboBox* shapeCombo() const { return shape_; }
    /// @brief Si hay cambios sin guardar, pregunta qué hacer con ellos.
    /// @return Falso si el usuario cancela o no se pudo guardar (hay que quedarse donde se estaba).
    bool confirmLeave();

private:
    void build();
    void loadForm(const CustomTool* t);
    void setStatus(const QString& text, bool error = false);
    void onSelection();
    /// @brief Si el formulario cambió desde que se cargó la herramienta.
    /// @return Verdadero si hay cambios sin guardar.
    bool dirty() const;
    QString translated(const std::string& problem) const;

    App* app_;
    std::string currentId_;
    std::string loadedDump_;  ///< La herramienta tal como la dejó el formulario al cargarla (para saber si cambió).
    QListWidget* list_{nullptr};
    QComboBox* process_{nullptr};
    QComboBox* shape_{nullptr};
    QComboBox* templates_{nullptr};
    QLineEdit* name_{nullptr};
    QLineEdit* technology_{nullptr};
    QPlainTextEdit* onCode_{nullptr};
    QPlainTextEdit* offCode_{nullptr};
    QPlainTextEdit* notes_{nullptr};
    QSpinBox* passes_{nullptr};
    std::map<QString, QDoubleSpinBox*> num_;
    QLabel* status_{nullptr};
    QPushButton* save_{nullptr};
    QPushButton* revert_{nullptr};
    QPushButton* dup_{nullptr};
    QPushButton* del_{nullptr};
    QPushButton* export_{nullptr};
    QPushButton* toDb_{nullptr};
    bool loading_{false};
};

}  // namespace flatcam::gui
