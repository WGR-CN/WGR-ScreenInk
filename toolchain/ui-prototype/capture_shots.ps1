# Phase 6 prototype screenshot batch (fully offscreen, no desktop interaction).
# English-only comments: PS5.1 parses BOM-less files as ANSI.
# Matrix: 5 scenes x 2 themes + RinUI comparison page.
$ErrorActionPreference = 'Stop'
$proto  = 'D:\WGR-ScreenInk\toolchain\ui-prototype'
$qtBin  = 'D:\WGR-ScreenInk\toolchain\Qt\6.8.3\mingw_64\bin'
$mingw  = 'D:\WGR-ScreenInk\toolchain\Qt\Tools\mingw1310_64\bin'
$exe    = Join-Path $proto 'bin-prototype\proto_quickwidget.exe'
$shots  = Join-Path $proto 'shots'

$env:PATH = "$qtBin;$mingw;$env:PATH"
# Real windows platform + WA_DontShowOnScreen in the exe: the widget tree is
# fully realized (GPU blur included) but never mapped to any desktop.
# QT_QPA_PLATFORM=offscreen is NOT used: offscreen silently breaks
# MultiEffect/ShaderEffect rendering (empty blur nodes).
$env:QSG_RHI_BACKEND = 'd3d11'
$env:QT_QPA_FONTDIR  = 'C:\Windows\Fonts'

if (-not (Test-Path $shots)) { New-Item -ItemType Directory -Path $shots | Out-Null }

function Shoot($out, $scene, $extra) {
    if ($scene) { $env:WGR_SCENE = $scene } else { Remove-Item Env:WGR_SCENE -ErrorAction SilentlyContinue }
    $args_ = @('--shot', (Join-Path $shots $out)) + $extra
    $p = Start-Process -FilePath $exe -ArgumentList $args_ -Wait -PassThru
    Write-Host "$out exit=$($p.ExitCode)"
    if ($p.ExitCode -ne 0) { Write-Warning "FAILED: $out (exit $($p.ExitCode))" }
}

# light = default (bridge darkMode=false), dark = --dark
Shoot 'proto_main_light.png'    ''          @()
Shoot 'proto_main_dark.png'     ''          @('--dark')
Shoot 'proto_color_light.png'   'color'     @()
Shoot 'proto_color_dark.png'    'color'     @('--dark')
Shoot 'proto_brush_light.png'   'brush'     @()
Shoot 'proto_brush_dark.png'    'brush'     @('--dark')
Shoot 'proto_menu_light.png'    'menu'      @()
Shoot 'proto_menu_dark.png'     'menu'      @('--dark')
Shoot 'proto_settings_light.png' 'settings' @()
Shoot 'proto_settings_dark.png' 'settings'  @('--dark')
# RinUI vendored-wheel comparison page (single shot, current default theme)
Shoot 'proto_rinui.png'         ''          @('--qml','rinui_demo.qml')

Get-ChildItem $shots -Filter *.png | ForEach-Object { "$($_.Name) $($_.Length)" }
