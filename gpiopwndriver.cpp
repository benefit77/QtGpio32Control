#include "gpiopwndriver.h"
#include "gpio15backend.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLibrary>
#include <QStringList>

#if defined(Q_OS_LINUX)
#include <dlfcn.h>
#endif

namespace {

using InitFn = bool (*)();
using DeinitFn = void (*)();
using SetTimeoutFn = void (*)(quint32);
using GetFirmware8Fn = quint8 (*)();
using GetFirmware32Fn = quint32 (*)();
using VoidFn = void (*)();
using GetAllLevelsFn = quint16 (*)();
using SetChannelBoolFn = void (*)(quint8, bool);
using SetAllLevelsFn = void (*)(quint16, bool);
using GetAllEndisFn = quint8 (*)();
using GetChannelU32Fn = quint32 (*)(quint8);
using SetChannelU32Fn = void (*)(quint8, quint32);
using GetChannelU8Fn = quint8 (*)(quint8);
using SetChannelU8Fn = void (*)(quint8, quint8);
using GetChannelU16Fn = quint16 (*)(quint8);
using SetChannelU16Fn = void (*)(quint8, quint16);
using StartFixedPulseFn = bool (*)(quint8, quint32);
using GetChannelBoolFn = bool (*)(quint8);
using StopFixedPulseFn = bool (*)(quint8);
using GetAdcVoltageFn = float (*)(quint8);
using PtoStartStopFn = bool (*)(quint8, bool, quint32);
using SetPtoFrequencyFn = bool (*)(quint8, quint32);
using ReadDiSummaryFn = bool (*)(quint32 *, quint32 *);

template <typename Function>
Function resolveRequired(QLibrary *library, const char *name, QStringList *missing)
{
    const Function function = reinterpret_cast<Function>(library->resolve(name));
    if (!function) {
        missing->append(QString::fromLatin1(name));
    }
    return function;
}

template <typename Function>
Function resolveOptional(QLibrary *library, const char *name)
{
    return reinterpret_cast<Function>(library->resolve(name));
}

} // namespace

struct GpioDriver::Functions
{
    InitFn init = nullptr;
    DeinitFn deinit = nullptr;
    SetTimeoutFn setTransferTimeout = nullptr;
    GetFirmware8Fn getFirmware8 = nullptr;
    GetFirmware32Fn getFirmware32 = nullptr;

    GetAllLevelsFn getAllInputLevels = nullptr;
    GetAllLevelsFn getAllOutputLevels = nullptr;
    SetChannelBoolFn setOutputChannel = nullptr;
    SetAllLevelsFn setAllOutputLevels = nullptr;

    GetAllEndisFn pwmGetAllEndis = nullptr;
    SetChannelBoolFn pwmSetEndis = nullptr;
    GetChannelU32Fn pwmGetFrequency = nullptr;
    SetChannelU32Fn pwmSetFrequency = nullptr;
    GetChannelU8Fn pwmGetDuty = nullptr;
    SetChannelU8Fn pwmSetDuty = nullptr;
    GetChannelU16Fn pwmGetOnTimeSteps = nullptr;
    SetChannelU16Fn pwmSetOnTimeSteps = nullptr;

    GetAdcVoltageFn adcGetVoltage = nullptr;

    GetAllEndisFn dacGetAllEndis = nullptr;
    SetChannelBoolFn dacSetEndis = nullptr;
    GetChannelU16Fn dacGetWeight = nullptr;
    SetChannelU16Fn dacSetWeight = nullptr;

    VoidFn ping = nullptr;
    StartFixedPulseFn pwmStartFixedPulse = nullptr;
    GetChannelU32Fn pwmGetSentPulseCount = nullptr;
    GetChannelBoolFn pwmIsFixedPulseComplete = nullptr;
    StopFixedPulseFn pwmStopFixedPulse = nullptr;

    GetAllEndisFn ptoGetAllStatus = nullptr;
    PtoStartStopFn ptoStartStop = nullptr;
    GetChannelU32Fn ptoGetFrequency = nullptr;
    SetPtoFrequencyFn ptoSetFrequency = nullptr;

    InitFn diCounterStart = nullptr;
    ReadDiSummaryFn diCounterReadSummary = nullptr;
    GetChannelU32Fn diCounterReadChannel = nullptr;
};

