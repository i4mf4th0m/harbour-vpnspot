TEMPLATE = app
TARGET = harbour-vpnspotd
QT = core dbus network
CONFIG += console c++11 exceptions link_pkgconfig
CONFIG -= app_bundle
# Use PIC objects (also required by reduced-relocations Qt builds) in a PIE.
QMAKE_CXXFLAGS += -fPIC
QMAKE_LFLAGS += -pie
# mb2 can reuse an existing build tree. Relink when qmake regenerates the
# flags in the Makefile, even if none of the object files changed.
PRE_TARGETDEPS += Makefile
PKGCONFIG += libcrypto libsystemd
SOURCES += main.cpp settings.cpp connman.cpp wifi.cpp
HEADERS += vpnspot.h
