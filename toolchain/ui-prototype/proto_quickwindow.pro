TEMPLATE = app
TARGET = proto_quickwindow
QT += quick qml gui core
CONFIG += c++17
windows:QT += gui_private

windows:LIBS += -ldwmapi

DEFINES += QT_DEPRECATED_WARNINGS

SOURCES += \
    cpp/main_quickwindow.cpp \
    cpp/WgrBridge.cpp

HEADERS += \
    cpp/WgrBridge.h

RESOURCES += qml.qrc

# Keep prototype binaries separate from production bin/.
DESTDIR = $$PWD/bin-prototype
MOC_DIR = $$PWD/build-proto-qw/moc
OBJECTS_DIR = $$PWD/build-proto-qw/obj
RCC_DIR = $$PWD/build-proto-qw/rcc
UI_DIR = $$PWD/build-proto-qw/ui
