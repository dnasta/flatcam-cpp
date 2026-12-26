# Tests unitarios del núcleo. Usan GoogleTest del sistema o, si no está instalado, lo descargan.
find_package(GTest QUIET)
if(NOT GTest_FOUND)
    include(FetchContent)
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()

add_executable(core_tests
    test_main.cpp
    test_types.cpp
    test_source_hygiene.cpp
    test_shape.cpp
    test_affine.cpp
    test_arcmath.cpp
    test_geometry.cpp
    test_aperture_macro.cpp
    test_gerber.cpp
    test_gerber_ops.cpp
    test_excellon.cpp
    test_preprocessors.cpp
    test_cnc_job.cpp
    test_cnc_job_geometry.cpp
    test_audit_fixes.cpp
    test_cutout.cpp
    test_cnc_job_laser.cpp
    test_paint.cpp
    test_ncc.cpp
    test_double_sided.cpp
    test_isolation.cpp
    test_milling.cpp
    test_panelize.cpp
    test_invert.cpp
    test_etch.cpp
    test_align.cpp
    test_fiducials.cpp
    test_thieving.cpp
    test_rules.cpp
    test_solderpaste.cpp
    test_pcbwizard.cpp
    test_calibration.cpp
    test_film.cpp
    test_autolevel.cpp
    test_height_map.cpp
    test_gcode_simulation.cpp
    test_gcode_dictionary.cpp
    test_material_removal.cpp
    test_custom_tool.cpp
    test_image_import.cpp
    test_pdf_import.cpp
    test_fonts.cpp
    test_geo_editor.cpp
    test_exc_editor.cpp
    test_grb_editor.cpp
    test_qrcode.cpp
    test_corners.cpp
    test_extract_drills.cpp
    test_punch.cpp
    test_sub.cpp
    test_optimal.cpp
    test_luz_de_noche.cpp
    test_project_file.cpp
    test_clearing_methods.cpp
    test_laser_lines.cpp
    test_ncc_isolation.cpp
    test_export.cpp
    test_svg_export.cpp
    test_svg_import.cpp
    test_dxf_import.cpp
    test_dxf_export.cpp
    test_hpgl2.cpp
    test_rest_machining.cpp
)
target_link_libraries(core_tests PRIVATE flatcam::core GTest::gtest)
target_include_directories(core_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(core_tests PRIVATE FLATCAM_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")

include(GoogleTest)
# MSVC arma en la pila los inicializadores de los goldens grandes: con el 1 MB de Windows se desborda al arrancar.
if(MSVC)
    target_link_options(core_tests PRIVATE /STACK:536870912)
    target_link_libraries(core_tests PRIVATE dbghelp)
endif()
gtest_discover_tests(core_tests DISCOVERY_TIMEOUT 120)

# Tests de la interfaz (solo si se compila la GUI). Corren sin pantalla: plataforma "offscreen" de Qt.
if(TARGET flatcam_gui)
    add_executable(gui_tests gui/test_gui.cpp gui/test_preferences.cpp gui/test_scripts.cpp gui/test_gcode_editor.cpp gui/test_new_objects.cpp gui/test_bookmarks.cpp gui/test_drill_renumber.cpp gui/test_app_level.cpp gui/test_tcl_shell.cpp gui/test_tcl_objects.cpp gui/test_tool_keys.cpp gui/test_audit_gui.cpp gui/test_simulator.cpp gui/test_custom_tools.cpp gui/test_theme.cpp gui/test_gcode_assist.cpp)
    target_link_libraries(gui_tests PRIVATE flatcam_gui GTest::gtest)
    target_include_directories(gui_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(gui_tests PRIVATE FLATCAM_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
    # Plataforma de Qt de los tests de la GUI: "offscreen" (sin pantalla). En Linux el CI usa "xcb" con xvfb: la Qt 6.4
    # de Ubuntu se cae al mostrar un QOpenGLWidget sin OpenGL en "offscreen" (error de Qt).
    if(MSVC)
        target_link_options(gui_tests PRIVATE /STACK:67108864)
    endif()
    set(FLATCAM_TEST_QPA "offscreen" CACHE STRING "Plataforma de Qt (QT_QPA_PLATFORM) de los tests de la GUI")
    gtest_discover_tests(gui_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=${FLATCAM_TEST_QPA}"
                         DISCOVERY_TIMEOUT 120)
endif()
