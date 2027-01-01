param(
    [int]$Port = 5065,
    [string]$OutputDirectory
)

$ErrorActionPreference = "Stop"
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if ([string]::IsNullOrWhiteSpace($OutputDirectory)) {
    $OutputDirectory = Join-Path $projectRoot "evidence\demo-run"
}
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
$executable = Join-Path $projectRoot "build-qt-release\bin\device_lab.exe"
if (-not (Test-Path -LiteralPath $executable)) {
    throw "未找到 Release 程序，请先运行 scripts\build.ps1"
}

$env:PATH = "D:\QT\6.11.2\mingw_64\bin;$env:PATH"
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null

& $executable `
    --port $Port `
    --data-dir (Join-Path $OutputDirectory "data") `
    --simulator-log-dir (Join-Path $OutputDirectory "simulator-logs") `
    --auto-demo $OutputDirectory
exit $LASTEXITCODE
