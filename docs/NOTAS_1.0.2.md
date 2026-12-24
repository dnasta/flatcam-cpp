<p align="center"><a href="#es">🇪🇸 Español</a> · <a href="#en">🇬🇧 English</a> · <a href="#de">🇩🇪 Deutsch</a> · <a href="#fr">🇫🇷 Français</a> · <a href="#it">🇮🇹 Italiano</a> · <a href="#pt">🇧🇷 Português</a> · <a href="#ro">🇷🇴 Română</a> · <a href="#ru">🇷🇺 Русский</a> · <a href="#tr">🇹🇷 Türkçe</a></p>

---

<a name="es"></a>
## 🇪🇸 Español

### Novedades

**FlatCAM-cpp 1.0.2** reúne todo lo hecho desde la 1.0.1:

- **Simulador:** ahora muestra el **material que se corta** en la vista 3D, con aceleración realista, la cámara y las opciones guardadas en Preferencias, y también interpreta el código de **hpgl** y **Roland**.
- **Herramientas personalizadas** (Opciones): plasma, chorro de agua, plotter, marcador, láser, pasta y más, con todos sus parámetros, su biblioteca exportable y el postprocesador `Generic_Custom`. *El G-code de plasma, agua y plotter no se probó en una máquina real: contanos cómo te va en Issues.*
- **Mapa de alturas** aplicado al G-code exportado, y el **sondeo con GRBL** lo alimenta solo. *Sin probar en una máquina real.*
- **Manual en línea** en 9 idiomas (Ayuda -> Ayuda en línea): https://dnasta.github.io/flatcam-cpp/
- **Linux ARM:** `.deb` y `.rpm` para **aarch64** (probados en Ubuntu 24.04 y Fedora 45 con escritorio).
- **Arreglos:** el `.deb` ahora declara el complemento SQLite que necesita el manual; la consola Tcl del paquete de Windows arranca con su biblioteca embebida; *Nuevo proyecto* avisa si hay ediciones sin guardar en Herramientas personalizadas; abrir un Gerber de KiCad ya no llena la terminal de avisos `Line ignored` de los atributos X2 (se ven con `FlatCAM --log-x2-attributes`).

**Instalar:** Descargá el archivo de tu sistema en *Assets* (abajo): `.dmg` (macOS), `-setup.exe` o `.zip` (Windows), `.AppImage`, `.deb` o `.rpm` (Linux; hay versión x86_64 y ARM).

