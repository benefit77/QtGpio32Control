#include "gpio15backend.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLibrary>
#include <QStringList>

namespace {

// Logical GPIO -> CH341 physical pin bit.
const int kGpioId[15] = {
    15, 14, 8, 9, 10, 11, 0, 1, 2, 3, 4, 5, 6, 7, 13
};

// +3000 is the model number for the 15GPIO adapter.
const int kDiGpio[7] = {0, 1, 2, 3, 4, 5, 14};
const int kDoGpio[8] = {6, 7, 8, 9, 10, 11, 12, 13};

#if defined(Q_OS_LINUX)
constexpr unsigned long kGetDrvVersionIoctl = 0x80025780UL;
constexpr unsigned long kPipeDataWriteIoctl = 0xC00257B1UL;
constexpr unsigned long kPipeWriteReadIoctl = 0xC00257B2UL;
constexpr int kCh341PacketLength = 32;
constexpr int kMaxBufferLength = 0x1000;
constexpr unsigned char kCmdSetOutput = 0xA1;
constexpr unsigned char kCmdGetInput = 0xA0;
constexpr unsigned char kI2cStreamMax = 0x3F;
#endif

} // namespace

#if defined(Q_OS_WIN)
#include <windows.h>

struct Gpio15Backend::Functions
{
    using OpenDeviceFn = HANDLE (WINAPI *)(ULONG);
    using CloseDeviceFn = void (WINAPI *)(ULONG);
    using GetDriverVersionFn = ULONG (WINAPI *)();
    using GetInputFn = int (WINAPI *)(ULONG, ULONG *);
    using SetOutputFn = int (WINAPI *)(ULONG, ULONG, ULONG, ULONG);

    OpenDeviceFn openDevice = nullptr;
    CloseDeviceFn closeDevice = nullptr;
    GetDriverVersionFn getDriverVersion = nullptr;
    GetInputFn getInput = nullptr;
    SetOutputFn setOutput = nullptr;
};
#else
struct Gpio15Backend::Functions
{
};
#endif

Gpio15Backend::Gpio15Backend()
    : m_deviceIndex(0)
    , m_open(false)
    , m_cachedDir(0)
    , m_cachedData(0)
#if defined(Q_OS_LINUX)
    , m_fd(-1)
#elif defined(Q_OS_WIN)
    , m_library(nullptr)
    , m_functions(new Functions)
#endif
{
}

Gpio15Backend::~Gpio15Backend()
{
    closeDevice();
#if defined(Q_OS_WIN)
    delete m_functions;
    m_functions = nullptr;
#endif
}

bool Gpio15Backend::isOpen() const
{
    return m_open;
}

QString Gpio15Backend::deviceName() const
{
    return m_deviceName;
}

QString Gpio15Backend::driverVersion() const
{
    return m_driverVersion;
}

QString Gpio15Backend::lastError() const
{
    return m_lastError;
}

bool Gpio15Backend::fail(const QString &message)
{
    m_lastError = message;
    return false;
}

quint32 Gpio15Backend::physicalToLogical(quint32 physical)
{
    quint32 logical = 0;
    for (int i = 0; i < 15; ++i) {
        if (physical & (quint32(1) << kGpioId[i])) {
            logical |= (quint32(1) << i);
        }
    }
    return logical;
}

quint32 Gpio15Backend::logicalToPhysical(quint32 logical)
{
    quint32 physical = 0;
    for (int i = 0; i < 15; ++i) {
        if (logical & (quint32(1) << i)) {
            physical |= (quint32(1) << kGpioId[i]);
        }
    }
    return physical;
}

