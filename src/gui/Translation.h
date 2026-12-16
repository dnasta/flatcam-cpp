/**
 * @file Translation.h
 * @brief Traducción de la interfaz a los idiomas del original (los `.bin` de `translate/`): alemán, inglés, español, francés,
 * italiano, portugués de Brasil, rumano, ruso y turco.
 *
 * Las tablas están en `:/i18n/<idioma>.json` (las arma `tools/gui_dump/build_translations.py`): `msg` son los
 * mensajes de la lógica (`tr_`, el `_()` del original, con su diccionario `.bin` y los textos propios del port) y `ui`
 * los textos de la interfaz generada (`trUi_`), tal como los muestra el original en ese idioma.
 *
 * ### Origen en el original
 * `reference/FlatCAM_2024_4/FlatCAM/app_Main.py` (`App.__init__`: `locale_alternate`, `gettext` con los `.mo`/`.bin` de
 * `locale_translation/` y `translate/`) y la función `_()` instalada con `builtins`. Los textos de la interfaz se
 * emparejan posición por posición entre el volcado del original en inglés y el de cada idioma (ver la sección 6 de
 * AGENTS.md, "Idiomas").
 *
 * ### Qué hace
 * - `tr_` traduce un mensaje de la lógica; si no está en la tabla, devuelve el mismo texto en inglés.
 * - `trUi_` traduce un texto de la interfaz generada (todo texto visible de `src/gui/generated/` va envuelto en `trUi_`).
 * - Las demás funciones listan los idiomas, dan su nombre en su propio idioma (el combo de Preferencias -> General ->
 *   Idiomas) y eligen el inicial: el de `settings.ini`, la variable `FLATCAM_LANGUAGE` o el del sistema.
 *
 * ### Unidades
 * No aplica.
 *
 * ### Verificación
 * `GuiTranslation.UsesFlatCamSpanishTable` (`tests/gui/test_gui.cpp`) y `GuiLanguage.*`; los textos salen exactamente
 * como en el original en cada idioma. Los tests de la GUI corren en español (`setLanguage("es")`).
 *
 * ### Desvíos conscientes (AGENTS.md 11.12 af)
 * `settings.ini` guarda el código ("es") y no el nombre; los ~25 mensajes propios del port que llegan a la interfaz se
 * escriben en inglés con `tr_()` y se tradujeron a mano (`tools/gui_dump/port_strings.json`); en italiano, portugués y
 * turco hay 1 o 2 textos con dos traducciones y se usa la más frecuente. La traducción de "Open" es "Abrir" (corregida a
 * pedido del usuario con `tools/gui_dump/es_corrections.json`).
 *
 * ### Errores del original (sección 14 de AGENTS.md)
 * Ninguno. (El original traduce "None" en los combos de puentes, que luego compara en inglés: el generador del port no
 * traduce ese texto, AGENTS.md 14, ronda 23.)
 */
#pragma once

#include <QString>
#include <QStringList>

namespace flatcam::gui {

/**
 * @brief Traduce un mensaje del original en inglés al idioma de la interfaz.
 *
 * Equivale al `_()` de FlatCAM: busca el texto exacto en la tabla `msg` del idioma y, si no está, devuelve el texto
 * original.
 * @param english Texto en inglés, tal como aparece en el código de FlatCAM.
 * @return El texto traducido.
 */
QString tr_(const char* english);

/**
 * @brief Igual que la versión con `const char*`, para textos que ya son `QString`.
 * @param english Texto en inglés, tal como aparece en el código de FlatCAM.
 * @return El texto traducido.
 */
QString tr_(const QString& english);

/**
 * @brief Un texto de la interfaz generada (`src/gui/generated/`): el que muestra el original en el idioma elegido.
 * @param english El texto del original en inglés (completo, con atajos y signos).
 * @return El texto en el idioma de la interfaz, o el mismo si no cambia.
 */
QString trUi_(const QString& english);

/** @brief Los códigos de los idiomas disponibles (`de`, `en`, `es`...), en el orden de sus nombres. @return Los códigos. */
QStringList availableLanguages();

/**
 * @brief El nombre de un idioma en ese idioma ("Español", "Deutsch"...), como en el combo de Preferencias.
 * @param code Código. @return El nombre, o vacío si no está.
 */
QString languageName(const QString& code);

/**
 * @brief El código de un idioma a partir de su nombre ("Español" -> "es").
 * @param name Nombre. @return El código, o vacío si no está.
 */
QString languageCode(const QString& name);

/**
 * @brief El idioma del sistema, si está disponible (`es_AR` -> `es`, `pt_BR` -> `pt_BR`); si no, inglés.
 * @return Su código.
 */
QString systemLanguage();

/** @brief El idioma de la interfaz (de fábrica, el del sistema). @return Su código. */
QString language();

/**
 * @brief Cambia el idioma de la interfaz. Los textos ya creados no cambian: se usa al arrancar (el original reinicia
 * la aplicación al cambiarlo).
 * @param code Código del idioma.
 * @return Falso si no está disponible (queda el anterior).
 */
bool setLanguage(const QString& code);

/**
 * @brief El idioma con que arranca la aplicación: `FLATCAM_LANGUAGE`, si no el guardado en `settings.ini`
 * (`language`), y si no el del sistema.
 * @param settingsFile Ruta del `settings.ini`.
 * @return Su código.
 */
QString startupLanguage(const QString& settingsFile);

}  // namespace flatcam::gui