Más información: [README en español](https://github.com/dnasta/flatcam-cpp/blob/main/README.md) · [Informar un problema](https://github.com/dnasta/flatcam-cpp/issues/new/choose) · [⬇ Descargas](https://github.com/dnasta/flatcam-cpp/releases/tag/v1.0.2#:~:text=Assets)

---

<a name="en"></a>
## 🇬🇧 English

### What's new

**FlatCAM-cpp 1.0.2** brings everything done since 1.0.1:

- **Simulator:** it now shows the **material being cut** in the 3D view, with realistic acceleration, the camera and options saved in Preferences, and it also reads **hpgl** and **Roland** code.
- **Custom tools** (Options): plasma, water jet, plotter, marker, laser, paste and more, with all their parameters, an exportable library and the `Generic_Custom` postprocessor. *Plasma, water jet and plotter G-code has not been tested on a real machine: tell us how it goes in Issues.*
- **Height map** applied to the exported G-code, and **GRBL probing** feeds it automatically. *Not tested on a real machine.*
- **Online manual** in 9 languages (Help -> Online help): https://dnasta.github.io/flatcam-cpp/
- **Linux ARM:** `.deb` and `.rpm` for **aarch64** (tested on Ubuntu 24.04 and Fedora 45 with a desktop).
- **Fixes:** the `.deb` now declares the SQLite plugin the manual needs; the Tcl console of the Windows package starts with its embedded library; *New project* warns about unsaved edits in Custom tools; opening a KiCad Gerber no longer floods the terminal with `Line ignored` warnings for X2 attributes (see them with `FlatCAM --log-x2-attributes`).

**Install:** Download the file for your system from *Assets* (below): `.dmg` (macOS), `-setup.exe` or `.zip` (Windows), `.AppImage`, `.deb` or `.rpm` (Linux; x86_64 and ARM versions).

More: [README in English](https://github.com/dnasta/flatcam-cpp/blob/main/README.en.md) · [Report a problem](https://github.com/dnasta/flatcam-cpp/issues/new/choose) · [⬇ Downloads](https://github.com/dnasta/flatcam-cpp/releases/tag/v1.0.2#:~:text=Assets)

---

<a name="de"></a>
## 🇩🇪 Deutsch

### Neuigkeiten

**FlatCAM-cpp 1.0.2** enthält alles, was seit 1.0.1 entstanden ist:

- **Simulator:** zeigt jetzt das **abgetragene Material** in der 3D-Ansicht, mit realistischer Beschleunigung, in den Einstellungen gespeicherter Kamera und Optionen, und liest auch **hpgl**- und **Roland**-Code.
- **Eigene Werkzeuge** (Optionen): Plasma, Wasserstrahl, Plotter, Marker, Laser, Paste und mehr, mit allen Parametern, exportierbarer Bibliothek und dem Postprozessor `Generic_Custom`. *Der G-Code für Plasma, Wasserstrahl und Plotter wurde nicht an einer echten Maschine getestet: Berichten Sie in den Issues, wie es läuft.*
- **Höhenkarte** wird auf den exportierten G-Code angewendet, und das **GRBL-Antasten** füllt sie automatisch. *An einer echten Maschine nicht getestet.*
- **Online-Handbuch** in 9 Sprachen (Hilfe -> Online-Hilfe): https://dnasta.github.io/flatcam-cpp/
- **Linux ARM:** `.deb` und `.rpm` für **aarch64** (getestet unter Ubuntu 24.04 und Fedora 45 mit Desktop).
- **Korrekturen:** Das `.deb` deklariert jetzt das SQLite-Plugin, das das Handbuch braucht; die Tcl-Konsole des Windows-Pakets startet mit ihrer eingebetteten Bibliothek; *Neues Projekt* warnt vor ungespeicherten Änderungen bei den eigenen Werkzeugen; ein KiCad-Gerber füllt das Terminal nicht mehr mit `Line ignored`-Meldungen zu X2-Attributen (sichtbar mit `FlatCAM --log-x2-attributes`).

**Installation:** Laden Sie unter *Assets* (unten) die Datei für Ihr System herunter: `.dmg` (macOS), `-setup.exe` oder `.zip` (Windows), `.AppImage`, `.deb` oder `.rpm` (Linux; x86_64 und ARM).

Mehr: [README (Deutsch)](https://github.com/dnasta/flatcam-cpp/blob/main/README.de.md) · [Problem melden](https://github.com/dnasta/flatcam-cpp/issues/new/choose) · [⬇ Downloads](https://github.com/dnasta/flatcam-cpp/releases/tag/v1.0.2#:~:text=Assets)

---

<a name="fr"></a>
## 🇫🇷 Français

### Nouveautés

**FlatCAM-cpp 1.0.2** réunit tout ce qui a été fait depuis la 1.0.1 :

- **Simulateur :** il affiche maintenant la **matière enlevée** dans la vue 3D, avec une accélération réaliste, la caméra et les options enregistrées dans les Préférences, et il lit aussi le code **hpgl** et **Roland**.
- **Outils personnalisés** (Options) : plasma, jet d’eau, traceur, marqueur, laser, pâte et plus, avec tous leurs paramètres, une bibliothèque exportable et le post-processeur `Generic_Custom`. *Le G-code plasma, jet d’eau et traceur n’a pas été testé sur une vraie machine : dites-nous ce que cela donne dans les Issues.*
- **Carte de hauteurs** appliquée au G-code exporté, et le **palpage GRBL** l’alimente automatiquement. *Non testé sur une vraie machine.*
- **Manuel en ligne** en 9 langues (Aide -> Aide en ligne) : https://dnasta.github.io/flatcam-cpp/
- **Linux ARM :** `.deb` et `.rpm` pour **aarch64** (testés sous Ubuntu 24.04 et Fedora 45 avec bureau).
- **Corrections :** le `.deb` déclare maintenant le module SQLite dont le manuel a besoin ; la console Tcl du paquet Windows démarre avec sa bibliothèque intégrée ; *Nouveau projet* prévient s’il y a des modifications non enregistrées dans les outils personnalisés ; ouvrir un Gerber KiCad ne remplit plus le terminal d’avertissements `Line ignored` pour les attributs X2 (visibles avec `FlatCAM --log-x2-attributes`).

**Installation:** Téléchargez le fichier de votre système dans *Assets* (ci-dessous) : `.dmg` (macOS), `-setup.exe` ou `.zip` (Windows), `.AppImage`, `.deb` ou `.rpm` (Linux ; versions x86_64 et ARM).

Plus d’informations: [README (français)](https://github.com/dnasta/flatcam-cpp/blob/main/README.fr.md) · [Signaler un problème](https://github.com/dnasta/flatcam-cpp/issues/new/choose) · [⬇ Téléchargements](https://github.com/dnasta/flatcam-cpp/releases/tag/v1.0.2#:~:text=Assets)

---

<a name="it"></a>
## 🇮🇹 Italiano

### Novità

**FlatCAM-cpp 1.0.2** riunisce tutto ciò che è stato fatto dalla 1.0.1:

- **Simulatore:** ora mostra il **materiale asportato** nella vista 3D, con accelerazione realistica, la camera e le opzioni salvate nelle Preferenze, e legge anche il codice **hpgl** e **Roland**.
- **Utensili personalizzati** (Opzioni): plasma, getto d’acqua, plotter, pennarello, laser, pasta e altro, con tutti i parametri, una libreria esportabile e il postprocessore `Generic_Custom`. *Il G-code per plasma, getto d’acqua e plotter non è stato provato su una macchina reale: raccontateci come va nelle Issues.*
- **Mappa delle altezze** applicata al G-code esportato, e la **sondatura GRBL** la alimenta da sola. *Non provata su una macchina reale.*
- **Manuale online** in 9 lingue (Aiuto -> Aiuto online): https://dnasta.github.io/flatcam-cpp/
- **Linux ARM:** `.deb` e `.rpm` per **aarch64** (provati su Ubuntu 24.04 e Fedora 45 con desktop).
- **Correzioni:** il `.deb` ora dichiara il plugin SQLite necessario al manuale; la console Tcl del pacchetto Windows parte con la sua libreria incorporata; *Nuovo progetto* avvisa se ci sono modifiche non salvate negli utensili personalizzati; aprire un Gerber di KiCad non riempie più il terminale di avvisi `Line ignored` per gli attributi X2 (si vedono con `FlatCAM --log-x2-attributes`).

**Installazione:** Scarica da *Assets* (qui sotto) il file per il tuo sistema: `.dmg` (macOS), `-setup.exe` o `.zip` (Windows), `.AppImage`, `.deb` o `.rpm` (Linux; versioni x86_64 e ARM).

Maggiori informazioni: [README (italiano)](https://github.com/dnasta/flatcam-cpp/blob/main/README.it.md) · [Segnala un problema](https://github.com/dnasta/flatcam-cpp/issues/new/choose) · [⬇ Download](https://github.com/dnasta/flatcam-cpp/releases/tag/v1.0.2#:~:text=Assets)

---

<a name="pt"></a>
## 🇧🇷 Português

### Novidades

**FlatCAM-cpp 1.0.2** reúne tudo o que foi feito desde a 1.0.1:

- **Simulador:** agora mostra o **material cortado** na vista 3D, com aceleração realista, a câmera e as opções salvas nas Preferências, e também lê código **hpgl** e **Roland**.
- **Ferramentas personalizadas** (Opções): plasma, jato d’água, plotter, marcador, laser, pasta e mais, com todos os parâmetros, uma biblioteca exportável e o pós-processador `Generic_Custom`. *O G-code de plasma, jato d’água e plotter não foi testado em uma máquina real: conte como foi nas Issues.*
- **Mapa de alturas** aplicado ao G-code exportado, e a **sondagem com GRBL** o alimenta sozinha. *Não testado em uma máquina real.*
- **Manual online** em 9 idiomas (Ajuda -> Ajuda online): https://dnasta.github.io/flatcam-cpp/
- **Linux ARM:** `.deb` e `.rpm` para **aarch64** (testados no Ubuntu 24.04 e no Fedora 45 com desktop).
- **Correções:** o `.deb` agora declara o plugin SQLite de que o manual precisa; o console Tcl do pacote do Windows inicia com a biblioteca embutida; *Novo projeto* avisa se há edições não salvas nas ferramentas personalizadas; abrir um Gerber do KiCad não enche mais o terminal de avisos `Line ignored` dos atributos X2 (aparecem com `FlatCAM --log-x2-attributes`).

**Instalação:** Baixe em *Assets* (abaixo) o arquivo do seu sistema: `.dmg` (macOS), `-setup.exe` ou `.zip` (Windows), `.AppImage`, `.deb` ou `.rpm` (Linux; versões x86_64 e ARM).

Mais informações: [README em português](https://github.com/dnasta/flatcam-cpp/blob/main/README.pt-BR.md) · [Informar um problema](https://github.com/dnasta/flatcam-cpp/issues/new/choose) · [⬇ Downloads](https://github.com/dnasta/flatcam-cpp/releases/tag/v1.0.2#:~:text=Assets)

---

<a name="ro"></a>
## 🇷🇴 Română

### Noutăți

**FlatCAM-cpp 1.0.2** cuprinde tot ce s-a făcut de la 1.0.1:

- **Simulator:** acum arată **materialul tăiat** în vederea 3D, cu accelerare realistă, camera și opțiunile salvate în Preferințe, și citește și cod **hpgl** și **Roland**.
- **Unelte personalizate** (Opțiuni): plasmă, jet de apă, plotter, marker, laser, pastă și altele, cu toți parametrii, o bibliotecă exportabilă și postprocesorul `Generic_Custom`. *G-code-ul pentru plasmă, jet de apă și plotter nu a fost testat pe o mașină reală: spuneți-ne cum merge în Issues.*
- **Harta înălțimilor** aplicată pe G-code-ul exportat, iar **palparea cu GRBL** o alimentează automat. *Netestat pe o mașină reală.*
- **Manual online** în 9 limbi (Ajutor -> Ajutor online): https://dnasta.github.io/flatcam-cpp/
- **Linux ARM:** `.deb` și `.rpm` pentru **aarch64** (testate pe Ubuntu 24.04 și Fedora 45 cu desktop).
- **Corecții:** `.deb` declară acum pluginul SQLite de care are nevoie manualul; consola Tcl din pachetul Windows pornește cu biblioteca încorporată; *Proiect nou* avertizează dacă există modificări nesalvate la uneltele personalizate; deschiderea unui Gerber KiCad nu mai umple terminalul cu avertismente `Line ignored` pentru atributele X2 (se văd cu `FlatCAM --log-x2-attributes`).

**Instalare:** Descărcați din *Assets* (mai jos) fișierul pentru sistemul dvs.: `.dmg` (macOS), `-setup.exe` sau `.zip` (Windows), `.AppImage`, `.deb` sau `.rpm` (Linux; versiuni x86_64 și ARM).

Mai multe informații: [README (română)](https://github.com/dnasta/flatcam-cpp/blob/main/README.ro.md) · [Raportează o problemă](https://github.com/dnasta/flatcam-cpp/issues/new/choose) · [⬇ Descărcări](https://github.com/dnasta/flatcam-cpp/releases/tag/v1.0.2#:~:text=Assets)

---

<a name="ru"></a>
## 🇷🇺 Русский

### Что нового

**FlatCAM-cpp 1.0.2** объединяет всё, что сделано после 1.0.1:

- **Симулятор:** теперь показывает **снимаемый материал** в 3D-виде, с реалистичным ускорением, камерой и параметрами, сохраняемыми в Настройках, а также читает код **hpgl** и **Roland**.
- **Пользовательские инструменты** (Параметры): плазма, гидроабразив, плоттер, маркер, лазер, паста и другое, со всеми параметрами, экспортируемой библиотекой и постпроцессором `Generic_Custom`. *G-code для плазмы, воды и плоттера не проверялся на реальном станке: расскажите в Issues, как всё прошло.*
- **Карта высот** применяется к экспортируемому G-code, а **зондирование через GRBL** заполняет её автоматически. *Не проверено на реальном станке.*
- **Онлайн-руководство** на 9 языках (Справка -> Онлайн-справка): https://dnasta.github.io/flatcam-cpp/
- **Linux ARM:** `.deb` и `.rpm` для **aarch64** (проверены в Ubuntu 24.04 и Fedora 45 с рабочим столом).
- **Исправления:** `.deb` теперь объявляет плагин SQLite, нужный руководству; консоль Tcl в пакете для Windows запускается со встроенной библиотекой; *Новый проект* предупреждает о несохранённых правках в пользовательских инструментах; открытие Gerber из KiCad больше не засыпает терминал предупреждениями `Line ignored` об атрибутах X2 (их видно с `FlatCAM --log-x2-attributes`).

**Установка:** Скачайте файл для вашей системы в разделе *Assets* (ниже): `.dmg` (macOS), `-setup.exe` или `.zip` (Windows), `.AppImage`, `.deb` или `.rpm` (Linux; версии x86_64 и ARM).

Подробнее: [README (русский)](https://github.com/dnasta/flatcam-cpp/blob/main/README.ru.md) · [Сообщить о проблеме](https://github.com/dnasta/flatcam-cpp/issues/new/choose) · [⬇ Загрузки](https://github.com/dnasta/flatcam-cpp/releases/tag/v1.0.2#:~:text=Assets)

---

<a name="tr"></a>
## 🇹🇷 Türkçe

### Yenilikler

**FlatCAM-cpp 1.0.2**, 1.0.1’den bu yana yapılan her şeyi bir araya getirir:

- **Simülatör:** artık 3B görünümde **kesilen malzemeyi** gösteriyor; gerçekçi ivmelenme, Tercihler’de saklanan kamera ve seçenekler sunuyor, ayrıca **hpgl** ve **Roland** kodunu da okuyor.
- **Özel araçlar** (Seçenekler): plazma, su jeti, çizici, işaretleyici, lazer, macun ve daha fazlası; tüm parametreleri, dışa aktarılabilir kitaplığı ve `Generic_Custom` art işlemcisiyle. *Plazma, su jeti ve çizici G-code’u gerçek bir makinede denenmedi: nasıl gittiğini Issues’ta bize yazın.*
- **Yükseklik haritası** dışa aktarılan G-code’a uygulanır ve **GRBL ile problama** onu otomatik doldurur. *Gerçek makinede denenmedi.*
- 9 dilde **çevrimiçi kılavuz** (Yardım -> Çevrimiçi yardım): https://dnasta.github.io/flatcam-cpp/
- **Linux ARM:** **aarch64** için `.deb` ve `.rpm` (masaüstlü Ubuntu 24.04 ve Fedora 45’te denendi).
- **Düzeltmeler:** `.deb` artık kılavuzun ihtiyaç duyduğu SQLite eklentisini bildiriyor; Windows paketindeki Tcl konsolu gömülü kitaplığıyla başlıyor; *Yeni proje*, özel araçlarda kaydedilmemiş düzenleme varsa uyarıyor; bir KiCad Gerber’ı açmak artık terminali X2 öznitelikleri için `Line ignored` uyarılarıyla doldurmuyor (`FlatCAM --log-x2-attributes` ile görülür).

**Kurulum:** Sisteminize uygun dosyayı *Assets* bölümünden (aşağıda) indirin: `.dmg` (macOS), `-setup.exe` veya `.zip` (Windows), `.AppImage`, `.deb` veya `.rpm` (Linux; x86_64 ve ARM sürümleri).

Daha fazla bilgi: [README (Türkçe)](https://github.com/dnasta/flatcam-cpp/blob/main/README.tr.md) · [Sorun bildir](https://github.com/dnasta/flatcam-cpp/issues/new/choose) · [⬇ İndirmeler](https://github.com/dnasta/flatcam-cpp/releases/tag/v1.0.2#:~:text=Assets)

---
