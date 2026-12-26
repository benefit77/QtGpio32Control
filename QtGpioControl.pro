QT += core gui widgets

TARGET = QtGpioControl
TEMPLATE = app
CONFIG += c++11

# Keep Chinese interface literals identical under MinGW/GCC and MSVC.
CODECFORSRC = UTF-8
win32-msvc* {
    QMAKE_CXXFLAGS += /utf-8
}
gcc {
    QMAKE_CXXFLAGS += -finput-charset=UTF-8 -fexec-charset=UTF-8
}
win32 {
    # The bundled Windows libraries are x64-only; keep application calls
    # within the Windows 7 SP1 API surface.
    DEFINES += WINVER=0x0601 _WIN32_WINNT=0x0601
}

INCLUDEPATH += $$PWD

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    gpiopwndriver.cpp \
    gpio15backend.cpp

HEADERS += \
    mainwindow.h \
    gpiopwndriver.h \
    gpio15backend.h

RESOURCES += \
    resources.qrc

unix:!android {
    # GpioDriver uses dlopen() to make libusb symbols globally visible before
    # loading the HID V1.2.0 x86_64 libgpiopwn.so.
    LIBS += -ldl
}
