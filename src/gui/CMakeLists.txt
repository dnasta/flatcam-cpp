# Interfaz gráfica de FlatCAM-cpp (Qt6). La ventana principal sale de tools/gui_dump/gen_cpp.py (generated/).
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

add_library(flatcam_gui STATIC
    Translation.cpp
    PlotCanvas.cpp
    MainGUI.cpp
    App.cpp
    AppProjectMenu.cpp
    AppRecent.cpp
    AppCanvasSelection.cpp
    AppGeneralOptions.cpp
    AppEditMenu.cpp
    AppJoin.cpp
    AppConvert.cpp
    AppHelp.cpp
    AppHelpContext.cpp
    help/ManualTemplate.cpp
    AppExport.cpp
    AppImport.cpp
    AppScripts.cpp
    BookmarkManager.cpp
    shell/FCShell.cpp
    shell/TclCommand.cpp
    shell/TclCommands.cpp
    shell/TclCommandsApp.cpp
    shell/TclCommandsObjects.cpp
    shell/TclCommandsCam.cpp
    AppTextEditor.cpp
    ThemeManager.cpp
    AppTheme.cpp
    GcodeAssist.cpp
    objects/ScriptObject.cpp
    generated/ScriptObjectUIBase.cpp
    generated/DocumentObjectUIBase.cpp
    widgets/FCTextEdits.cpp
    CanvasPicker.cpp
    ExclusionAreasManager.cpp
    ToolsDatabase.cpp
    ToolsDBTab.cpp
    ProjectIO.cpp
    objects/FlatCAMObj.cpp
    objects/ObjectCollection.cpp
    objects/ObjectUIs.cpp
    tools/ToolPanels.cpp
    tools/DrillingTool.cpp
    tools/CutOutTool.cpp
    tools/ClearingTools.cpp
    tools/PaintTool.cpp
    tools/NccTool.cpp
    tools/DblSidedTool.cpp
    tools/PanelizeTool.cpp
    tools/InvertTool.cpp
    tools/CalculatorsTool.cpp
    tools/CornersTool.cpp
    tools/ExtractDrillsTool.cpp
    tools/PunchTool.cpp
    tools/SubTool.cpp
    tools/OptimalTool.cpp
    generated/OptimalToolUIBase.cpp
    tools/EtchTool.cpp
    generated/EtchToolUIBase.cpp
    tools/AlignTool.cpp
    generated/AlignToolUIBase.cpp
    tools/FiducialsTool.cpp
    generated/FiducialsToolUIBase.cpp
    tools/ThievingTool.cpp
    generated/ThievingToolUIBase.cpp
    AppEditors.cpp
    objects/DocumentObject.cpp
    tools/RulesTool.cpp
    tools/SolderPasteTool.cpp
    tools/PcbWizardTool.cpp
    tools/CalibrationTool.cpp
    tools/FilmTool.cpp
    tools/ImageTool.cpp
    generated/ImageToolUIBase.cpp
    objects/CNCAutolevel.cpp
    generated/RulesToolUIBase.cpp
    generated/SolderPasteToolUIBase.cpp
    generated/PcbWizardToolUIBase.cpp
    generated/CalibrationToolUIBase.cpp
    generated/FilmToolUIBase.cpp
    editors/GeoEditor.cpp
    editors/ExcEditor.cpp
    editors/GrbEditor.cpp
    editors/GCodeEditor.cpp
    sim/SimPlayer.cpp
    sim/SimFlatView.cpp
    sim/SimToolMesh.cpp
    sim/SimView3D.cpp
    sim/SimulatorTab.cpp
    CustomToolsTab.cpp
    AppCustomTools.cpp
    AppSimulator.cpp
    generated/GeoEditorUIBase.cpp
    generated/GeoPaintToolUIBase.cpp
    generated/GeoTextToolUIBase.cpp
    generated/GeoTransformToolUIBase.cpp
    generated/ExcEditorUIBase.cpp
    generated/GrbEditorUIBase.cpp
    generated/GCodeEditorUIBase.cpp
    generated/GrbTransformToolUIBase.cpp
    tools/QRCodeTool.cpp
    generated/QRCodeToolUIBase.cpp
    generated/SubToolUIBase.cpp
    generated/PunchToolUIBase.cpp
    generated/ExtractDrillsToolUIBase.cpp
    generated/CornersToolUIBase.cpp
    generated/CalculatorsToolUIBase.cpp
    generated/InvertToolUIBase.cpp
    generated/PanelizeToolUIBase.cpp
    tools/TransformTool.cpp
    tools/DistanceTool.cpp
    tools/MoveTool.cpp
    tools/PropertiesTool.cpp
    tools/IsolationTool.cpp
    generated/IsolationToolUIBase.cpp
    generated/DblSidedToolUIBase.cpp
    generated/TransformToolUIBase.cpp
    generated/DistanceToolUIBase.cpp
    generated/DistanceMinToolUIBase.cpp
    generated/PropertiesToolUIBase.cpp
    objects/GeometryObject.cpp
    objects/CNCJobObject.cpp
    generated/MainGUIBase.cpp
    generated/ToolsDB2UIBase.cpp
    generated/GerberObjectUIBase.cpp
    generated/ExcellonObjectUIBase.cpp
    generated/GeometryObjectUIBase.cpp
    generated/CNCObjectUIBase.cpp
    generated/NccToolUIBase.cpp
    generated/PaintToolUIBase.cpp
    generated/DrillingToolUIBase.cpp
    generated/CutOutToolUIBase.cpp
    generated/AboutDialogUIBase.cpp
    generated/PreferencesTabUIBase.cpp
    Preferences.cpp
    PreferencesGroups.cpp
    AppUnits.cpp
    widgets/FCButton.h
    widgets/FCSpinners.cpp
    widgets/FCComboBox.cpp
    widgets/RadioSet.cpp
    widgets/FCPrefWidgets.cpp
    widgets/DialogBoxRadio.cpp
    widgets/FCTable.cpp
    widgets/NumericalEval.cpp
    widgets/FCLabel.cpp
    widgets/FCEntry.cpp
    widgets/FCCheckBox.h
    widgets/FCDock.h
    widgets/FCTree.cpp
    widgets/KeySensitiveListView.cpp
    widgets/VerticalScrollArea.cpp
    widgets/FCDetachableTab.cpp
    widgets/FlatCAMInfoBar.cpp
    widgets/FlatCAMActivityView.cpp
    resources/flatcam.qrc
)
target_include_directories(flatcam_gui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
# El núcleo usa identificadores como `slots` (ExcellonTool::slots, como en FlatCAM): sin las palabras clave de Qt no se
# convierten en macros y las estructuras del núcleo tienen el mismo tamaño en la GUI. Se usa Q_SIGNALS/Q_SLOTS/Q_EMIT.
target_compile_definitions(flatcam_gui PUBLIC QT_NO_KEYWORDS)
target_compile_definitions(flatcam_gui PRIVATE FLATCAM_APP_VERSION="${PROJECT_VERSION}")
target_link_libraries(flatcam_gui PUBLIC flatcam::core Qt6::Widgets Qt6::OpenGLWidgets Qt6::Svg Qt6::PrintSupport)
# La consola Tcl (ToolShell) usa el intérprete Tcl real (8.6 o 9; el FlatCAM en Python usa el 8.6 de tkinter).
# pkg-config `tcl` (en macOS, el tcl-tk de Homebrew); si no, FindTCL de CMake.
find_package(PkgConfig QUIET)
if(APPLE AND EXISTS "/opt/homebrew/opt/tcl-tk/lib/pkgconfig")
    set(ENV{PKG_CONFIG_PATH} "/opt/homebrew/opt/tcl-tk/lib/pkgconfig:$ENV{PKG_CONFIG_PATH}")
endif()
if(PkgConfig_FOUND)
    pkg_check_modules(FLATCAM_TCL QUIET IMPORTED_TARGET tcl)
endif()
if(TARGET PkgConfig::FLATCAM_TCL)
    target_link_libraries(flatcam_gui PUBLIC PkgConfig::FLATCAM_TCL)
    message(STATUS "Tcl ${FLATCAM_TCL_VERSION} (pkg-config) para la consola Tcl")
else()
    # vcpkg (Windows) instala tcl.h y tcl90/tcl86t.lib sin pkg-config: se buscan antes que FindTCL.
    find_path(TCL_INCLUDE_PATH tcl.h PATH_SUFFIXES tcl tcl9 tcl8.6)
    find_library(TCL_LIBRARY NAMES tcl91 tcl91t tcl90 tcl90t tcl9tcl91 tcl9tcl90 tcl86t tcl86 tcl9.1 tcl9.0 tcl8.6)
    if(TCL_INCLUDE_PATH AND TCL_LIBRARY)
        set(TCL_FOUND TRUE)
    else()
        find_package(TCL)
    endif()
    if(NOT TCL_FOUND)
        message(FATAL_ERROR "Falta Tcl (8.6 o 9) para la consola Tcl: brew install tcl-tk / apt install tcl-dev / vcpkg tcl")
    endif()
    target_include_directories(flatcam_gui PUBLIC ${TCL_INCLUDE_PATH})
    target_link_libraries(flatcam_gui PUBLIC ${TCL_LIBRARY})
    message(STATUS "Tcl (FindTCL): ${TCL_LIBRARY}")
endif()
# GRBL de la autonivelación: QtSerialPort es opcional (sin él, no se listan ni abren puertos).
find_package(Qt6 QUIET COMPONENTS SerialPort)
if(TARGET Qt6::SerialPort)
    target_link_libraries(flatcam_gui PUBLIC Qt6::SerialPort)
    target_compile_definitions(flatcam_gui PRIVATE FLATCAM_HAVE_SERIALPORT)
endif()
# Manual del usuario (Qt Help): un .qch por idioma que arma tools/manual/build_manual.py con qhelpgenerator y que va
# embebido en el programa. Si falta Qt6::Help, qhelpgenerator o Python, el programa se arma igual y "Manual del usuario"
# abre la página del proyecto.
find_package(Qt6 QUIET COMPONENTS Help Sql)
find_package(Python3 QUIET COMPONENTS Interpreter)
if(TARGET Qt6::qhelpgenerator)
    get_target_property(FLATCAM_QHELPGEN_TARGET Qt6::qhelpgenerator IMPORTED_LOCATION)
    if(FLATCAM_QHELPGEN_TARGET)
        set(FLATCAM_QHELPGEN_PATH "${FLATCAM_QHELPGEN_TARGET}")
    endif()
endif()
if(NOT FLATCAM_QHELPGEN_PATH)
    find_program(FLATCAM_QHELPGEN_PATH qhelpgenerator
        HINTS "${Qt6_DIR}/../../../libexec" "${Qt6_DIR}/../../../bin" "${Qt6_DIR}/../../../share/qt/libexec"
              "${QT6_INSTALL_PREFIX}/libexec" "${QT6_INSTALL_PREFIX}/share/qt/libexec" "${QT6_INSTALL_PREFIX}/bin"
        PATHS /usr/lib/qt6/libexec /usr/lib/qt6/bin /usr/lib64/qt6/libexec /usr/lib64/qt6/bin /opt/homebrew/opt/qt/share/qt/libexec /opt/homebrew/opt/qt/bin)
endif()
if(TARGET Qt6::Help AND FLATCAM_QHELPGEN_PATH AND Python3_FOUND)
    set(FLATCAM_MANUAL_DIR ${CMAKE_CURRENT_BINARY_DIR}/manual)
    set(FLATCAM_MANUAL_LANGS en es de fr it pt_BR ro ru tr)
    set(FLATCAM_MANUAL_QCH "")
    foreach(l ${FLATCAM_MANUAL_LANGS})
        list(APPEND FLATCAM_MANUAL_QCH ${FLATCAM_MANUAL_DIR}/flatcam_manual_${l}.qch ${FLATCAM_MANUAL_DIR}/flatcam_manual_${l}.qhc)
    endforeach()
    file(GLOB_RECURSE FLATCAM_MANUAL_SRC CONFIGURE_DEPENDS
        ${CMAKE_SOURCE_DIR}/docs/manual/*.html ${CMAKE_SOURCE_DIR}/docs/manual/*.json ${CMAKE_SOURCE_DIR}/docs/manual/*.png)
    file(GLOB FLATCAM_MANUAL_I18N CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/i18n/*.json)
    file(GLOB FLATCAM_MANUAL_PANELS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tools/gui_dump/panels/*.json)
    add_custom_command(
        OUTPUT ${FLATCAM_MANUAL_QCH} ${FLATCAM_MANUAL_DIR}/manual.qrc
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/manual/build_manual.py
                --out ${FLATCAM_MANUAL_DIR} --qhelpgenerator ${FLATCAM_QHELPGEN_PATH}
        DEPENDS ${CMAKE_SOURCE_DIR}/tools/manual/build_manual.py ${CMAKE_SOURCE_DIR}/tools/gui_dump/main_gui.json
                ${CMAKE_CURRENT_SOURCE_DIR}/resources/preferences_fields.json
                ${FLATCAM_MANUAL_SRC} ${FLATCAM_MANUAL_I18N} ${FLATCAM_MANUAL_PANELS}
        COMMENT "Armando el manual del usuario (Qt Help)")
    add_custom_target(flatcam_manual DEPENDS ${FLATCAM_MANUAL_QCH})
    add_dependencies(flatcam_gui flatcam_manual)
    target_sources(flatcam_gui PRIVATE help/ManualWindow.cpp ${FLATCAM_MANUAL_DIR}/manual.qrc)
    set_source_files_properties(${FLATCAM_MANUAL_DIR}/manual.qrc PROPERTIES GENERATED TRUE)
    target_link_libraries(flatcam_gui PUBLIC Qt6::Help)
    target_compile_definitions(flatcam_gui PUBLIC FLATCAM_HAVE_QTHELP)
    message(STATUS "Manual del usuario: Qt Help + ${FLATCAM_QHELPGEN_PATH}")
else()
    message(STATUS "Manual del usuario: sin Qt6::Help, qhelpgenerator o Python: se abre la página del proyecto")
endif()
if(MSVC)
    target_compile_options(flatcam_gui PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(flatcam_gui PRIVATE -Wall -Wextra -Wpedantic)
endif()

set(FLATCAM_APP_ICON ${CMAKE_CURRENT_SOURCE_DIR}/resources/FlatCAM.icns)
set_source_files_properties(${FLATCAM_APP_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
add_executable(flatcam MACOSX_BUNDLE WIN32 main.cpp ${FLATCAM_APP_ICON})
if(WIN32)
    target_sources(flatcam PRIVATE resources/flatcam.rc)
endif()
target_link_libraries(flatcam PRIVATE flatcam_gui)
set_target_properties(flatcam PROPERTIES
    OUTPUT_NAME "FlatCAM"
    MACOSX_BUNDLE_BUNDLE_NAME "FlatCAM"
    MACOSX_BUNDLE_GUI_IDENTIFIER "org.flatcam.cpp"
    MACOSX_BUNDLE_ICON_FILE "FlatCAM.icns"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_COPYRIGHT "Licencia MIT. FlatCAM (c) 2014-2024 Juan Pablo Caram, Marius Stanciu y colaboradores; port a C++ (c) 2026 dnasta")

# Instalación en Linux (los paquetes .deb y .rpm se arman con CPack; el AppImage con tools/package_linux.sh). En
# macOS y Windows el paquete lo arman tools/package_macos.sh y tools/package_windows.ps1.
if(UNIX AND NOT APPLE)
    include(GNUInstallDirs)
    set_target_properties(flatcam PROPERTIES OUTPUT_NAME "flatcam")
    install(TARGETS flatcam RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES resources/linux/flatcam.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    foreach(size 16 24 32 48 128 256 512)
        install(FILES resources/images/flatcam_cpp_logo${size}.png
                DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps RENAME flatcam.png)
    endforeach()
endif()