GpioDriver::GpioDriver()
    : m_version(ApiVersion::Hid)
    , m_library(nullptr)
    , m_functions(new Functions)
    , m_gpio15(new Gpio15Backend)
    , m_backendSelected(false)
    , m_extendedApi(false)
    , m_deviceInitialized(false)
#if defined(Q_OS_LINUX)
    , m_libusbHandle(nullptr)
#endif
{
}

GpioDriver::~GpioDriver()
{
    unload();
    delete m_gpio15;
    m_gpio15 = nullptr;
    delete m_functions;
}

QString GpioDriver::platformDirectory()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("win64");
#elif defined(Q_OS_LINUX)
#if defined(Q_PROCESSOR_ARM_64)
    return QStringLiteral("jetson64");
#else
    return QStringLiteral("linux64");
#endif
#else
    return QString();
#endif
}

QString GpioDriver::apiDirectory(ApiVersion version)
{
    switch (version) {
    case ApiVersion::WinUsb:
        return QStringLiteral("winusb");
    case ApiVersion::Gpio15:
        return QStringLiteral("gpio15");
    case ApiVersion::Hid:
    default:
        return QStringLiteral("hid");
    }
}

QString GpioDriver::libraryFileName()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("libgpiopwn.dll");
#elif defined(Q_OS_LINUX)
    return QStringLiteral("libgpiopwn.so");
#else
    return QString();
#endif
}

QString GpioDriver::findLibrary(ApiVersion version) const
{
    const QString platform = platformDirectory();
    const QString fileName = libraryFileName();
    if (platform.isEmpty() || fileName.isEmpty()) {
        return QString();
    }

    QStringList libraryRoots;
    const QString environmentRoot =
            QString::fromLocal8Bit(qgetenv("GPIO_LIB_ROOT")).trimmed();
    if (!environmentRoot.isEmpty()) {
        libraryRoots.append(environmentRoot);
    }

    // AppImage's runtime exports the original .AppImage path. Use it to find
    // replaceable communication libraries beside the AppImage rather than
    // inside the mounted, read-only AppDir.
    const QString appImagePath =
            QString::fromLocal8Bit(qgetenv("APPIMAGE")).trimmed();
    if (!appImagePath.isEmpty()) {
        const QDir appImageDir(QFileInfo(appImagePath).absolutePath());
        libraryRoots.append(appImageDir.filePath(QStringLiteral("lib")));
        libraryRoots.append(appImageDir.absolutePath());
    }

    // During development the executable is usually inside a build directory.
    // Walk up to the repository root; for deployment, lib/ beside the
    // executable is found on the first iteration.
    QDir searchDir(QCoreApplication::applicationDirPath());
    for (int depth = 0; depth < 10; ++depth) {
        libraryRoots.append(searchDir.filePath(QStringLiteral("lib")));
        if (!searchDir.cdUp()) {
            break;
        }
    }
    libraryRoots.append(QDir::current().filePath(QStringLiteral("lib")));

    libraryRoots.removeDuplicates();
    const QString relativePath = QDir(apiDirectory(version))
            .filePath(QDir(platform).filePath(fileName));
    for (const QString &root : libraryRoots) {
        const QString candidate = QDir(root).filePath(relativePath);
        if (QFileInfo::exists(candidate)) {
            return QDir::cleanPath(candidate);
        }
    }
    return QString();
}

#if defined(Q_OS_LINUX)
bool GpioDriver::loadLibusb(QString *errorMessage)
{
    if (m_libusbHandle) {
        return true;
    }

    // The V1.2.0 x86_64 library leaves libusb symbols unresolved. Loading
    // libusb with RTLD_GLOBAL first makes those symbols visible to QLibrary.
    QStringList candidates;
    const QString bundledLibusb =
            QDir(QCoreApplication::applicationDirPath())
            .filePath(QStringLiteral("../lib/libusb-1.0.so.0"));
    if (QFileInfo::exists(bundledLibusb)) {
        candidates.append(QDir::cleanPath(bundledLibusb));
    }
    candidates.append(QStringLiteral("libusb-1.0.so.0"));
    candidates.append(QStringLiteral("libusb-1.0.so"));

    for (const QString &name : candidates) {
        const QByteArray encodedName = name.toLocal8Bit();
        m_libusbHandle = dlopen(encodedName.constData(),
                                RTLD_LAZY | RTLD_GLOBAL);
        if (m_libusbHandle) {
            return true;
        }
    }

    if (errorMessage) {
        const char *reason = dlerror();
        *errorMessage = QStringLiteral("无法加载 libusb-1.0：%1")
                .arg(reason ? QString::fromLocal8Bit(reason) : QStringLiteral("未知错误"));
    }
    return false;
}

