# QtGpioControl — GPIO 控制图形界面（跨平台）

基于 Qt5 的 USB-GPIO 图形控制工具，已把两种设备通信方式整合到同一个项目中：

- **HID**：固定使用 V1.2.0 库，不再更新。
- **WinUSB**：当前使用新版 V1.2.6 库，后续可持续替换升级。

程序在连接设备前选择通信方式，并在运行时动态加载对应的 `libgpiopwn`，不会因为
两套库导出同名函数而链接冲突。

## 发布包与最低系统要求

| 发布包 | 最低系统 | 说明 |
|--------|----------|------|
| Windows ZIP | Windows 7 SP1 64 位 | Qt 5.15.2、MinGW 8.1 运行库、VC++ 运行库安装程序及两套通信库全部随包提供 |
| Linux AppImage | Ubuntu 16.04 x86_64（glibc 2.23） | 在 Ubuntu 16.04 容器中构建；Qt、xcb 插件、libusb 和两套通信库全部打入 AppImage |

Windows 7 32 位不支持，因为厂商提供的两套 `libgpiopwn` 均只有 64 位版本。
Windows 7 需要 SP1、SHA-2 更新以及 VC++ 运行库；对应安装程序已放在发布 ZIP
中。Qt 5.15 官方仍支持 Windows 7 x86_64、MinGW 8.1，因此不需要为了 Win7
降低 Qt 版本。

Linux 端使用 Ubuntu 16.04 的 Qt 5.5 工具链构建，不依赖目标机器安装 Qt。
AppImage 需要 FUSE 挂载；没有 FUSE 时可设置 `APPIMAGE_EXTRACT_AND_RUN=1`。

## 通信方式与接口

| 项目 | HID（V1.2.0 固定库） | WinUSB（V1.2.6+ 持续更新） |
|------|------------------------|------------------------------|
| GPIO 输入/输出 | 16 路 GPI / 16 路 GPO | 16 路 GPI / 16 路 GPO |
| PWM | 4 路，占空比 0–100% | 4 路，占空比 0–100% |
| ADC | 6 路 | ADC 电压读取 |
| DAC | 2 路，权重 0–4095 | 2 路，权重 0–4095 |
| 固件版本 | 单字节，例如 `0x6E (110)` | `major.minor.patch` |
| 批量输出 | 逐通道下发，不调用批量接口 | `SetAllOutputChannelsLevel` |
| PWM 启停参数 | `true` 表示停止 | `true` 表示使能 |
| Ping | 不支持 | 支持 |
| PWM 固定脉冲 | 不支持 | 支持 |
| PTO 脉冲输出 | 不支持 | 支持，4 路 |
| DI 频率计数 | 不支持 | 支持，16 路 |

两套库的启停参数和状态位含义相反，统一驱动层
[`gpiopwndriver.cpp`](gpiopwndriver.cpp) 已做归一化。新功能页和按钮只有在加载
到包含完整扩展接口的 WinUSB 库后才会启用。

## 功能

- 在 HID 与 WinUSB 之间切换；选择结果保存在本机设置中。
- 16 路输入电平读取，连接后按 100 ms 间隔自动轮询，也支持手动刷新。
- 16 路输出逐通道控制、全高/全低和批量应用。
- DO 开关速度测试：选择通道和时长后反复切换高/低电平，通过回读统计成功翻转次数和完整周期数，结束后自动置低。
- 连续 PWM：频率、占空比、OnTime 步长、启停和回读。
- WinUSB 固定脉冲 PWM：数量、启停、已发送数量和完成状态。
- 6 路 ADC 电压读取。
- 2 路 DAC：权重、换算电压、启停和回读。
- WinUSB PTO：4 路频率、脉冲数量、启停和状态读取。
- WinUSB DI 频率计数：总计数、测量时长、平均频率和逐通道计数/频率。
- WinUSB Ping 心跳检测。
- 带毫秒时间戳的操作日志。

## 项目结构

```text
QtGpioControl/
├── QtGpioControl.pro
├── main.cpp
├── mainwindow.h/cpp          # 统一界面
├── gpiopwndriver.h/cpp       # 动态库加载与 API 差异归一化
├── packaging/
│   ├── windows/              # Windows 说明和 VC++ 运行库安装脚本
│   └── linux/                # desktop 文件和 AppImage 构建脚本
├── .github/workflows/        # GitHub Actions 远程编译与发布
├── lib/
│   ├── hid/                  # 固定 V1.2.0 库
│   │   ├── win64/libgpiopwn.dll
│   │   ├── linux64/libgpiopwn.so
│   │   └── jetson64/libgpiopwn.so
│   └── winusb/               # 当前 V1.2.6+，可替换升级
│       ├── win64/libgpiopwn.dll
│       └── linux64/libgpiopwn.so
└── sdk/
    ├── v1.2.0/include/libgpiopwn.h
    └── v1.2.6/include/libgpiopwn.h
```

