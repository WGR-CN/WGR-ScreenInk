# WGR - Writing Glass Realtime（屏幕批注软件）
# 开发者：WGR | 许可证：GPL-3.0-or-later
QT       += core gui widgets openglwidgets
CONFIG   += c++17
TEMPLATE  = app
TARGET    = WGR

VERSION                = 1.0.0.0
QMAKE_TARGET_PRODUCT   = "WGR (Writing Glass Realtime)"
QMAKE_TARGET_COMPANY   = "WGR"
QMAKE_TARGET_DESCRIPTION = "WGR - Writing Glass Realtime screen annotation"
QMAKE_TARGET_COPYRIGHT = "Copyright (c) 2026 WGR. GPL-3.0-or-later."
QMAKE_TARGET_ORIGINAL_FILENAME = "WGR.exe"
QMAKE_TARGET_INTERNALNAME = "WGR"

SOURCES += \
    src/main.cpp \
    src/MainWindow.cpp \
    src/Overlay.cpp \
    src/Toolbar.cpp \
    src/EulaDialog.cpp \
    src/glass/GlassRenderer.cpp \
    src/glass/GlassShaderManager.cpp \
    src/glass/BackdropSource.cpp \
    src/glass/GlassBackdropWindow.cpp

HEADERS += \
    src/Common.h \
    src/MainWindow.h \
    src/Overlay.h \
    src/Toolbar.h \
    src/EulaDialog.h \
    src/glass/GlassConfig.h \
    src/glass/GlassRenderer.h \
    src/glass/GlassShaderManager.h \
    src/glass/BackdropSource.h \
    src/glass/GlassBackdropWindow.h

# 液态玻璃着色器（Qt 资源系统，: /glass/shaders/*）
RESOURCES += src/glass/glass_shaders.qrc

win32: LIBS += -luser32 -lole32 -loleaut32 -luuid -lgdi32

# 产物与中间文件全部放在项目目录（D 盘），不写 C 盘
DESTDIR     = $$PWD/bin
OBJECTS_DIR = $$PWD/build/obj
MOC_DIR     = $$PWD/build/moc
RCC_DIR     = $$PWD/build/rcc
UI_DIR      = $$PWD/build/ui
