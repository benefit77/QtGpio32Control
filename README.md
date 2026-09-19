# QtGpioControl — GPIO 控制图形界面 (跨平台)

基于 Qt5 的图形界面工具，用于控制 USB-GPIO 设备，**支持 Windows / Linux / Jetson 三平台**。

> 本程序适配 **旧版 API 固件**（参考 `16-32路GPIO\旧`），硬件资源与旧版固件一致：
> 16 路 GPI / 16 路 GPO、4 路 PWM（占空比 0-100）、6 路 ADC、2 路 DAC（权重 0-4095）。

## 功能

| 功能 | 说明 |
|------|------|
| **GPIO 输入** | 实时读取 16 路输入通道电平，支持自动轮询 |
| **GPIO 输出** | 单独或批量控制 16 路输出通道电平（批量=逐通道下发） |
| **PWM 控制** | 4 路 PWM，设置频率、占空比（0-100）、OnTime步长，启停控制 |
| **ADC 采集** | 读取 6 路模拟输入通道电压 |
| **DAC 输出** | 2 路 DAC，设置输出电压权重（0-4095，对应 0-3.3V），启停控制 |
| **固件信息** | 显示旧版固件版本号（单字节，正常为 0x6E） |
| **调试日志** | 显示所有操作的详细日志 |

## 旧版 API 固件适配说明

参考 `C:\Users\Administrator\Desktop\TL\16-32路GPIO\旧`（`GPIO_函数调用说明.docx`、
`PWN\GPIO_PWN(源码）` 中的 libgpiopwn 1.1.0 源码），旧版 API 与新版 SDK 头文件
（`16-32路GPIO\windows\库文件\include\libgpiopwn.h`）的差别及本程序的对应处理：

| 项目 | 新版 SDK 头文件 | 旧版 API 固件 | 本程序处理 |
|------|----------------|--------------|-----------|
| 固件版本 | `uint32_t`，显示为 major.minor.patch | `uint8_t`，正常为 `0x6E` | 按单字节显示 `0x6E (110)` |
| 批量设置输出 | `libgpiopwn_GPIO_SetAllOutputChannelsLevel()` | 无此函数 | 逐通道调用 `SetOutputChannelLevel()` |
| PWM 通道 | 1-16 | 1-4 | 下拉框仅 4 个通道 |
| PWM 占空比 | 0-255 | 0-100 | 滑块/输入框 0-100 |
| ADC 通道 | 1-16 | 1-6 | 下拉框仅 6 个通道 |
| DAC 通道 | 1-16 | 1-2 | 下拉框仅 2 个通道 |
| DAC 权重 | 0-1023 | 0-4095（`Vout = 3.3 × 权重 / 4095`） | 输入范围 0-4095 并实时换算电压 |

`include/libgpiopwn.h` 已按旧版 API 重写：去掉 `SetAllOutputChannelsLevel()`，
`GetFirmwareVersion()` 返回 `uint8_t`。程序只调用旧版 API 中存在的函数，
因此 `lib/win64` 中现有的库文件可以直接使用，也可以替换为旧版 SDK 自行编译的库文件。

> PWM 频率输入范围 1-1000000 Hz；旧版固件会把不可行的频率自动修正为最接近的可行值。

## 项目结构

```
QtGpioControl/
├── QtGpioControl.pro      # Qt 项目文件 (自动识别平台)
├── main.cpp                # 入口
├── mainwindow.h/cpp        # 主窗口界面
├── include/
│   └── libgpiopwn.h        # 跨平台头文件
├── lib/
│   ├── win64/              # Windows 库 (libgpiopwn.dll + libusb-1.0.lib)
│   ├── linux64/            # Linux x86_64 库 (libgpiopwn.so)
│   └── jetson64/           # Jetson ARM64 库 (libgpiopwn.so)
└── README.md
```

## 编译方法

### Windows (当前环境)

```bash
# 使用 Qt Creator 打开 QtGpioControl.pro，选择 MinGW 64-bit kit
# 或者命令行:
set PATH=C:\Qt\5.15.2\mingw81_64\bin;%PATH%
cd C:\QtGpioControl
qmake QtGpioControl.pro -spec win32-g++ "CONFIG+=release"
mingw32-make -j4
```

### Linux (PC x86_64)

```bash
# 安装依赖
sudo apt install qt5-default libusb-1.0-0-dev

# 编译
cd QtGpioControl
qmake QtGpioControl.pro "CONFIG+=release"
make -j4
```

### Jetson (NVIDIA ARM64)

把项目复制到 Jetson 上，然后：

```bash
# Jetson 自带 Qt5
sudo apt install libusb-1.0-0-dev

cd QtGpioControl
qmake QtGpioControl.pro "CONFIG+=release"
make -j4
```

> **注意**：项目会自动检测平台 (`win32` / `linux:aarch64` / `linux:x86_64`) 并选择对应的库文件。如果 Jetson 上缺少 `libusb-1.0.so`，请复制 `libusb-1.0.so` 到 `lib/jetson64/` 目录，或通过 `apt install` 安装。

## 注意事项

- **Windows**: 运行前确保 `lib/win64/libgpiopwn.dll` 和 Qt DLL 与 exe 同目录
- **Linux/Jetson**: 运行时需要能找到 `libgpiopwn.so`。项目已设置 `RPATH=$ORIGIN`，
  把 `libgpiopwn.so` 与可执行文件放在同一目录即可；也可以走 `LD_LIBRARY_PATH` 或安装到 `/usr/lib`
- **libusb**: Linux/Jetson 上需要安装 (`sudo apt install libusb-1.0-0-dev`)。
  Linux/Jetson 版 `libgpiopwn.so` 自身不记录 libusb 依赖，需要由主程序链接 libusb 提供符号，
  所以**编译期**就必须装好 libusb 开发包
- **Linux 免 root 访问设备**: 默认需要 root 权限，否则连接会失败。可添加 udev 规则后重启：

  ```bash
  echo 'SUBSYSTEM=="usb", ATTRS{idVendor}=="0483", ATTRS{idProduct}=="5750", MODE="0666"' \
      | sudo tee /etc/udev/rules.d/99-gpiopwn.rules
  sudo udevadm control --reload-rules && sudo udevadm trigger
  ```

  （设备 VID/PID 为 0483:5750，与旧版固件一致）
