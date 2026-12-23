# Phase 3 生产 staging 构建：产物输出到 bin-glass\，绝不触碰运行中的 bin\WGR.exe
# 用法：qmake WGRScreenInk-glass.pro && mingw32-make -f Makefile.Release
include(WGRScreenInk.pro)
DESTDIR = $$PWD/bin-glass
