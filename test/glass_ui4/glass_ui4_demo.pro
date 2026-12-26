# WGR UI-4 独立 GlassRenderer 原型 Demo（隔离测试，不接入生产）
QT += core gui widgets openglwidgets opengl
CONFIG += c++17 release console
CONFIG -= debug_and_release
TEMPLATE = app
TARGET = wgr_ui4_demo
DESTDIR = $$PWD/../../build/ui4-demo
OBJECTS_DIR = $$PWD/../../build/ui4-demo-build/obj
MOC_DIR = $$PWD/../../build/ui4-demo-build/moc
RCC_DIR = $$PWD/../../build/ui4-demo-build/rcc
INCLUDEPATH += $$PWD/../../src/glass
SOURCES += $$PWD/demo_main.cpp \
    $$PWD/../../src/glass/GlassRenderer.cpp \
    $$PWD/../../src/glass/GlassShaderManager.cpp \
    $$PWD/../../src/glass/BackdropSource.cpp \
    $$PWD/../../src/glass/GlassBackdropWindow.cpp
HEADERS += $$PWD/../../src/glass/GlassConfig.h \
    $$PWD/../../src/glass/GlassRenderer.h \
    $$PWD/../../src/glass/GlassShaderManager.h \
    $$PWD/../../src/glass/BackdropSource.h \
    $$PWD/../../src/glass/GlassBackdropWindow.h
RESOURCES += $$PWD/../../src/glass/glass_shaders.qrc
LIBS += -lgdi32 -luser32 -lpsapi -lwinmm -ld3d11 -ldxgi