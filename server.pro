QT       += core gui network widgets
TEMPLATE  = app
TARGET    = chatserver
CONFIG   += c++17 warn_on
CONFIG   -= app_bundle

INCLUDEPATH += $$PWD/../common
DEPENDPATH  += $$PWD/../common
LIBS        += -L$$PWD/../lib -lchatcommon
PRE_TARGETDEPS += $$PWD/../lib/libchatcommon.a

DESTDIR = $$PWD/../bin

HEADERS += \
    chatserver.h \
    chathub.h \
    chattask.h \
    chattcpserver.h \
    serverwindow.h

SOURCES += \
    main.cpp \
    chatserver.cpp \
    chathub.cpp \
    chattask.cpp \
    chattcpserver.cpp \
    serverwindow.cpp
