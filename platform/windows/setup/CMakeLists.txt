set(HUXERUI_WINDOWS_PROJECT_VERSION "${PROJECT_VERSION}")
# These two identifiers must remain stable across upgrades.
set(HUXERUI_WINDOWS_BUNDLE_UPGRADE_CODE "29D2D634-F7FE-4D7C-87EA-E39B5F55B5ED")
set(HUXERUI_WINDOWS_MSI_UPGRADE_CODE "AEF92761-1FD6-4378-AFAF-A137F759BE36")
set(TARGET_NAME Plumora)
set(PROJECT_ID FarnaHerry)
set(out "${CMAKE_CURRENT_BINARY_DIR}")
set(shell "${huxerui_SOURCE_DIR}/tools/huxerui_cli/templates/platform/windows/app")
configure_file("${PROJECT_SOURCE_DIR}/assets/plumora.ico" app.ico COPYONLY)
configure_file("${shell}/app.manifest" setup.manifest @ONLY)
foreach(locale IN ITEMS strings strings-zh)
    set(dir "resources/${locale}")
    configure_file("${shell}/package/${dir}/common.properties" "${dir}/common.properties" @ONLY)
    configure_file("${dir}/maintenance.properties" "${dir}/maintenance.properties" COPYONLY)
endforeach()
configure_file("${shell}/package/Bundle.wxs.in" Bundle.wxs @ONLY)
# Register an Open With candidate through MSI, with no changes to user defaults.
set(package_template "${shell}/package/Package.wxs.in")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${package_template}")
file(READ "${package_template}" msi_template)
if(NOT msi_template MATCHES "<ComponentGroupRef Id=\"ApplicationFiles\" />" OR
   NOT msi_template MATCHES "ARPINSTALLLOCATION")
    message(FATAL_ERROR "Review HuxerUI's MSI template before packaging Plumora")
endif()
string(REPLACE "<ComponentGroupRef Id=\"ApplicationFiles\" />"
    "<ComponentGroupRef Id=\"ApplicationFiles\" /><ComponentRef Id=\"OpenWith\" />"
    msi_template "${msi_template}")
string(CONFIGURE "${msi_template}" msi @ONLY)
file(CONFIGURE OUTPUT Package.wxs CONTENT "${msi}" @ONLY)
set(extensions "")
foreach(ext IN ITEMS txt md markdown log ini cfg json yaml yml csv)
    string(APPEND extensions
        "      <RegistryValue Key=\"Classes\\Applications\\Plumora.exe\\SupportedTypes\" Name=\".${ext}\" Type=\"string\" Value=\"\" />\n"
        "      <RegistryValue Key=\"Classes\\.${ext}\\OpenWithProgids\" Name=\"dev.farna.Plumora.Installed.Text\" Type=\"string\" Value=\"\" />\n"
        "      <RegistryValue Key=\"dev.farna.Plumora\\Capabilities\\FileAssociations\" Name=\".${ext}\" Type=\"string\" Value=\"dev.farna.Plumora.Installed.Text\" />\n")
endforeach()
configure_file(OpenWith.wxs.in OpenWith.wxs @ONLY)

if(NOT HUXERUI_WIX_ROOT)
    set(HUXERUI_WIX_ROOT "${CMAKE_BINARY_DIR}/wix")
endif()
set(HUXERUI_PACKAGE ON)
huxerui_add_windows_installer(PlumoraInstaller
    SOURCES "${shell}/package/src/main.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/app.cpp" ../window_frame.cpp ../plumora.rc "${out}/setup.manifest"
    RESOURCE_NAMESPACE installer RESOURCES "${out}/resources"
    INTEGRATION_OUTPUT "${out}/$<CONFIG>/installer.json")
huxerui_use_library(PlumoraInstaller TARGET Ink::Ink)
target_compile_definitions(PlumoraInstaller PRIVATE PLUMORA_SETUP_VERSION="${PROJECT_VERSION}")
target_include_directories(PlumoraInstaller PRIVATE "${PROJECT_SOURCE_DIR}/src")
set_target_properties(PlumoraInstaller PROPERTIES OUTPUT_NAME "Plumora-Installer")
target_include_directories(PlumoraInstaller BEFORE PRIVATE
    "${huxerui_SOURCE_DIR}/platform/windows" .. "${PROJECT_SOURCE_DIR}/assets")
target_compile_options(PlumoraInstaller PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/utf-8>")
_huxerui_install_runtime_dependencies(Plumora Plumora . "$<TARGET_FILE_NAME:Plumora>")

add_custom_target(PlumoraSetup
    COMMAND "${CMAKE_COMMAND}" "-Dbuild=${CMAKE_BINARY_DIR}" "-Dconfig=$<CONFIG>"
        "-Dsetup=Plumora-${PROJECT_VERSION}-windows-x86_64.exe"
        "-Dpayloads=${huxerui_SOURCE_DIR}/cmake/HuxerUIGenerateWixPayloads.cmake"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/package.cmake"
    WORKING_DIRECTORY "${out}"
    DEPENDS Plumora PlumoraInstaller VERBATIM)
