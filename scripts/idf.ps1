# SPDX-FileCopyrightText: 2026 <copyright holders>
# SPDX-License-Identifier: MIT
# Runs idf.py inside the EIM-provided ESP-IDF v5.5.5 environment.
# Usage (from any shell):  powershell -NoProfile -ExecutionPolicy Bypass -File tools\idf.ps1 build
# Clears MSYS/Git-Bash variables that make ESP-IDF refuse to run.
$ErrorActionPreference = 'Stop'
Remove-Item Env:MSYSTEM -ErrorAction SilentlyContinue
Remove-Item Env:MSYSTEM_PREFIX -ErrorAction SilentlyContinue
Remove-Item Env:MINGW_PREFIX -ErrorAction SilentlyContinue
. 'C:\Espressif\tools\Microsoft.v5.5.5.PowerShell_profile.ps1' *> $null
Set-Location (Split-Path $PSScriptRoot -Parent)
& idf.py @args
exit $LASTEXITCODE
