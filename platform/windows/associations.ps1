[CmdletBinding()]
param(
    [string]$Executable,
    [switch]$Unregister
)

$ErrorActionPreference = 'Stop'
if (-not $Executable) {
    $Executable = Join-Path $PSScriptRoot 'Plumora.exe'
    if (-not (Test-Path -LiteralPath $Executable)) {
        $Executable = Join-Path $PSScriptRoot '..\..\build\Release\Plumora.exe'
    }
}
$Executable = [IO.Path]::GetFullPath($Executable)
if (-not $Unregister -and -not (Test-Path -LiteralPath $Executable -PathType Leaf)) {
    throw "Build Plumora first or supply -Executable. File not found: $Executable"
}

# Register alternatives only. Do not change UserChoice or any extension's default value.
$extensions = '.txt', '.md', '.markdown', '.log', '.ini', '.cfg', '.json', '.yaml', '.yml', '.csv'
$id = 'dev.farna.Plumora'
$progId = "$id.Text"
$prog = "Software\Classes\$progId"
$app = 'Software\Classes\Applications\Plumora.exe'
$cap = "Software\$id\Capabilities"
$command = '"{0}" "%1"' -f $Executable
$icon = '"{0}",0' -f $Executable
$hkcu = [Microsoft.Win32.Registry]::CurrentUser

foreach ($path in @($app, $prog)) {
    $existing = [Microsoft.Win32.Registry]::GetValue("HKEY_CURRENT_USER\$path\shell\open\command", '', $null)
    if ($existing -and $existing -ne $command) {
        throw "Another copy is registered at $path. Unregister it from its original location first."
    }
}

function Update-PlumoraValue([string]$Path, [string]$Name, [string]$Value) {
    if ($Unregister) {
        $key = $hkcu.OpenSubKey($Path, $true)
        if (-not $key) { return }
        try {
            if ($key.GetValue($Name) -eq $Value) { $key.DeleteValue($Name, $false) }
        } finally { $key.Dispose() }
    } else {
        $key = $hkcu.CreateSubKey($Path)
        try { $key.SetValue($Name, $Value, [Microsoft.Win32.RegistryValueKind]::String) }
        finally { $key.Dispose() }
    }
}

Update-PlumoraValue $prog '' 'Plumora Text Document'
Update-PlumoraValue $prog 'FriendlyAppName' 'Plumora'
Update-PlumoraValue "$prog\Application" 'ApplicationName' 'Plumora'
Update-PlumoraValue "$prog\Application" 'ApplicationIcon' $icon
Update-PlumoraValue $app 'FriendlyAppName' 'Plumora'
foreach ($path in @($app, $prog)) {
    Update-PlumoraValue "$path\DefaultIcon" '' $icon
    Update-PlumoraValue "$path\shell\open\command" '' $command
}
Update-PlumoraValue $cap 'ApplicationName' 'Plumora'
Update-PlumoraValue $cap 'ApplicationDescription' 'Plumora UTF-8 text editor'
Update-PlumoraValue $cap 'ApplicationIcon' $icon
foreach ($ext in $extensions) {
    Update-PlumoraValue "$app\SupportedTypes" $ext ''
    Update-PlumoraValue "$cap\FileAssociations" $ext $progId
    Update-PlumoraValue "Software\Classes\$ext\OpenWithProgids" $progId ''
}
Update-PlumoraValue 'Software\RegisteredApplications' $id $cap

if ($Unregister) {
    # Only prune empty, app-owned keys. Leave shared extension keys intact.
    foreach ($path in @($app, $prog)) {
        foreach ($suffix in @('\shell\open\command', '\shell\open', '\shell', '\Application', '\DefaultIcon', '\SupportedTypes', '')) {
            $key = $hkcu.OpenSubKey("$path$suffix")
            if (-not $key) { continue }
            $empty = $key.SubKeyCount -eq 0 -and $key.ValueCount -eq 0
            $key.Dispose()
            if ($empty) { $hkcu.DeleteSubKey("$path$suffix", $false) }
        }
    }
    foreach ($path in @("$cap\FileAssociations", $cap, "Software\$id")) {
        $key = $hkcu.OpenSubKey($path)
        if (-not $key) { continue }
        $empty = $key.SubKeyCount -eq 0 -and $key.ValueCount -eq 0
        $key.Dispose()
        if ($empty) { $hkcu.DeleteSubKey($path, $false) }
    }
}
if (-not ('Plumora.Shell' -as [type])) {
    Add-Type -Namespace Plumora -Name Shell -MemberDefinition @'
        [System.Runtime.InteropServices.DllImport("shell32.dll")]
        public static extern void SHChangeNotify(int eventId, uint flags, System.IntPtr item1, System.IntPtr item2);
'@
}
[Plumora.Shell]::SHChangeNotify(0x08000000, 0, [IntPtr]::Zero, [IntPtr]::Zero)
