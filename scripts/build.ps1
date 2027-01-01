param(
    [ValidateSet("Release", "Debug")][string]$Configuration = "Release",
    [switch]$Clean
)

$ErrorActionPreference = "Stop"
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$asciiLink = "C:\qtlab_src_link"

if (-not (Test-Path -LiteralPath $asciiLink)) {
    New-Item -ItemType Junction -Path $asciiLink -Target $projectRoot | Out-Null
}

$qtRoot = "D:\QT\6.11.2\mingw_64"
$mingwRoot = "D:\QT\Tools\mingw1310_64"
$ninjaRoot = "D:\QT\Tools\Ninja"
$cmake = "D:\QT\Tools\CMake_64\bin\cmake.exe"
$ctest = "D:\QT\Tools\CMake_64\bin\ctest.exe"
$buildDirectory = Join-Path $asciiLink ("build-qt-" + $Configuration.ToLowerInvariant())

$env:PATH = "$qtRoot\bin;$mingwRoot\bin;$ninjaRoot;$env:PATH"

if ($Clean -and (Test-Path -LiteralPath $buildDirectory)) {
    $resolvedBuild = (Resolve-Path -LiteralPath $buildDirectory).Path
    if (-not $resolvedBuild.StartsWith($asciiLink, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "拒绝清理 ASCII 联接之外的目录：$resolvedBuild"
    }
    Remove-Item -LiteralPath $resolvedBuild -Recurse -Force
}

& $cmake -S $asciiLink -B $buildDirectory -G Ninja `
    "-DCMAKE_BUILD_TYPE=$Configuration" `
    "-DCMAKE_PREFIX_PATH=$qtRoot"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $cmake --build $buildDirectory
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $ctest --test-dir $buildDirectory --output-on-failure
exit $LASTEXITCODE
