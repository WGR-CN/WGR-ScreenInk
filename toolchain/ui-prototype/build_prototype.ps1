# Phase 6 UI prototype build script (isolated from production).
# English-only comments: PS5.1 parses BOM-less files as ANSI.
param(
    [switch]$Shots,
    [switch]$Run
)

$ErrorActionPreference = 'Stop'
$proto   = 'D:\WGR-ScreenInk\toolchain\ui-prototype'
$qtBin   = 'D:\WGR-ScreenInk\toolchain\Qt\6.8.3\mingw_64\bin'
$mingw   = 'D:\WGR-ScreenInk\toolchain\Qt\Tools\mingw1310_64\bin'
$qmake   = Join-Path $qtBin 'qmake.exe'
$mingw32 = Join-Path $mingw 'mingw32-make.exe'

$env:PATH = "$qtBin;$mingw;$env:PATH"

if (-not (Test-Path $qmake)) { Write-Host "FATAL qmake missing: $qmake"; exit 5 }

Push-Location $proto
try {
    if (-not (Test-Path 'build-proto')) { New-Item -ItemType Directory -Path 'build-proto' | Out-Null }
    Push-Location 'build-proto'

    & $qmake ..\ui-prototype.pro -spec win32-g++ "CONFIG+=release"
    if ($LASTEXITCODE -ne 0) { Pop-Location; Pop-Location; exit 6 }

    & $mingw32 -j4
    if ($LASTEXITCODE -ne 0) { Pop-Location; Pop-Location; exit 7 }

    Pop-Location

    Write-Host '--- build ok, binaries:'
    Get-ChildItem (Join-Path $proto 'bin-prototype') | Format-Table Name, Length

    if ($Shots) {
        $env:QT_QPA_PLATFORM = 'offscreen'
        $env:QSG_RHI_BACKEND = 'd3d11'
        $shotExe = Join-Path $proto 'bin-prototype\proto_quickwindow.exe'
        $outDir  = Join-Path $proto 'shots'
        if (-not (Test-Path $outDir)) { New-Item -ItemType Directory -Path $outDir | Out-Null }
        Write-Host '--- capturing offscreen screenshots...'
        & $shotExe --shot (Join-Path $outDir 'proto_main_light.png')
        Write-Host "exit=$LASTEXITCODE"
        Remove-Item Env:QT_QPA_PLATFORM -ErrorAction SilentlyContinue
        Remove-Item Env:QSG_RHI_BACKEND -ErrorAction SilentlyContinue
    }

    if ($Run) {
        # Visible run is FORBIDDEN on the main desktop; use an isolated desktop
        # or skip. Default: not executed in this script unless explicitly asked.
        Write-Host 'Run requested - launch manually from an isolated desktop.'
    }
}
finally {
    Pop-Location
}
