#include "mainwindow.h"
#include "gpiopwndriver.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>

namespace {

const int kGpioChannelCount = 16;
const int kPwmChannelCount = 4;
const int kPwmDutyMax = 100;
const int kAdcChannelCount = 6;
const int kDacChannelCount = 2;
const int kDacWeightMax = 4095;
const int kPtoChannelCount = 4;
const int kDiChannelCount = 16;
const float kDacReferenceVoltage = 3.3f;
const int kApiIndexHid = 0;
const int kApiIndexWinUsb = 1;
const int kApiIndexGpio15 = 2;
const int kGpio15InputCount = 7;
const int kGpio15OutputCount = 8;

QString channelLabel(int channel)
{
    return QStringLiteral("通道 %1").arg(channel);
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_driver(new GpioDriver)
    , m_connected(false)
    , m_fixedPulseChannel(1)
    , m_pwmTabIndex(-1)
    , m_adcTabIndex(-1)
    , m_dacTabIndex(-1)
    , m_ptoTabIndex(-1)
    , m_diTabIndex(-1)
    , m_doSpeedTestRunning(false)
    , m_doSpeedTestChannel(1)
    , m_doSpeedTestLevel(false)
    , m_doSpeedTestHighSeen(false)
    , m_doSpeedTestFlips(0)
    , m_doSpeedTestCycles(0)
    , m_doSpeedTestEndMs(0)
    , m_doSpeedTestLastUiMs(0)
{
    setWindowTitle(QStringLiteral("GPIO 控制工具 v2.0 — HID / WinUSB / 15GPIO"));
    resize(1000, 780);
    setupUi();

    inputPollTimer = new QTimer(this);
    inputPollTimer->setInterval(100);
    connect(inputPollTimer, &QTimer::timeout, this, &MainWindow::on_inputPollTimer);

    fixedPulseTimer = new QTimer(this);
    fixedPulseTimer->setInterval(100);
    connect(fixedPulseTimer, &QTimer::timeout,
            this, &MainWindow::on_fixedPulseTimer);

    const QSettings settings;
    const int savedApiIndex = settings.value(QStringLiteral("apiVersionIndex"),
                                             kApiIndexWinUsb).toInt();
    cmbApiVersion->setCurrentIndex(
            savedApiIndex >= kApiIndexHid && savedApiIndex <= kApiIndexGpio15
            ? savedApiIndex
            : kApiIndexWinUsb);
    connect(cmbApiVersion,
            static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
            this, &MainWindow::onApiVersionChanged);

    updateConnectionState(false);
}

MainWindow::~MainWindow()
{
    if (inputPollTimer) {
        inputPollTimer->stop();
    }
    if (fixedPulseTimer) {
        fixedPulseTimer->stop();
    }
    if (m_doSpeedTestRunning && m_driver && m_driver->isLoaded()) {
        m_driver->setOutputChannel(
                static_cast<quint8>(m_doSpeedTestChannel), false);
        m_doSpeedTestRunning = false;
    }
    delete m_driver;
    m_driver = nullptr;
}

void MainWindow::setupUi()
{
    QWidget *centralWidget = new QWidget(this);
    setCentralWidget(centralWidget);
    QVBoxLayout *mainLayout = new QVBoxLayout(centralWidget);
    mainLayout->setSpacing(8);
    mainLayout->setContentsMargins(10, 10, 10, 10);

    // Connection controls
    QGroupBox *grpConnection = new QGroupBox(QStringLiteral("设备连接"), this);
    QHBoxLayout *connectionLayout = new QHBoxLayout(grpConnection);
    connectionLayout->addWidget(new QLabel(QStringLiteral("设备选择:")));

    cmbApiVersion = new QComboBox();
    cmbApiVersion->addItem(QStringLiteral("HID"));
    cmbApiVersion->addItem(QStringLiteral("WinUSB"));
    cmbApiVersion->addItem(QStringLiteral("15GPIO"));
    cmbApiVersion->setItemData(
            kApiIndexHid,
            QStringLiteral("HID 固定使用 V1.2.0 库，不再更新"),
            Qt::ToolTipRole);
    cmbApiVersion->setItemData(
            kApiIndexWinUsb,
            QStringLiteral("WinUSB 当前使用 V1.2.6 库，后续可直接替换升级"),
            Qt::ToolTipRole);
    cmbApiVersion->setItemData(
            kApiIndexGpio15,
            QStringLiteral("CH341 15GPIO：7 路固定 DI、8 路固定 DO"),
            Qt::ToolTipRole);
    cmbApiVersion->setMinimumWidth(245);
    connectionLayout->addWidget(cmbApiVersion);

    btnConnect = new QPushButton(QStringLiteral("连接设备"));
    btnDisconnect = new QPushButton(QStringLiteral("断开设备"));
    btnPing = new QPushButton(QStringLiteral("Ping"));
    btnPing->setToolTip(QStringLiteral("发送 WinUSB 心跳检测"));
    lblStatus = new QLabel(QStringLiteral("未连接"));
    lblFirmware = new QLabel(QStringLiteral("固件版本: --"));

    connectionLayout->addWidget(btnConnect);
    connectionLayout->addWidget(btnDisconnect);
    connectionLayout->addWidget(btnPing);
    connectionLayout->addWidget(lblStatus);
    connectionLayout->addWidget(lblFirmware);
    connectionLayout->addStretch();

    connect(btnConnect, &QPushButton::clicked,
            this, &MainWindow::on_btnConnect_clicked);
    connect(btnDisconnect, &QPushButton::clicked,
            this, &MainWindow::on_btnDisconnect_clicked);
    connect(btnPing, &QPushButton::clicked,
            this, &MainWindow::on_btnPing_clicked);
    mainLayout->addWidget(grpConnection);

    tabWidget = new QTabWidget();
    mainLayout->addWidget(tabWidget);

    // GPIO page
    QWidget *pageGpio = new QWidget();
    QVBoxLayout *gpioLayout = new QVBoxLayout(pageGpio);

    grpInput = new QGroupBox(QStringLiteral("输入通道（读取）"));
    QGridLayout *inputGrid = new QGridLayout(grpInput);
    inputGrid->setSpacing(6);
    for (int i = 0; i < kGpioChannelCount; ++i) {
        lblInputChannels[i] = new QLabel(QStringLiteral("IN%1: --").arg(i + 1));
        lblInputChannels[i]->setMinimumWidth(105);
        lblInputChannels[i]->setAlignment(Qt::AlignCenter);
        lblInputChannels[i]->setStyleSheet(
                QStringLiteral("background-color:#444;color:#fff;padding:5px;"
                               "border-radius:4px;font-weight:bold;"));
        inputGrid->addWidget(lblInputChannels[i], i / 4, i % 4);
    }

    QHBoxLayout *inputControlLayout = new QHBoxLayout();
    btnRefreshInput = new QPushButton(QStringLiteral("立即刷新"));
    QLabel *inputPollHint =
            new QLabel(QStringLiteral("连接后自动每 100 ms 刷新"));
    inputPollHint->setStyleSheet(QStringLiteral("color:#666;"));
    inputControlLayout->addWidget(btnRefreshInput);
    inputControlLayout->addWidget(inputPollHint);
    inputControlLayout->addStretch();

    connect(btnRefreshInput, &QPushButton::clicked,
            this, &MainWindow::on_btnRefreshInput_clicked);
    gpioLayout->addWidget(grpInput);
    gpioLayout->addLayout(inputControlLayout);

    grpOutput = new QGroupBox(QStringLiteral("输出通道（控制）"));
    QVBoxLayout *outputLayout = new QVBoxLayout(grpOutput);
    QGridLayout *outputGrid = new QGridLayout();
    outputGrid->setSpacing(6);
    for (int i = 0; i < kGpioChannelCount; ++i) {
        chkOutputChannels[i] = new QCheckBox(QStringLiteral("OUT%1").arg(i + 1));
        chkOutputChannels[i]->setMinimumWidth(105);
        connect(chkOutputChannels[i], &QCheckBox::clicked, this, [this, i]() {
            onOutputChannelToggle(i);
        });
        outputGrid->addWidget(chkOutputChannels[i], i / 4, i % 4);
    }

    QHBoxLayout *outputControlLayout = new QHBoxLayout();
    btnAllOutputHigh = new QPushButton(QStringLiteral("全部置高"));
    btnAllOutputLow = new QPushButton(QStringLiteral("全部置低"));
    btnApplyOutputs = new QPushButton(QStringLiteral("应用输出"));
    outputControlLayout->addWidget(btnAllOutputHigh);
    outputControlLayout->addWidget(btnAllOutputLow);
    outputControlLayout->addWidget(btnApplyOutputs);
    outputControlLayout->addStretch();
    connect(btnAllOutputHigh, &QPushButton::clicked,
            this, &MainWindow::on_btnAllOutputHigh_clicked);
    connect(btnAllOutputLow, &QPushButton::clicked,
            this, &MainWindow::on_btnAllOutputLow_clicked);
    connect(btnApplyOutputs, &QPushButton::clicked,
            this, &MainWindow::on_btnApplyOutputs_clicked);
    outputLayout->addLayout(outputGrid);
    outputLayout->addLayout(outputControlLayout);
    gpioLayout->addWidget(grpOutput);

    QGroupBox *grpDoSpeedTest =
            new QGroupBox(QStringLiteral("DO 开关速度测试"));
    QGridLayout *doSpeedLayout = new QGridLayout(grpDoSpeedTest);
    doSpeedLayout->addWidget(new QLabel(QStringLiteral("DO 通道:")), 0, 0);
    cmbDoSpeedChannel = new QComboBox();
    for (int i = 1; i <= kGpioChannelCount; ++i) {
        cmbDoSpeedChannel->addItem(channelLabel(i));
    }
    doSpeedLayout->addWidget(cmbDoSpeedChannel, 0, 1);

    doSpeedLayout->addWidget(new QLabel(QStringLiteral("测试时长:")), 0, 2);
    spinDoSpeedDuration = new QSpinBox();
    spinDoSpeedDuration->setRange(100, 60000);
    spinDoSpeedDuration->setSingleStep(100);
    spinDoSpeedDuration->setValue(1000);
    spinDoSpeedDuration->setSuffix(QStringLiteral(" ms"));
    doSpeedLayout->addWidget(spinDoSpeedDuration, 0, 3);

    btnDoSpeedTest = new QPushButton(QStringLiteral("开始测试"));
    btnDoSpeedTest->setCheckable(true);
    btnDoSpeedTest->setMinimumWidth(100);
    doSpeedLayout->addWidget(btnDoSpeedTest, 0, 4);

    lblDoSpeedResult = new QLabel(
            QStringLiteral("成功翻转: --，完整周期: --"));
    doSpeedLayout->addWidget(lblDoSpeedResult, 0, 5);
    doSpeedLayout->setColumnStretch(5, 1);

    QLabel *doSpeedHint = new QLabel(
            QStringLiteral("运行时会反复切换所选 DO 的高/低电平，并通过回读确认；"
                           "结束后自动置低。"));
    doSpeedHint->setStyleSheet(QStringLiteral("color:#666;"));
    doSpeedLayout->addWidget(doSpeedHint, 1, 0, 1, 6);
    connect(btnDoSpeedTest, &QPushButton::toggled,
            this, &MainWindow::onDoSpeedTestToggled);
    gpioLayout->addWidget(grpDoSpeedTest);

    lblResourceHint = new QLabel(
            QStringLiteral("HID 与 WinUSB 的硬件资源一致：16 路 GPI、16 路 GPO、"
                           "4 路 PWM、6 路 ADC、2 路 DAC。"));
    lblResourceHint->setStyleSheet(QStringLiteral("color:#666;"));
    gpioLayout->addWidget(lblResourceHint);
    gpioLayout->addStretch();
    tabWidget->addTab(pageGpio, QStringLiteral("GPIO 控制"));

    // PWM page
    QWidget *pagePwm = new QWidget();
    QVBoxLayout *pwmLayout = new QVBoxLayout(pagePwm);

    QGroupBox *grpPwmContinuous = new QGroupBox(QStringLiteral("连续 PWM"));
    QGridLayout *pwmGrid = new QGridLayout(grpPwmContinuous);

    pwmGrid->addWidget(new QLabel(QStringLiteral("PWM 通道:")), 0, 0);
    cmbPwmChannel = new QComboBox();
    for (int i = 1; i <= kPwmChannelCount; ++i) {
        cmbPwmChannel->addItem(channelLabel(i));
    }
    pwmGrid->addWidget(cmbPwmChannel, 0, 1);
    pwmGrid->setColumnStretch(2, 1);

    pwmGrid->addWidget(new QLabel(QStringLiteral("频率 (Hz):")), 1, 0);
    spinPwmFrequency = new QSpinBox();
    spinPwmFrequency->setRange(1, 1000000);
    spinPwmFrequency->setValue(1000);
    spinPwmFrequency->setSuffix(QStringLiteral(" Hz"));
    pwmGrid->addWidget(spinPwmFrequency, 1, 1);

    pwmGrid->addWidget(new QLabel(QStringLiteral("占空比:")), 2, 0);
    QHBoxLayout *pwmDutyLayout = new QHBoxLayout();
    sliderPwmDuty = new QSlider(Qt::Horizontal);
    sliderPwmDuty->setRange(0, kPwmDutyMax);
    sliderPwmDuty->setValue(50);
    spinPwmDuty = new QSpinBox();
    spinPwmDuty->setRange(0, kPwmDutyMax);
    spinPwmDuty->setValue(50);
    spinPwmDuty->setSuffix(QStringLiteral("%"));
    lblPwmDutyValue = new QLabel(QStringLiteral("50%"));
    pwmDutyLayout->addWidget(sliderPwmDuty);
    pwmDutyLayout->addWidget(spinPwmDuty);
    pwmDutyLayout->addWidget(lblPwmDutyValue);
    pwmGrid->addLayout(pwmDutyLayout, 2, 1, 1, 2);

    connect(sliderPwmDuty, &QSlider::valueChanged, this, [this](int value) {
        spinPwmDuty->setValue(value);
        lblPwmDutyValue->setText(QStringLiteral("%1%").arg(value));
    });
    connect(spinPwmDuty,
            static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this, [this](int value) {
        sliderPwmDuty->setValue(value);
        lblPwmDutyValue->setText(QStringLiteral("%1%").arg(value));
    });

    pwmGrid->addWidget(new QLabel(QStringLiteral("OnTime 步长:")), 3, 0);
    spinPwmOntimeSteps = new QSpinBox();
    spinPwmOntimeSteps->setRange(0, 65535);
    spinPwmOntimeSteps->setValue(0);
    pwmGrid->addWidget(spinPwmOntimeSteps, 3, 1);

    QHBoxLayout *pwmButtonsLayout = new QHBoxLayout();
    btnPwmApply = new QPushButton(QStringLiteral("应用设置"));
    btnPwmStart = new QPushButton(QStringLiteral("启动"));
    btnPwmStop = new QPushButton(QStringLiteral("停止"));
    btnPwmRead = new QPushButton(QStringLiteral("读取当前"));
    pwmButtonsLayout->addWidget(btnPwmApply);
    pwmButtonsLayout->addWidget(btnPwmStart);
    pwmButtonsLayout->addWidget(btnPwmStop);
    pwmButtonsLayout->addWidget(btnPwmRead);
    pwmButtonsLayout->addStretch();
    pwmGrid->addLayout(pwmButtonsLayout, 4, 0, 1, 3);

    lblPwmReadFreq = new QLabel(QStringLiteral("当前频率: --"));
    lblPwmReadDuty = new QLabel(QStringLiteral("当前占空比: --"));
    lblPwmStatus = new QLabel(QStringLiteral("状态: --"));
    pwmGrid->addWidget(lblPwmReadFreq, 5, 0);
    pwmGrid->addWidget(lblPwmReadDuty, 5, 1);
    pwmGrid->addWidget(lblPwmStatus, 5, 2);

    connect(btnPwmApply, &QPushButton::clicked,
            this, &MainWindow::on_btnPwmApply_clicked);
    connect(btnPwmStart, &QPushButton::clicked,
            this, &MainWindow::on_btnPwmStart_clicked);
    connect(btnPwmStop, &QPushButton::clicked,
            this, &MainWindow::on_btnPwmStop_clicked);
    connect(btnPwmRead, &QPushButton::clicked,
            this, &MainWindow::on_btnPwmRead_clicked);
    pwmLayout->addWidget(grpPwmContinuous);

    grpPwmFixedPulse = new QGroupBox(
            QStringLiteral("固定脉冲输出（仅 WinUSB）"));
    QGridLayout *fixedPulseLayout = new QGridLayout(grpPwmFixedPulse);
    fixedPulseLayout->addWidget(new QLabel(QStringLiteral("脉冲数量:")), 0, 0);
    spinPwmPulseCount = new QSpinBox();
    spinPwmPulseCount->setRange(1, 1000000000);
    spinPwmPulseCount->setValue(10);
    fixedPulseLayout->addWidget(spinPwmPulseCount, 0, 1);

    QHBoxLayout *fixedPulseButtons = new QHBoxLayout();
    btnPwmPulseStart = new QPushButton(QStringLiteral("启动固定脉冲"));
    btnPwmPulseStop = new QPushButton(QStringLiteral("停止固定脉冲"));
    btnPwmPulseRefresh = new QPushButton(QStringLiteral("刷新计数"));
    fixedPulseButtons->addWidget(btnPwmPulseStart);
    fixedPulseButtons->addWidget(btnPwmPulseStop);
    fixedPulseButtons->addWidget(btnPwmPulseRefresh);
    fixedPulseButtons->addStretch();
    fixedPulseLayout->addLayout(fixedPulseButtons, 1, 0, 1, 2);

    lblPwmPulseStatus = new QLabel(QStringLiteral("已发送: --，状态: --"));
    fixedPulseLayout->addWidget(lblPwmPulseStatus, 2, 0, 1, 2);
    connect(btnPwmPulseStart, &QPushButton::clicked,
            this, &MainWindow::on_btnPwmPulseStart_clicked);
    connect(btnPwmPulseStop, &QPushButton::clicked,
            this, &MainWindow::on_btnPwmPulseStop_clicked);
    connect(btnPwmPulseRefresh, &QPushButton::clicked,
            this, &MainWindow::on_btnPwmPulseRefresh_clicked);
    pwmLayout->addWidget(grpPwmFixedPulse);
    pwmLayout->addStretch();
    m_pwmTabIndex = tabWidget->addTab(pagePwm, QStringLiteral("PWM 控制"));

    // ADC page
    QWidget *pageAdc = new QWidget();
    QVBoxLayout *adcLayout = new QVBoxLayout(pageAdc);
    QHBoxLayout *adcChannelLayout = new QHBoxLayout();
    adcChannelLayout->addWidget(new QLabel(QStringLiteral("ADC 通道:")));
    cmbAdcChannel = new QComboBox();
    for (int i = 1; i <= kAdcChannelCount; ++i) {
        cmbAdcChannel->addItem(channelLabel(i));
    }
    adcChannelLayout->addWidget(cmbAdcChannel);
    adcChannelLayout->addStretch();
    adcLayout->addLayout(adcChannelLayout);

    QHBoxLayout *adcValueLayout = new QHBoxLayout();
    lblAdcVoltage = new QLabel(QStringLiteral("电压: -- V"));
    lblAdcVoltage->setStyleSheet(
            QStringLiteral("font-size:20px;font-weight:bold;color:#0066cc;"));
    btnAdcRead = new QPushButton(QStringLiteral("读取电压"));
    adcValueLayout->addWidget(lblAdcVoltage);
    adcValueLayout->addWidget(btnAdcRead);
    adcValueLayout->addStretch();
    adcLayout->addLayout(adcValueLayout);
    adcLayout->addStretch();
    connect(btnAdcRead, &QPushButton::clicked,
            this, &MainWindow::on_btnAdcRead_clicked);
    m_adcTabIndex = tabWidget->addTab(pageAdc, QStringLiteral("ADC 采集"));

    // DAC page
    QWidget *pageDac = new QWidget();
    QVBoxLayout *dacLayout = new QVBoxLayout(pageDac);
    QHBoxLayout *dacChannelLayout = new QHBoxLayout();
    dacChannelLayout->addWidget(new QLabel(QStringLiteral("DAC 通道:")));
    cmbDacChannel = new QComboBox();
    for (int i = 1; i <= kDacChannelCount; ++i) {
        cmbDacChannel->addItem(channelLabel(i));
    }
    dacChannelLayout->addWidget(cmbDacChannel);
    dacChannelLayout->addStretch();
    dacLayout->addLayout(dacChannelLayout);

    QHBoxLayout *dacWeightLayout = new QHBoxLayout();
    dacWeightLayout->addWidget(
            new QLabel(QStringLiteral("输出电压权重 (0-4095):")));
    spinDacWeight = new QSpinBox();
    spinDacWeight->setRange(0, kDacWeightMax);
    spinDacWeight->setValue(0);
    lblDacVoltage = new QLabel(QStringLiteral("输出电压: 0.000 V"));
    lblDacVoltage->setStyleSheet(
            QStringLiteral("font-size:16px;font-weight:bold;color:#0066cc;"));
    dacWeightLayout->addWidget(spinDacWeight);
    dacWeightLayout->addWidget(lblDacVoltage);
    dacWeightLayout->addStretch();
    dacLayout->addLayout(dacWeightLayout);

    connect(spinDacWeight,
            static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged),
            this, [this](int value) {
        const float voltage = kDacReferenceVoltage
                * static_cast<float>(value)
                / static_cast<float>(kDacWeightMax);
        lblDacVoltage->setText(
                QStringLiteral("输出电压: %1 V").arg(voltage, 0, 'f', 3));
    });

    QHBoxLayout *dacButtonsLayout = new QHBoxLayout();
    btnDacApply = new QPushButton(QStringLiteral("应用设置"));
    btnDacStart = new QPushButton(QStringLiteral("启动"));
    btnDacStop = new QPushButton(QStringLiteral("停止"));
    btnDacRead = new QPushButton(QStringLiteral("读取当前"));
    dacButtonsLayout->addWidget(btnDacApply);
    dacButtonsLayout->addWidget(btnDacStart);
    dacButtonsLayout->addWidget(btnDacStop);
    dacButtonsLayout->addWidget(btnDacRead);
    dacButtonsLayout->addStretch();
    dacLayout->addLayout(dacButtonsLayout);

    QHBoxLayout *dacInfoLayout = new QHBoxLayout();
    lblDacReadWeight = new QLabel(QStringLiteral("当前权重: --"));
    lblDacStatus = new QLabel(QStringLiteral("状态: --"));
    dacInfoLayout->addWidget(lblDacReadWeight);
    dacInfoLayout->addWidget(lblDacStatus);
    dacInfoLayout->addStretch();
    dacLayout->addLayout(dacInfoLayout);
    dacLayout->addStretch();

    connect(btnDacApply, &QPushButton::clicked,
            this, &MainWindow::on_btnDacApply_clicked);
    connect(btnDacStart, &QPushButton::clicked,
            this, &MainWindow::on_btnDacStart_clicked);
    connect(btnDacStop, &QPushButton::clicked,
            this, &MainWindow::on_btnDacStop_clicked);
    connect(btnDacRead, &QPushButton::clicked,
            this, &MainWindow::on_btnDacRead_clicked);
    m_dacTabIndex = tabWidget->addTab(pageDac, QStringLiteral("DAC 输出"));

    // PTO page
    QWidget *pagePto = new QWidget();
    QVBoxLayout *ptoLayout = new QVBoxLayout(pagePto);
    QLabel *ptoHint = new QLabel(
            QStringLiteral("PTO 为 WinUSB 库提供的 4 路脉冲输出接口。"));
    ptoHint->setStyleSheet(QStringLiteral("color:#666;"));
    ptoLayout->addWidget(ptoHint);

    QGridLayout *ptoGrid = new QGridLayout();
    ptoGrid->addWidget(new QLabel(QStringLiteral("PTO 通道:")), 0, 0);
    cmbPtoChannel = new QComboBox();
    for (int i = 1; i <= kPtoChannelCount; ++i) {
        cmbPtoChannel->addItem(channelLabel(i));
    }
    ptoGrid->addWidget(cmbPtoChannel, 0, 1);

    ptoGrid->addWidget(new QLabel(QStringLiteral("频率 (Hz):")), 1, 0);
    spinPtoFrequency = new QSpinBox();
    spinPtoFrequency->setRange(1, 1000000);
    spinPtoFrequency->setValue(1000);
    spinPtoFrequency->setSuffix(QStringLiteral(" Hz"));
    ptoGrid->addWidget(spinPtoFrequency, 1, 1);

    ptoGrid->addWidget(new QLabel(QStringLiteral("脉冲数量:")), 2, 0);
    spinPtoPulseCount = new QSpinBox();
    spinPtoPulseCount->setRange(1, 1000000000);
    spinPtoPulseCount->setValue(100);
    ptoGrid->addWidget(spinPtoPulseCount, 2, 1);

    QHBoxLayout *ptoButtonsLayout = new QHBoxLayout();
    btnPtoApplyFrequency = new QPushButton(QStringLiteral("设置频率"));
    btnPtoStart = new QPushButton(QStringLiteral("启动"));
    btnPtoStop = new QPushButton(QStringLiteral("停止"));
    btnPtoRead = new QPushButton(QStringLiteral("读取状态"));
    ptoButtonsLayout->addWidget(btnPtoApplyFrequency);
    ptoButtonsLayout->addWidget(btnPtoStart);
    ptoButtonsLayout->addWidget(btnPtoStop);
    ptoButtonsLayout->addWidget(btnPtoRead);
    ptoButtonsLayout->addStretch();
    ptoGrid->addLayout(ptoButtonsLayout, 3, 0, 1, 2);
    ptoLayout->addLayout(ptoGrid);

    lblPtoStatus = new QLabel(QStringLiteral("状态: --"));
    ptoLayout->addWidget(lblPtoStatus);
    ptoLayout->addStretch();
    connect(btnPtoApplyFrequency, &QPushButton::clicked,
            this, &MainWindow::on_btnPtoApplyFrequency_clicked);
    connect(btnPtoStart, &QPushButton::clicked,
            this, &MainWindow::on_btnPtoStart_clicked);
    connect(btnPtoStop, &QPushButton::clicked,
            this, &MainWindow::on_btnPtoStop_clicked);
    connect(btnPtoRead, &QPushButton::clicked,
            this, &MainWindow::on_btnPtoRead_clicked);
    m_ptoTabIndex = tabWidget->addTab(pagePto, QStringLiteral("PTO 输出"));

    // DI frequency counter page
    QWidget *pageDi = new QWidget();
    QVBoxLayout *diLayout = new QVBoxLayout(pageDi);
    QLabel *diHint = new QLabel(
            QStringLiteral("DI 频率计数为 WinUSB 功能。可先将 PWM 输出接入 DI 通道测试。"));
    diHint->setStyleSheet(QStringLiteral("color:#666;"));
    diLayout->addWidget(diHint);

    QHBoxLayout *diControlsLayout = new QHBoxLayout();
    btnDiCounterStart = new QPushButton(QStringLiteral("开始计数"));
    btnDiCounterRead = new QPushButton(QStringLiteral("读取结果"));
    lblDiSummary = new QLabel(QStringLiteral("总计数: --，测量时长: --"));
    diControlsLayout->addWidget(btnDiCounterStart);
    diControlsLayout->addWidget(btnDiCounterRead);
    diControlsLayout->addWidget(lblDiSummary);
    diControlsLayout->addStretch();
    diLayout->addLayout(diControlsLayout);

    tblDiChannels = new QTableWidget(kDiChannelCount, 3);
    tblDiChannels->setHorizontalHeaderLabels(
            QStringList() << QStringLiteral("DI 通道")
                          << QStringLiteral("上升沿计数")
                          << QStringLiteral("估算频率"));
    tblDiChannels->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tblDiChannels->setSelectionBehavior(QAbstractItemView::SelectRows);
    tblDiChannels->verticalHeader()->setVisible(false);
    tblDiChannels->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    for (int i = 0; i < kDiChannelCount; ++i) {
        tblDiChannels->setItem(
                i, 0, new QTableWidgetItem(QStringLiteral("DI%1").arg(i + 1)));
        tblDiChannels->setItem(i, 1, new QTableWidgetItem(QStringLiteral("--")));
        tblDiChannels->setItem(i, 2, new QTableWidgetItem(QStringLiteral("--")));
    }
    diLayout->addWidget(tblDiChannels);

    connect(btnDiCounterStart, &QPushButton::clicked,
            this, &MainWindow::on_btnDiCounterStart_clicked);
    connect(btnDiCounterRead, &QPushButton::clicked,
            this, &MainWindow::on_btnDiCounterRead_clicked);
    m_diTabIndex = tabWidget->addTab(pageDi, QStringLiteral("DI 频率计数"));

    // Log area
    QGroupBox *grpLog = new QGroupBox(QStringLiteral("日志"));
    QVBoxLayout *logLayout = new QVBoxLayout(grpLog);
    txtLog = new QTextEdit();
    txtLog->setReadOnly(true);
    txtLog->setMaximumHeight(150);
    txtLog->setStyleSheet(
            QStringLiteral("font-family:Consolas,monospace;font-size:11px;"));
    QHBoxLayout *logButtonsLayout = new QHBoxLayout();
    QPushButton *btnClearLog = new QPushButton(QStringLiteral("清空日志"));
    connect(btnClearLog, &QPushButton::clicked,
            this, &MainWindow::on_btnClearLog_clicked);
    logButtonsLayout->addWidget(btnClearLog);
    logButtonsLayout->addStretch();
    logLayout->addWidget(txtLog);
    logLayout->addLayout(logButtonsLayout);
    mainLayout->addWidget(grpLog);

    grpPwmFixedPulse->setEnabled(false);
}

bool MainWindow::isGpio15Mode() const
{
    return cmbApiVersion
            && cmbApiVersion->currentIndex() == kApiIndexGpio15;
}

int MainWindow::inputChannelCount() const
{
    return isGpio15Mode() ? kGpio15InputCount : kGpioChannelCount;
}

int MainWindow::outputChannelCount() const
{
    return isGpio15Mode() ? kGpio15OutputCount : kGpioChannelCount;
}

void MainWindow::updateDeviceUiForSelection()
{
    const bool gpio15 = isGpio15Mode();
    const int inputs = inputChannelCount();
    const int outputs = outputChannelCount();

    grpInput->setTitle(gpio15
            ? QStringLiteral("DI 输入通道（7 路）")
            : QStringLiteral("输入通道（读取）"));
    grpOutput->setTitle(gpio15
            ? QStringLiteral("DO 输出通道（8 路）")
            : QStringLiteral("输出通道（控制）"));
    lblResourceHint->setText(gpio15
            ? QStringLiteral("15GPIO：7 路固定 DI（DI1–DI7）、8 路固定 DO"
                             "（DO1–DO8），无 PWM、ADC、DAC。")
            : QStringLiteral("HID 与 WinUSB 的硬件资源一致：16 路 GPI、"
                             "16 路 GPO、4 路 PWM、6 路 ADC、2 路 DAC。"));

    for (int i = 0; i < kGpioChannelCount; ++i) {
        lblInputChannels[i]->setVisible(i < inputs);
        chkOutputChannels[i]->setVisible(i < outputs);
        chkOutputChannels[i]->setText(
                QStringLiteral("%1%2")
                .arg(gpio15 ? QStringLiteral("DO") : QStringLiteral("OUT"))
                .arg(i + 1));
        if (!m_connected) {
            lblInputChannels[i]->setText(
                    QStringLiteral("%1%2: --")
                    .arg(gpio15 ? QStringLiteral("DI")
                                : QStringLiteral("IN"))
                    .arg(i + 1));
        }
    }

    const int previousChannel = cmbDoSpeedChannel->currentIndex();
    cmbDoSpeedChannel->clear();
    for (int i = 1; i <= outputs; ++i) {
        cmbDoSpeedChannel->addItem(
                gpio15 ? QStringLiteral("DO%1").arg(i) : channelLabel(i));
    }
    cmbDoSpeedChannel->setCurrentIndex(
            qBound(0, previousChannel, outputs - 1));
}

void MainWindow::onApiVersionChanged(int index)
{
    QSettings settings;
    settings.setValue(QStringLiteral("apiVersionIndex"), index);
    if (!m_connected) {
        logMessage(QStringLiteral("已选择 %1；连接设备时自动加载对应通信库")
                   .arg(cmbApiVersion->currentText()));
        updateDeviceUiForSelection();
        updateApiCapabilities();
    }
}

void MainWindow::on_btnConnect_clicked()
{
    GpioDriver::ApiVersion version = GpioDriver::ApiVersion::WinUsb;
    QString modeName = QStringLiteral("WinUSB (V1.2.6+)");
    switch (cmbApiVersion->currentIndex()) {
    case kApiIndexHid:
        version = GpioDriver::ApiVersion::Hid;
        modeName = QStringLiteral("HID (V1.2.0)");
        break;
    case kApiIndexGpio15:
        version = GpioDriver::ApiVersion::Gpio15;
        modeName = QStringLiteral("15GPIO");
        break;
    case kApiIndexWinUsb:
    default:
        break;
    }

    logMessage(QStringLiteral("正在加载 %1 设备后端...").arg(modeName));
    QString error;
    if (!m_driver->load(version, &error)) {
        logMessage(QStringLiteral("错误: %1").arg(error));
        QMessageBox::critical(this, QStringLiteral("通信库加载失败"), error);
        return;
    }

    logMessage(QStringLiteral("已加载设备后端: %1").arg(m_driver->libraryPath()));
    if (!m_driver->initDevice()) {
        const QString detail = m_driver->deviceError();
        logMessage(detail.isEmpty()
                ? QStringLiteral("错误: 设备初始化失败")
                : QStringLiteral("错误: %1").arg(detail));
        m_driver->unload();
        const QString hint = version == GpioDriver::ApiVersion::Gpio15
                ? QStringLiteral(
                        "15GPIO 需要 CH341PAR 驱动（Windows）或 ch34x_pis "
                        "内核驱动（Linux），并确认设备已连接。")
                : QStringLiteral(
                        "请检查 USB 连接、驱动和供电，并确认所选 HID/WinUSB "
                        "设备与硬件匹配。");
        QMessageBox::warning(
                this, QStringLiteral("连接失败"),
                QStringLiteral("无法初始化设备。\n") + hint);
        return;
    }

    m_connected = true;
    updateConnectionState(true);
    updateFirmwareVersion();

    if (version == GpioDriver::ApiVersion::WinUsb
            && !m_driver->supportsExtendedApi()) {
        logMessage(QStringLiteral(
                "警告: 已加载的 WinUSB 库不包含完整扩展接口，"
                "Ping、固定脉冲、PTO 和 DI 频率计数已禁用"));
    }

    updateOutputChannelsDisplay(m_driver->readOutputLevels());
    refreshInputLevels(false);
    inputPollTimer->start();
    logMessage(QStringLiteral("设备连接成功"));
}

void MainWindow::on_btnDisconnect_clicked()
{
    if (!m_connected) {
        return;
    }
    if (m_doSpeedTestRunning) {
        stopDoSpeedTest(false);
    }
    inputPollTimer->stop();
    fixedPulseTimer->stop();
    m_driver->deinitDevice();
    m_driver->unload();
    m_connected = false;
    updateConnectionState(false);
    logMessage(QStringLiteral("设备已断开"));
}

void MainWindow::on_btnPing_clicked()
{
    if (!m_connected || !m_driver->supportsExtendedApi()) {
        logMessage(QStringLiteral("Ping 仅支持 WinUSB 通信库"));
        return;
    }
    m_driver->ping();
    logMessage(QStringLiteral("已发送 Ping 心跳检测"));
}

void MainWindow::updateConnectionState(bool connected)
{
    updateDeviceUiForSelection();
    btnConnect->setEnabled(!connected);
    btnDisconnect->setEnabled(connected);
    cmbApiVersion->setEnabled(!connected);

    if (connected) {
        lblStatus->setText(QStringLiteral("已连接"));
        lblStatus->setStyleSheet(
                QStringLiteral("color:#008000;font-weight:bold;"));
    } else {
        lblStatus->setText(QStringLiteral("未连接"));
        lblStatus->setStyleSheet(
                QStringLiteral("color:#cc0000;font-weight:bold;"));
        lblFirmware->setText(isGpio15Mode()
                ? QStringLiteral("设备信息: --")
                : QStringLiteral("固件版本: --"));
        {
            QSignalBlocker blocker(btnDoSpeedTest);
            btnDoSpeedTest->setChecked(false);
        }
        btnDoSpeedTest->setText(QStringLiteral("开始测试"));
        cmbDoSpeedChannel->setEnabled(true);
        spinDoSpeedDuration->setEnabled(true);
        lblDoSpeedResult->setText(
                QStringLiteral("成功翻转: --，完整周期: --"));
        for (int i = 0; i < kGpioChannelCount; ++i) {
            lblInputChannels[i]->setText(
                    QStringLiteral("%1%2: --")
                    .arg(isGpio15Mode() ? QStringLiteral("DI")
                                        : QStringLiteral("IN"))
                    .arg(i + 1));
            lblInputChannels[i]->setStyleSheet(
                    QStringLiteral("background-color:#444;color:#fff;padding:5px;"
                                   "border-radius:4px;font-weight:bold;"));
            chkOutputChannels[i]->setChecked(false);
        }
        lblPtoStatus->setText(QStringLiteral("状态: --"));
        lblDiSummary->setText(QStringLiteral("总计数: --，测量时长: --"));
    }
    updateApiCapabilities();
}

void MainWindow::updateApiCapabilities()
{
    const bool gpio15 = isGpio15Mode();
    const bool extended =
            m_connected && m_driver->isLoaded() && m_driver->supportsExtendedApi();
    btnPing->setEnabled(extended);
    grpPwmFixedPulse->setEnabled(!gpio15 && extended);
    if (m_pwmTabIndex >= 0) {
        tabWidget->setTabEnabled(m_pwmTabIndex, !gpio15);
    }
    if (m_adcTabIndex >= 0) {
        tabWidget->setTabEnabled(m_adcTabIndex, !gpio15);
    }
    if (m_dacTabIndex >= 0) {
        tabWidget->setTabEnabled(m_dacTabIndex, !gpio15);
    }
    if (m_ptoTabIndex >= 0) {
        tabWidget->setTabEnabled(m_ptoTabIndex, extended);
    }
    if (m_diTabIndex >= 0) {
        tabWidget->setTabEnabled(m_diTabIndex, extended);
    }
    const int currentTab = tabWidget->currentIndex();
    if (currentTab != 0
            && ((gpio15
                 && (currentTab == m_pwmTabIndex
                     || currentTab == m_adcTabIndex
                     || currentTab == m_dacTabIndex))
                || (!extended
                    && (currentTab == m_ptoTabIndex
                        || currentTab == m_diTabIndex)))) {
        tabWidget->setCurrentIndex(0);
    }
}

void MainWindow::updateFirmwareVersion()
{
    if (!m_connected) {
        return;
    }
    const QString label = isGpio15Mode()
            ? QStringLiteral("设备信息")
            : QStringLiteral("固件版本");
    QString versionText;
    if (!m_driver->firmwareVersionText(&versionText)) {
        lblFirmware->setText(QStringLiteral("%1: 读取失败").arg(label));
        logMessage(
                QStringLiteral("固件版本读取失败（通信库返回 0），"
                               "请确认设备已响应且通信方式选择正确"));
        return;
    }
    lblFirmware->setText(QStringLiteral("%1: %2").arg(label, versionText));
    logMessage(QStringLiteral("%1: %2").arg(label, versionText));
}

void MainWindow::updateInputChannelsDisplay(quint16 value)
{
    const bool gpio15 = isGpio15Mode();
    const QString prefix = gpio15
            ? QStringLiteral("DI")
            : QStringLiteral("IN");
    for (int i = 0; i < inputChannelCount(); ++i) {
        const bool high = ((value >> i) & 1) != 0;
        lblInputChannels[i]->setText(
                QStringLiteral("%1%2: %3").arg(prefix).arg(i + 1)
                .arg(high ? QStringLiteral("高") : QStringLiteral("低")));
        lblInputChannels[i]->setStyleSheet(
                high
                ? QStringLiteral("background-color:#00aa00;color:#fff;padding:5px;"
                                 "border-radius:4px;font-weight:bold;")
                : QStringLiteral("background-color:#333;color:#aaa;padding:5px;"
                                 "border-radius:4px;font-weight:bold;"));
    }
}

void MainWindow::updateOutputChannelsDisplay(quint16 value)
{
    for (int i = 0; i < outputChannelCount(); ++i) {
        chkOutputChannels[i]->setChecked(((value >> i) & 1) != 0);
    }
}

void MainWindow::refreshInputLevels(bool writeLog)
{
    if (!m_connected) {
        return;
    }
    const quint16 value = m_driver->readInputLevels();
    updateInputChannelsDisplay(value);
    if (writeLog) {
        logMessage(QStringLiteral("输入已刷新: 0x%1")
                   .arg(value, 4, 16, QLatin1Char('0')));
    }
}

void MainWindow::on_btnRefreshInput_clicked()
{
    if (!m_connected) {
        logMessage(QStringLiteral("请先连接设备"));
        return;
    }
    refreshInputLevels(true);
}

void MainWindow::on_inputPollTimer()
{
    if (!m_connected) {
        inputPollTimer->stop();
        return;
    }
    refreshInputLevels(false);
}

void MainWindow::onOutputChannelToggle(int channelIndex)
{
    if (!m_connected) {
        chkOutputChannels[channelIndex]->setChecked(
                !chkOutputChannels[channelIndex]->isChecked());
        logMessage(QStringLiteral("请先连接设备"));
        return;
    }
    const bool level = chkOutputChannels[channelIndex]->isChecked();
    m_driver->setOutputChannel(static_cast<quint8>(channelIndex + 1), level);
    logMessage(QStringLiteral("输出通道%1 -> %2")
               .arg(channelIndex + 1)
               .arg(level ? QStringLiteral("高电平")
                          : QStringLiteral("低电平")));
}

void MainWindow::onDoSpeedTestToggled(bool checked)
{
    if (!checked) {
        if (m_doSpeedTestRunning) {
            stopDoSpeedTest(false);
        } else {
            btnDoSpeedTest->setText(QStringLiteral("开始测试"));
        }
        return;
    }

    if (!m_connected) {
        logMessage(QStringLiteral("请先连接设备"));
        QSignalBlocker blocker(btnDoSpeedTest);
        btnDoSpeedTest->setChecked(false);
        btnDoSpeedTest->setText(QStringLiteral("开始测试"));
        return;
    }

    m_doSpeedTestChannel = cmbDoSpeedChannel->currentIndex() + 1;
    m_doSpeedTestFlips = 0;
    m_doSpeedTestCycles = 0;
    m_doSpeedTestHighSeen = false;

    // Start from a known low level. The output is forced low again when the
    // test finishes, including manual stop or disconnect.
    m_driver->setTransferTimeout(500);
    m_driver->setOutputChannel(
            static_cast<quint8>(m_doSpeedTestChannel), false);
    quint16 levels = m_driver->readOutputLevels();
    const quint16 bit =
            static_cast<quint16>(1u << (m_doSpeedTestChannel - 1));
    m_doSpeedTestLevel = (levels & bit) != 0;
    updateOutputChannelsDisplay(levels);

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    m_doSpeedTestEndMs =
            now + static_cast<qint64>(spinDoSpeedDuration->value());
    m_doSpeedTestLastUiMs = now;
    m_doSpeedTestRunning = true;

    inputPollTimer->stop();
    for (int i = 0; i < kGpioChannelCount; ++i) {
        chkOutputChannels[i]->setEnabled(false);
    }
    btnAllOutputHigh->setEnabled(false);
    btnAllOutputLow->setEnabled(false);
    btnApplyOutputs->setEnabled(false);
    cmbDoSpeedChannel->setEnabled(false);
    spinDoSpeedDuration->setEnabled(false);
    btnDoSpeedTest->setText(QStringLiteral("停止测试"));
    updateDoSpeedTestResult(false);
    logMessage(QStringLiteral("DO%1 开关速度测试开始，时长=%2 ms")
               .arg(m_doSpeedTestChannel)
               .arg(spinDoSpeedDuration->value()));
    QTimer::singleShot(0, this, [this]() {
        runDoSpeedTestSlice();
    });
}

void MainWindow::runDoSpeedTestSlice()
{
    if (!m_doSpeedTestRunning) {
        return;
    }
    if (!m_connected) {
        stopDoSpeedTest(false);
        return;
    }

    const quint16 bit =
            static_cast<quint16>(1u << (m_doSpeedTestChannel - 1));
    const qint64 sliceEndMs = QDateTime::currentMSecsSinceEpoch() + 25;

    while (m_doSpeedTestRunning) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now >= m_doSpeedTestEndMs) {
            stopDoSpeedTest(true);
            return;
        }

