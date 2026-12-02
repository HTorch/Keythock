param(
    [string]$CMake = "",
    [ValidateSet("x64", "x86")][string]$Architecture = "x64"
)
$ErrorActionPreference = "Stop"
$project = Split-Path -Parent $PSScriptRoot
if (-not $CMake) {
    $found = Get-Command cmake -ErrorAction SilentlyContinue
    if ($found) { $CMake = $found.Source }
    else { $CMake = "C:\Program Files (x86)\Microsoft Visual Studio\2019\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" }
}
if (-not (Test-Path -LiteralPath $CMake -PathType Leaf)) { throw "CMake not found. Pass -CMake with its full executable path." }
$ctest = Join-Path (Split-Path -Parent $CMake) "ctest.exe"
$build = Join-Path $project "build\client-$Architecture"
$platform = if ($Architecture -eq "x64") { "x64" } else { "Win32" }
function Assert-Success([string]$Action) { if ($LASTEXITCODE -ne 0) { throw "$Action failed ($LASTEXITCODE); no client was packaged." } }
& $CMake -S $project -B $build -G "Visual Studio 16 2019" -A $platform -T v142
Assert-Success "Configure"
& $CMake --build $build --config Release
Assert-Success "Build"
& $ctest --test-dir $build -C Release --output-on-failure
Assert-Success "Tests"
$keyboard = Join-Path $env:APPDATA "Mechvibes\soundpacks\keyboard\mv-3a137eb4382f4c63bc782fb72d3af5d7\config.json"
$mouse = Join-Path $env:APPDATA "Mechvibes\soundpacks\mouse\mv-8766755ac0114af6910846c956403ee4\config.json"
if ((Test-Path -LiteralPath $keyboard) -and (Test-Path -LiteralPath $mouse)) {
    & (Join-Path $build "Release\keythock_asset_tests.exe") $keyboard $mouse
    Assert-Success "Hayyoth fixture test"
}
$dist = Join-Path $project "dist"
New-Item -Path $dist -ItemType Directory -Force | Out-Null
$name = "Keythock-0.1.0-win-$Architecture-$(Get-Date -Format yyyyMMdd-HHmmss)"
$client = Join-Path $dist $name
$zip = "$client.zip"
if ((Test-Path -LiteralPath $client) -or (Test-Path -LiteralPath $zip)) { throw "Client output already exists; rerun in a moment." }
& $CMake --install $build --config Release --prefix $client
Assert-Success "Package installation"
New-Item -ItemType File -Path (Join-Path $client "portable.flag") | Out-Null
Compress-Archive -Path (Join-Path $client '*') -DestinationPath $zip -CompressionLevel Optimal
$hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash
Set-Content -LiteralPath "$zip.sha256" -Value "$hash  $name.zip" -Encoding ascii
Write-Host "Client: $(Join-Path $client 'Keythock.exe')"
Write-Host "ZIP:    $zip"
Write-Host "SHA256: $hash"
