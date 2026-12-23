# WGR Phase 3 集成验收测试（真实 Toolbar + GPU 液态玻璃）
# 独立测试产物：与生产 WGR.exe 完全隔离，不部署、不触碰 bin\WGR.exe
TEMPLATE = app
TARGET = glass_toolbar_test
QT += core gui widgets openglwidgets
CONFIG += c++17 console
DEFINES += QT_DEPRECATED_WARNINGS

INCLUDEPATH += $$PWD/../src

SOURCES += \
    glass_toolbar_test_main.cpp \
    ../src/Toolbar.cpp \
    ../src/glass/GlassRenderer.cpp \
    ../src/glass/GlassShaderManager.cpp \
    ../src/glass/BackdropSource.cpp \
    ../src/glass/GlassBackdropWindow.cpp

HEADERS += \
    ../src/Common.h \
    ../src/Toolbar.h \
    ../src/glass/GlassConfig.h \
    ../src/glass/GlassRenderer.h \
    ../src/glass/GlassShaderManager.h \
    ../src/glass/BackdropSource.h \
    ../src/glass/GlassBackdropWindow.h

RESOURCES += ../src/glass/glass_shaders.qrc

win32: LIBS += -luser32 -lole32 -loleaut32 -luuid -lgdi32 -lwinmm

DESTDIR = $$PWD/build-glasstoolbar
OBJECTS_DIR = $$PWD/build-glasstoolbar/obj
MOC_DIR = $$PWD/build-glasstoolbar/obj/moc
RCC_DIR = $$PWD/build-glasstoolbar/obj/rcc
UI_DIR = $$PWD/build-glasstoolbar/obj/ui
