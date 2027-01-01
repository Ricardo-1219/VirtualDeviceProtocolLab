param(
    [Parameter(Mandatory = $true)][string]$InputDocx,
    [Parameter(Mandatory = $true)][string]$OutputDir,
    [int]$Dpi = 120
)

$ErrorActionPreference = "Stop"
$inputPath = (Resolve-Path -LiteralPath $InputDocx).Path
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
$outputPath = (Resolve-Path -LiteralPath $OutputDir).Path
$pdfPath = Join-Path $outputPath ([IO.Path]::GetFileNameWithoutExtension($inputPath) + ".pdf")

$word = $null
$document = $null
try {
    $word = New-Object -ComObject Word.Application
    $word.Visible = $false
    $word.DisplayAlerts = 0
    $document = $word.Documents.Open($inputPath, $false, $true, $false)
    $document.ExportAsFixedFormat($pdfPath, 17)
}
finally {
    if ($null -ne $document) {
        $document.Close($false)
        [void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($document)
    }
    if ($null -ne $word) {
        if ($word.Documents.Count -eq 0) {
            $word.Quit($false)
        }
        [void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($word)
    }
}

$pdftoppm = "C:\Users\33610\.cache\codex-runtimes\codex-primary-runtime\dependencies\native\poppler\Library\bin\pdftoppm.exe"
& $pdftoppm -png -r $Dpi $pdfPath (Join-Path $outputPath "page")
Get-ChildItem -LiteralPath $outputPath -File | Select-Object Name, Length
