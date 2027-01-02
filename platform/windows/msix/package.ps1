# Build an unsigned Store candidate from a clean component install.
param(
    [Parameter(Mandatory)][string]$BuildDir,
    [Parameter(Mandatory)][ValidateSet('Release')][string]$Config,
    [Parameter(Mandatory)][version]$Version
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..\..\..").Path
$bin = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Windows Kits\10\bin'
$sdk = Get-ChildItem -LiteralPath $bin -Directory |
    Where-Object { $_.Name -match '^10\.0\.\d+\.0$' -and (Test-Path "$_\x64\makeappx.exe") } |
    Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
if (!$sdk) { throw 'Install the Windows SDK with x64 MakeAppx and mt.exe.' }
$tools = Join-Path $sdk.FullName 'x64'

# Partner Center reserves the last part and requires a positive major, even before 1.0.
if ($Version.Major -ge 65535 -or $Version.Minor -gt 65535 -or $Version.Build -lt 0 -or $Version.Build -gt 65535) {
    throw "Version outside the Store range: $Version"
}
[xml]$manifest = Get-Content -LiteralPath "$PSScriptRoot\AppxManifest.xml" -Encoding UTF8 -Raw
$identity = $manifest.Package.Identity
$identity.Version = "$($Version.Major + 1).$($Version.Minor).$($Version.Build).0"
if ($env:PLUMORA_STORE_NAME) { $identity.Name = $env:PLUMORA_STORE_NAME }
if ($env:PLUMORA_STORE_PUBLISHER) { $identity.Publisher = $env:PLUMORA_STORE_PUBLISHER }
if ($env:PLUMORA_STORE_PUBLISHER_DISPLAY) {
    $manifest.Package.Properties.PublisherDisplayName = $env:PLUMORA_STORE_PUBLISHER_DISPLAY
}
Write-Host "Confirm with Partner Center before submission: $($identity.Name), $($identity.Publisher), $($manifest.Package.Properties.PublisherDisplayName), $($identity.Version)"

Add-Type -AssemblyName System.Drawing
function Write-StoreLogos([string]$Destination) {
    $sizes = @{ StoreLogo = 50; Square44x44Logo = 44; Square150x150Logo = 150 }
    [void][IO.Directory]::CreateDirectory($Destination)
    $source = [Drawing.Image]::FromFile("$root\assets\plumora.png")
    try {
        foreach ($entry in $sizes.GetEnumerator()) {
            $size = $entry.Value
            $image = [Drawing.Bitmap]::new($size, $size)
            $graphics = [Drawing.Graphics]::FromImage($image)
            try {
                $graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
                $graphics.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::Half
                $graphics.DrawImage($source, 0, 0, $size, $size)
                $image.Save("$Destination\$($entry.Key).png", [Drawing.Imaging.ImageFormat]::Png)
            } finally {
                $graphics.Dispose()
                $image.Dispose()
            }
        }
    } finally { $source.Dispose() }
}

$BuildDir = (Resolve-Path -LiteralPath $BuildDir).Path
$name = "Plumora-$Version-windows-x86_64.msix"
$work = Join-Path $BuildDir ("msix-" + [guid]::NewGuid().ToString('N'))
$payload = Join-Path $work 'payload'
[void](New-Item -ItemType Directory -Path $work)
try {
    cmake --install $BuildDir --config $Config --component Plumora --prefix $payload
    if ($LASTEXITCODE) { throw 'Store staging failed' }
    $manifest.Save("$payload\AppxManifest.xml")
    Write-StoreLogos "$payload\Assets"
    & "$tools\makeappx.exe" pack /d $payload /p "$work\$name"
    if ($LASTEXITCODE) { throw 'MakeAppx pack failed' }
    & "$tools\makeappx.exe" unpack /p "$work\$name" /d "$work\check"
    if ($LASTEXITCODE) { throw 'MakeAppx unpack failed' }
    & "$root\tests\msix.ps1" -Directory "$work\check" -Tools $tools -Version $Version -Expected $manifest
    Move-Item -LiteralPath "$work\$name" -Destination "$BuildDir\$name" -Force
    Get-FileHash -LiteralPath "$BuildDir\$name" -Algorithm SHA256 | Format-List
} finally {
    if ((Split-Path -Parent $work) -eq $BuildDir -and (Split-Path -Leaf $work) -match '^msix-[a-f0-9]{32}$') {
        Remove-Item -LiteralPath $work -Recurse -Force
    }
}
