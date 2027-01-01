param(
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path

if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot "build.ps1") -Configuration Release
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$buildBin = Join-Path $projectRoot "build-qt-release\bin"
$deliverables = Join-Path $projectRoot "deliverables"
$releaseName = "设备通信模拟器与协议测试平台-Windows-x64-Release"
$releaseRoot = Join-Path $deliverables $releaseName
$archive = Join-Path $deliverables ($releaseName + ".zip")
$windeployqt = "D:\QT\6.11.2\mingw_64\bin\windeployqt.exe"

if (-not (Test-Path -LiteralPath (Join-Path $buildBin "device_lab.exe"))) {
    throw "未找到 Release 主程序：$buildBin\device_lab.exe"
}

New-Item -ItemType Directory -Force -Path $deliverables | Out-Null
if (Test-Path -LiteralPath $releaseRoot) {
    $resolvedRelease = (Resolve-Path -LiteralPath $releaseRoot).Path
    if (-not $resolvedRelease.StartsWith($deliverables, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "拒绝清理交付目录之外的路径：$resolvedRelease"
    }
    Remove-Item -LiteralPath $resolvedRelease -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $releaseRoot | Out-Null

Copy-Item -LiteralPath (Join-Path $buildBin "device_lab.exe") -Destination $releaseRoot
Copy-Item -LiteralPath (Join-Path $buildBin "device_simulator.exe") -Destination $releaseRoot
Copy-Item -LiteralPath (Join-Path $projectRoot "packaging\README-运行说明.txt") `
    -Destination (Join-Path $releaseRoot "README-运行说明.txt")
Copy-Item -LiteralPath (Join-Path $projectRoot "docs\protocol.md") `
    -Destination (Join-Path $releaseRoot "通信协议.md")

$env:PATH = "D:\QT\6.11.2\mingw_64\bin;D:\QT\Tools\mingw1310_64\bin;$env:PATH"
& $windeployqt --release --compiler-runtime --no-translations --dir $releaseRoot `
    (Join-Path $releaseRoot "device_lab.exe")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (Test-Path -LiteralPath $archive) {
    Remove-Item -LiteralPath $archive -Force
}
Compress-Archive -Path (Join-Path $releaseRoot "*") -DestinationPath $archive -CompressionLevel Optimal
Write-Host "Release 目录：$releaseRoot"
Write-Host "Release 压缩包：$archive"
