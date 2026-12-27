# 构建 LumaInkGuard.exe（纯 Win32，无 Qt 依赖）
# 用法：在 PowerShell 中运行本脚本；默认输出到 ..\bin-m3\LumaInkGuard.exe
param(
    [string]$OutDir = ""
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($OutDir)) {
    $OutDir = Join-Path $root 'bin-m3'
}
$gxx = 'D:\WGR-ScreenInk\toolchain\Qt\Tools\mingw1310_64\bin\g++.exe'
if (-not (Test-Path -LiteralPath $gxx)) {
    throw "MinGW g++ not found: $gxx"
}
New-Item -ItemType Directory -Path $OutDir -Force | Out-Null
$env:PATH = 'D:\WGR-ScreenInk\toolchain\Qt\Tools\mingw1310_64\bin;' + $env:PATH
$src = Join-Path $PSScriptRoot 'LumaInkGuard.cpp'
$out = Join-Path $OutDir 'LumaInkGuard.exe'
& $gxx -std=c++17 -O2 -s -municode -mwindows -static $src -o $out -lshell32 -luser32 -ladvapi32
if ($LASTEXITCODE -ne 0) { throw "g++ failed: $LASTEXITCODE" }
$f = Get-Item -LiteralPath $out
"BUILT $($f.FullName) bytes=$($f.Length) md5=$((Get-FileHash -LiteralPath $out -Algorithm MD5).Hash)"