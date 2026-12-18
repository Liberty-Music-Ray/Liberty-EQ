# Builds Liberty EQ and copies the plugin into the "VST" folder next to this "repo" folder.
# Run from anywhere:  powershell -ExecutionPolicy Bypass -File .\scripts\build_vst.ps1
# Optional offline SDK:  ... -Sdk C:\path\to\vst3sdk
param([string]$Sdk = "")
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
Push-Location $root
try {
    $cfg = @("-B", "build")
    if ($Sdk -ne "") { $cfg += "-DFETCHCONTENT_SOURCE_DIR_VST3SDK=$Sdk" }
    cmake @cfg
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }
    cmake --build build --config Release --target LibertyEQ
    if ($LASTEXITCODE -ne 0) { throw "build failed" }
    $built = Join-Path $root "build\VST3\Release\LibertyEQ.vst3"
    $dest = Join-Path (Split-Path $root -Parent) "VST\LibertyEQ.vst3"
    if (Test-Path $dest) { Remove-Item $dest -Recurse -Force }
    Copy-Item $built $dest -Recurse
    Write-Host "Done. Plugin copied to $dest"
} finally { Pop-Location }