        const bool targetLevel = !m_doSpeedTestLevel;
        m_driver->setOutputChannel(
                static_cast<quint8>(m_doSpeedTestChannel), targetLevel);
        const quint16 levels = m_driver->readOutputLevels();
        const bool actualLevel = (levels & bit) != 0;

        // Count only transitions verified by readback.
        if (actualLevel != m_doSpeedTestLevel) {
            m_doSpeedTestLevel = actualLevel;
            ++m_doSpeedTestFlips;
            if (actualLevel) {
                m_doSpeedTestHighSeen = true;
            } else if (m_doSpeedTestHighSeen) {
                ++m_doSpeedTestCycles;
                m_doSpeedTestHighSeen = false;
            }
        }

        if (now - m_doSpeedTestLastUiMs >= 100) {
            updateDoSpeedTestResult(false);
            updateOutputChannelsDisplay(levels);
            m_doSpeedTestLastUiMs = now;
        }

        if (now >= sliceEndMs) {
            break;
        }
    }

    if (m_doSpeedTestRunning) {
        QTimer::singleShot(0, this, [this]() {
            runDoSpeedTestSlice();
        });
    }
}

void MainWindow::stopDoSpeedTest(bool completed)
{
    if (!m_doSpeedTestRunning && !btnDoSpeedTest->isChecked()
            && btnDoSpeedTest->text() == QStringLiteral("开始测试")) {
        return;
    }

    m_doSpeedTestRunning = false;
    if (m_connected) {
        m_driver->setOutputChannel(
                static_cast<quint8>(m_doSpeedTestChannel), false);
        updateOutputChannelsDisplay(m_driver->readOutputLevels());
        m_driver->setTransferTimeout(2000);
        inputPollTimer->start();
    }

    updateDoSpeedTestResult(true);
    for (int i = 0; i < kGpioChannelCount; ++i) {
        chkOutputChannels[i]->setEnabled(true);
    }
    btnAllOutputHigh->setEnabled(true);
    btnAllOutputLow->setEnabled(true);
    btnApplyOutputs->setEnabled(true);
    cmbDoSpeedChannel->setEnabled(true);
    spinDoSpeedDuration->setEnabled(true);
    {
        QSignalBlocker blocker(btnDoSpeedTest);
        btnDoSpeedTest->setChecked(false);
    }
    btnDoSpeedTest->setText(QStringLiteral("开始测试"));
    logMessage(
            QStringLiteral("DO%1 开关测试%2：成功翻转 %3 次，完整周期 %4 次")
            .arg(m_doSpeedTestChannel)
            .arg(completed ? QStringLiteral("完成") : QStringLiteral("已停止"))
            .arg(m_doSpeedTestFlips)
            .arg(m_doSpeedTestCycles));
}

