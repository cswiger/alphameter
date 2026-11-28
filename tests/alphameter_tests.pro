QT += core gui quick quickcontrols2 testlib
CONFIG += c++17 testcase
TARGET = alphameter_tests
TEMPLATE = app

INCLUDEPATH += ../src

# No headband code here: the backend is driven by a fake source.
HEADERS += ../src/backend.h ../src/eeg.h ../src/source.h ../src/theme.h ../src/translator.h
SOURCES += alphameter_tests.cpp ../src/backend.cpp ../src/eeg.cpp ../src/theme.cpp ../src/translator.cpp
