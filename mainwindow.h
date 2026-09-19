#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTimer>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QSpinBox>
#include <QSlider>
#include <QGroupBox>
#include <QGridLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTabWidget>
#include <QStatusBar>
#include <QTextEdit>
#include <QCheckBox>
#include <QProgressBar>
#include <QScrollArea>

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    // 连接管理
    void on_btnConnect_clicked();
    void on_btnDisconnect_clicked();

    // GPIO 输入
    void on_btnRefreshInput_clicked();
    void on_inputPollTimer();

    // GPIO 输出
    void onOutputChannelToggle(int channel);
    void on_btnAllOutputHigh_clicked();
    void on_btnAllOutputLow_clicked();
    void on_btnApplyOutputs_clicked();

    // PWM
    void on_btnPwmApply_clicked();
    void on_btnPwmStart_clicked();
    void on_btnPwmStop_clicked();
    void on_btnPwmRead_clicked();

    // ADC
    void on_btnAdcRead_clicked();

    // DAC
    void on_btnDacApply_clicked();
    void on_btnDacStart_clicked();
    void on_btnDacStop_clicked();
    void on_btnDacRead_clicked();

    // 调试日志
    void on_btnClearLog_clicked();

private:
    void setupUI();
    void updateConnectionState(bool connected);
    void logMessage(const QString &msg);
    void updateFirmwareVersion();
    void updateInputChannelsDisplay(uint16_t value);
    void updateOutputChannelsDisplay(uint16_t value);

    // --- UI 控件 ---

    // 连接控制
    QPushButton *btnConnect;
    QPushButton *btnDisconnect;
    QLabel *lblStatus;
    QLabel *lblFirmware;

    // 选项卡
    QTabWidget *tabWidget;

    // ===== GPIO 页面 =====
    // 输入通道
    QLabel *lblInputChannels[16];
    QPushButton *btnRefreshInput;
    QCheckBox *chkAutoPoll;
    QSpinBox *spinPollInterval;
    QTimer *inputPollTimer;

    // 输出通道
    QCheckBox *chkOutputChannels[16];
    QPushButton *btnAllOutputHigh;
    QPushButton *btnAllOutputLow;
    QPushButton *btnApplyOutputs;

    // ===== PWM 页面 =====
    QComboBox *cmbPwmChannel;
    QSpinBox *spinPwmFrequency;
    QSlider *sliderPwmDuty;
    QSpinBox *spinPwmDuty;
    QSpinBox *spinPwmOntimeSteps;
    QLabel *lblPwmDutyValue;
    QPushButton *btnPwmApply;
    QPushButton *btnPwmStart;
    QPushButton *btnPwmStop;
    QPushButton *btnPwmRead;
    QLabel *lblPwmStatus;
    QLabel *lblPwmReadFreq;
    QLabel *lblPwmReadDuty;

    // ===== ADC 页面 =====
    QComboBox *cmbAdcChannel;
    QLabel *lblAdcVoltage;
    QPushButton *btnAdcRead;

    // ===== DAC 页面 =====
    QComboBox *cmbDacChannel;
    QSpinBox *spinDacWeight;
    QLabel *lblDacVoltage;
    QLabel *lblDacReadWeight;
    QPushButton *btnDacApply;
    QPushButton *btnDacStart;
    QPushButton *btnDacStop;
    QPushButton *btnDacRead;
    QLabel *lblDacStatus;

    // 日志
    QTextEdit *txtLog;

    // 状态
    bool m_connected;
};

#endif // MAINWINDOW_H