void MainWindow::updateDoSpeedTestResult(bool finished)
{
    if (finished) {
        lblDoSpeedResult->setText(
                QStringLiteral("测试结果: 成功翻转 %1 次，完整周期 %2 次")
                .arg(m_doSpeedTestFlips)
                .arg(m_doSpeedTestCycles));
        return;
    }

    const qint64 remainingMs = qMax<qint64>(
            0, m_doSpeedTestEndMs - QDateTime::currentMSecsSinceEpoch());
    lblDoSpeedResult->setText(
            QStringLiteral("成功翻转: %1，完整周期: %2，剩余: %3 ms")
            .arg(m_doSpeedTestFlips)
            .arg(m_doSpeedTestCycles)
            .arg(remainingMs));
}

void MainWindow::on_btnAllOutputHigh_clicked()
{
    if (!m_connected) {
        logMessage(QStringLiteral("请先连接设备"));
        return;
    }
    const int outputs = outputChannelCount();
    for (int i = 0; i < outputs; ++i) {
        chkOutputChannels[i]->setChecked(true);
    }
    const bool bulk = m_driver->supportsBulkOutput();
    m_driver->setAllOutputChannels(
            outputs == kGpio15OutputCount ? 0x00FF : 0xFFFF, true);
    logMessage(bulk
               ? QStringLiteral("所有输出通道已通过批量接口置高")
               : QStringLiteral("所有输出通道已逐通道置高"));
}

