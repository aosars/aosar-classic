# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# The previous checker can be renamed but cannot be overwritten. Keep
# every handle open through the checker and test executable links.
param([string]$Source)
$ErrorActionPreference = 'Stop'
$image = Join-Path $PWD 'native/config/aosar_check_config.exe'
$bytes = [IO.File]::ReadAllBytes($Source)
$text = [Text.Encoding]::UTF8.GetString($bytes)
$invalid = $text.Replace('2500u, 1500u', '0u, 1500u')
if ($invalid -eq $text) { throw 'Missing timer fixture' }

# A reader without delete sharing blocks even a rename. Release it only
# when the first attempt has failed, independent of CMake's retry interval.
$fixture = Join-Path $PWD 'native/retire-test.exe'
$script = Join-Path $PSScriptRoot '../../../config/retire_checker.cmake'
[IO.File]::WriteAllBytes($fixture, $bytes)
$reader = [IO.File]::Open($fixture, 'Open', 'Read', 'Read')
try {
    $retried = $false
    cmake "-Dchecker=$fixture" -P $script | ForEach-Object {
        if ($_ -match 'Retrying executable rename') {
            $retried = $true
            $reader.Dispose()
        }
    }
    if (($LASTEXITCODE -ne 0) -or !$retried -or (Test-Path -LiteralPath $fixture)) {
        throw 'Expected a successful rename after releasing the reader'
    }
} finally {
    $reader.Dispose()
}

$held = [Collections.Generic.List[IDisposable]]::new()
try {
    foreach ($bad in $true, $false, $true, $false, $true, $false) {
        $held.Add([IO.File]::Open($image, 'Open', 'Read', 'Read, Delete'))
        if ($bad) {
            [IO.File]::WriteAllBytes($Source, [Text.Encoding]::UTF8.GetBytes($invalid))
        } else {
            [IO.File]::WriteAllBytes($Source, $bytes)
        }
        $log = cmake --build native --target aosar_check_config
        $rc = $LASTEXITCODE
        if (!($log -match 'Linking C executable config') -or
            ($bad -and (($rc -eq 0) -or !($log -match 'Invalid native Dem configuration'))) -or
            (!$bad -and ($rc -ne 0))) {
            throw "Unexpected checker result ($rc) $log"
        }
    }

    # The last restored event table also forces the native test to relink.
    $app = Join-Path $PWD 'native/dem_binding.exe'
    $held.Add([IO.File]::Open($app, 'Open', 'Read', 'Read, Delete'))
    $log = cmake --build native --target dem_binding
    if (($LASTEXITCODE -ne 0) -or !($log -match 'Linking C executable dem_binding')) {
        throw "Unexpected test link result $log"
    }
} finally {
    foreach ($handle in $held) { $handle.Dispose() }
    [IO.File]::WriteAllBytes($Source, $bytes)
}
