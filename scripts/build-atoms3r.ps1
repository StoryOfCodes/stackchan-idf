# Builds the AtomS3R + Atomic Voice Base firmware (BOARD=atoms3r) with EIM ESP-IDF v5.5.5.
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File scripts\build-atoms3r.ps1 [extra idf.py args, default: build]
$ErrorActionPreference = 'Stop'
$defaults = 'sdkconfig.defaults;sdkconfig.defaults.esp32s3;sdkconfig.defaults.atoms3r'
if (Test-Path (Join-Path (Split-Path $PSScriptRoot -Parent) 'sdkconfig.defaults.local')) { $defaults += ';sdkconfig.defaults.local' }
[string[]]$a = @($args)
if ($a.Count -eq 0) { $a = @('build') }
& (Join-Path $PSScriptRoot 'idf.ps1') -B build-atoms3r "-DSDKCONFIG=build-atoms3r/sdkconfig" "-DSDKCONFIG_DEFAULTS=$defaults" @a
exit $LASTEXITCODE