void MainWindow::on_btnAllOutputLow_clicked()
{
    if (!m_connected) {
        logMessage(QStringLiteral("请先连接设备"));
        return;
    }
    const int outputs = outputChannelCount();
    for (int i = 0; i < outputs; ++i) {
        chkOutputChannels[i]->setChecked(false);
    }
    const bool bulk = m_driver->supportsBulkOutput();
    m_driver->setAllOutputChannels(
            outputs == kGpio15OutputCount ? 0x00FF : 0xFFFF, false);
    logMessage(bulk
               ? QStringLiteral("所有输出通道已通过批量接口置低")
               : QStringLiteral("所有输出通道已逐通道置低"));
}

void MainWindow::on_btnApplyOutputs_clicked()
{
    if (!m_connected) {
        logMessage(QStringLiteral("请先连接设备"));
        return;
    }
    quint16 bitfield = 0;
    for (int i = 0; i < outputChannelCount(); ++i) {
        const bool level = chkOutputChannels[i]->isChecked();
        if (level) {
            bitfield |= static_cast<quint16>(1u << i);
        }
        m_driver->setOutputChannel(static_cast<quint8>(i + 1), level);
    }
    logMessage(QStringLiteral("输出状态已应用: 0x%1")
               .arg(bitfield, 4, 16, QLatin1Char('0')));
}

