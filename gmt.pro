# qmake alternatifi (CMake yoksa): yalnızca GMT arayüz uygulamasını derler.
QT       += core widgets serialbus
CONFIG   += c++17
TARGET    = gmt
TEMPLATE  = app
VERSION   = 0.3.1
DEFINES  += GMT_VERSION_STR=\\\"$$VERSION\\\" GMT_BUILD_TYPE=\\\"qmake\\\"
INCLUDEPATH += src
win32: CONFIG += windows

HEADERS += src/ccp/CcpDefs.h src/ccp/Measurement.h src/ccp/CcpMaster.h \
           src/common/CanBus.h src/ecu/EcuMemoryMap.h src/ecu/DummyEcu.h \
           apps/gmt/MainWindow.h apps/gmt/TrendWidget.h apps/gmt/AboutDialog.h
SOURCES += src/ccp/CcpDefs.cpp src/ccp/Measurement.cpp src/ccp/CcpMaster.cpp \
           src/common/CanBus.cpp src/ecu/DummyEcu.cpp \
           apps/gmt/main.cpp apps/gmt/MainWindow.cpp apps/gmt/TrendWidget.cpp \
           apps/gmt/AboutDialog.cpp
