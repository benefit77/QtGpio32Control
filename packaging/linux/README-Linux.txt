QtGpioControl Linux AppImage
============================

Architecture: @TARGET_ARCH@

支持 @TARGET_ARCH@ Linux，AppImage 在 Ubuntu 16.04（glibc 2.23）环境中构建，
设计为可在 Ubuntu 16.04 及更新的兼容发行版上运行。

无需安装 Qt。AppImage 内已包含 Qt 运行库、xcb 平台插件、libusb-1.0
和内嵌中文字体。

HID/WinUSB 通信库不内嵌，必须与 AppImage 放在同一目录：

    QtGpioControl-*.AppImage
    lib/
    ├── hid/@LIBS_SUBDIR@/libgpiopwn.so
    └── winusb/@LIBS_SUBDIR@/libgpiopwn.so

推荐直接解压发布页提供的完整 @TARGET_ARCH@.tar.gz，解压后的目录已经包含
AppImage 和 lib/，可直接运行。

如果只下载了单独的 AppImage，则需要把 @LIBS_SUBDIR@-libs.tar.gz 解压到
AppImage 所在目录。

运行：

    chmod +x QtGpioControl-*.AppImage
    ./QtGpioControl-*.AppImage

如果系统没有 FUSE，或挂载 AppImage 失败：

    APPIMAGE_EXTRACT_AND_RUN=1 ./QtGpioControl-*.AppImage

Linux 访问 USB 设备通常需要 udev 权限。进入“未连接”状态的常见原因是没有
0766/0666 权限。可新增 /etc/udev/rules.d/99-gpiopwn.rules：

    SUBSYSTEM=="usb", ATTRS{idVendor}=="0483", ATTRS{idProduct}=="5750", MODE="0666"

然后执行：

    sudo udevadm control --reload-rules
    sudo udevadm trigger

连接前选择：

    HID    - 固定使用 V1.2.0 库
    WinUSB - 当前使用 V1.2.6+ 库，后续可直接替换升级
    15GPIO - CH341 设备，7 路固定 DI、8 路固定 DO

15GPIO 在 Linux 上通过 /dev/ch34x_pisN 访问，运行前需要系统安装
ch34x_pis 内核驱动。AppImage 无法内置内核模块；若设备节点不存在，请先安装
对应内核驱动并重新插拔设备。

更新 WinUSB 时，直接替换：

    lib/winusb/@LIBS_SUBDIR@/libgpiopwn.so

无需重新制作或重新编译 AppImage。

说明：当前资料只提供 ARM64 的 HID 库，没有 WinUSB 的 ARM64 库。因此
aarch64/Jetson 完整包默认只包含 lib/hid/jetson64。取得厂商 ARM64 WinUSB
库后，把它放到 lib/winusb/jetson64/libgpiopwn.so 即可启用 WinUSB。

注意：DO 开关速度测试会真实、快速地切换所输出的通道。运行前请确认负载可以
承受快速通断。
