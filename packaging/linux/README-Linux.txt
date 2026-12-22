QtGpioControl Linux AppImage
============================

支持 x86_64 Linux，AppImage 在 Ubuntu 16.04（glibc 2.23）环境中构建，
设计为可在 Ubuntu 16.04 及更新的兼容发行版上运行。

无需安装 Qt。AppImage 内已包含 Qt 运行库、平台插件、HID/WinUSB 通信库
以及 libusb-1.0。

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

注意：DO 开关速度测试会真实、快速地切换所输出的通道。运行前请确认负载可以
承受快速通断。
