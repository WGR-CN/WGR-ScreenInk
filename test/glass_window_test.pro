# WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
# Phase 2 独立测试：真实桌面上的 GPU 液态玻璃窗口
#   不接入生产 WGR.exe；不修改 WGRScreenInk.pro；产物在 test/build-glasswin/
# 模式：无参=交互面板 | --probe=排除机制探测 | --verify=全自动 10 项验收（约 40 秒）
QT += core gui widgets openglwidgets
TEMPLATE = app
CONFIG += console c++17
CONFIG -= app_bundle
TARGET = glass_window_test
DESTDIR = build-glasswin
OBJECTS_DIR = build-glasswin/obj
MOC_DIR = build-glasswin/moc
RCC_DIR = build-glasswin/rcc

SOURCES += glass_window_test_main.cpp \
    ../src/glass/GlassRenderer.cpp \
    ../src/glass/GlassShaderManager.cpp \
    ../src/glass/BackdropSource.cpp \
    ../src/glass/GlassBackdropWindow.cpp

HEADERS += ../src/glass/GlassConfig.h \
    ../src/glass/GlassRenderer.h \
    ../src/glass/GlassShaderManager.h \
    ../src/glass/BackdropSource.h \
    ../src/glass/GlassBackdropWindow.h

RESOURCES += ../src/glass/glass_shaders.qrc
LIBS += -lgdi32 -luser32 -lwinmm
