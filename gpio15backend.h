#ifndef GPIO15BACKEND_H
#define GPIO15BACKEND_H

#include <QString>
#include <QtGlobal>

class QLibrary;

// CH341 based 15GPIO device: 7 fixed DI channels and 8 fixed DO channels.
// Windows uses the vendor CH341DLLA64.dll; Linux uses /dev/ch34x_pisN.
class Gpio15Backend
{
public:
    Gpio15Backend();
    ~Gpio15Backend();

    Gpio15Backend(const Gpio15Backend &) = delete;
    Gpio15Backend &operator=(const Gpio15Backend &) = delete;

    bool openDevice(int index = 0);
    void closeDevice();
    bool isOpen() const;

    QString deviceName() const;
    QString driverVersion() const;
    QString lastError() const;

    // Channel masks are normalized:
    //   DI1..DI7 -> bits 0..6
    //   DO1..DO8 -> bits 0..7
    bool readInputMask(quint16 *mask);
    quint16 outputMask() const;
    bool setOutputChannel(quint8 channelOrder, bool high);
    bool setAllOutputs(quint16 values);

private:
    struct Functions;

    static quint32 physicalToLogical(quint32 physical);
    static quint32 logicalToPhysical(quint32 logical);

    bool writeOutputState();
    bool readRawInput(quint32 *logicalStatus);
    bool fail(const QString &message);

    int m_deviceIndex;
    bool m_open;
    quint32 m_cachedDir;
    quint32 m_cachedData;
    QString m_deviceName;
    QString m_driverVersion;
    QString m_lastError;

#if defined(Q_OS_LINUX)
    int m_fd;
#elif defined(Q_OS_WIN)
    QLibrary *m_library;
    Functions *m_functions;
#endif
};

#endif // GPIO15BACKEND_H