#if defined(Q_OS_LINUX)

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {

bool ch34xWriteData(int fd, const unsigned char *buffer, quint32 length)
{
    if (length > static_cast<quint32>(kMaxBufferLength)) {
        length = kMaxBufferLength;
    }
    unsigned char *argument =
            static_cast<unsigned char *>(std::malloc(4 + length));
    if (!argument) {
        return false;
    }
    std::memcpy(argument, &length, 4);
    std::memcpy(argument + 4, buffer, length);
    const int result =
            ioctl(fd, kPipeDataWriteIoctl,
                  reinterpret_cast<unsigned long>(argument));
    std::free(argument);
    return result >= 0;
}

bool ch34xWriteRead(int fd, quint32 writeLength,
                    const unsigned char *writeBuffer,
                    quint32 *readLength, unsigned char *readBuffer)
{
    if (!readLength || !readBuffer || writeLength < 9) {
        return false;
    }
    const unsigned char readStep = writeBuffer[writeLength - 8];
    const unsigned char readTimes = writeBuffer[writeLength - 4];
    const quint32 totalRead =
            static_cast<quint32>(readStep) * static_cast<quint32>(readTimes);
    if (totalRead == 0 || totalRead > static_cast<quint32>(kMaxBufferLength)) {
        return false;
    }

    const size_t allocation =
            16 + static_cast<size_t>(kMaxBufferLength) * 2;
    unsigned char *argument =
            static_cast<unsigned char *>(std::malloc(allocation));
    if (!argument) {
        return false;
    }
    std::memset(argument, 0, allocation);
    std::memcpy(argument, &writeLength, 4);
    argument[8] = readStep;
    argument[12] = readTimes;
    std::memcpy(argument + 16, writeBuffer, writeLength);

    const int result =
            ioctl(fd, kPipeWriteReadIoctl,
                  reinterpret_cast<unsigned long>(argument));
    if (result < 0) {
        std::free(argument);
        return false;
    }
    std::memcpy(readLength, argument + 4, 4);
    if (*readLength > static_cast<quint32>(kMaxBufferLength)) {
        *readLength = kMaxBufferLength;
    }
    std::memcpy(readBuffer, argument + 16 + kMaxBufferLength, *readLength);
    std::free(argument);
    return true;
}

} // namespace

bool Gpio15Backend::openDevice(int index)
{
    if (m_open) {
        closeDevice();
    }
    if (index < 0 || index > 15) {
        return fail(QStringLiteral("无效的 CH341 设备序号: %1").arg(index));
    }

    m_deviceIndex = index;
    const QByteArray path =
            QStringLiteral("/dev/ch34x_pis%1").arg(index).toLocal8Bit();
    m_fd = ::open(path.constData(), O_RDWR);
    if (m_fd < 0) {
        return fail(QStringLiteral("无法打开 %1：%2。请确认已安装 ch34x_pis 驱动")
                    .arg(QString::fromLocal8Bit(path),
                         QString::fromLocal8Bit(std::strerror(errno))));
    }

    m_deviceName = QString::fromLocal8Bit(path);
    m_driverVersion.clear();
    quint16 version = 0;
    if (ioctl(m_fd, kGetDrvVersionIoctl,
              reinterpret_cast<unsigned long>(&version)) == 0) {
        m_driverVersion = QStringLiteral("v%1.%2")
                .arg((version >> 8) & 0xFF)
                .arg(version & 0xFF);
    }

    m_cachedDir = 0;
    for (int gpio : kDoGpio) {
        m_cachedDir |= (quint32(1) << gpio);
    }
    m_cachedData = 0;
    m_lastError.clear();
    m_open = true;

    if (!writeOutputState()) {
        closeDevice();
        return fail(QStringLiteral("CH341 初始化 GPIO 方向失败"));
    }
    return true;
}

void Gpio15Backend::closeDevice()
{
    if (m_fd >= 0) {
        ::close(m_fd);
        m_fd = -1;
    }
    m_open = false;
}

bool Gpio15Backend::writeOutputState()
{
    if (!m_open || m_fd < 0) {
        return false;
    }

    const quint32 mappedDir = logicalToPhysical(m_cachedDir);
    const quint32 mappedData = logicalToPhysical(m_cachedData);

    unsigned char command[kCh341PacketLength] = {0};
    command[0] = kCmdSetOutput;
    command[1] = 0x6A;
    command[2] = 0x1F;
    command[3] = static_cast<unsigned char>((mappedData >> 8) & 0xEF);
    command[4] = static_cast<unsigned char>(((mappedDir >> 8) & 0xEF) | 0x10);
    command[5] = static_cast<unsigned char>(mappedData & 0xFF);
    command[6] = static_cast<unsigned char>(mappedDir & 0xFF);
    command[7] = static_cast<unsigned char>((mappedData >> 16) & 0x0F);
    return ch34xWriteData(m_fd, command, 11);
}

