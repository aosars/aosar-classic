# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# The previous checker can be renamed but cannot be overwritten. Keep
# every handle open until all six links and post-build checks complete.
param([string]$Source)
$ErrorActionPreference = 'Stop'
$image = Join-Path $PWD 'native/config/aosar_check_config.exe'
$bytes = [IO.File]::ReadAllBytes($Source)
$text = [Text.Encoding]::UTF8.GetString($bytes)
$invalid = $text.Replace('2500u, 1500u', '0u, 1500u')
if ($invalid -eq $text) { throw 'Missing timer fixture' }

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
} finally {
    foreach ($handle in $held) { $handle.Dispose() }
    [IO.File]::WriteAllBytes($Source, $bytes)
}