void GpioDriver::unloadLibusb()
{
    if (m_libusbHandle) {
        dlclose(m_libusbHandle);
        m_libusbHandle = nullptr;
    }
}
#endif

void GpioDriver::resetFunctionTable()
{
    *m_functions = Functions();
    m_extendedApi = false;
}

bool GpioDriver::hasLibraryBackend() const
{
    return isLoaded()
            && m_version != ApiVersion::Gpio15
            && m_library
            && m_functions->init;
}

bool GpioDriver::load(ApiVersion version, QString *errorMessage)
{
    unload();
    m_version = version;

    if (version == ApiVersion::Gpio15) {
        m_libraryPath = QStringLiteral("15GPIO 内置 CH341 后端");
        m_backendSelected = true;
        return true;
    }

#if defined(Q_OS_LINUX)
    if (!loadLibusb(errorMessage)) {
        return false;
    }
#endif

    const QString path = findLibrary(version);
    if (path.isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral(
                    "未找到 %1 通信库：lib/%2/%3/%4。"
                    "请将 lib 目录放在 AppImage/可执行文件同目录；"
                    "WinUSB Jetson 库需由 SDK 单独提供。")
                    .arg(apiVersionName(),
                         apiDirectory(version),
                         platformDirectory(),
                         libraryFileName());
        }
#if defined(Q_OS_LINUX)
        unloadLibusb();
#endif
        return false;
    }

    m_library = new QLibrary(path);
    if (!m_library->load()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("加载 %1 失败：%2")
                    .arg(path, m_library->errorString());
        }
        delete m_library;
        m_library = nullptr;
#if defined(Q_OS_LINUX)
        unloadLibusb();
