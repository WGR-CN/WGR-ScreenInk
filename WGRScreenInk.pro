# WGR - Writing Glass Realtime（屏幕批注软件）
# 开发者：WGR | 许可证：GPL-3.0-or-later
QT       += core gui widgets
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
    src/EulaDialog.cpp

HEADERS += \
    src/Common.h \
    src/MainWindow.h \
    src/Overlay.h \
    src/Toolbar.h \
    src/EulaDialog.h

win32: LIBS += -luser32 -lole32 -loleaut32 -luuid

# 产物与中间文件全部放在项目目录（D 盘），不写 C 盘
DESTDIR     = $$PWD/bin
OBJECTS_DIR = $$PWD/build/obj
MOC_DIR     = $$PWD/build/moc
RCC_DIR     = $$PWD/build/rcc
UI_DIR      = $$PWD/build/ui

# 升级分支构建（CONFIG+=upgrade）：产物输出到独立目录，不覆盖生产 bin\WGR.exe。
# 生产构建（不带 upgrade）行为与原来完全一致。
upgrade {
    DESTDIR     = $$PWD/build/deploy-upgrade
    OBJECTS_DIR = $$PWD/build/obj-upgrade
    MOC_DIR     = $$PWD/build/moc-upgrade
    RCC_DIR     = $$PWD/build/rcc-upgrade
}
