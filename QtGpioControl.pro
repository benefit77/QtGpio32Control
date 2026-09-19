QT       += core gui widgets

TARGET = QtGpioControl
TEMPLATE = app
CONFIG += c++11

# 包含目录
INCLUDEPATH += include

# ============================================================
# 跨平台库链接
# 根据编译平台自动选择对应的库文件
# ============================================================
win32 {
    # ---- Windows ----
    # libgpiopwn: 使用 MinGW dlltool 生成的导入库
    # libusb: MSVC编译的静态库
    LIBS += -L$$PWD/lib/win64 -lgpiopwn
    LIBS += $$PWD/lib/win64/libusb-1.0.lib
}
unix:!android {
    # ---- Linux / Jetson (Unix 系) ----
    # 运行时优先在可执行文件同目录查找 libgpiopwn.so
    # (与 Windows 下 DLL 与 exe 同目录的习惯一致，可省去设置 LD_LIBRARY_PATH)
    QMAKE_RPATHDIR += $ORIGIN

    # 检测架构: aarch64 = Jetson/ARM64, x86_64 = PC Linux
    contains(QMAKE_HOST.arch, aarch64) {
        # Jetson (ARM64)
        LIBS += -L$$PWD/lib/jetson64 -lgpiopwn -lusb-1.0
    } else {
        # PC Linux (x86_64)
        LIBS += -L$$PWD/lib/linux64 -lgpiopwn -lusb-1.0
    }
}

SOURCES += \
    main.cpp \
    mainwindow.cpp

HEADERS += \
    mainwindow.h

RESOURCES =
