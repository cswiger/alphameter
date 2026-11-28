QT += core gui qml quick quickcontrols2 multimedia

CONFIG += c++17 release link_pkgconfig
TARGET = alphameter
TEMPLATE = app

# BrainBit's libneurosdk2 is installed by hand into /usr/local (see README).
# btguard.c overrides three GIO D-Bus calls so the SDK can't un-pair other
# Bluetooth devices; --export-dynamic lets the SDK bind to those overrides.
PKGCONFIG += gio-2.0
INCLUDEPATH += /usr/local/include
LIBS += -L/usr/local/lib -Wl,-rpath,/usr/local/lib -lneurosdk2 -ldl
QMAKE_LFLAGS += -Wl,--export-dynamic

HEADERS += \
    src/backend.h \
    src/demosource.h \
    src/eeg.h \
    src/headband.h \
    src/source.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/demosource.cpp \
    src/eeg.cpp \
    src/headband.cpp \
    src/theme.cpp \
    src/translator.cpp \
    src/btguard.c

RESOURCES += src/resources.qrc