#endif
        return false;
    }

    QStringList missing;
    m_functions->init = resolveRequired<InitFn>(
            m_library, "libgpiopwn_Init", &missing);
    m_functions->deinit = resolveRequired<DeinitFn>(
            m_library, "libgpiopwn_Deinit", &missing);
    m_functions->setTransferTimeout = resolveRequired<SetTimeoutFn>(
            m_library, "libgpiopwn_SetTransferTimeout", &missing);

    if (version == ApiVersion::WinUsb) {
        m_functions->getFirmware32 = resolveRequired<GetFirmware32Fn>(
                m_library, "libgpiopwn_GetFirmwareVersion", &missing);
    } else {
        m_functions->getFirmware8 = resolveRequired<GetFirmware8Fn>(
                m_library, "libgpiopwn_GetFirmwareVersion", &missing);
    }

    m_functions->getAllInputLevels = resolveRequired<GetAllLevelsFn>(
            m_library, "libgpiopwn_GPIO_GetAllInputChannelsLevel", &missing);
    m_functions->getAllOutputLevels = resolveRequired<GetAllLevelsFn>(
            m_library, "libgpiopwn_GPIO_GetAllOutputChannelsLevel", &missing);
    m_functions->setOutputChannel = resolveRequired<SetChannelBoolFn>(
            m_library, "libgpiopwn_GPIO_SetOutputChannelLevel", &missing);

    m_functions->pwmGetAllEndis = resolveRequired<GetAllEndisFn>(
            m_library, "libgpiopwn_PWN_GetAllChannelsEndis", &missing);
    m_functions->pwmSetEndis = resolveRequired<SetChannelBoolFn>(
            m_library, "libgpiopwn_PWN_EndisChannel", &missing);
    m_functions->pwmGetFrequency = resolveRequired<GetChannelU32Fn>(
            m_library, "libgpiopwn_PWN_GetChannelFrequency", &missing);
    m_functions->pwmSetFrequency = resolveRequired<SetChannelU32Fn>(
            m_library, "libgpiopwn_PWN_SetChannelFrequency", &missing);
    m_functions->pwmGetDuty = resolveRequired<GetChannelU8Fn>(
            m_library, "libgpiopwn_PWN_GetChannelDutyRatio", &missing);
    m_functions->pwmSetDuty = resolveRequired<SetChannelU8Fn>(
            m_library, "libgpiopwn_PWN_SetChannelDutyRatio", &missing);
    m_functions->pwmGetOnTimeSteps = resolveRequired<GetChannelU16Fn>(
            m_library, "libgpiopwn_PWN_GetChannelOntimeSteps", &missing);
    m_functions->pwmSetOnTimeSteps = resolveRequired<SetChannelU16Fn>(
            m_library, "libgpiopwn_PWN_SetChannelOntimeSteps", &missing);

    m_functions->adcGetVoltage = resolveRequired<GetAdcVoltageFn>(
            m_library, "libgpiopwn_ADC_GetChannelVoltage", &missing);

    m_functions->dacGetAllEndis = resolveRequired<GetAllEndisFn>(
            m_library, "libgpiopwn_DAC_GetAllChannelsEndis", &missing);
    m_functions->dacSetEndis = resolveRequired<SetChannelBoolFn>(
            m_library, "libgpiopwn_DAC_EndisChannel", &missing);
    m_functions->dacGetWeight = resolveRequired<GetChannelU16Fn>(
            m_library, "libgpiopwn_DAC_GetChannelOutputVoltageWeight", &missing);
    m_functions->dacSetWeight = resolveRequired<SetChannelU16Fn>(
            m_library, "libgpiopwn_DAC_SetChannelOutputVoltageWeight", &missing);

    if (!missing.isEmpty()) {
        if (errorMessage) {
            *errorMessage = QStringLiteral("通信库 %1 缺少必要导出：%2")
                    .arg(path, missing.join(QStringLiteral(", ")));
        }
        unload();
        return false;
    }

    m_functions->setAllOutputLevels = resolveOptional<SetAllLevelsFn>(
            m_library, "libgpiopwn_GPIO_SetAllOutputChannelsLevel");

    m_functions->ping = resolveOptional<VoidFn>(
            m_library, "libgpiopwn_Ping");
    m_functions->pwmStartFixedPulse = resolveOptional<StartFixedPulseFn>(
            m_library, "libgpiopwn_PWM_StartFixedPulse");
    m_functions->pwmGetSentPulseCount = resolveOptional<GetChannelU32Fn>(
            m_library, "libgpiopwn_PWM_GetSentPulseCount");
    m_functions->pwmIsFixedPulseComplete = resolveOptional<GetChannelBoolFn>(
            m_library, "libgpiopwn_PWM_IsFixedPulseComplete");
    m_functions->pwmStopFixedPulse = resolveOptional<StopFixedPulseFn>(
            m_library, "libgpiopwn_PWM_StopFixedPulse");

    m_functions->ptoGetAllStatus = resolveOptional<GetAllEndisFn>(
            m_library, "libgpiopwn_PTO_GetAllChannelsStartop");
    m_functions->ptoStartStop = resolveOptional<PtoStartStopFn>(
            m_library, "libgpiopwn_PTO_Startop");
    m_functions->ptoGetFrequency = resolveOptional<GetChannelU32Fn>(
            m_library, "libgpiopwn_PTO_GetChannelFrequency");
    m_functions->ptoSetFrequency = resolveOptional<SetPtoFrequencyFn>(
            m_library, "libgpiopwn_PTO_SetChannelFrequency");

    m_functions->diCounterStart = resolveOptional<InitFn>(
            m_library, "libgpiopwn_DI_FreqCounterStart");
    m_functions->diCounterReadSummary = resolveOptional<ReadDiSummaryFn>(
            m_library, "libgpiopwn_DI_FreqCounterReadSummary");
    m_functions->diCounterReadChannel = resolveOptional<GetChannelU32Fn>(
            m_library, "libgpiopwn_DI_FreqCounterReadChannel");

    m_extendedApi =
            m_functions->ping
            && m_functions->pwmStartFixedPulse
            && m_functions->pwmGetSentPulseCount
            && m_functions->pwmIsFixedPulseComplete
            && m_functions->pwmStopFixedPulse
            && m_functions->ptoGetAllStatus
            && m_functions->ptoStartStop
            && m_functions->ptoGetFrequency
            && m_functions->ptoSetFrequency
            && m_functions->diCounterStart
            && m_functions->diCounterReadSummary
            && m_functions->diCounterReadChannel;

    m_libraryPath = path;
    m_backendSelected = true;
    return true;
}

