cmake_minimum_required(VERSION 3.21)
project(Jieju VERSION 1.3.1 LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Network)
qt_standard_project_setup()

if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
endif()

add_library(capture_region STATIC src/capture/capture_region.cpp)
target_include_directories(capture_region PUBLIC src)
target_compile_features(capture_region PUBLIC cxx_std_17)
target_link_libraries(capture_region PUBLIC Qt6::Gui)

add_library(png_output STATIC src/output/png_files.cpp src/output/image_clipboard.cpp)
target_include_directories(png_output PUBLIC src)
target_compile_features(png_output PUBLIC cxx_std_17)
target_link_libraries(png_output PUBLIC Qt6::Gui)

set(redaction_detection_sources
    src/capture/ocr_layout.cpp
    src/capture/screenshot_redaction.cpp
    src/capture/table_grid.cpp
    src/capture/table_redaction.cpp
)

set(selection_sources
    src/capture/capture_toolbar_settings.cpp
    src/capture/selection_overlay.cpp
    src/capture/selection_edit.cpp
    src/capture/selection_quick_save.cpp
    src/capture/selection_redaction.cpp
    src/capture/selection_size_editor.cpp
    src/capture/selection_toolbar.cpp
    src/capture/color_bubble.cpp
    src/capture/color_palette_panel.cpp
    src/capture/annotation_layer.cpp
    src/capture/annotation_options.cpp
    src/capture/offline_ocr.cpp
    ${redaction_detection_sources}
    src/capture/text_recognition_panel.cpp
    src/output/png_dialog.cpp
    src/output/screenshot_directory.cpp
    src/ui/tool_icons.cpp
)

set(settings_sources
    src/settings/global_capture_shortcut.cpp
    src/settings/launch_on_startup.cpp
    src/settings/shortcut_dialog.cpp
)
set(update_sources
    src/update/app_updater.cpp
    src/update/update_release.cpp
)

