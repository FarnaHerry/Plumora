# Patch build-local copies of the native adapters only, even for a shared SDK.
function(plumora_drag_host platform)
    set(root "${huxerui_SOURCE_DIR}/platform/${platform}")
    set(out "${CMAKE_CURRENT_BINARY_DIR}/drag-host/${platform}")
    set(patches "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/drag-${platform}.patch")
    if(platform STREQUAL "windows")
        # Keep the first-present workaround separate until HuxerUI issue 268 is resolved.
        list(APPEND patches "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/first-frame-windows.patch")
        configure_file("${PROJECT_SOURCE_DIR}/platform/windows/first_frame.h"
            "${out}/plumora_first_frame.h" COPYONLY)
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${patches})
    get_target_property(sources huxerui_core_objects SOURCES)
    foreach(name IN LISTS ARGN)
        if(NOT "${root}/${name}" IN_LIST sources)
            message(FATAL_ERROR "Review the HuxerUI drag adapter for ${platform}")
        endif()
        configure_file("${root}/${name}" "${out}/stage/${name}" COPYONLY)
    endforeach()
    execute_process(COMMAND "${GIT_EXECUTABLE}" apply --no-index --ignore-space-change ${patches}
        WORKING_DIRECTORY "${out}/stage" COMMAND_ERROR_IS_FATAL ANY)
    foreach(name IN LISTS ARGN)
        file(COPY_FILE "${out}/stage/${name}" "${out}/${name}" ONLY_IF_DIFFERENT)
        list(REMOVE_ITEM sources "${root}/${name}")
        list(APPEND sources "${out}/${name}")
        set_source_files_properties("${out}/${name}" TARGET_DIRECTORY huxerui_core_objects
            PROPERTIES INCLUDE_DIRECTORIES "${root}")
    endforeach()
    set_property(TARGET huxerui_core_objects PROPERTY SOURCES "${sources}")
endfunction()

if(WIN32)
    plumora_drag_host(windows win32_file_drop.cpp win32_adapter.cpp)
elseif(APPLE AND NOT IOS)
    # The AppKit adapter also forwards Dock/Finder reopen events to Plumora.
    plumora_drag_host(macos appkit_adapter.mm)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    plumora_drag_host(linux linux_adapter.cpp)
endif()