void GpioDriver::unload()
{
    if (m_deviceInitialized) {
        deinitDevice();
    }
    if (m_library) {
        m_library->unload();
        delete m_library;
        m_library = nullptr;
    }
    m_libraryPath.clear();
    m_backendSelected = false;
    resetFunctionTable();
#if defined(Q_OS_LINUX)
    unloadLibusb();
#endif
}

bool GpioDriver::isLoaded() const
{
    return m_backendSelected && m_version == ApiVersion::Gpio15
            ? true
            : (m_backendSelected && m_library && m_functions->init);
}

GpioDriver::ApiVersion GpioDriver::apiVersion() const
{
    return m_version;
}

QString GpioDriver::libraryPath() const
{
    return m_libraryPath;
}

QString GpioDriver::apiVersionName() const
{
    switch (m_version) {
    case ApiVersion::WinUsb:
        return QStringLiteral("WinUSB (V1.2.6+)");
    case ApiVersion::Gpio15:
        return QStringLiteral("15GPIO");
    case ApiVersion::Hid:
    default:
        return QStringLiteral("HID (V1.2.0)");
    }
}

bool GpioDriver::supportsExtendedApi() const
{
    return hasLibraryBackend()
            && m_version == ApiVersion::WinUsb
            && m_extendedApi;
}

bool GpioDriver::supportsBulkOutput() const
{
    if (m_version == ApiVersion::Gpio15) {
        return isLoaded();
    }
    return hasLibraryBackend()
            && m_version == ApiVersion::WinUsb
            && m_functions->setAllOutputLevels;
}

bool GpioDriver::isGpio15() const
{
    return m_version == ApiVersion::Gpio15;
}

bool GpioDriver::initDevice()
{
    if (!isLoaded()) {
        return false;
    }
    if (m_deviceInitialized) {
        return true;
    }
    if (m_version == ApiVersion::Gpio15) {
        if (!m_gpio15->openDevice(0)) {
            return false;
        }
        m_deviceInitialized = true;
        return true;
    }
    if (!m_functions->init()) {
        return false;
    }
    m_deviceInitialized = true;
    m_functions->setTransferTimeout(2000);
    return true;
}

void GpioDriver::deinitDevice()
{
    if (m_version == ApiVersion::Gpio15) {
        m_gpio15->closeDevice();
    } else if (m_deviceInitialized && m_functions->deinit) {
        m_functions->deinit();
    }
    m_deviceInitialized = false;
}

void GpioDriver::setTransferTimeout(quint32 timeoutMs)
{
    if (hasLibraryBackend()) {
        m_functions->setTransferTimeout(timeoutMs);
    }
}

bool GpioDriver::firmwareVersionText(QString *text) const
{
    if (!isLoaded()) {
        return false;
    }

    if (m_version == ApiVersion::Gpio15) {
        if (text) {
            QString value = m_gpio15->deviceName();
            if (!m_gpio15->driverVersion().isEmpty()) {
                value += QStringLiteral("，驱动 %1").arg(
                        m_gpio15->driverVersion());
            }
            value += QStringLiteral("，7DI/8DO");
            *text = value;
        }
        return true;
    }

    if (m_version == ApiVersion::WinUsb) {
        const quint32 raw = m_functions->getFirmware32();
        if (raw == 0) {
            return false;
        }
        const quint8 major = static_cast<quint8>((raw >> 16) & 0xFF);
        const quint8 minor = static_cast<quint8>((raw >> 8) & 0xFF);
        const quint8 patch = static_cast<quint8>(raw & 0xFF);
        if (text) {
            const QString rawHex = QStringLiteral("0x%1")
                    .arg(raw, 8, 16, QLatin1Char('0'))
                    .toUpper()
                    .replace(QStringLiteral("0X"), QStringLiteral("0x"));
            *text = QStringLiteral("%1.%2.%3 (0x%4)")
                    .arg(static_cast<int>(major))
                    .arg(static_cast<int>(minor))
                    .arg(static_cast<int>(patch))
                    .arg(rawHex.mid(2));
        }
    } else {
        const quint8 raw = m_functions->getFirmware8();
        if (raw == 0) {
            return false;
        }
        if (text) {
            const QString rawHex = QStringLiteral("0x%1")
                    .arg(raw, 2, 16, QLatin1Char('0'))
                    .toUpper()
                    .replace(QStringLiteral("0X"), QStringLiteral("0x"));
            *text = QStringLiteral("%1 (%2)")
                    .arg(rawHex)
                    .arg(static_cast<int>(raw));
        }
    }
    return true;
}