void MainWindow::on_btnPwmApply_clicked()
{
    if (!m_connected) {
        logMessage(QStringLiteral("请先连接设备"));
        return;
    }
    const quint8 channel =
            static_cast<quint8>(cmbPwmChannel->currentIndex() + 1);
    const quint32 frequency =
            static_cast<quint32>(spinPwmFrequency->value());
    const quint8 duty = static_cast<quint8>(spinPwmDuty->value());
    const quint16 steps = static_cast<quint16>(spinPwmOntimeSteps->value());

    m_driver->setPwmFrequency(channel, frequency);
    m_driver->setPwmDutyRatio(channel, duty);
    if (steps > 0) {
        m_driver->setPwmOnTimeSteps(channel, steps);
    }
    logMessage(QStringLiteral(
            "PWM 通道%1: 频率=%2 Hz，占空比=%3%，OnTime 步长=%4")
            .arg(channel).arg(frequency).arg(duty).arg(steps));
}

void MainWindow::on_btnPwmStart_clicked()
{
    if (!m_connected) {
        logMessage(QStringLiteral("请先连接设备"));
        return;
    }
    const quint8 channel =
            static_cast<quint8>(cmbPwmChannel->currentIndex() + 1);
    m_driver->setPwmEnabled(channel, true);
    lblPwmStatus->setText(
            QStringLiteral("状态: 通道%1 运行中").arg(channel));
    lblPwmStatus->setStyleSheet(
            QStringLiteral("color:#008000;font-weight:bold;"));
    logMessage(QStringLiteral("PWM 通道%1 已启动").arg(channel));
}