qt_add_executable(Jieju WIN32
    src/app/main.cpp
    src/app/main_window.cpp
    src/capture/desktop_capture.cpp
    src/capture/scroll_capture.cpp
    src/capture/scroll_stitcher.cpp
    src/capture/window_targets.cpp
    ${selection_sources}
    src/history/capture_history.cpp
    src/history/history_panel.cpp
    src/history/history_list.cpp
    src/history/history_group_tabs.cpp
    src/pins/pinned_image.cpp
    src/pins/pinned_images.cpp
    ${settings_sources}
    ${update_sources}
    src/stitching/stitch_dialog.cpp
    src/ui/app_theme.cpp
    src/ui/image_preview.cpp
    src/ui/release_notes_dialog.cpp
    src/ui/window_chrome.cpp
)
target_link_libraries(Jieju PRIVATE capture_region png_output Qt6::Widgets Qt6::Network)
target_compile_definitions(Jieju PRIVATE JIEJU_VERSION="${PROJECT_VERSION}")
set(github_branding_assets
    assets/branding/GitHub_Invertocat_Black.png
    assets/branding/GitHub_Invertocat_White.png
)
qt_add_resources(Jieju "branding"
    PREFIX "/branding"
    BASE assets/branding
    FILES assets/branding/logo.png ${github_branding_assets}
)
if(WIN32)
    enable_language(RC)
    configure_file(assets/branding/jieju.rc.in "${CMAKE_CURRENT_BINARY_DIR}/jieju.rc" @ONLY)
    target_sources(Jieju PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/jieju.rc")
    target_link_libraries(Jieju PRIVATE dwmapi user32 advapi32)
endif()

set(JIEJU_OCR_RUNTIME_DIR "" CACHE PATH "Tesseract 运行目录，包含可执行文件、依赖和 tessdata")
if(JIEJU_OCR_RUNTIME_DIR)
    add_custom_command(TARGET Jieju POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${JIEJU_OCR_RUNTIME_DIR}" "$<TARGET_FILE_DIR:Jieju>/ocr"
        VERBATIM
    )
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    if(WIN32)
        qt_add_executable(window_chrome_test tests/window_chrome_test.cpp src/ui/window_chrome.cpp src/ui/tool_icons.cpp)
        target_include_directories(window_chrome_test PRIVATE src)
        target_compile_features(window_chrome_test PRIVATE cxx_std_17)
        target_link_libraries(window_chrome_test PRIVATE Qt6::Widgets Qt6::Test dwmapi user32)
        add_test(NAME window_chrome_test COMMAND window_chrome_test -platform windows -o -,txt)
    endif()

    qt_add_executable(app_theme_test tests/app_theme_test.cpp src/ui/app_theme.cpp src/ui/tool_icons.cpp)
    target_include_directories(app_theme_test PRIVATE src)
    target_compile_features(app_theme_test PRIVATE cxx_std_17)
    target_link_libraries(app_theme_test PRIVATE Qt6::Widgets Qt6::Test)
    if(WIN32)
        target_link_libraries(app_theme_test PRIVATE dwmapi)
        add_test(NAME app_theme_test COMMAND app_theme_test -platform windows -o -,txt)
    else()
        add_test(NAME app_theme_test COMMAND app_theme_test -platform offscreen -o -,txt)
    endif()

    qt_add_executable(update_release_test tests/update_release_test.cpp ${update_sources})
    target_include_directories(update_release_test PRIVATE src)
    target_compile_features(update_release_test PRIVATE cxx_std_17)
    target_link_libraries(update_release_test PRIVATE Qt6::Gui Qt6::Network Qt6::Test)
    add_test(NAME update_release_test COMMAND update_release_test -o -,txt)

    qt_add_executable(shortcut_dialog_test
        tests/shortcut_dialog_test.cpp
        src/capture/capture_toolbar_settings.cpp
        ${settings_sources}
        ${update_sources}
        src/output/screenshot_directory.cpp
        src/ui/app_theme.cpp
        src/ui/tool_icons.cpp
        src/ui/window_chrome.cpp
    )
    target_include_directories(shortcut_dialog_test PRIVATE src)
    target_compile_features(shortcut_dialog_test PRIVATE cxx_std_17)
    target_link_libraries(shortcut_dialog_test PRIVATE png_output Qt6::Widgets Qt6::Network Qt6::Test)
    qt_add_resources(shortcut_dialog_test "shortcut_dialog_branding"
        PREFIX "/branding"
        BASE assets/branding
        FILES ${github_branding_assets}
    )
    if(WIN32)
        target_link_libraries(shortcut_dialog_test PRIVATE dwmapi user32 advapi32)
    endif()
    add_test(NAME shortcut_dialog_test COMMAND shortcut_dialog_test -platform offscreen -o -,txt)

    qt_add_executable(capture_region_test tests/capture_region_test.cpp)
    target_link_libraries(capture_region_test PRIVATE capture_region Qt6::Test)
    add_test(NAME capture_region_test COMMAND capture_region_test -o -,txt)

    qt_add_executable(selection_overlay_test
        tests/selection_overlay_test.cpp
        ${selection_sources}
    )
    target_link_libraries(selection_overlay_test PRIVATE capture_region png_output Qt6::Widgets Qt6::Test)
    add_test(NAME selection_overlay_test COMMAND selection_overlay_test -platform offscreen -o -,txt)

    qt_add_executable(screenshot_redaction_test
        tests/screenshot_redaction_test.cpp
        ${redaction_detection_sources}
    )
    target_include_directories(screenshot_redaction_test PRIVATE src)
    target_compile_features(screenshot_redaction_test PRIVATE cxx_std_17)
    target_link_libraries(screenshot_redaction_test PRIVATE Qt6::Gui Qt6::Test)
    add_test(NAME screenshot_redaction_test COMMAND screenshot_redaction_test -o -,txt)

    qt_add_executable(capture_history_test tests/capture_history_test.cpp src/history/capture_history.cpp)
    target_include_directories(capture_history_test PRIVATE src)
    target_compile_features(capture_history_test PRIVATE cxx_std_17)
    target_link_libraries(capture_history_test PRIVATE png_output Qt6::Test)
    add_test(NAME capture_history_test COMMAND capture_history_test -platform offscreen -o -,txt)

    qt_add_executable(png_files_test tests/png_files_test.cpp)
    target_link_libraries(png_files_test PRIVATE png_output Qt6::Test)
    add_test(NAME png_files_test COMMAND png_files_test -o -,txt)

    qt_add_executable(scroll_stitcher_test tests/scroll_stitcher_test.cpp src/capture/scroll_stitcher.cpp)
    target_include_directories(scroll_stitcher_test PRIVATE src)
    target_compile_features(scroll_stitcher_test PRIVATE cxx_std_17)
    target_link_libraries(scroll_stitcher_test PRIVATE Qt6::Gui Qt6::Test)
    add_test(NAME scroll_stitcher_test COMMAND scroll_stitcher_test -o -,txt)

    qt_add_executable(history_panel_test
        tests/history_panel_test.cpp
        src/history/capture_history.cpp
        src/history/history_panel.cpp
        src/history/history_list.cpp
        src/history/history_group_tabs.cpp
        src/ui/tool_icons.cpp
    )
    target_include_directories(history_panel_test PRIVATE src)
    target_compile_features(history_panel_test PRIVATE cxx_std_17)
    target_link_libraries(history_panel_test PRIVATE png_output Qt6::Widgets Qt6::Test)
    add_test(NAME history_panel_test COMMAND history_panel_test -platform offscreen -o -,txt)

    qt_add_executable(stitch_dialog_test
        tests/stitch_dialog_test.cpp
        src/stitching/stitch_dialog.cpp
        src/ui/app_theme.cpp
        src/ui/tool_icons.cpp
        src/ui/window_chrome.cpp
    )
    target_include_directories(stitch_dialog_test PRIVATE src)
    target_compile_features(stitch_dialog_test PRIVATE cxx_std_17)
    target_link_libraries(stitch_dialog_test PRIVATE Qt6::Widgets Qt6::Test)
    if(WIN32)
        target_link_libraries(stitch_dialog_test PRIVATE dwmapi user32)
    endif()
    add_test(NAME stitch_dialog_test COMMAND stitch_dialog_test -platform offscreen -o -,txt)
endif()