QString GpioDriver::deviceError() const
{
    return m_version == ApiVersion::Gpio15
            ? m_gpio15->lastError()
            : QString();
}

void GpioDriver::ping()
{
    if (supportsExtendedApi() && m_functions->ping) {
        m_functions->ping();
    }
}

quint16 GpioDriver::readInputLevels() const
{
    if (m_version == ApiVersion::Gpio15 && m_deviceInitialized) {
        quint16 mask = 0;
        m_gpio15->readInputMask(&mask);
        return mask;
    }
    return hasLibraryBackend() ? m_functions->getAllInputLevels() : 0;
}

quint16 GpioDriver::readOutputLevels() const
{
    if (m_version == ApiVersion::Gpio15) {
        return m_deviceInitialized ? m_gpio15->outputMask() : 0;
    }
    return hasLibraryBackend() ? m_functions->getAllOutputLevels() : 0;
}

void GpioDriver::setOutputChannel(quint8 channelOrder, bool level) const
{
    if (m_version == ApiVersion::Gpio15) {
        if (m_deviceInitialized) {
            m_gpio15->setOutputChannel(channelOrder, level);
        }
    } else if (hasLibraryBackend()) {
        m_functions->setOutputChannel(channelOrder, level);
    }
}

bool GpioDriver::setAllOutputChannels(quint16 channelMask, bool level) const
{
    if (!isLoaded()) {
        return false;
    }
    if (m_version == ApiVersion::Gpio15) {
        if (!m_deviceInitialized) {
            return false;
        }
        const quint16 activeMask = 0x00FF;
        const quint16 selectedMask = channelMask & activeMask;
        const quint16 values = level
                ? selectedMask
                : static_cast<quint16>(m_gpio15->outputMask() & ~selectedMask);
        return m_gpio15->setAllOutputs(values);
    }
    // Some HID V1.2.0 binaries export this symbol, but the HID firmware
    // contract does not define it. Only WinUSB is allowed to call it.
    if (m_version == ApiVersion::WinUsb && m_functions->setAllOutputLevels) {
        m_functions->setAllOutputLevels(channelMask, level);
        return true;
    }
    for (int bit = 0; bit < 16; ++bit) {
        if (channelMask & (quint16(1) << bit)) {
            m_functions->setOutputChannel(static_cast<quint8>(bit + 1), level);
        }
    }
    return false;
}

quint8 GpioDriver::pwmEnableMask() const
{
    return hasLibraryBackend() ? m_functions->pwmGetAllEndis() : 0;
}

bool GpioDriver::setPwmEnabled(quint8 channelOrder, bool enabled) const
{
    if (!hasLibraryBackend()) {
        return false;
    }
    // HID V1.2.0 uses true=stop; WinUSB uses true=enable.
    const bool nativeArgument =
            m_version == ApiVersion::WinUsb ? enabled : !enabled;
    m_functions->pwmSetEndis(channelOrder, nativeArgument);
    return true;
}

bool GpioDriver::pwmChannelEnabled(quint8 allChannelsMask, quint8 channelOrder) const
{
    if (!hasLibraryBackend() || channelOrder == 0 || channelOrder > 8) {
        return false;
    }
    const bool bitSet = (allChannelsMask & (quint8(1) << (channelOrder - 1))) != 0;
    return m_version == ApiVersion::WinUsb ? bitSet : !bitSet;
}

quint32 GpioDriver::pwmFrequency(quint8 channelOrder) const
{
    return hasLibraryBackend() ? m_functions->pwmGetFrequency(channelOrder) : 0;
}

void GpioDriver::setPwmFrequency(quint8 channelOrder, quint32 frequencyHz) const
{
    if (hasLibraryBackend()) {
        m_functions->pwmSetFrequency(channelOrder, frequencyHz);
    }
}

quint8 GpioDriver::pwmDutyRatio(quint8 channelOrder) const
{
    return hasLibraryBackend() ? m_functions->pwmGetDuty(channelOrder) : 0;
}

void GpioDriver::setPwmDutyRatio(quint8 channelOrder, quint8 dutyPercent) const
{
    if (hasLibraryBackend()) {
        m_functions->pwmSetDuty(channelOrder, dutyPercent);
    }
}