void MainWindow::on_btnPwmStop_clicked()
{
    if (!m_connected) {
        logMessage(QStringLiteral("请先连接设备"));
        return;
    }
    const quint8 channel =
            static_cast<quint8>(cmbPwmChannel->currentIndex() + 1);
    m_driver->setPwmEnabled(channel, false);
    lblPwmStatus->setText(
            QStringLiteral("状态: 通道%1 已停止").arg(channel));
    lblPwmStatus->setStyleSheet(
            QStringLiteral("color:#cc0000;font-weight:bold;"));
    logMessage(QStringLiteral("PWM 通道%1 已停止").arg(channel));
}

void MainWindow::on_btnPwmRead_clicked()
{
    if (!m_connected) {
        logMessage(QStringLiteral("请先连接设备"));
        return;
    }
    const quint8 channel =
            static_cast<quint8>(cmbPwmChannel->currentIndex() + 1);
    const quint32 frequency = m_driver->pwmFrequency(channel);
    const quint8 duty = m_driver->pwmDutyRatio(channel);
    const quint16 steps = m_driver->pwmOnTimeSteps(channel);
    const quint8 enableMask = m_driver->pwmEnableMask();
    const bool running = m_driver->pwmChannelEnabled(enableMask, channel);

    lblPwmReadFreq->setText(
            QStringLiteral("当前频率: %1 Hz").arg(frequency));
    lblPwmReadDuty->setText(
            QStringLiteral("当前占空比: %1%").arg(duty));
    lblPwmStatus->setText(
            QStringLiteral("状态: %1")
            .arg(running ? QStringLiteral("运行中")
                         : QStringLiteral("已停止")));
    lblPwmStatus->setStyleSheet(
            running
            ? QStringLiteral("color:#008000;font-weight:bold;")
            : QStringLiteral("color:#cc0000;font-weight:bold;"));
    logMessage(QStringLiteral(
            "PWM 通道%1 读取: 频率=%2 Hz，占空比=%3%，步长=%4")
            .arg(channel).arg(frequency).arg(duty).arg(steps));
}

