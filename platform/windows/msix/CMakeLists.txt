find_program(powershell NAMES pwsh powershell REQUIRED)
add_custom_target(PlumoraMSIX
    COMMAND "${powershell}" -NoProfile -File "${CMAKE_CURRENT_SOURCE_DIR}/package.ps1"
        -BuildDir "${PROJECT_BINARY_DIR}" -Config "$<CONFIG>" -Version "${PROJECT_VERSION}"
    DEPENDS Plumora
    VERBATIM)