quint16 GpioDriver::pwmOnTimeSteps(quint8 channelOrder) const
{
    return hasLibraryBackend()
            ? m_functions->pwmGetOnTimeSteps(channelOrder)
            : 0;
}

void GpioDriver::setPwmOnTimeSteps(quint8 channelOrder, quint16 steps) const
{
    if (hasLibraryBackend()) {
        m_functions->pwmSetOnTimeSteps(channelOrder, steps);
    }
}

bool GpioDriver::startFixedPulse(quint8 channelOrder, quint32 pulseCount) const
{
    return supportsExtendedApi()
            && m_functions->pwmStartFixedPulse(channelOrder, pulseCount);
}

quint32 GpioDriver::sentPulseCount(quint8 channelOrder) const
{
    return supportsExtendedApi()
            ? m_functions->pwmGetSentPulseCount(channelOrder)
            : 0;
}

bool GpioDriver::isFixedPulseComplete(quint8 channelOrder) const
{
    return supportsExtendedApi()
            && m_functions->pwmIsFixedPulseComplete(channelOrder);
}

bool GpioDriver::stopFixedPulse(quint8 channelOrder) const
{
    return supportsExtendedApi()
            && m_functions->pwmStopFixedPulse(channelOrder);
}

float GpioDriver::adcVoltage(quint8 channelOrder) const
{
    return hasLibraryBackend()
            ? m_functions->adcGetVoltage(channelOrder)
            : 0.0f;
}

quint8 GpioDriver::dacEnableMask() const
{
    return hasLibraryBackend() ? m_functions->dacGetAllEndis() : 0;
}

bool GpioDriver::setDacEnabled(quint8 channelOrder, bool enabled) const
{
    if (!hasLibraryBackend()) {
        return false;
    }
    const bool nativeArgument =
            m_version == ApiVersion::WinUsb ? enabled : !enabled;
    m_functions->dacSetEndis(channelOrder, nativeArgument);
    return true;
}

bool GpioDriver::dacChannelEnabled(quint8 allChannelsMask, quint8 channelOrder) const
{
    if (!hasLibraryBackend() || channelOrder == 0 || channelOrder > 8) {
        return false;
    }
    const bool bitSet = (allChannelsMask & (quint8(1) << (channelOrder - 1))) != 0;
    return m_version == ApiVersion::WinUsb ? bitSet : !bitSet;
}

quint16 GpioDriver::dacWeight(quint8 channelOrder) const
{
    return hasLibraryBackend() ? m_functions->dacGetWeight(channelOrder) : 0;
}

void GpioDriver::setDacWeight(quint8 channelOrder, quint16 weight) const
{
    if (hasLibraryBackend()) {
        m_functions->dacSetWeight(channelOrder, weight);
    }
}

quint8 GpioDriver::ptoStatusMask() const
{
    return supportsExtendedApi() ? m_functions->ptoGetAllStatus() : 0;
}

bool GpioDriver::ptoStartStop(quint8 channelOrder, bool start, quint32 pulseCount) const
{
    return supportsExtendedApi()
            && m_functions->ptoStartStop(channelOrder, start, pulseCount);
}

quint32 GpioDriver::ptoFrequency(quint8 channelOrder) const
{
    return supportsExtendedApi() ? m_functions->ptoGetFrequency(channelOrder) : 0;
}

bool GpioDriver::setPtoFrequency(quint8 channelOrder, quint32 frequencyHz) const
{
    return supportsExtendedApi()
            && m_functions->ptoSetFrequency(channelOrder, frequencyHz);
}

bool GpioDriver::ptoChannelRunning(quint8 statusMask, quint8 channelOrder) const
{
    if (channelOrder == 0 || channelOrder > 8) {
        return false;
    }
    return (statusMask & (quint8(1) << (channelOrder - 1))) != 0;
}

bool GpioDriver::startDiFrequencyCounter() const
{
    return supportsExtendedApi() && m_functions->diCounterStart();
}

bool GpioDriver::readDiCounterSummary(quint32 *totalCount, quint32 *elapsedMs) const
{
    return supportsExtendedApi()
            && m_functions->diCounterReadSummary(totalCount, elapsedMs);
}

quint32 GpioDriver::readDiChannelCount(quint8 zeroBasedChannel) const
{
    return supportsExtendedApi()
            ? m_functions->diCounterReadChannel(zeroBasedChannel)
            : 0;
}
