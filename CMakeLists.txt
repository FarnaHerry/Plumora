cmake_minimum_required(VERSION 3.24)
project(Plumora VERSION 0.1.17 LANGUAGES C CXX)

option(PLUMORA_WINDOWS_STORE "Build the Microsoft Store edition (Windows x64)" OFF)
if(WIN32)
    option(PLUMORA_WINDOWS_SETUP "Build the x64 WiX Burn installer" OFF)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND (CMAKE_VS_PLATFORM_NAME STREQUAL "x64" OR
       (NOT CMAKE_VS_PLATFORM_NAME AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64)$")))
        set(plumora_windows_x64 TRUE)
    endif()
endif()
if(PLUMORA_WINDOWS_STORE)
    if(NOT plumora_windows_x64 OR NOT MSVC OR PLUMORA_WINDOWS_SETUP)
        message(FATAL_ERROR "Use a separate MSVC x64 build with PLUMORA_WINDOWS_SETUP=OFF for the Store")
    endif()
    # Keep the MSIX self-contained on machines without the Visual C++ redistributable.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

include(FetchContent)
find_package(Git REQUIRED)
set(HUXERUI_BUILD_EXAMPLES OFF)
set(HUXERUI_BUILD_TESTS OFF)
set(HUXERUI_BUILD_CLI OFF)
set(HUXERUI_BUILD_SHARED OFF)
set(HUXERUI_BUILD_STATIC ON)
FetchContent_Declare(huxerui
    URL https://github.com/HuxerUI/HuxerUI/archive/775ab771f72b65fd5207bac6029cced299286da1.tar.gz
    URL_HASH SHA256=486b06642663161c48689567c805df99c43cae4d7fd64f22931e31dc309c18e4)
FetchContent_Declare(ink
    GIT_REPOSITORY https://github.com/FarnaHerry/HuxerUI-Ink.git
    GIT_TAG be495ad435e2278a257c6c93f529d2ad6755610b)
FetchContent_Declare(codeeditor
    GIT_REPOSITORY https://github.com/HuxerUI/Lib-CodeEditor.git
    GIT_TAG c387116929b67cdef6a0b8ceecbbc006ff6169de
    UPDATE_DISCONNECTED TRUE
    PATCH_COMMAND "${GIT_EXECUTABLE}" apply --ignore-space-change "${CMAKE_CURRENT_SOURCE_DIR}/cmake/editor-focus.patch")
FetchContent_Declare(md4c
    URL https://github.com/mity/md4c/archive/refs/tags/v0.6.0.tar.gz
    URL_HASH SHA256=4d151298125a81da3b2efa2e0eed8bdb7a9318569804e4fa4d7a2375ab83ef70
    SOURCE_SUBDIR parser-only
    PATCH_COMMAND "${GIT_EXECUTABLE}" apply --ignore-space-change "${CMAKE_CURRENT_SOURCE_DIR}/cmake/md4c-offsets.patch")
FetchContent_MakeAvailable(huxerui ink codeeditor md4c)
add_library(plumora_markdown STATIC "${md4c_SOURCE_DIR}/src/md4c.c")
set_target_properties(plumora_markdown PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(plumora_markdown PUBLIC "${md4c_SOURCE_DIR}/src")
include(cmake/drag-cursor.cmake)

# Use the host codec at build time, including when cross-compiling for mobile.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(gb_tables "${CMAKE_CURRENT_BINARY_DIR}/gb18030.inc")
add_custom_command(OUTPUT "${gb_tables}"
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/cmake/gb18030.py" "${gb_tables}"
    DEPENDS cmake/gb18030.py VERBATIM)
add_library(plumora_text STATIC src/text_file.cpp "${gb_tables}")
set_target_properties(plumora_text PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(plumora_text PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_features(plumora_text PRIVATE cxx_std_20)

# Existing build trees already have the focus patch and skip FetchContent's patch step.
# Apply extensions once, including on incremental upgrades.
function(plumora_patch_editor patch)
    execute_process(COMMAND "${GIT_EXECUTABLE}" apply --ignore-space-change --reverse --check "${patch}"
        WORKING_DIRECTORY "${codeeditor_SOURCE_DIR}" RESULT_VARIABLE needs_patch ERROR_QUIET)
    if(needs_patch)
        execute_process(COMMAND "${GIT_EXECUTABLE}" apply --ignore-space-change "${patch}"
            WORKING_DIRECTORY "${codeeditor_SOURCE_DIR}" COMMAND_ERROR_IS_FATAL ANY)
    endif()
endfunction()
if(NOT FETCHCONTENT_SOURCE_DIR_CODEEDITOR)
    plumora_patch_editor("${CMAKE_CURRENT_SOURCE_DIR}/cmake/editor-history.patch")
    plumora_patch_editor("${CMAKE_CURRENT_SOURCE_DIR}/cmake/editor-markdown.patch")
    plumora_patch_editor("${CMAKE_CURRENT_SOURCE_DIR}/cmake/editor-line-endings.patch")
endif()

huxerui_add_app(Plumora
    SOURCES src/main.cpp src/app.cpp src/session.cpp src/workspace.cpp
        src/ui/components.cpp src/ui/editor_page.cpp src/ui/floating_panel.cpp
        src/ui/preview.cpp src/ui/settings_page.cpp src/ui/start_page.cpp
        src/ui/status_bar.cpp src/ui/tab_strip.cpp src/ui/title_bar.cpp
        src/ui/toolbar.cpp src/ui/windows_update.cpp
    BUNDLE_NAME Plumora
    BUNDLE_IDENTIFIER dev.farna.plumora)
target_compile_features(Plumora PRIVATE cxx_std_20)
if(MSVC)
    target_precompile_headers(Plumora PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:<huxerui/huxerui.h$<ANGLE-R>>")
    target_compile_options(Plumora PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/MP3>")
endif()
target_link_libraries(Plumora PRIVATE plumora_markdown plumora_text)
target_compile_definitions(Plumora PRIVATE PLUMORA_VERSION="${PROJECT_VERSION}")
if(APPLE)
    target_link_libraries(Plumora PRIVATE "-framework CoreText" "-framework CoreGraphics")
endif()
set_target_properties(Plumora PROPERTIES CXX_EXTENSIONS OFF)
target_include_directories(Plumora PRIVATE src)
huxerui_add_resources(Plumora ROOT "${CMAKE_CURRENT_SOURCE_DIR}/resources" NAMESPACE plumora_ui)
huxerui_use_library(Plumora TARGET Ink::Ink)
huxerui_use_library(Plumora TARGET HuxerUI::CodeEditor)

if(NOT ANDROID AND NOT IOS)
    option(PLUMORA_SIMULATE_MOBILE "Run single-document mobile behavior in desktop Debug builds" OFF)
    if(PLUMORA_SIMULATE_MOBILE)
        target_compile_definitions(Plumora PRIVATE
            $<$<CONFIG:Debug>:PLUMORA_MOBILE=1> $<$<CONFIG:Debug>:PLUMORA_SIMULATE_MOBILE=1>)
    else()
        target_compile_definitions(Plumora PRIVATE $<$<CONFIG:Debug>:PLUMORA_DEBUG_PREVIEW=1>)
    endif()
endif()

if(ANDROID OR IOS)
    target_compile_definitions(Plumora PRIVATE PLUMORA_MOBILE=1)
elseif(WIN32)
    enable_language(RC)
    target_link_libraries(Plumora PRIVATE dwrite)
    if(PLUMORA_WINDOWS_STORE)
        target_compile_definitions(Plumora PRIVATE PLUMORA_WINDOWS_STORE=1)
        target_sources(Plumora PRIVATE platform/windows/msix/Plumora.exe.manifest)
        add_subdirectory(platform/windows/msix)
    elseif(plumora_windows_x64)
        FetchContent_Declare(desktopupdater
            GIT_REPOSITORY https://github.com/HuxerUI/Lib-DesktopUpdater.git
            GIT_TAG b2429cfa764e884f73271238ded863a60320bb0e
            UPDATE_DISCONNECTED TRUE
            SOURCE_SUBDIR src)
        FetchContent_MakeAvailable(desktopupdater)
        # Only ship the Burn handoff. The default library also builds libarchive
        # for portable / macOS packages, which Plumora never unpacks.
        set(updater "${desktopupdater_SOURCE_DIR}")
        huxerui_add_library(plumora_updater
            SOURCES "${updater}/src/crypto.cpp" "${updater}/src/desktop_updater.cpp"
                "${updater}/src/json.cpp" "${updater}/src/manifest.cpp" "${updater}/src/semver.cpp"
                "${updater}/platform/windows/src/updater_windows.cpp" platform/windows/setup_only.cpp
            PUBLIC_INCLUDES "${updater}/include")
        target_include_directories(plumora_updater PRIVATE "${updater}/src")
        target_compile_definitions(plumora_updater PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
        target_link_libraries(plumora_updater PRIVATE wintrust crypt32)
        huxerui_use_library(Plumora TARGET plumora_updater)
        file(STRINGS platform/windows/update-key.txt updater_key)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS platform/windows/update-key.txt)
        target_compile_definitions(Plumora PRIVATE PLUMORA_WINDOWS_UPDATER=1 PLUMORA_UPDATE_KEY="${updater_key}")
        install(FILES "${updater}/LICENSE" DESTINATION licenses RENAME DesktopUpdater.txt COMPONENT Plumora)
    endif()
    target_sources(Plumora PRIVATE platform/windows/plumora.rc platform/windows/window_frame.cpp)
    target_compile_definitions(Plumora PRIVATE
        PLUMORA_MAJOR=${PROJECT_VERSION_MAJOR}
        PLUMORA_MINOR=${PROJECT_VERSION_MINOR} PLUMORA_PATCH=${PROJECT_VERSION_PATCH})
    target_include_directories(Plumora PRIVATE platform/windows assets)
    set_property(SOURCE platform/windows/plumora.rc APPEND PROPERTY
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/plumora.ico")
    install(TARGETS Plumora RUNTIME DESTINATION . COMPONENT Plumora)
    if(NOT PLUMORA_WINDOWS_STORE)
        install(FILES platform/windows/associations.ps1 DESTINATION . COMPONENT Plumora)
    endif()
    install(DIRECTORY "$<TARGET_FILE_DIR:Plumora>/Plumora.resources" DESTINATION . COMPONENT Plumora)
    if(PLUMORA_WINDOWS_SETUP)
        add_subdirectory(platform/windows/setup)
    endif()
elseif(APPLE)
    enable_language(OBJCXX)
    set_property(TARGET Plumora PROPERTY OBJCXX_STANDARD 20)
    target_sources(Plumora PRIVATE assets/plumora.icns platform/macos/motion.mm platform/macos/window_frame.mm)
    target_link_libraries(Plumora PRIVATE "-framework QuartzCore")
    set_source_files_properties(assets/plumora.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(Plumora PROPERTIES MACOSX_BUNDLE_INFO_PLIST
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/macos/Info.plist.in")
    install(TARGETS Plumora BUNDLE DESTINATION . COMPONENT Plumora)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include(GNUInstallDirs)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PLUMORA_GTK REQUIRED IMPORTED_TARGET gtk4)
    target_sources(Plumora PRIVATE platform/linux/window_frame.cpp)
    target_link_libraries(Plumora PRIVATE PkgConfig::PLUMORA_GTK)
    # X Shape is only needed on X11 desktops without a compositor.
    pkg_check_modules(PLUMORA_XSHAPE QUIET IMPORTED_TARGET xext)
    if(PLUMORA_XSHAPE_FOUND)
        target_compile_definitions(Plumora PRIVATE PLUMORA_XSHAPE=1)
        target_link_libraries(Plumora PRIVATE PkgConfig::PLUMORA_XSHAPE)
    endif()
    pkg_check_modules(PLUMORA_WAYLAND QUIET IMPORTED_TARGET wayland-client)
    if(PLUMORA_WAYLAND_FOUND)
        target_compile_definitions(Plumora PRIVATE PLUMORA_WAYLAND=1)
        target_link_libraries(Plumora PRIVATE PkgConfig::PLUMORA_WAYLAND)
    endif()
    pkg_check_modules(PLUMORA_X11 QUIET IMPORTED_TARGET x11)
    if(PLUMORA_X11_FOUND)
        target_compile_definitions(Plumora PRIVATE PLUMORA_X11=1)
        target_link_libraries(Plumora PRIVATE PkgConfig::PLUMORA_X11)
    endif()
    if(PLUMORA_WAYLAND_FOUND OR PLUMORA_X11_FOUND)
        target_link_libraries(Plumora PRIVATE ${CMAKE_DL_LIBS})
        set_property(TARGET Plumora PROPERTY ENABLE_EXPORTS ON)
    endif()
    install(TARGETS Plumora RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Plumora)
    install(DIRECTORY "$<TARGET_FILE_DIR:Plumora>/Plumora.resources"
        DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT Plumora)
    install(FILES platform/linux/dev.farna.Plumora.desktop
        DESTINATION "${CMAKE_INSTALL_DATADIR}/applications" COMPONENT Plumora)
    install(FILES assets/plumora.svg DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps"
        RENAME dev.farna.Plumora.svg COMPONENT Plumora)
    install(FILES assets/plumora.png DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps"
        RENAME dev.farna.Plumora.png COMPONENT Plumora)
endif()

install(FILES LICENSE THIRD_PARTY.md DESTINATION licenses COMPONENT Plumora)
install(FILES "${huxerui_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME HuxerUI.txt COMPONENT Plumora)
install(FILES "${ink_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME Ink.txt COMPONENT Plumora)
install(FILES "${md4c_SOURCE_DIR}/LICENSE.md" DESTINATION licenses RENAME MD4C.txt COMPONENT Plumora)

include(CTest)
if(BUILD_TESTING)
    add_custom_target(plumora_tests)
    if(WIN32)
        add_executable(setup_destination_tests tests/setup_destination.cpp)
        target_compile_features(setup_destination_tests PRIVATE cxx_std_20)
        target_include_directories(setup_destination_tests PRIVATE platform/windows/setup)
        if(MSVC)
            target_compile_options(setup_destination_tests PRIVATE /utf-8)
        endif()
        add_test(NAME setup_destination COMMAND setup_destination_tests)
        add_dependencies(plumora_tests setup_destination_tests)
    endif()
    if(TARGET plumora_updater)
        add_executable(update_tests tests/windows_update.cpp)
        target_compile_features(update_tests PRIVATE cxx_std_20)
        target_include_directories(update_tests PRIVATE src "${updater}/src")
        target_compile_definitions(update_tests PRIVATE PLUMORA_VERSION="0.1.5" PLUMORA_UPDATE_KEY="${updater_key}")
        target_link_libraries(update_tests PRIVATE plumora_updater HuxerUI::huxerui_static)
        add_test(NAME windows_update COMMAND update_tests)
        add_dependencies(plumora_tests update_tests)
    endif()
    add_executable(preferences_tests tests/preferences.cpp)
    target_compile_features(preferences_tests PRIVATE cxx_std_20)
    target_include_directories(preferences_tests PRIVATE src)
    target_link_libraries(preferences_tests PRIVATE HuxerUI::huxerui_static plumora_text)
    add_test(NAME preferences COMMAND preferences_tests)
    add_executable(navigation_tests tests/navigation.cpp)
    target_compile_features(navigation_tests PRIVATE cxx_std_20)
    target_include_directories(navigation_tests PRIVATE src)
    add_test(NAME navigation COMMAND navigation_tests)
    add_executable(markdown_tests tests/markdown.cpp)
    target_compile_features(markdown_tests PRIVATE cxx_std_20)
    target_include_directories(markdown_tests PRIVATE src)
    target_link_libraries(markdown_tests PRIVATE HuxerUI::CodeEditor HuxerUI::huxerui_static plumora_markdown)
    add_test(NAME markdown COMMAND markdown_tests)
    add_executable(tab_tests tests/tab_book.cpp)
    target_compile_features(tab_tests PRIVATE cxx_std_20)
    target_include_directories(tab_tests PRIVATE src)
    add_test(NAME tab_book COMMAND tab_tests)
    add_executable(text_file_tests tests/text_file.cpp)
    target_link_libraries(text_file_tests PRIVATE plumora_text)
    target_compile_features(text_file_tests PRIVATE cxx_std_20)
    target_include_directories(text_file_tests PRIVATE src)
    add_executable(line_ending_tests tests/line_endings.cpp)
    target_link_libraries(line_ending_tests PRIVATE plumora_text codeeditor_core)
    target_include_directories(line_ending_tests PRIVATE src "${codeeditor_SOURCE_DIR}/tests")
    if(MSVC)
        target_compile_options(navigation_tests PRIVATE /utf-8)
        target_compile_options(markdown_tests PRIVATE /utf-8)
        target_compile_options(text_file_tests PRIVATE /utf-8)
        target_compile_options(line_ending_tests PRIVATE /utf-8)
    endif()
    add_test(NAME text_file COMMAND text_file_tests)
    add_test(NAME line_endings COMMAND line_ending_tests)
    add_dependencies(plumora_tests preferences_tests navigation_tests markdown_tests tab_tests text_file_tests line_ending_tests)
endif()
