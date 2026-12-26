#ifndef GPIOPWNDRIVER_H
#define GPIOPWNDRIVER_H

#include <QString>
#include <QtGlobal>

class QLibrary;
class Gpio15Backend;

// Runtime adapter for the supported devices:
//   - HID: fixed V1.2.0 library
//   - WinUSB: V1.2.6+ library, replaceable as WinUSB releases are updated
//   - 15GPIO: CH341, 7 fixed DI and 8 fixed DO channels
// The libraries export the same names, so they must not be linked statically
// into one executable. This class loads one selected library and normalizes
// API differences (notably EndisChannel polarity).
class GpioDriver
{
public:
    enum class ApiVersion {
        Hid,
        WinUsb,
        Gpio15
    };

    GpioDriver();
    ~GpioDriver();

    GpioDriver(const GpioDriver &) = delete;
    GpioDriver &operator=(const GpioDriver &) = delete;

    bool load(ApiVersion version, QString *errorMessage = nullptr);
    void unload();

    bool isLoaded() const;
    ApiVersion apiVersion() const;
    QString libraryPath() const;
    QString apiVersionName() const;
    bool supportsExtendedApi() const;
    bool supportsBulkOutput() const;
    bool isGpio15() const;

    bool initDevice();
    void deinitDevice();
    void setTransferTimeout(quint32 timeoutMs);
    bool firmwareVersionText(QString *text) const;
    QString deviceError() const;

    // WinUSB heartbeat
    void ping();

    // GPIO
    quint16 readInputLevels() const;
    quint16 readOutputLevels() const;
    void setOutputChannel(quint8 channelOrder, bool level) const;
    bool setAllOutputChannels(quint16 channelMask, bool level) const;

    // Continuous PWM
    quint8 pwmEnableMask() const;
    bool setPwmEnabled(quint8 channelOrder, bool enabled) const;
    bool pwmChannelEnabled(quint8 allChannelsMask, quint8 channelOrder) const;
    quint32 pwmFrequency(quint8 channelOrder) const;
    void setPwmFrequency(quint8 channelOrder, quint32 frequencyHz) const;
    quint8 pwmDutyRatio(quint8 channelOrder) const;
    void setPwmDutyRatio(quint8 channelOrder, quint8 dutyPercent) const;
    quint16 pwmOnTimeSteps(quint8 channelOrder) const;
    void setPwmOnTimeSteps(quint8 channelOrder, quint16 steps) const;

    // WinUSB fixed pulse PWM
    bool startFixedPulse(quint8 channelOrder, quint32 pulseCount) const;
    quint32 sentPulseCount(quint8 channelOrder) const;
    bool isFixedPulseComplete(quint8 channelOrder) const;
    bool stopFixedPulse(quint8 channelOrder) const;

    // ADC / DAC
    float adcVoltage(quint8 channelOrder) const;
    quint8 dacEnableMask() const;
    bool setDacEnabled(quint8 channelOrder, bool enabled) const;
    bool dacChannelEnabled(quint8 allChannelsMask, quint8 channelOrder) const;
    quint16 dacWeight(quint8 channelOrder) const;
    void setDacWeight(quint8 channelOrder, quint16 weight) const;

    // WinUSB PTO
    quint8 ptoStatusMask() const;
    bool ptoStartStop(quint8 channelOrder, bool start, quint32 pulseCount) const;
    quint32 ptoFrequency(quint8 channelOrder) const;
    bool setPtoFrequency(quint8 channelOrder, quint32 frequencyHz) const;
    bool ptoChannelRunning(quint8 statusMask, quint8 channelOrder) const;

    // WinUSB DI frequency counter
    bool startDiFrequencyCounter() const;
    bool readDiCounterSummary(quint32 *totalCount, quint32 *elapsedMs) const;
    quint32 readDiChannelCount(quint8 zeroBasedChannel) const;

private:
    struct Functions;

    static QString platformDirectory();
    static QString apiDirectory(ApiVersion version);
    static QString libraryFileName();
    QString findLibrary(ApiVersion version) const;
    void resetFunctionTable();
    bool hasLibraryBackend() const;

#if defined(Q_OS_LINUX)
    bool loadLibusb(QString *errorMessage);
    void unloadLibusb();
#endif

    ApiVersion m_version;
    QLibrary *m_library;
    Functions *m_functions;
    Gpio15Backend *m_gpio15;
    bool m_backendSelected;
    bool m_extendedApi;
    bool m_deviceInitialized;
    QString m_libraryPath;

#if defined(Q_OS_LINUX)
    void *m_libusbHandle;
#endif
};

#endif // GPIOPWNDRIVER_H
