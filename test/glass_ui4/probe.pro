QT += core gui widgets openglwidgets
TEMPLATE = app
CONFIG += console c++17
CONFIG -= app_bundle
TARGET = ui4_probe
DESTDIR = $$PWD/../../build/ui4-probe
OBJECTS_DIR = $$PWD/../../build/ui4-probe/obj
MOC_DIR = $$PWD/../../build/ui4-probe/moc
RCC_DIR = $$PWD/../../build/ui4-probe/rcc
INCLUDEPATH += $$PWD/../../src/glass
SOURCES += probe_main.cpp \
    ../../src/glass/GlassRenderer.cpp \
    ../../src/glass/GlassShaderManager.cpp \
    ../../src/glass/BackdropSource.cpp \
    ../../src/glass/GlassBackdropWindow.cpp
HEADERS += ../../src/glass/GlassConfig.h \
    ../../src/glass/GlassRenderer.h \
    ../../src/glass/GlassShaderManager.h \
    ../../src/glass/BackdropSource.h \
    ../../src/glass/GlassBackdropWindow.h
RESOURCES += ../../src/glass/glass_shaders.qrc
LIBS += -lgdi32 -luser32 -lwinmm