void MainWindow::on_btnPwmPulseStart_clicked()
{
    if (!m_connected || !m_driver->supportsExtendedApi()) {
        logMessage(QStringLiteral("固定脉冲输出仅支持 WinUSB 通信库"));
        return;
    }
    const quint8 channel =
            static_cast<quint8>(cmbPwmChannel->currentIndex() + 1);
    const quint32 count =
            static_cast<quint32>(spinPwmPulseCount->value());
    if (!m_driver->startFixedPulse(channel, count)) {
        logMessage(QStringLiteral("固定脉冲启动失败"));
        lblPwmPulseStatus->setText(QStringLiteral("启动失败"));
        return;
    }
    m_fixedPulseChannel = channel;
    fixedPulseTimer->start();
    lblPwmPulseStatus->setText(
            QStringLiteral("已发送: 0/%1，状态: 运行中").arg(count));
    logMessage(QStringLiteral("PWM 通道%1 启动固定脉冲，数量=%2")
               .arg(channel).arg(count));
}

void MainWindow::on_btnPwmPulseStop_clicked()
{
    if (!m_connected || !m_driver->supportsExtendedApi()) {
        logMessage(QStringLiteral("固定脉冲输出仅支持 WinUSB 通信库"));
        return;
    }
    fixedPulseTimer->stop();
    const bool ok = m_driver->stopFixedPulse(
            static_cast<quint8>(m_fixedPulseChannel));
    logMessage(ok
               ? QStringLiteral("PWM 通道%1 固定脉冲已停止")
                 .arg(m_fixedPulseChannel)
               : QStringLiteral("停止固定脉冲返回失败"));
    refreshFixedPulseStatus(static_cast<quint8>(m_fixedPulseChannel));
}

void MainWindow::on_btnPwmPulseRefresh_clicked()
{
    if (!m_connected || !m_driver->supportsExtendedApi()) {
        logMessage(QStringLiteral("固定脉冲输出仅支持 WinUSB 通信库"));
        return;
    }
    refreshFixedPulseStatus(
            static_cast<quint8>(cmbPwmChannel->currentIndex() + 1));
}

void MainWindow::on_fixedPulseTimer()
{
    if (!m_connected || !m_driver->supportsExtendedApi()) {
        fixedPulseTimer->stop();
        return;
    }
    const quint8 channel = static_cast<quint8>(m_fixedPulseChannel);
    const quint32 sent = m_driver->sentPulseCount(channel);
    const bool complete = m_driver->isFixedPulseComplete(channel);
    lblPwmPulseStatus->setText(
            QStringLiteral("已发送: %1，状态: %2")
            .arg(sent)
            .arg(complete ? QStringLiteral("已完成")
                          : QStringLiteral("运行中")));
    if (complete) {
        fixedPulseTimer->stop();
        logMessage(QStringLiteral("PWM 通道%1 固定脉冲发送完成，共 %2 个")
                   .arg(channel).arg(sent));
    }
}

void MainWindow::refreshFixedPulseStatus(quint8 channelOrder)
{
    const quint32 sent = m_driver->sentPulseCount(channelOrder);
    const bool complete = m_driver->isFixedPulseComplete(channelOrder);
    lblPwmPulseStatus->setText(
            QStringLiteral("通道%1 已发送: %2，状态: %3")
            .arg(channelOrder)
            .arg(sent)
            .arg(complete ? QStringLiteral("已完成")
                          : QStringLiteral("未完成/已停止")));
}

void MainWindow::on_btnAdcRead_clicked()
{
    if (!m_connected) {
        logMessage(QStringLiteral("请先连接设备"));
        return;
    }
    const quint8 channel =
            static_cast<quint8>(cmbAdcChannel->currentIndex() + 1);
    const float voltage = m_driver->adcVoltage(channel);
    lblAdcVoltage->setText(
            QStringLiteral("电压: %1 V").arg(voltage, 0, 'f', 3));
    logMessage(QStringLiteral("ADC 通道%1 电压: %2 V")
               .arg(channel).arg(voltage, 0, 'f', 3));
}

void MainWindow::on_btnDacApply_clicked()
{
    if (!m_connected) {
        logMessage(QStringLiteral("请先连接设备"));
        return;
    }
    const quint8 channel =
            static_cast<quint8>(cmbDacChannel->currentIndex() + 1);
    const quint16 weight = static_cast<quint16>(spinDacWeight->value());
    const float voltage = kDacReferenceVoltage
            * static_cast<float>(weight)
            / static_cast<float>(kDacWeightMax);
    m_driver->setDacWeight(channel, weight);
    logMessage(QStringLiteral("DAC 通道%1: 权重=%2，电压=%3 V")
               .arg(channel).arg(weight).arg(voltage, 0, 'f', 3));
}

void MainWindow::on_btnDacStart_clicked()
{
    if (!m_connected) {
        logMessage(QStringLiteral("请先连接设备"));
        return;
    }
    const quint8 channel =
            static_cast<quint8>(cmbDacChannel->currentIndex() + 1);
    m_driver->setDacEnabled(channel, true);
    lblDacStatus->setText(
            QStringLiteral("状态: 通道%1 运行中").arg(channel));
    lblDacStatus->setStyleSheet(
            QStringLiteral("color:#008000;font-weight:bold;"));
    logMessage(QStringLiteral("DAC 通道%1 已启动").arg(channel));
}

void MainWindow::on_btnDacStop_clicked()
{
    if (!m_connected) {
        logMessage(QStringLiteral("请先连接设备"));
        return;
    }
    const quint8 channel =
            static_cast<quint8>(cmbDacChannel->currentIndex() + 1);
    m_driver->setDacEnabled(channel, false);
    lblDacStatus->setText(
            QStringLiteral("状态: 通道%1 已停止").arg(channel));
    lblDacStatus->setStyleSheet(
            QStringLiteral("color:#cc0000;font-weight:bold;"));
    logMessage(QStringLiteral("DAC 通道%1 已停止").arg(channel));
}

