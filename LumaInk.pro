# LumaInk（原 WGR - Writing Glass Realtime，屏幕批注软件）
# 开发者：WGR | 许可证：GPL-3.0-or-later
QT       += core gui widgets network
CONFIG   += c++17
TEMPLATE  = app
TARGET    = LumaInk
RC_ICONS  = assets/lumaink.ico

VERSION                = 1.3.0.0
QMAKE_TARGET_PRODUCT   = "LumaInk"
QMAKE_TARGET_COMPANY   = "WGR"
QMAKE_TARGET_DESCRIPTION = "LumaInk screen annotation (formerly WGR-ScreenInk)"
QMAKE_TARGET_COPYRIGHT = "Copyright (c) 2026 WGR. GPL-3.0-or-later."
QMAKE_TARGET_ORIGINAL_FILENAME = "LumaInk.exe"
QMAKE_TARGET_INTERNALNAME = "LumaInk"

SOURCES += \
    src/main.cpp \
    src/MainWindow.cpp \
    src/Overlay.cpp \
    src/Toolbar.cpp \
    src/ToolbarShell.cpp \
    src/EulaDialog.cpp

HEADERS += \
    src/Common.h \
    src/MainWindow.h \
    src/Overlay.h \
    src/Toolbar.h \
    src/ToolbarShell.h \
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

# M3 QML 现代工具栏（CONFIG+=m3）：独立构建目录 + 独立输出 bin-m3，
# 定义 WGR_QML_UI 后 ToolbarShell::create("modern") 可用；不带 m3 构建时
# modern 请求自动回退 classic，classic 路径与原生产完全一致。
m3 {
    QT        += quick quickwidgets openglwidgets opengl
    DEFINES   += WGR_QML_UI
    DESTDIR     = $$PWD/bin-m3
    OBJECTS_DIR = $$PWD/build/obj-m3
    MOC_DIR     = $$PWD/build/moc-m3
    RCC_DIR     = $$PWD/build/rcc-m3
    SOURCES   += src/QmlToolbar.cpp src/WgrBridge.cpp src/Ui3SelfTest.cpp src/Ui4SelfTest.cpp src/Settings2SelfTest.cpp \
                 src/MajorUpdateDialog.cpp src/glass/GlassRenderer.cpp src/glass/GlassShaderManager.cpp \
                 src/glass/BackdropSource.cpp src/glass/GlassBackdropWindow.cpp
    HEADERS   += src/QmlToolbar.h src/WgrBridge.h src/Ui3SelfTest.h src/Ui4SelfTest.h src/Settings2SelfTest.h \
                 src/MajorUpdateDialog.h src/glass/GlassConfig.h src/glass/GlassRenderer.h \
                 src/glass/GlassShaderManager.h src/glass/BackdropSource.h \
                 src/glass/GlassBackdropWindow.h
    RESOURCES += qmlui/qmlui.qrc src/glass/glass_shaders.qrc
    win32: LIBS += -lpsapi -lopengl32 -ldwmapi -lgdi32 -ld3d11 -ldxgi
}


