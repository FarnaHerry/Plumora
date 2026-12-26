# HuxerUI 0.9.5 predates PR 259. Keep its installer-only changes together.
set(revision 39ae74ed442b5d3c028bef4e77e5ca01f702528f)
set(sdk "${CMAKE_CURRENT_BINARY_DIR}/sdk")
set(package tools/huxerui_cli/templates/platform/windows/app/package)
function(plumora_setup_source path digest)
    set(source "https://raw.githubusercontent.com/HuxerUI/HuxerUI/${revision}/${path}")
    if(PLUMORA_SETUP_SOURCE)
        set(source "file:///${PLUMORA_SETUP_SOURCE}/${path}")
    endif()
    file(DOWNLOAD "${source}" "${sdk}/${path}" EXPECTED_HASH "SHA256=${digest}" TLS_VERIFY ON)
endfunction()

plumora_setup_source("cmake/HuxerUIWindowsInstaller.cmake"
    7ef9a99ca77467c2164b16125e19d7f0bada448968cc44d5b0944beddc03fc7f)
plumora_setup_source("cmake/HuxerUIRuntimeDependencies.cmake"
    4e87b00042d71fa935e3aa29f4fa3893ffffc880fad50bc6555bf1e8f2da4a3d)
plumora_setup_source("include/huxerui/windows/installer.h"
    95311b75e9fc7f1edf3200dfeee5f56d697b1435be8c5ad14325d4f0aafca8f0)
plumora_setup_source("platform/windows/windows_installer.cpp"
    f0feb3818698b10b88d360f6b6bea24ea182dbca6dfb23eabfa312c39ee068d0)
plumora_setup_source("platform/windows/windows_installer_process.h"
    29f8b46d909f1142a4f45fcf927a59ad86f4dbdad9c0efcbe438ee85ba6310e3)
plumora_setup_source("${package}/Bundle.wxs.in"
    de94aabeebcc8cc6bb6590e1e81aa7471b773e6df9eb88faf06fc40b5ae61fa2)
plumora_setup_source("${package}/Package.wxs.in"
    52f0ce35cacc8adbd40b9ade1463aa2ef0614e5b5d5cd54927574d7320161930)
plumora_setup_source("${package}/src/app.cpp"
    5eb2272e71201469f256ba72c73b9bc8281026c3c255e2f03c2af480e0ce811d)
plumora_setup_source("${package}/resources/strings/common.properties"
    9063598b783ad59e46b73f4caff8f0c0a8447c10899c9f9692b90c335cb26cd5)
plumora_setup_source("${package}/resources/strings-zh/common.properties"
    609c7ca329198bdaab1e5b35f45000bfd3327d1480fafbd9ec182993a36e52bd)

include("${sdk}/cmake/HuxerUIRuntimeDependencies.cmake")
include("${sdk}/cmake/HuxerUIWindowsInstaller.cmake")
