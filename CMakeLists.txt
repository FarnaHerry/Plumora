cmake_minimum_required(VERSION 3.24)
project(Plumora VERSION 0.1.5 LANGUAGES C CXX)

include(FetchContent)
find_package(Git REQUIRED)
set(HUXERUI_BUILD_EXAMPLES OFF)
set(HUXERUI_BUILD_TESTS OFF)
set(HUXERUI_BUILD_CLI OFF)
set(HUXERUI_BUILD_SHARED OFF)
set(HUXERUI_BUILD_STATIC ON)
FetchContent_Declare(huxerui
    URL https://github.com/HuxerUI/HuxerUI/archive/refs/tags/v0.9.5.tar.gz
    URL_HASH SHA256=86c2ce2a5d8622fb6bcb4f50da0ce00508554b07ae6b0df8da709f369a843f88)
FetchContent_Declare(ink
    GIT_REPOSITORY https://github.com/FarnaHerry/HuxerUI-Ink.git
    GIT_TAG b7b59c5ee1c9ee07bbdd16fa32b1b67242c39048)
FetchContent_Declare(codeeditor
    GIT_REPOSITORY https://github.com/HuxerUI/Lib-CodeEditor.git
    GIT_TAG c387116929b67cdef6a0b8ceecbbc006ff6169de
    UPDATE_DISCONNECTED TRUE
    PATCH_COMMAND "${GIT_EXECUTABLE}" apply --ignore-space-change "${CMAKE_CURRENT_SOURCE_DIR}/cmake/editor-focus.patch")
FetchContent_MakeAvailable(huxerui ink codeeditor)
include(cmake/drag-cursor.cmake)

# Existing build trees already have the focus patch and skip FetchContent's patch step.
# Apply the history extension once, including on incremental upgrades.
if(NOT FETCHCONTENT_SOURCE_DIR_CODEEDITOR)
    set(history_patch "${CMAKE_CURRENT_SOURCE_DIR}/cmake/editor-history.patch")
    execute_process(COMMAND "${GIT_EXECUTABLE}" apply --ignore-space-change --reverse --check "${history_patch}"
        WORKING_DIRECTORY "${codeeditor_SOURCE_DIR}" RESULT_VARIABLE needs_patch ERROR_QUIET)
    if(needs_patch)
        execute_process(COMMAND "${GIT_EXECUTABLE}" apply --ignore-space-change "${history_patch}"
            WORKING_DIRECTORY "${codeeditor_SOURCE_DIR}" COMMAND_ERROR_IS_FATAL ANY)
    endif()
endif()

huxerui_add_app(Plumora
    SOURCES src/main.cpp src/app.cpp
    BUNDLE_NAME Plumora
    BUNDLE_IDENTIFIER dev.farna.plumora)
target_compile_features(Plumora PRIVATE cxx_std_20)
target_compile_definitions(Plumora PRIVATE PLUMORA_VERSION="${PROJECT_VERSION}")
if(APPLE)
    target_link_libraries(Plumora PRIVATE "-framework CoreText" "-framework CoreGraphics")
endif()
set_target_properties(Plumora PROPERTIES CXX_EXTENSIONS OFF)
target_include_directories(Plumora PRIVATE src)
huxerui_add_resources(Plumora ROOT "${CMAKE_CURRENT_SOURCE_DIR}/resources" NAMESPACE plumora_ui)
huxerui_use_library(Plumora TARGET Ink::Ink)
huxerui_use_library(Plumora TARGET HuxerUI::CodeEditor)

if(ANDROID OR IOS)
    target_compile_definitions(Plumora PRIVATE PLUMORA_MOBILE=1)
elseif(WIN32)
    enable_language(RC)
    target_link_libraries(Plumora PRIVATE dwrite)
    option(PLUMORA_WINDOWS_SETUP "Build the x64 WiX Burn installer" OFF)
    target_sources(Plumora PRIVATE platform/windows/plumora.rc)
    target_compile_definitions(Plumora PRIVATE
        PLUMORA_MAJOR=${PROJECT_VERSION_MAJOR}
        PLUMORA_MINOR=${PROJECT_VERSION_MINOR} PLUMORA_PATCH=${PROJECT_VERSION_PATCH})
    target_include_directories(Plumora PRIVATE platform/windows assets)
    set_property(SOURCE platform/windows/plumora.rc APPEND PROPERTY
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/plumora.ico")
    install(TARGETS Plumora RUNTIME DESTINATION . COMPONENT Plumora)
    install(FILES platform/windows/associations.ps1 DESTINATION . COMPONENT Plumora)
    install(DIRECTORY "$<TARGET_FILE_DIR:Plumora>/Plumora.resources" DESTINATION . COMPONENT Plumora)
    if(PLUMORA_WINDOWS_SETUP)
        add_subdirectory(platform/windows/setup)
    endif()
elseif(APPLE)
    target_sources(Plumora PRIVATE assets/plumora.icns)
    set_source_files_properties(assets/plumora.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(Plumora PROPERTIES MACOSX_BUNDLE_INFO_PLIST
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/macos/Info.plist.in")
    install(TARGETS Plumora BUNDLE DESTINATION . COMPONENT Plumora)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include(GNUInstallDirs)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PLUMORA_GTK REQUIRED IMPORTED_TARGET gtk4)
    target_link_libraries(Plumora PRIVATE PkgConfig::PLUMORA_GTK)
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

include(CTest)
if(BUILD_TESTING)
    add_executable(preferences_tests tests/preferences.cpp)
    target_compile_features(preferences_tests PRIVATE cxx_std_20)
    target_include_directories(preferences_tests PRIVATE src)
    target_link_libraries(preferences_tests PRIVATE HuxerUI::huxerui_static)
    add_test(NAME preferences COMMAND preferences_tests)
    add_executable(navigation_tests tests/navigation.cpp)
    target_compile_features(navigation_tests PRIVATE cxx_std_20)
    target_include_directories(navigation_tests PRIVATE src)
    add_test(NAME navigation COMMAND navigation_tests)
    add_executable(markdown_tests tests/markdown.cpp)
    target_compile_features(markdown_tests PRIVATE cxx_std_20)
    target_include_directories(markdown_tests PRIVATE src)
    target_link_libraries(markdown_tests PRIVATE HuxerUI::CodeEditor HuxerUI::huxerui_static)
    add_test(NAME markdown COMMAND markdown_tests)
    add_executable(tab_tests tests/tab_book.cpp)
    target_compile_features(tab_tests PRIVATE cxx_std_20)
    target_include_directories(tab_tests PRIVATE src)
    add_test(NAME tab_book COMMAND tab_tests)
    add_executable(text_file_tests tests/text_file.cpp)
    target_compile_features(text_file_tests PRIVATE cxx_std_20)
    target_include_directories(text_file_tests PRIVATE src)
    if(MSVC)
        target_compile_options(markdown_tests PRIVATE /utf-8)
        target_compile_options(text_file_tests PRIVATE /utf-8)
    endif()
    add_test(NAME text_file COMMAND text_file_tests)
endif()
