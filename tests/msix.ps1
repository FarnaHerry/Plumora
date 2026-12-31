# Inspect MakeAppx's unpacked output, including the embedded Win32 manifest.
param(
    [Parameter(Mandatory)][string]$Directory,
    [Parameter(Mandatory)][string]$Tools,
    [Parameter(Mandatory)][version]$Version,
    [Parameter(Mandatory)][xml]$Expected
)
$ErrorActionPreference = 'Stop'
[xml]$xml = Get-Content -LiteralPath "$Directory\AppxManifest.xml" -Encoding UTF8 -Raw
$package = $xml.Package
$identity = $package.Identity
$app = $package.Applications.Application
if ($identity.Name -cne $Expected.Package.Identity.Name -or
    $identity.Publisher -cne $Expected.Package.Identity.Publisher -or
    $package.Properties.PublisherDisplayName -cne $Expected.Package.Properties.PublisherDisplayName -or
    $identity.Version -cne "$($Version.Major + 1).$($Version.Minor).$($Version.Build).0" -or
    $identity.ProcessorArchitecture -ne 'x64' -or $app.Executable -ne 'Plumora.exe' -or
    $app.EntryPoint -ne 'Windows.FullTrustApplication' -or
    ($package.Resources.Resource.Language -join ',') -ne 'en-US,zh-CN' -or
    ($package.Capabilities.ChildNodes.Name -join ',') -cne 'runFullTrust') {
    throw 'Unexpected package identity, application, language or capability'
}
$types = $app.Extensions.Extension.FileTypeAssociation.SupportedFileTypes.FileType
if (Compare-Object $types '.txt','.md','.markdown','.log','.ini','.cfg','.json','.yaml','.yml','.csv') {
    throw 'Unexpected Open With file types'
}
foreach ($file in 'Plumora.resources\huxerui\resources.bin', 'licenses\LICENSE', 'licenses\THIRD_PARTY.md',
                  'licenses\HuxerUI.txt', 'licenses\Ink.txt', 'licenses\MD4C.txt') {
    if (!(Get-Item -LiteralPath "$Directory\$file").Length) { throw "Missing or empty $file" }
}
$extra = Get-ChildItem -LiteralPath $Directory -Recurse -File | Where-Object {
    $_.Name -match '\.(exe|dll|msi|ps1|pdb|cmd|bat)$|^DesktopUpdater.txt$' -and $_.FullName -ne "$Directory\Plumora.exe"
}
if ($extra) { throw "Unexpected executable, script or updater files: $extra" }

$exe = "$Directory\Plumora.exe"
$image = [IO.File]::ReadAllBytes($exe)
$machine = [BitConverter]::ToUInt16($image, [BitConverter]::ToInt32($image, 0x3c) + 4)
$ascii = [Text.Encoding]::ASCII.GetString($image)
if ($machine -ne 0x8664 -or (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion -ne $Version.ToString() -or
    !$ascii.Contains('ms-windows-store://downloadsandupdates') -or $ascii.Contains('windows-x64.json') -or
    $ascii -match '(MSVCP|VCRUNTIME)\d+[^.]{0,8}\.dll') {
    throw 'Expected the matching self-contained x64 Store executable without DesktopUpdater'
}
& "$Tools\mt.exe" -nologo "-inputresource:$exe;#1" "-out:$Directory\embedded.xml"
if ($LASTEXITCODE) { throw 'Failed to extract the application manifest' }
[xml]$embedded = Get-Content -LiteralPath "$Directory\embedded.xml" -Raw
if ($embedded.assembly.application.windowsSettings.dpiAwareness.InnerText -ne 'PerMonitorV2') {
    throw 'Missing PerMonitorV2 declaration'
}
Add-Type -AssemblyName System.Drawing
foreach ($size in 44, 50, 150) {
    $logo = if ($size -eq 50) { 'StoreLogo' } else { "Square$($size)x$($size)Logo" }
    $icon = [Drawing.Image]::FromFile("$Directory\Assets\$logo.png")
    try {
        if ($icon.Width -ne $size -or $icon.Height -ne $size -or $icon.RawFormat.Guid -ne [Drawing.Imaging.ImageFormat]::Png.Guid) {
            throw "Invalid $logo"
        }
    } finally { $icon.Dispose() }
}
Write-Host "MSIX checks passed for $($identity.Name) $($identity.Version)"
