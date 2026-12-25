TEMPLATE = app
TARGET = proto_quickwidget
QT += quick qml quickwidgets widgets gui core
CONFIG += c++17

DEFINES += QT_DEPRECATED_WARNINGS

SOURCES += \
    cpp/main_quickwidget.cpp \
    cpp/WgrBridge.cpp

HEADERS += \
    cpp/WgrBridge.h

RESOURCES += qml.qrc

DESTDIR = $$PWD/bin-prototype
MOC_DIR = $$PWD/build-proto-qwg/moc
OBJECTS_DIR = $$PWD/build-proto-qwg/obj
RCC_DIR = $$PWD/build-proto-qwg/rcc
UI_DIR = $$PWD/build-proto-qwg/ui
