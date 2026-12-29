$ErrorActionPreference = 'Stop'

$root = $PSScriptRoot
$mode = 'auto'
$forward = @()

for ($i = 0; $i -lt $args.Count; $i++) {
    if ($i -eq 0 -and $args[$i] -in @('-Release', '--release')) {
        $mode = 'release'
    } elseif ($i -eq 0 -and $args[$i] -in @('-Debug', '--debug')) {
        $mode = 'debug'
    } else {
        $forward += $args[$i]
    }
}

$cache = Join-Path $root 'build\CMakeCache.txt'
$buildIsDebug = (Test-Path -LiteralPath $cache) -and [bool](Select-String -LiteralPath $cache -Pattern '^CMAKE_BUILD_TYPE:STRING=Debug$' -Quiet)

$relative = switch ($mode) {
    'release' {
        @(
            'build\Release\Plumora.exe',
            'build\RelWithDebInfo\Plumora.exe'
        ) + $(if (-not $buildIsDebug) { @('build\Plumora.exe') } else { @() }) + @(
            'dist\Plumora.exe'
        )
    }
    'debug' {
        @(
            'build-debug\Debug\Plumora.exe',
            'build-debug\Plumora.exe',
            'build\Debug\Plumora.exe'
        ) + $(if ($buildIsDebug) { @('build\Plumora.exe') } else { @() })
    }
    default {
        @(
            'build\Release\Plumora.exe',
            'build\RelWithDebInfo\Plumora.exe',
            'build\Debug\Plumora.exe',
            'build\Plumora.exe',
            'build-debug\Debug\Plumora.exe',
            'build-debug\Plumora.exe',
            'dist\Plumora.exe'
        )
    }
}

$selected = $relative |
    ForEach-Object { Join-Path $root $_ } |
    Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } |
    ForEach-Object { Get-Item -LiteralPath $_ } |
    Sort-Object LastWriteTimeUtc -Descending |
    Select-Object -First 1

if (-not $selected) {
    [Console]::Error.WriteLine("Compiled Plumora.exe not found ($mode). Build it first:")
    [Console]::Error.WriteLine('  cmake -S . -B build')
    [Console]::Error.WriteLine('  cmake --build build --config Release --target Plumora --parallel 3')
    exit 1
}

& $selected.FullName @forward
if ($null -ne $LASTEXITCODE) {
    exit $LASTEXITCODE
}