`32GPIO.zip` 中的原始资料没有改动。压缩包内 WinUSB/V1.2.6 资料不包含 Jetson
ARM64 库，因此仓库只放入了资料中实际提供的 HID/V1.2.0 Jetson 库。拿到厂商提供
的 WinUSB Jetson 库后，放到 `lib/winusb/jetson64/libgpiopwn.so` 即可启用；
在此之前 Jetson 请选择 HID。

## 更新 WinUSB 库

WinUSB 库目录使用稳定的 `lib/winusb/` 名称，不与版本号绑定。后续 SDK 更新时，
直接替换对应平台目录中的文件即可：

- Windows：`lib/winusb/win64/libgpiopwn.dll`
- Linux：`lib/winusb/linux64/libgpiopwn.so`
- Jetson：`lib/winusb/jetson64/libgpiopwn.so`

不需要修改界面或配置文件。如果新库只增加导出函数，现有项目可以直接使用；
如果现有函数签名或启停语义发生变化，则需要同步调整 `gpiopwndriver.cpp`。
HID 库保持 `lib/hid/` 不变。

## 编译

程序不直接链接 `libgpiopwn` 或 `libusb`，只需安装 Qt5 开发包。Linux 构建使用
`dlopen()` 先加载系统中的 `libusb-1.0`，再加载所选的 `libgpiopwn`。

界面使用项目内嵌的文泉驿微米黑字体，不依赖操作系统是否安装中文字体。字体采用
Apache License 2.0，声明和许可证位于 `assets/fonts/`。

### 命令行构建

```bash
mkdir -p build/release
cd build/release
qmake ../../QtGpioControl.pro CONFIG+=release
make -j4
```

Windows 可在 Qt Creator 中使用 MinGW 64-bit kit 打开 `QtGpioControl.pro`，或在
Qt 命令行环境中执行：

```bat
qmake QtGpioControl.pro -spec win32-g++ "CONFIG+=release"
mingw32-make -j4
```

### GitHub Actions 自动构建

工作流位于 `.github/workflows/build-release.yml`：

- 推送到 `main`：自动编译 Windows 包和 Ubuntu 16.04 AppImage，并上传为
  Actions artifacts，不创建 Release。
- 推送 `v*` 标签：编译后创建 GitHub Release，上传 Windows ZIP、
  Linux AppImage 和 `SHA256SUMS.txt`。
- 在 Actions 页面手动运行 `Build and Release` 并填写版本号：编译并创建对应
  `v<version>` Release。

手动触发示例（使用 GitHub CLI）：

```bash
gh workflow run build-release.yml -f version=2.0.0
```

本地验证 AppImage 打包脚本时，可以跳过 apt：

```bash
SKIP_APT=1 PACKAGE_SUFFIX=local VERSION=2.0.0 bash packaging/linux/build-appimage.sh
```

## 部署

程序按以下顺序查找库：

1. 环境变量 `GPIO_LIB_ROOT` 指定的库根目录；
2. 可执行文件所在目录及其上级目录中的 `lib/`；
3. 当前工作目录中的 `lib/`。

开发构建通常能从 `build/` 向上找到源码目录里的 `lib/`。正式发布时，把整个
`lib/` 放在可执行文件旁：

```text
QtGpioControl.exe
lib/
├── hid/win64/libgpiopwn.dll
└── winusb/win64/libgpiopwn.dll
```

Windows Release ZIP 由 `windeployqt` 自动补齐 Qt DLL、MinGW 运行库和
`platforms/qwindows.dll`，同时包含 `VC_redist.x64.exe` 与
`install-vc-runtime.bat`。不要只复制 exe。

Linux/Jetson 上同样保留 `lib/hid/...` 和 `lib/winusb/...` 目录结构。运行环境
普通源码包还需要系统提供 `libusb-1.0.so.0`；AppImage 已内置该库。编译时不需要
`libusb` 开发包。

Linux 下免 root 访问设备可添加以下 udev 规则（设备 VID/PID 为 `0483:5750`）：

```bash
echo 'SUBSYSTEM=="usb", ATTRS{idVendor}=="0483", ATTRS{idProduct}=="5750", MODE="0666"' \
    | sudo tee /etc/udev/rules.d/99-gpiopwn.rules
sudo udevadm control --reload-rules
sudo udevadm trigger
```

## 验证库文件

无硬件时也可以检查当前平台的 HID/WinUSB 库是否完整、可加载：

```bash
./QtGpioControl --check-libraries
```

预期分别输出 `OK`；WinUSB 应显示 `extended=yes`，HID 显示
`extended=no`。

无图形桌面时检查内嵌中文字体：

```bash
QT_QPA_PLATFORM=offscreen ./QtGpioControl --check-font
```

预期输出 `OK ... chinese_glyph=yes`。

## 使用注意

- 连接前确认所选通信方式与设备匹配。程序不会在连接失败后自动
  改试另一套库，避免把两代启停语义混用。
- 连接成功后不要切换通信方式；切换前先断开设备。
- WinUSB 的固定脉冲、PTO、DI 计数和 Ping 需要完整的更新版库；缺少扩展符号
  时程序仍可使用公共功能，并会在日志中给出警告。
