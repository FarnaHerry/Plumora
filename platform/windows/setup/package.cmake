cmake_minimum_required(VERSION 3.24)
file(READ "${config}/installer.json" metadata)
string(JSON wix GET "${metadata}" wix)
string(JSON bootstrapper GET "${metadata}" installer)
string(JSON component GET "${metadata}" installComponent)

# Use fresh staging directories, even on incremental builds.
file(REAL_PATH "." root)
string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef stage_id)
set(stage "${root}/staging-${stage_id}")
function(run)
    execute_process(COMMAND ${ARGV} COMMAND_ERROR_IS_FATAL ANY)
endfunction()
run("${CMAKE_COMMAND}" --install "${build}" --config "${config}"
    --component Plumora --prefix "${stage}/app")
run("${CMAKE_COMMAND}" --install "${build}" --config "${config}"
    --component "${component}" --prefix "${stage}/installer")
get_filename_component(installer_name "${bootstrapper}" NAME_WE)
foreach(icon IN ITEMS bamboo check folder)
    if(NOT EXISTS "${stage}/installer/${installer_name}.resources/huxerui/ink/images/${icon}.huxv")
        message(FATAL_ERROR "Missing Ink installer icon ${icon}")
    endif()
endforeach()
run("${CMAKE_COMMAND}" "-DHUXERUI_WIX_PAYLOAD_DIRECTORY=${stage}/installer"
    "-DHUXERUI_WIX_PAYLOAD_EXECUTABLE=${bootstrapper}"
    "-DHUXERUI_WIX_PAYLOAD_OUTPUT=${stage}/payloads.wxs" -P "${payloads}")
run("${wix}" build Package.wxs OpenWith.wxs -arch x64 -bindpath "Application=${stage}/app"
    -bindpath "Project=${root}" -out "${stage}/Plumora.msi")
run("${wix}" build Bundle.wxs "${stage}/payloads.wxs" -arch x64
    -bindpath "Installer=${stage}/installer" -bindpath "Package=${stage}"
    -bindpath "Project=${root}" -out "${stage}/Plumora-windows-x64-Setup.exe")
file(COPY_FILE "${stage}/Plumora-windows-x64-Setup.exe" "${build}/Plumora-windows-x64-Setup.exe")
file(COPY_FILE "${stage}/Plumora.msi" "${root}/${config}/Plumora.msi")
file(REMOVE_RECURSE "${stage}")
