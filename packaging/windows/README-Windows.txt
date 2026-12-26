QtGpioControl Windows x64
=========================

最低系统要求：

  Windows 7 SP1 64 位

Windows 7 32 位不支持，因为设备厂商提供的 libgpiopwn 通信库只有 64 位版本。
Windows 8/8.1/10/11 64 位也可直接使用。

当前发布包未做商业代码签名，Windows 可能显示 SmartScreen 提示。

首次运行：

1. 解压整个压缩包，不要只复制 QtGpioControl.exe。
2. 如果系统没有 Visual C++ 运行库，右键“以管理员身份运行”
   install-vc-runtime.bat，或手动安装 VC_redist.x64.exe。
3. 运行 QtGpioControl.exe。

Windows 7 建议先安装全部系统更新，尤其是 SHA-2 支持更新
KB4474419、KB4490628。若 VC 运行库安装失败，先安装这些更新并重启。

压缩包已经包含：

  - Qt5 运行库和 Windows 平台插件
  - MinGW 编译器运行库
  - lib/hid/win64/libgpiopwn.dll
  - lib/winusb/win64/libgpiopwn.dll
  - lib/gpio15/win64/CH341DLLA64.dll
  - drivers/CH341PAR_DRIVER_INSTALLER.exe
  - Visual C++ 2015-2019 x64 运行库安装程序
  - Qt、字体和第三方组件的许可证文本

连接前选择通信方式：

  HID    - 固定使用 V1.2.0 库，不再更新
  WinUSB - 当前使用 V1.2.6+ 库，后续可直接替换升级
  15GPIO - CH341，7 路固定 DI、8 路固定 DO

使用 15GPIO 前，如果设备未出现在系统中，请以管理员身份运行
drivers\CH341PAR_DRIVER_INSTALLER.exe 安装 CH341PAR 驱动，然后重新插拔设备。

以后更新 WinUSB 库时，只替换：

  lib\winusb\win64\libgpiopwn.dll

警告：DO 开关速度测试会真实、快速地切换输出通道。运行前请确认外接负载能够
承受快速通断。
