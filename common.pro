# 公共协议库：服务器与客户端共用，避免"两端各写一套 JSON"造成字段不一致
QT       += core network
QT       -= gui

TEMPLATE  = lib
TARGET    = chatcommon
CONFIG   += staticlib c++17
CONFIG   -= app_bundle

DESTDIR   = $$PWD/../lib

INCLUDEPATH += $$PWD

HEADERS += \
    protocol.h

SOURCES += \
    protocol.cpp
