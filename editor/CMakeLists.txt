# =============================================================================
# gbe_editor: the desktop editor (Qt 6 Widgets, D-003).
#
# Only user-interface code lives here. Everything the editor *does* (editing,
# undo, saving, generating, building) is in core/, shared with the gbe CLI.
# =============================================================================

# AUTOMOC runs Qt's "meta-object compiler", which writes the extra code that
# Q_OBJECT classes need for signals and slots.
set(CMAKE_AUTOMOC ON)

add_executable(gbe_editor WIN32
    main.cpp
    editor_state.cpp editor_state.hpp
    main_window.cpp main_window.hpp
    scene_view.cpp scene_view.hpp
    hierarchy_panel.cpp hierarchy_panel.hpp
    inspector_panel.cpp inspector_panel.hpp
    assets_panel.cpp assets_panel.hpp
    console_panel.cpp console_panel.hpp
    resources_panel.cpp resources_panel.hpp
    generated_code_panel.cpp generated_code_panel.hpp
    play_controller.cpp play_controller.hpp)
target_link_libraries(gbe_editor PRIVATE gbe_editor_core gbe_build Qt6::Widgets)
gbe_strict_warnings(gbe_editor)

# windeployqt copies the Qt DLLs and plugins next to gbe_editor.exe, so it runs
# straight from the build folder.
get_target_property(_qmake_location Qt6::qmake IMPORTED_LOCATION)
get_filename_component(_qt_bin_dir "${_qmake_location}" DIRECTORY)
add_custom_command(TARGET gbe_editor POST_BUILD
    COMMAND "${_qt_bin_dir}/windeployqt.exe" --no-translations --no-compiler-runtime
            --no-system-d3d-compiler --no-opengl-sw --verbose 0 $<TARGET_FILE:gbe_editor>
    COMMENT "Copying Qt runtime files with windeployqt")
