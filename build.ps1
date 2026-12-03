<#
.SYNOPSIS
    Builds Digger for Macintosh 68k inside the Retro68 Docker image.

.PARAMETER Image
    Docker image providing the Retro68 toolchain.

.PARAMETER BuildDir
    Build output directory, relative to the project root.

.PARAMETER Clean
    Remove the build directory before configuring.

.PARAMETER AudioDiagnostics
    Build the separate audio diagnostic disk image.

.EXAMPLE
    .\build.ps1 -Clean
#>
[CmdletBinding()]
param(
    [string]$Image = $(if ($env:DOCKER_IMAGE) { $env:DOCKER_IMAGE } else { 'ghcr.io/autc04/retro68' }),
    [string]$BuildDir = $env:BUILD_DIR,
    [switch]$Clean,
    [switch]$AudioDiagnostics
)

$ErrorActionPreference = 'Stop'

$projectDir = $PSScriptRoot
$cleanFlag = if ($Clean) { '1' } else { '0' }
$audioDiagFlag = if ($AudioDiagnostics) { 'ON' } else { 'OFF' }
$diskName = if ($AudioDiagnostics) { 'DiggerMac-AudioDiag.dsk' } else { 'DiggerMac.dsk' }
if (-not $BuildDir) {
    $BuildDir = if ($AudioDiagnostics) { 'build-audio-diag' } else { 'build-retro68' }
}

$script = @'
set -euo pipefail
cd /src
if [ "${CLEAN}" = "1" ]; then rm -rf "${BUILD_DIR}"; fi
cmake -S . -B "${BUILD_DIR}" \
  -DDIGGER_AUDIO_DIAGNOSTICS="${AUDIO_DIAG}" \
  -DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/m68k-apple-macos/cmake/retro68.toolchain.cmake
cmake --build "${BUILD_DIR}"
test -f "${BUILD_DIR}/Digger.bin"
test -f "${BUILD_DIR}/${DISK_NAME}"
'@ -replace "`r", ''

# Compiler diagnostics go to stderr; only the exit code decides success.
$ErrorActionPreference = 'Continue'
docker run --rm `
    -v "${projectDir}:/src" `
    -e "BUILD_DIR=$BuildDir" `
    -e "CLEAN=$cleanFlag" `
    -e "AUDIO_DIAG=$audioDiagFlag" `
    -e "DISK_NAME=$diskName" `
    $Image /bin/bash -c $script 2>&1 | ForEach-Object { "$_" }
$exitCode = $LASTEXITCODE
$ErrorActionPreference = 'Stop'

if ($exitCode -ne 0) {
    throw "Build failed with exit code $exitCode"
}

Write-Host "Build complete: $BuildDir/$diskName"