bool Gpio15Backend::readRawInput(quint32 *logicalStatus)
{
    if (!m_open || m_fd < 0 || !logicalStatus) {
        return false;
    }
    // CH341GetInput may return the full I2C stream length (up to 0x3F).
    unsigned char buffer[kMaxBufferLength] = {0};
    buffer[0] = kCmdGetInput;
    buffer[1] = kI2cStreamMax;
    buffer[5] = 1;
    quint32 length = 0;
    if (!ch34xWriteRead(m_fd, 9, buffer, &length, buffer)
            || length < 3) {
        return false;
    }
    const quint32 physical =
            static_cast<quint32>(buffer[0])
            | (static_cast<quint32>(buffer[1] & 0xEF) << 8)
            | (static_cast<quint32>(buffer[2] & 0x80) << 16);
    *logicalStatus = physicalToLogical(physical);
    return true;
}

#elif defined(Q_OS_WIN)

namespace {

QStringList ch341DllCandidates()
{
    QStringList files;
    QDir appDir(QCoreApplication::applicationDirPath());
    for (int depth = 0; depth < 10; ++depth) {
        files << appDir.filePath(QStringLiteral("lib/gpio15/win64/CH341DLLA64.dll"));
        files << appDir.filePath(QStringLiteral("CH341DLLA64.dll"));
        files << appDir.filePath(QStringLiteral("lib/gpio15/win64/CH341DLL64.dll"));
        files << appDir.filePath(QStringLiteral("CH341DLL64.dll"));
        if (!appDir.cdUp()) {
            break;
        }
    }
    files << QDir::current().filePath(QStringLiteral("lib/gpio15/win64/CH341DLLA64.dll"));
    files << QStringLiteral("CH341DLLA64.dll");
    files << QStringLiteral("CH341DLL64.dll");
    files << QStringLiteral("CH341DLL.dll");
    files.removeDuplicates();
    return files;
}

} // namespace

bool Gpio15Backend::openDevice(int index)
{
    if (m_open) {
        closeDevice();
    }
    m_deviceIndex = index;
    m_lastError.clear();

    if (!m_library) {
        for (const QString &candidate : ch341DllCandidates()) {
            if (candidate.contains(QLatin1Char('/'))
                    && !QFileInfo::exists(candidate)) {
                continue;
            }
            QLibrary *library = new QLibrary(candidate);
            if (library->load()) {
                m_library = library;
                break;
            }
            delete library;
        }
    }
    if (!m_library) {
        return fail(QStringLiteral(
                "无法加载 CH341DLLA64.dll。64 位程序需要 64 位 CH341 DLL。"));
    }

    auto resolve = [this](const char *name) -> QFunctionPointer {
        return m_library->resolve(name);
    };
    m_functions->openDevice =
            reinterpret_cast<Functions::OpenDeviceFn>(
                resolve("CH341OpenDevice"));
    if (!m_functions->openDevice) {
        m_functions->openDevice =
                reinterpret_cast<Functions::OpenDeviceFn>(
                    resolve("CH341OpenDeviceEx"));
    }
    m_functions->closeDevice =
            reinterpret_cast<Functions::CloseDeviceFn>(
                resolve("CH341CloseDevice"));
    if (!m_functions->closeDevice) {
        m_functions->closeDevice =
                reinterpret_cast<Functions::CloseDeviceFn>(
                    resolve("CH341CloseDeviceEx"));
    }
    m_functions->getDriverVersion =
            reinterpret_cast<Functions::GetDriverVersionFn>(
                resolve("CH341GetDrvVersion"));
    m_functions->getInput =
            reinterpret_cast<Functions::GetInputFn>(
                resolve("CH341GetInput"));
    m_functions->setOutput =
            reinterpret_cast<Functions::SetOutputFn>(
                resolve("CH341SetOutput"));

    QStringList missing;
    if (!m_functions->openDevice) missing << QStringLiteral("CH341OpenDevice");
    if (!m_functions->closeDevice) missing << QStringLiteral("CH341CloseDevice");
    if (!m_functions->getInput) missing << QStringLiteral("CH341GetInput");
    if (!m_functions->setOutput) missing << QStringLiteral("CH341SetOutput");
    if (!missing.isEmpty()) {
        return fail(QStringLiteral("CH341DLLA64.dll 缺少函数: %1")
                    .arg(missing.join(QStringLiteral(", "))));
    }

    if (!m_functions->openDevice(static_cast<ULONG>(index))) {
        return fail(QStringLiteral("CH341 打开设备 #%1 失败").arg(index));
    }
    m_open = true;
    m_deviceName = QStringLiteral("CH341 #%1").arg(index);

    if (m_functions->getDriverVersion) {
        const ULONG version = m_functions->getDriverVersion();
        if (version != 0) {
            m_driverVersion = QStringLiteral("v%1.%2")
                    .arg((version >> 8) & 0xFF)
                    .arg(version & 0xFF);
        }
    }

    m_cachedDir = 0;
    for (int gpio : kDoGpio) {
        m_cachedDir |= (quint32(1) << gpio);
    }
    m_cachedData = 0;
    if (!writeOutputState()) {
        closeDevice();
        return fail(QStringLiteral("CH341 初始化 GPIO 方向失败"));
    }
    return true;
}

