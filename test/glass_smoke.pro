# GlassRenderer 离屏冒烟测试（无窗口、不接入主程序；产物全部在 D:\WGR-ScreenInk 下，不触碰 bin\ 生产目录）
QT       += core gui opengl
CONFIG   += console c++17
TEMPLATE  = app
TARGET    = glass_smoke

DESTDIR     = $$PWD/build-glass
OBJECTS_DIR = $$PWD/build-glass/obj
MOC_DIR     = $$PWD/build-glass/moc
RCC_DIR     = $$PWD/build-glass/rcc

SOURCES += glass_smoke_main.cpp \
    ../src/glass/GlassRenderer.cpp \
    ../src/glass/GlassShaderManager.cpp

HEADERS += ../src/glass/GlassConfig.h \
    ../src/glass/GlassRenderer.h \
    ../src/glass/GlassShaderManager.h

# 与主工程共用同一份着色器资源
RESOURCES += ../src/glass/glass_shaders.qrc
