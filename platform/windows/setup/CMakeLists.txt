include(upstream.cmake)
set(PLUMORA_SETUP_VERSION "${PROJECT_VERSION}" CACHE STRING "Numeric Windows release version")
if(NOT PLUMORA_SETUP_VERSION MATCHES "^[0-9]+[.][0-9]+[.][0-9]+$")
    message(FATAL_ERROR "Expected PLUMORA_SETUP_VERSION=x.y.z")
endif()
set(HUXERUI_WINDOWS_PROJECT_VERSION "${PLUMORA_SETUP_VERSION}")
# These two identifiers must remain stable across upgrades.
set(HUXERUI_WINDOWS_BUNDLE_UPGRADE_CODE "29D2D634-F7FE-4D7C-87EA-E39B5F55B5ED")
set(HUXERUI_WINDOWS_MSI_UPGRADE_CODE "AEF92761-1FD6-4378-AFAF-A137F759BE36")
set(TARGET_NAME Plumora)
set(PROJECT_ID FarnaHerry)
set(out "${CMAKE_CURRENT_BINARY_DIR}")
set(shell "${huxerui_SOURCE_DIR}/tools/huxerui_cli/templates/platform/windows/app")
configure_file("${PROJECT_SOURCE_DIR}/assets/plumora.ico" app.ico COPYONLY)
configure_file("${shell}/app.manifest" setup.manifest @ONLY)
foreach(file IN ITEMS src/app.cpp resources/strings/common.properties resources/strings-zh/common.properties)
    configure_file("${sdk}/${package}/${file}" "${file}" @ONLY)
endforeach()
configure_file("${sdk}/${package}/Bundle.wxs.in" Bundle.wxs @ONLY)
# Register an Open With candidate through MSI, with no changes to user defaults.
file(READ "${sdk}/${package}/Package.wxs.in" msi_template)
string(REPLACE "<ComponentGroupRef Id=\"ApplicationFiles\" />"
    "<ComponentGroupRef Id=\"ApplicationFiles\" /><ComponentRef Id=\"OpenWith\" />"
    msi_template "${msi_template}")
string(CONFIGURE "${msi_template}" msi @ONLY)
file(CONFIGURE OUTPUT Package.wxs CONTENT "${msi}" @ONLY)
set(extensions "")
foreach(ext IN ITEMS txt md markdown log ini cfg json yaml yml csv)
    string(APPEND extensions
        "      <RegistryValue Key=\"Classes\\.${ext}\\OpenWithProgids\" Name=\"dev.farna.Plumora.Installed.Text\" Type=\"string\" Value=\"\" />\n"
        "      <RegistryValue Key=\"dev.farna.Plumora\\Capabilities\\FileAssociations\" Name=\".${ext}\" Type=\"string\" Value=\"dev.farna.Plumora.Installed.Text\" />\n")
endforeach()
configure_file(OpenWith.wxs.in OpenWith.wxs @ONLY)

if(NOT HUXERUI_WIX_ROOT)
    set(HUXERUI_WIX_ROOT "${CMAKE_BINARY_DIR}/wix")
endif()
set(HUXERUI_PACKAGE ON)
huxerui_add_windows_installer(PlumoraInstaller
    SOURCES "${shell}/package/src/main.cpp" "${out}/src/app.cpp" ../plumora.rc "${out}/setup.manifest"
    RESOURCE_NAMESPACE installer RESOURCES "${out}/resources"
    INTEGRATION_OUTPUT "${out}/$<CONFIG>/installer.json")
set_target_properties(PlumoraInstaller PROPERTIES OUTPUT_NAME "Plumora-Installer")
target_include_directories(PlumoraInstaller BEFORE PRIVATE
    "${sdk}/include" "${huxerui_SOURCE_DIR}/platform/windows" .. "${PROJECT_SOURCE_DIR}/assets")
target_compile_options(PlumoraInstaller PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/utf-8>")
_huxerui_install_runtime_dependencies(Plumora Plumora . "$<TARGET_FILE_NAME:Plumora>")

add_custom_target(PlumoraSetup
    COMMAND "${CMAKE_COMMAND}" "-Dbuild=${CMAKE_BINARY_DIR}" "-Dconfig=$<CONFIG>"
        "-Dpayloads=${huxerui_SOURCE_DIR}/cmake/HuxerUIGenerateWixPayloads.cmake"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/package.cmake"
    WORKING_DIRECTORY "${out}"
    DEPENDS Plumora PlumoraInstaller VERBATIM)
