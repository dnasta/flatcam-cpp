/**
 * @file ThemeManager.h
 * @brief Temas de la interfaz: familia (Moderno, Clásico, FlatCAM) x variante (Claro, Oscuro) x modo (Color, Escala de
 *        grises, Monocromático), cambiables al vuelo desde Ver -> Tema de la interfaz.
 *
 * Desvío consciente respecto del original: FlatCAM solo tiene un tema claro y uno oscuro (que cambia los íconos y
 * exige reiniciar). El port agrega 18 combinaciones y las aplica sin reiniciar con una paleta de Qt y, en la familia
 * Moderno, una hoja de estilos (Qt Style Sheets). Todas usan el estilo Fusion, que sí respeta la paleta en macOS,
 * Windows y Linux.
 *
 * - **Moderno**: hojas de estilo con esquinas redondeadas y aspecto parecido al de las aplicaciones de macOS.
 * - **Clásico**: Fusion con su paleta estándar, sin hojas de estilo.
 * - **FlatCAM**: la paleta de Windows que usa el original (sin hojas de estilo propias; las del original se conservan).
 * - **Escala de grises**: los mismos colores de la combinación sin saturación.
 * - **Monocromático**: solo blanco y negro (el texto deshabilitado queda en gris medio para poder distinguirlo).
 */
#pragma once

#include <QColor>
#include <QHash>
#include <QIcon>
#include <QObject>
#include <QPalette>
#include <QString>
#include <optional>

namespace flatcam::gui {

/// Familia de aspecto.
enum class ThemeFamily { Modern, Classic, FlatCAM };
/// Variante de luminosidad.
enum class ThemeVariant { Light, Dark };
/// Modo de color.
enum class ThemeMode { Color, Grayscale, Monochrome };

/// Una de las 18 combinaciones.
struct ThemeChoice {
    ThemeFamily family{ThemeFamily::FlatCAM};   ///< Familia.
    ThemeVariant variant{ThemeVariant::Light};  ///< Variante.
    ThemeMode mode{ThemeMode::Color};           ///< Modo de color.

    /// @return Texto estable ("modern/dark/mono") que se guarda en `settings.ini`.
    QString toString() const;
    /// @param text Texto de `toString()`. @return La combinación, o nada si no es válida.
    static std::optional<ThemeChoice> fromString(const QString& text);
    /// Igualdad campo por campo.
    bool operator==(const ThemeChoice& o) const {
        return family == o.family && variant == o.variant && mode == o.mode;
    }
    /// Desigualdad.
    bool operator!=(const ThemeChoice& o) const { return !(*this == o); }
};

/// Colores de un tema (ya convertidos a su modo).
struct ThemeColors {
    QColor window;        ///< Fondo de ventanas y paneles.
    QColor base;          ///< Fondo de campos, listas y tablas.
    QColor altBase;       ///< Filas alternas.
    QColor text;          ///< Texto.
    QColor textDim;       ///< Texto secundario.
    QColor border;        ///< Bordes.
    QColor accent;        ///< Selección y énfasis.
    QColor accentText;    ///< Texto sobre el acento.
    QColor button;        ///< Fondo de botones.
    QColor hover;         ///< Botón con el mouse encima.
    QColor pressed;       ///< Botón apretado.
    QColor disabledText;  ///< Texto deshabilitado.
    QColor paper;         ///< Fondo de la zona de dibujo (canvas).
};

/**
 * @brief Aplica y recuerda el tema. Un único objeto por aplicación.
 */
class ThemeManager : public QObject {
    Q_OBJECT
public:
    /// @return El administrador único.
    static ThemeManager& instance();

    /// @return Los colores de una combinación, ya pasados a su modo (puro: se prueba sin interfaz).
    static ThemeColors colors(const ThemeChoice& choice);
    /// @return La paleta de Qt para esos colores.
    static QPalette palette(const ThemeColors& c);
    /// @return La hoja de estilos de la combinación (vacía si no es de la familia Moderno).
    static QString styleSheet(const ThemeChoice& choice, const ThemeColors& c);

    /// @return Combinación guardada en `settings.ini` (FlatCAM, Claro, Color si no hay).
    static ThemeChoice load(const QString& settingsFile);
    /// Guarda la combinación en `settings.ini`.
    static void save(const QString& settingsFile, const ThemeChoice& choice);

    /// @return La combinación en uso.
    ThemeChoice current() const { return current_; }
    /// @return El color del fondo de la zona de dibujo.
    QColor paper() const { return colors_.paper; }
    /// @return Los colores en uso.
    const ThemeColors& activeColors() const { return colors_; }

    /// Aplica la combinación a la aplicación (estilo, paleta y hoja de estilos) y emite `changed`.
    void apply(const ThemeChoice& choice);

    /// @param original Ícono de FlatCAM (trazos negros o de color). @return El ícono adaptado al tema: en las variantes
    ///        oscuras los grises y negros pasan a claros, en Escala de grises se quita el color y en Monocromático
    ///        queda en blanco y negro. Con Claro + Color devuelve el original. En modo Color los trazos neutros
    ///        se pintan con el tono `hue` de la paleta de íconos (se toma módulo 8) y los íconos ya coloridos se conservan.
    ///        Además agrega la versión deshabilitada (más clara que la que genera Qt) para que se lea sobre fondos oscuros.
    QIcon themedIcon(const QIcon& original, int hue = 0) const;
    /// @param c Color de dibujo de un objeto del canvas. @return El mismo color adaptado al modo (gris o blanco/negro).
    QColor themedPlotColor(const QColor& c) const;
    /// Cambia los íconos de todas las ventanas abiertas (acciones, botones) al tema en uso.
    void refreshIcons();

    /// Adapta al tema los íconos de lo que se muestra por primera vez (los paneles se arman después de cambiar el tema).
    bool eventFilter(QObject* obj, QEvent* ev) override;

Q_SIGNALS:
    /// Se aplicó otro tema.
    void changed();

private:
    ThemeManager() = default;
    void themeWidgetIcons(QObject* obj);
    ThemeChoice current_;
    mutable QHash<QString, QIcon> iconCache_;
    bool filterInstalled_{false};
    ThemeColors colors_ = colors(ThemeChoice{});
};

}  // namespace flatcam::gui