void MainWindow::on_btnDacRead_clicked()
{
    if (!m_connected) {
        logMessage(QStringLiteral("请先连接设备"));
        return;
    }
    const quint8 channel =
            static_cast<quint8>(cmbDacChannel->currentIndex() + 1);
    const quint16 weight = m_driver->dacWeight(channel);
    const quint8 enableMask = m_driver->dacEnableMask();
    const bool running = m_driver->dacChannelEnabled(enableMask, channel);
    const float voltage = kDacReferenceVoltage
            * static_cast<float>(weight)
            / static_cast<float>(kDacWeightMax);

    lblDacReadWeight->setText(
            QStringLiteral("当前权重: %1 (%2 V)")
            .arg(weight).arg(voltage, 0, 'f', 3));
    lblDacStatus->setText(
            QStringLiteral("状态: %1")
            .arg(running ? QStringLiteral("运行中")
                         : QStringLiteral("已停止")));
    lblDacStatus->setStyleSheet(
            running
            ? QStringLiteral("color:#008000;font-weight:bold;")
            : QStringLiteral("color:#cc0000;font-weight:bold;"));
    logMessage(QStringLiteral("DAC 通道%1 读取: 权重=%2，电压=%3 V")
               .arg(channel).arg(weight).arg(voltage, 0, 'f', 3));
}

void MainWindow::on_btnPtoApplyFrequency_clicked()
{
    if (!m_connected || !m_driver->supportsExtendedApi()) {
        logMessage(QStringLiteral("PTO 仅支持 WinUSB 通信库"));
        return;
    }
    const quint8 channel =
            static_cast<quint8>(cmbPtoChannel->currentIndex() + 1);
    const quint32 frequency =
            static_cast<quint32>(spinPtoFrequency->value());
    const bool ok = m_driver->setPtoFrequency(channel, frequency);
    logMessage(ok
               ? QStringLiteral("PTO 通道%1 频率已设为 %2 Hz")
                 .arg(channel).arg(frequency)
               : QStringLiteral("PTO 频率设置失败"));
}

void MainWindow::on_btnPtoStart_clicked()
{
    if (!m_connected || !m_driver->supportsExtendedApi()) {
        logMessage(QStringLiteral("PTO 仅支持 WinUSB 通信库"));
        return;
    }
    const quint8 channel =
            static_cast<quint8>(cmbPtoChannel->currentIndex() + 1);
    const quint32 frequency =
            static_cast<quint32>(spinPtoFrequency->value());
    const quint32 pulseCount =
            static_cast<quint32>(spinPtoPulseCount->value());
    if (!m_driver->setPtoFrequency(channel, frequency)) {
        logMessage(QStringLiteral("PTO 频率设置失败，未启动"));
        lblPtoStatus->setText(QStringLiteral("状态: 频率设置失败"));
        return;
    }
    if (!m_driver->ptoStartStop(channel, true, pulseCount)) {
        logMessage(QStringLiteral("PTO 通道%1 启动失败").arg(channel));
        lblPtoStatus->setText(QStringLiteral("状态: 启动失败"));
        return;
    }
    lblPtoStatus->setText(
            QStringLiteral("状态: 通道%1 运行中，频率=%2 Hz，脉冲=%3")
            .arg(channel).arg(frequency).arg(pulseCount));
    lblPtoStatus->setStyleSheet(
            QStringLiteral("color:#008000;font-weight:bold;"));
    logMessage(QStringLiteral("PTO 通道%1 已启动: %2 Hz，%3 个脉冲")
               .arg(channel).arg(frequency).arg(pulseCount));
}

void MainWindow::on_btnPtoStop_clicked()
{
    if (!m_connected || !m_driver->supportsExtendedApi()) {
        logMessage(QStringLiteral("PTO 仅支持 WinUSB 通信库"));
        return;
    }
    const quint8 channel =
            static_cast<quint8>(cmbPtoChannel->currentIndex() + 1);
    const bool ok = m_driver->ptoStartStop(channel, false, 0);
    lblPtoStatus->setText(
            ok ? QStringLiteral("状态: 通道%1 已停止").arg(channel)
               : QStringLiteral("状态: 停止失败"));
    lblPtoStatus->setStyleSheet(
            ok ? QStringLiteral("color:#cc0000;font-weight:bold;")
               : QString());
    logMessage(ok
               ? QStringLiteral("PTO 通道%1 已停止").arg(channel)
               : QStringLiteral("PTO 通道%1 停止失败").arg(channel));
}

void MainWindow::on_btnPtoRead_clicked()
{
    if (!m_connected || !m_driver->supportsExtendedApi()) {
        logMessage(QStringLiteral("PTO 仅支持 WinUSB 通信库"));
        return;
    }
    const quint8 channel =
            static_cast<quint8>(cmbPtoChannel->currentIndex() + 1);
    const quint32 frequency = m_driver->ptoFrequency(channel);
    const quint8 statusMask = m_driver->ptoStatusMask();
    const bool running = m_driver->ptoChannelRunning(statusMask, channel);
    lblPtoStatus->setText(
            QStringLiteral("通道%1: 频率=%2 Hz，状态=%3")
            .arg(channel).arg(frequency)
            .arg(running ? QStringLiteral("运行中")
                         : QStringLiteral("已停止")));
    lblPtoStatus->setStyleSheet(
            running
            ? QStringLiteral("color:#008000;font-weight:bold;")
            : QStringLiteral("color:#cc0000;font-weight:bold;"));
    logMessage(QStringLiteral("PTO 通道%1 读取: 频率=%2 Hz，%3")
               .arg(channel).arg(frequency)
               .arg(running ? QStringLiteral("运行中")
                            : QStringLiteral("已停止")));
}

void MainWindow::on_btnDiCounterStart_clicked()
{
    if (!m_connected || !m_driver->supportsExtendedApi()) {
        logMessage(QStringLiteral("DI 频率计数仅支持 WinUSB 通信库"));
        return;
    }
    const bool ok = m_driver->startDiFrequencyCounter();
    lblDiSummary->setText(
            ok ? QStringLiteral("计数已开始，请稍候再读取结果")
               : QStringLiteral("启动 DI 频率计数失败"));
    logMessage(ok
               ? QStringLiteral("DI 频率计数已开始")
               : QStringLiteral("DI 频率计数启动失败"));
}

void MainWindow::on_btnDiCounterRead_clicked()
{
    if (!m_connected || !m_driver->supportsExtendedApi()) {
        logMessage(QStringLiteral("DI 频率计数仅支持 WinUSB 通信库"));
        return;
    }

    quint32 totalCount = 0;
    quint32 elapsedMs = 0;
    if (!m_driver->readDiCounterSummary(&totalCount, &elapsedMs)) {
        logMessage(QStringLiteral("读取 DI 计数汇总失败"));
        lblDiSummary->setText(QStringLiteral("总计数: 读取失败"));
        return;
    }

    const double averageFrequency = elapsedMs > 0
            ? static_cast<double>(totalCount) * 1000.0
              / static_cast<double>(elapsedMs)
            : 0.0;
    lblDiSummary->setText(
            QStringLiteral("总计数: %1，测量时长: %2 ms，平均频率: %3 Hz")
            .arg(totalCount)
            .arg(elapsedMs)
            .arg(averageFrequency, 0, 'f', 2));

    for (int i = 0; i < kDiChannelCount; ++i) {
        const quint32 count =
                m_driver->readDiChannelCount(static_cast<quint8>(i));
        const double frequency = elapsedMs > 0
                ? static_cast<double>(count) * 1000.0
                  / static_cast<double>(elapsedMs)
                : 0.0;
        tblDiChannels->item(i, 1)->setText(QString::number(count));
        tblDiChannels->item(i, 2)->setText(
                QStringLiteral("%1 Hz").arg(frequency, 0, 'f', 2));
    }
    logMessage(
            QStringLiteral("DI 计数已读取: 总数=%1，时长=%2 ms，平均频率=%3 Hz")
            .arg(totalCount).arg(elapsedMs)
            .arg(averageFrequency, 0, 'f', 2));
}

void MainWindow::logMessage(const QString &message)
{
    if (!txtLog) {
        return;
    }
    const QString timestamp =
            QDateTime::currentDateTime().toString(QStringLiteral("hh:mm:ss.zzz"));
    txtLog->append(QStringLiteral("[%1] %2").arg(timestamp, message));
}

void MainWindow::on_btnClearLog_clicked()
{
    txtLog->clear();
}
