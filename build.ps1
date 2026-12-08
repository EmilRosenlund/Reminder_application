param([switch]$Clean)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot

if ($Clean -and (Test-Path "$root\build")) {
    Remove-Item "$root\build" -Recurse -Force
}

cmake -S $root -B "$root\build" -G "Visual Studio 17 2022" -A x64
cmake --build "$root\build" --config Release

$exe = "$root\build\Release\PersistentReminder.exe"
if (Test-Path $exe) {
    $size = [math]::Round((Get-Item $exe).Length / 1KB)
    Write-Host ""
    Write-Host "Built: $exe ($size KB)"
} else {
    throw "Build did not produce $exe"
}