void Gpio15Backend::closeDevice()
{
    if (m_open && m_functions && m_functions->closeDevice) {
        m_functions->closeDevice(static_cast<ULONG>(m_deviceIndex));
    }
    m_open = false;
    if (m_library) {
        m_library->unload();
        delete m_library;
        m_library = nullptr;
        *m_functions = Functions();
    }
}

bool Gpio15Backend::writeOutputState()
{
    if (!m_open || !m_functions || !m_functions->setOutput) {
        return false;
    }
    return m_functions->setOutput(
                static_cast<ULONG>(m_deviceIndex),
                0x1F,
                static_cast<ULONG>(logicalToPhysical(m_cachedDir)),
                static_cast<ULONG>(logicalToPhysical(m_cachedData)))
            != 0;
}

bool Gpio15Backend::readRawInput(quint32 *logicalStatus)
{
    if (!m_open || !m_functions || !m_functions->getInput
            || !logicalStatus) {
        return false;
    }
    ULONG physical = 0;
    if (!m_functions->getInput(static_cast<ULONG>(m_deviceIndex),
                               &physical)) {
        return false;
    }
    *logicalStatus = physicalToLogical(static_cast<quint32>(physical));
    return true;
}

#else

bool Gpio15Backend::openDevice(int)
{
    return fail(QStringLiteral("15GPIO 仅支持 Windows 和 Linux"));
}

void Gpio15Backend::closeDevice()
{
    m_open = false;
}

bool Gpio15Backend::writeOutputState()
{
    return false;
}

bool Gpio15Backend::readRawInput(quint32 *)
{
    return false;
}

#endif

bool Gpio15Backend::readInputMask(quint16 *mask)
{
    if (!mask) {
        return false;
    }
    quint32 logical = 0;
    if (!readRawInput(&logical)) {
        return false;
    }
    quint16 result = 0;
    for (int i = 0; i < 7; ++i) {
        if (logical & (quint32(1) << kDiGpio[i])) {
            result |= static_cast<quint16>(1u << i);
        }
    }
    *mask = result;
    return true;
}

quint16 Gpio15Backend::outputMask() const
{
    quint16 mask = 0;
    for (int i = 0; i < 8; ++i) {
        if (m_cachedData & (quint32(1) << kDoGpio[i])) {
            mask |= static_cast<quint16>(1u << i);
        }
    }
    return mask;
}

bool Gpio15Backend::setOutputChannel(quint8 channelOrder, bool high)
{
    if (!m_open || channelOrder == 0 || channelOrder > 8) {
        return false;
    }
    const int gpio = kDoGpio[channelOrder - 1];
    const quint32 oldDir = m_cachedDir;
    const quint32 oldData = m_cachedData;
    m_cachedDir |= (quint32(1) << gpio);
    if (high) {
        m_cachedData |= (quint32(1) << gpio);
    } else {
        m_cachedData &= ~(quint32(1) << gpio);
    }
    if (!writeOutputState()) {
        m_cachedDir = oldDir;
        m_cachedData = oldData;
        return false;
    }
    return true;
}

bool Gpio15Backend::setAllOutputs(quint16 values)
{
    if (!m_open) {
        return false;
    }
    const quint32 oldData = m_cachedData;
    for (int i = 0; i < 8; ++i) {
        const int gpio = kDoGpio[i];
        m_cachedDir |= (quint32(1) << gpio);
        if (values & static_cast<quint16>(1u << i)) {
            m_cachedData |= (quint32(1) << gpio);
        } else {
            m_cachedData &= ~(quint32(1) << gpio);
        }
    }
    if (!writeOutputState()) {
        m_cachedData = oldData;
        return false;
    }
    return true;
}
