#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QtGlobal>

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QPushButton;
class QSlider;
class QSpinBox;
class QTabWidget;
class QTableWidget;
class QTextEdit;
class QTimer;
class GpioDriver;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void onApiVersionChanged(int index);

    void on_btnConnect_clicked();
    void on_btnDisconnect_clicked();
    void on_btnPing_clicked();

    void on_btnRefreshInput_clicked();
    void on_inputPollTimer();
    void onOutputChannelToggle(int channelIndex);
    void onDoSpeedTestToggled(bool checked);
    void on_btnAllOutputHigh_clicked();
    void on_btnAllOutputLow_clicked();
    void on_btnApplyOutputs_clicked();

    void on_btnPwmApply_clicked();
    void on_btnPwmStart_clicked();
    void on_btnPwmStop_clicked();
    void on_btnPwmRead_clicked();
    void on_btnPwmPulseStart_clicked();
    void on_btnPwmPulseStop_clicked();
    void on_btnPwmPulseRefresh_clicked();
    void on_fixedPulseTimer();

    void on_btnAdcRead_clicked();

    void on_btnDacApply_clicked();
    void on_btnDacStart_clicked();
    void on_btnDacStop_clicked();
    void on_btnDacRead_clicked();

    void on_btnPtoApplyFrequency_clicked();
    void on_btnPtoStart_clicked();
    void on_btnPtoStop_clicked();
    void on_btnPtoRead_clicked();

    void on_btnDiCounterStart_clicked();
    void on_btnDiCounterRead_clicked();

    void on_btnClearLog_clicked();

private:
    void setupUi();
    void updateConnectionState(bool connected);
    void updateDeviceUiForSelection();
    void updateApiCapabilities();
    void updateFirmwareVersion();
    void updateInputChannelsDisplay(quint16 value);
    void updateOutputChannelsDisplay(quint16 value);
    void refreshInputLevels(bool writeLog);
    void refreshFixedPulseStatus(quint8 channelOrder);
    void runDoSpeedTestSlice();
    void stopDoSpeedTest(bool completed);
    void updateDoSpeedTestResult(bool finished);
    void logMessage(const QString &message);
    bool isGpio15Mode() const;
    int inputChannelCount() const;
    int outputChannelCount() const;

    GpioDriver *m_driver;
    bool m_connected;
    int m_fixedPulseChannel;
    int m_pwmTabIndex;
    int m_adcTabIndex;
    int m_dacTabIndex;
    int m_ptoTabIndex;
    int m_diTabIndex;

    // Connection
    QComboBox *cmbApiVersion;
    QPushButton *btnConnect;
    QPushButton *btnDisconnect;
    QPushButton *btnPing;
    QLabel *lblStatus;
    QLabel *lblFirmware;
    QTabWidget *tabWidget;

    // GPIO
    QGroupBox *grpInput;
    QGroupBox *grpOutput;
    QLabel *lblInputChannels[16];
    QPushButton *btnRefreshInput;
    QTimer *inputPollTimer;
    QCheckBox *chkOutputChannels[16];
    QPushButton *btnAllOutputHigh;
    QPushButton *btnAllOutputLow;
    QPushButton *btnApplyOutputs;
    QLabel *lblResourceHint;

    QComboBox *cmbDoSpeedChannel;
    QSpinBox *spinDoSpeedDuration;
    QPushButton *btnDoSpeedTest;
    QLabel *lblDoSpeedResult;
    bool m_doSpeedTestRunning;
    int m_doSpeedTestChannel;
    bool m_doSpeedTestLevel;
    bool m_doSpeedTestHighSeen;
    quint64 m_doSpeedTestFlips;
    quint64 m_doSpeedTestCycles;
    qint64 m_doSpeedTestEndMs;
    qint64 m_doSpeedTestLastUiMs;

    // PWM
    QComboBox *cmbPwmChannel;
    QSpinBox *spinPwmFrequency;
    QSlider *sliderPwmDuty;
    QSpinBox *spinPwmDuty;
    QLabel *lblPwmDutyValue;
    QSpinBox *spinPwmOntimeSteps;
    QPushButton *btnPwmApply;
    QPushButton *btnPwmStart;
    QPushButton *btnPwmStop;
    QPushButton *btnPwmRead;
    QLabel *lblPwmReadFreq;
    QLabel *lblPwmReadDuty;
    QLabel *lblPwmStatus;

    QGroupBox *grpPwmFixedPulse;
    QSpinBox *spinPwmPulseCount;
    QPushButton *btnPwmPulseStart;
    QPushButton *btnPwmPulseStop;
    QPushButton *btnPwmPulseRefresh;
    QLabel *lblPwmPulseStatus;
    QTimer *fixedPulseTimer;

    // ADC
    QComboBox *cmbAdcChannel;
    QLabel *lblAdcVoltage;
    QPushButton *btnAdcRead;

    // DAC
    QComboBox *cmbDacChannel;
    QSpinBox *spinDacWeight;
    QLabel *lblDacVoltage;
    QLabel *lblDacReadWeight;
    QPushButton *btnDacApply;
    QPushButton *btnDacStart;
    QPushButton *btnDacStop;
    QPushButton *btnDacRead;
    QLabel *lblDacStatus;

    // PTO (WinUSB)
    QComboBox *cmbPtoChannel;
    QSpinBox *spinPtoFrequency;
    QSpinBox *spinPtoPulseCount;
    QPushButton *btnPtoApplyFrequency;
    QPushButton *btnPtoStart;
    QPushButton *btnPtoStop;
    QPushButton *btnPtoRead;
    QLabel *lblPtoStatus;

    // DI frequency counter (WinUSB)
    QPushButton *btnDiCounterStart;
    QPushButton *btnDiCounterRead;
    QLabel *lblDiSummary;
    QTableWidget *tblDiChannels;

    // Log
    QTextEdit *txtLog;
};

#endif // MAINWINDOW_H
