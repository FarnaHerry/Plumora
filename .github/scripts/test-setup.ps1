# Exercise only on a disposable GitHub-hosted Windows runner.
$ErrorActionPreference = 'Stop'
if ($env:SETUP_TEST_ENVIRONMENT -ne 'github-hosted' -or $env:RUNNER_OS -ne 'Windows') {
    throw 'This test installs a machine-wide application. Run it on the Windows CI runner.'
}
$version = (Get-Item .\dist\Plumora.exe).VersionInfo.ProductVersion
$setup = (Resolve-Path -LiteralPath ".\Plumora-$version-windows-x86_64.exe").Path
if ($version -notmatch '^\d+\.\d+\.\d+$' -or (Get-Item $setup).VersionInfo.ProductVersion -ne $version) {
    throw "Expected a matching program and installer version, got program $version"
}
if ($env:GITHUB_REF_TYPE -eq 'tag' -and $env:GITHUB_REF_NAME -ne "v$version") {
    throw "Version $version does not match $env:GITHUB_REF_NAME"
}
$root = Join-Path $env:ProgramFiles 'Plumora'
$command = 'HKLM:\SOFTWARE\Classes\dev.farna.Plumora.Installed.Text\shell\open\command'
$application = 'HKLM:\SOFTWARE\Classes\Applications\Plumora.exe'
$metadata = 'HKLM:\SOFTWARE\Classes\dev.farna.Plumora.Installed.Text\Application'
if ((Test-Path $root) -or (Test-Path $command)) { throw 'Expected a clean runner' }
function Invoke-PlumoraSetup([string]$Action) {
    $process = Start-Process -FilePath $setup -WindowStyle Hidden -PassThru -Wait -ArgumentList @(
        "/$Action", '/quiet', '/norestart', '/log', "$Action.log"
    )
    if ($process.ExitCode -ne 0) {
        Get-Content "$Action.log" -Tail 40 -ErrorAction SilentlyContinue
        throw "$Action failed with exit code $($process.ExitCode)"
    }
}
Invoke-PlumoraSetup install
try {
    # Exercise actual file recovery and the registered destination on repair.
    Remove-Item -LiteralPath (Join-Path $root 'Plumora.resources\huxerui\ink\images\save.huxv')
    Invoke-PlumoraSetup repair
    foreach ($file in 'Plumora.exe', 'Plumora.resources\huxerui\resources.bin',
                      'Plumora.resources\huxerui\ink\images\settings.huxv',
                      'Plumora.resources\huxerui\ink\images\save.huxv',
                      'Plumora.resources\huxerui\ink\images\undo.huxv', 'licenses\LICENSE') {
        $installed = (Get-FileHash (Join-Path $root $file)).Hash
        if ($installed -ne (Get-FileHash (Join-Path dist $file)).Hash) { throw "Unexpected $file" }
    }
    if ((Get-Item $command).GetValue('') -ne ('"{0}\Plumora.exe" "%1"' -f $root)) {
        throw 'Missing Open With command'
    }
    if ((Get-Item $application).GetValue('FriendlyAppName') -cne 'Plumora' -or
        (Get-Item $metadata).GetValue('ApplicationName') -cne 'Plumora' -or
        (Get-Item "$application\shell\open\command").GetValue('') -ne (Get-Item $command).GetValue('') -or
        (Get-Item "$application\SupportedTypes").GetValueNames() -notcontains '.txt') {
        throw 'Incorrect Open With metadata'
    }
} finally {
    Invoke-PlumoraSetup uninstall
}
if ((Test-Path "$root\Plumora.exe") -or (Test-Path $command)) { throw 'Incomplete uninstall' }
if ((Test-Path $metadata) -or (Test-Path $application)) { throw 'Stale Open With registration' }
