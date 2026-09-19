#include "mainwindow.h"
#include <libgpiopwn.h>
#include <QMessageBox>
#include <QDateTime>

// ============================================================
// 旧版 API 固件的硬件资源上限
// 参考 16-32路GPIO\旧\GPIO_函数调用说明.docx 与旧版 libgpiopwn(1.1.0)
// ============================================================
static const int   kGpioChannelCount = 16;    // 16 路 GPI + 16 路 GPO
static const int   kPwmChannelCount  = 4;     // PWM 通道 1..4
static const int   kPwmDutyMax       = 100;   // 占空比 0..100 (%)
static const int   kAdcChannelCount  = 6;     // ADC 通道 1..6
static const int   kDacChannelCount  = 2;     // DAC 通道 1..2
static const int   kDacWeightMax     = 4095;  // DAC 输出电压权重 0..4095
static const float kDacVref          = 3.3f;  // DAC 参考电压 (V)

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_connected(false)
{
    setWindowTitle("GPIO 控制工具 v1.1 (旧版 API 固件)");
    resize(850, 650);
    setupUI();

    inputPollTimer = new QTimer(this);
    connect(inputPollTimer, &QTimer::timeout, this, &MainWindow::on_inputPollTimer);

    updateConnectionState(false);
}

MainWindow::~MainWindow()
{
    if (m_connected) {
        libgpiopwn_Deinit();
    }
}

// ============================================================
// UI 搭建
// ============================================================
void MainWindow::setupUI()
{
    QWidget *centralWidget = new QWidget(this);
    setCentralWidget(centralWidget);

    QVBoxLayout *mainLayout = new QVBoxLayout(centralWidget);
    mainLayout->setSpacing(8);
    mainLayout->setContentsMargins(10, 10, 10, 10);

    // ---- 顶部：连接控制区 ----
    QGroupBox *grpConnection = new QGroupBox("设备连接");
    QHBoxLayout *connLayout = new QHBoxLayout(grpConnection);

    btnConnect = new QPushButton("连接设备");
    btnDisconnect = new QPushButton("断开设备");
    lblStatus = new QLabel("未连接");
    lblStatus->setStyleSheet("color: red; font-weight: bold;");
    lblFirmware = new QLabel("固件版本: --");

    connLayout->addWidget(btnConnect);
    connLayout->addWidget(btnDisconnect);
    connLayout->addWidget(lblStatus);
    connLayout->addWidget(lblFirmware);
    connLayout->addStretch();

    connect(btnConnect, &QPushButton::clicked, this, &MainWindow::on_btnConnect_clicked);
    connect(btnDisconnect, &QPushButton::clicked, this, &MainWindow::on_btnDisconnect_clicked);

    mainLayout->addWidget(grpConnection);

    // ---- 选项卡 ----
    tabWidget = new QTabWidget();
    mainLayout->addWidget(tabWidget);

    // ============================================================
    // 页面 1: GPIO
    // ============================================================
    QWidget *pageGpio = new QWidget();
    QVBoxLayout *gpioLayout = new QVBoxLayout(pageGpio);

    // --- 输入通道 ---
    QGroupBox *grpInput = new QGroupBox("输入通道 (读取)");
    QGridLayout *inputGrid = new QGridLayout(grpInput);
    inputGrid->setSpacing(6);

    for (int i = 0; i < kGpioChannelCount; i++) {
        lblInputChannels[i] = new QLabel(QString("IN%1: --").arg(i + 1));
        lblInputChannels[i]->setMinimumWidth(90);
        lblInputChannels[i]->setAlignment(Qt::AlignCenter);
        lblInputChannels[i]->setStyleSheet(
            "background-color: #444; color: white; padding: 4px; "
            "border-radius: 4px; font-weight: bold;");
        inputGrid->addWidget(lblInputChannels[i], i / 4, i % 4);
    }

    QHBoxLayout *inputCtrlLayout = new QHBoxLayout();
    btnRefreshInput = new QPushButton("立即刷新");
    chkAutoPoll = new QCheckBox("自动轮询");
    spinPollInterval = new QSpinBox();
    spinPollInterval->setRange(50, 5000);
    spinPollInterval->setValue(200);
    spinPollInterval->setSuffix(" ms");
    spinPollInterval->setEnabled(false);

    inputCtrlLayout->addWidget(btnRefreshInput);
    inputCtrlLayout->addWidget(chkAutoPoll);
    inputCtrlLayout->addWidget(spinPollInterval);
    inputCtrlLayout->addStretch();

    connect(btnRefreshInput, &QPushButton::clicked, this, &MainWindow::on_btnRefreshInput_clicked);
    connect(chkAutoPoll, &QCheckBox::toggled, this, [this](bool checked) {
        spinPollInterval->setEnabled(checked);
        if (checked) {
            inputPollTimer->start(spinPollInterval->value());
        } else {
            inputPollTimer->stop();
        }
    });
    connect(spinPollInterval, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {
        if (chkAutoPoll->isChecked()) {
            inputPollTimer->start(val);
        }
    });

    QVBoxLayout *inputSection = new QVBoxLayout();
    inputSection->addWidget(grpInput);
    inputSection->addLayout(inputCtrlLayout);
    gpioLayout->addLayout(inputSection);

    // --- 输出通道 ---
    QGroupBox *grpOutput = new QGroupBox("输出通道 (控制)");
    QVBoxLayout *outSection = new QVBoxLayout(grpOutput);

    QGridLayout *outGrid = new QGridLayout();
    outGrid->setSpacing(6);
    for (int i = 0; i < kGpioChannelCount; i++) {
        chkOutputChannels[i] = new QCheckBox(QString("OUT%1").arg(i + 1));
        chkOutputChannels[i]->setMinimumWidth(90);
        chkOutputChannels[i]->setStyleSheet("QCheckBox { padding: 4px; }");
        connect(chkOutputChannels[i], &QCheckBox::clicked, this, [this, i]() {
            onOutputChannelToggle(i);
        });
        outGrid->addWidget(chkOutputChannels[i], i / 4, i % 4);
    }

    QHBoxLayout *outCtrlLayout = new QHBoxLayout();
    btnAllOutputHigh = new QPushButton("全部置高");
    btnAllOutputLow = new QPushButton("全部置低");
    btnApplyOutputs = new QPushButton("应用输出");

    outCtrlLayout->addWidget(btnAllOutputHigh);
    outCtrlLayout->addWidget(btnAllOutputLow);
    outCtrlLayout->addWidget(btnApplyOutputs);
    outCtrlLayout->addStretch();

    connect(btnAllOutputHigh, &QPushButton::clicked, this, &MainWindow::on_btnAllOutputHigh_clicked);
    connect(btnAllOutputLow, &QPushButton::clicked, this, &MainWindow::on_btnAllOutputLow_clicked);
    connect(btnApplyOutputs, &QPushButton::clicked, this, &MainWindow::on_btnApplyOutputs_clicked);

    outSection->addLayout(outGrid);
    outSection->addLayout(outCtrlLayout);

    gpioLayout->addWidget(grpOutput);

    QLabel *lblFwHint = new QLabel(
        "本程序按旧版 API 固件适配: 16 路 GPI / 16 路 GPO、4 路 PWM (占空比 0-100)、"
        "6 路 ADC、2 路 DAC (权重 0-4095)");
    lblFwHint->setStyleSheet("color: #666;");
    gpioLayout->addWidget(lblFwHint);
    gpioLayout->addStretch();

    tabWidget->addTab(pageGpio, "GPIO 控制");

    // ============================================================
    // 页面 2: PWM
    // ============================================================
    QWidget *pagePwm = new QWidget();
    QVBoxLayout *pwmLayout = new QVBoxLayout(pagePwm);

    // 通道选择
    QHBoxLayout *pwmChLayout = new QHBoxLayout();
    pwmChLayout->addWidget(new QLabel("PWM 通道:"));
    cmbPwmChannel = new QComboBox();
    for (int i = 1; i <= kPwmChannelCount; i++) cmbPwmChannel->addItem(QString("通道 %1").arg(i));
    cmbPwmChannel->setCurrentIndex(0);
    pwmChLayout->addWidget(cmbPwmChannel);
    pwmChLayout->addStretch();
    pwmLayout->addLayout(pwmChLayout);

    // 频率
    QHBoxLayout *pwmFreqLayout = new QHBoxLayout();
    pwmFreqLayout->addWidget(new QLabel("频率 (Hz):"));
    spinPwmFrequency = new QSpinBox();
    spinPwmFrequency->setRange(1, 1000000);
    spinPwmFrequency->setValue(1000);
    spinPwmFrequency->setSuffix(" Hz");
    spinPwmFrequency->setToolTip("旧版固件会把不可行的频率自动修正为最接近的可行频率");
    pwmFreqLayout->addWidget(spinPwmFrequency);
    pwmFreqLayout->addStretch();
    pwmLayout->addLayout(pwmFreqLayout);

    // 占空比
    QHBoxLayout *pwmDutyLayout = new QHBoxLayout();
    pwmDutyLayout->addWidget(new QLabel("占空比:"));
    sliderPwmDuty = new QSlider(Qt::Horizontal);
    sliderPwmDuty->setRange(0, kPwmDutyMax);
    sliderPwmDuty->setValue(50);
    spinPwmDuty = new QSpinBox();
    spinPwmDuty->setRange(0, kPwmDutyMax);
    spinPwmDuty->setValue(50);
    lblPwmDutyValue = new QLabel("50%");
    connect(sliderPwmDuty, &QSlider::valueChanged, this, [this](int val) {
        spinPwmDuty->setValue(val);
        lblPwmDutyValue->setText(QString("%1%").arg(val));
    });
    connect(spinPwmDuty, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {
        sliderPwmDuty->setValue(val);
    });
    pwmDutyLayout->addWidget(sliderPwmDuty);
    pwmDutyLayout->addWidget(spinPwmDuty);
    pwmDutyLayout->addWidget(lblPwmDutyValue);
    pwmLayout->addLayout(pwmDutyLayout);

    // OnTime步长
    QHBoxLayout *pwmOntimeLayout = new QHBoxLayout();
    pwmOntimeLayout->addWidget(new QLabel("OnTime 步长:"));
    spinPwmOntimeSteps = new QSpinBox();
    spinPwmOntimeSteps->setRange(0, 65535);
    spinPwmOntimeSteps->setValue(0);
    pwmOntimeLayout->addWidget(spinPwmOntimeSteps);
    pwmOntimeLayout->addStretch();
    pwmLayout->addLayout(pwmOntimeLayout);

    // 按钮
    QHBoxLayout *pwmBtnLayout = new QHBoxLayout();
    btnPwmApply = new QPushButton("应用设置");
    btnPwmStart = new QPushButton("启动");
    btnPwmStop = new QPushButton("停止");
    btnPwmRead = new QPushButton("读取当前");
    pwmBtnLayout->addWidget(btnPwmApply);
    pwmBtnLayout->addWidget(btnPwmStart);
    pwmBtnLayout->addWidget(btnPwmStop);
    pwmBtnLayout->addWidget(btnPwmRead);
    pwmBtnLayout->addStretch();
    pwmLayout->addLayout(pwmBtnLayout);

    // 读取显示
    QHBoxLayout *pwmReadLayout = new QHBoxLayout();
    lblPwmReadFreq = new QLabel("当前频率: --");
    lblPwmReadDuty = new QLabel("当前占空比: --");
    lblPwmStatus = new QLabel("状态: --");
    pwmReadLayout->addWidget(lblPwmReadFreq);
    pwmReadLayout->addWidget(lblPwmReadDuty);
    pwmReadLayout->addWidget(lblPwmStatus);
    pwmReadLayout->addStretch();
    pwmLayout->addLayout(pwmReadLayout);

    pwmLayout->addStretch();

    connect(btnPwmApply, &QPushButton::clicked, this, &MainWindow::on_btnPwmApply_clicked);
    connect(btnPwmStart, &QPushButton::clicked, this, &MainWindow::on_btnPwmStart_clicked);
    connect(btnPwmStop, &QPushButton::clicked, this, &MainWindow::on_btnPwmStop_clicked);
    connect(btnPwmRead, &QPushButton::clicked, this, &MainWindow::on_btnPwmRead_clicked);

    tabWidget->addTab(pagePwm, "PWM 控制 (4 路)");

    // ============================================================
    // 页面 3: ADC
    // ============================================================
    QWidget *pageAdc = new QWidget();
    QVBoxLayout *adcLayout = new QVBoxLayout(pageAdc);

    QHBoxLayout *adcChLayout = new QHBoxLayout();
    adcChLayout->addWidget(new QLabel("ADC 通道:"));
    cmbAdcChannel = new QComboBox();
    for (int i = 1; i <= kAdcChannelCount; i++) cmbAdcChannel->addItem(QString("通道 %1").arg(i));
    adcChLayout->addWidget(cmbAdcChannel);
    adcChLayout->addStretch();
    adcLayout->addLayout(adcChLayout);

    QHBoxLayout *adcValLayout = new QHBoxLayout();
    lblAdcVoltage = new QLabel("电压: -- V");
    lblAdcVoltage->setStyleSheet("font-size: 20px; font-weight: bold; color: #0066cc;");
    btnAdcRead = new QPushButton("读取电压");
    adcValLayout->addWidget(lblAdcVoltage);
    adcValLayout->addWidget(btnAdcRead);
    adcValLayout->addStretch();
    adcLayout->addLayout(adcValLayout);

    adcLayout->addStretch();

    connect(btnAdcRead, &QPushButton::clicked, this, &MainWindow::on_btnAdcRead_clicked);

    tabWidget->addTab(pageAdc, "ADC 采集 (6 路)");

    // ============================================================
    // 页面 4: DAC
    // ============================================================
    QWidget *pageDac = new QWidget();
    QVBoxLayout *dacLayout = new QVBoxLayout(pageDac);

    QHBoxLayout *dacChLayout = new QHBoxLayout();
    dacChLayout->addWidget(new QLabel("DAC 通道:"));
    cmbDacChannel = new QComboBox();
    for (int i = 1; i <= kDacChannelCount; i++) cmbDacChannel->addItem(QString("通道 %1").arg(i));
    dacChLayout->addWidget(cmbDacChannel);
    dacChLayout->addStretch();
    dacLayout->addLayout(dacChLayout);

    QHBoxLayout *dacValLayout = new QHBoxLayout();
    dacValLayout->addWidget(new QLabel(QString("输出电压权重 (0-%1):").arg(kDacWeightMax)));
    spinDacWeight = new QSpinBox();
    spinDacWeight->setRange(0, kDacWeightMax);
    spinDacWeight->setValue(0);
    dacValLayout->addWidget(spinDacWeight);
    lblDacVoltage = new QLabel("输出电压: 0.000 V");
    lblDacVoltage->setStyleSheet("font-size: 16px; font-weight: bold; color: #0066cc;");
    dacValLayout->addWidget(lblDacVoltage);
    dacValLayout->addStretch();
    dacLayout->addLayout(dacValLayout);

    connect(spinDacWeight, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {
        float voltage = kDacVref * (float)val / (float)kDacWeightMax;
        lblDacVoltage->setText(QString("输出电压: %1 V").arg(voltage, 0, 'f', 3));
    });

    QHBoxLayout *dacBtnLayout = new QHBoxLayout();
    btnDacApply = new QPushButton("应用设置");
    btnDacStart = new QPushButton("启动");
    btnDacStop = new QPushButton("停止");
    btnDacRead = new QPushButton("读取当前");
    dacBtnLayout->addWidget(btnDacApply);
    dacBtnLayout->addWidget(btnDacStart);
    dacBtnLayout->addWidget(btnDacStop);
    dacBtnLayout->addWidget(btnDacRead);
    dacBtnLayout->addStretch();
    dacLayout->addLayout(dacBtnLayout);

    QHBoxLayout *dacInfoLayout = new QHBoxLayout();
    lblDacReadWeight = new QLabel("当前权重: --");
    lblDacStatus = new QLabel("状态: --");
    dacInfoLayout->addWidget(lblDacReadWeight);
    dacInfoLayout->addWidget(lblDacStatus);
    dacInfoLayout->addStretch();
    dacLayout->addLayout(dacInfoLayout);

    dacLayout->addStretch();

    connect(btnDacApply, &QPushButton::clicked, this, &MainWindow::on_btnDacApply_clicked);
    connect(btnDacStart, &QPushButton::clicked, this, &MainWindow::on_btnDacStart_clicked);
    connect(btnDacStop, &QPushButton::clicked, this, &MainWindow::on_btnDacStop_clicked);
    connect(btnDacRead, &QPushButton::clicked, this, &MainWindow::on_btnDacRead_clicked);

    tabWidget->addTab(pageDac, "DAC 输出 (2 路)");

    // ---- 底部：日志 ----
    QGroupBox *grpLog = new QGroupBox("日志");
    QVBoxLayout *logLayout = new QVBoxLayout(grpLog);

    txtLog = new QTextEdit();
    txtLog->setReadOnly(true);
    txtLog->setMaximumHeight(150);
    txtLog->setStyleSheet("font-family: Consolas, monospace; font-size: 11px;");

    QHBoxLayout *logBtnLayout = new QHBoxLayout();
    QPushButton *btnClearLog = new QPushButton("清空日志");
    connect(btnClearLog, &QPushButton::clicked, this, &MainWindow::on_btnClearLog_clicked);
    logBtnLayout->addWidget(btnClearLog);
    logBtnLayout->addStretch();

    logLayout->addWidget(txtLog);
    logLayout->addLayout(logBtnLayout);

    mainLayout->addWidget(grpLog);
}

// ============================================================
// 连接管理
// ============================================================
void MainWindow::on_btnConnect_clicked()
{
    logMessage("正在连接设备...");
    bool ok = libgpiopwn_Init();
    if (ok) {
        m_connected = true;
        updateConnectionState(true);
        logMessage("设备连接成功！");
        updateFirmwareVersion();
    } else {
        logMessage("错误: 设备连接失败，请检查USB连接");
        QMessageBox::warning(this, "连接失败", "无法连接设备，请检查:\n"
                            "1. USB 线是否已连接\n"
                            "2. 设备驱动是否已安装\n"
                            "3. 设备是否已上电");
    }
}

void MainWindow::on_btnDisconnect_clicked()
{
    if (m_connected) {
        inputPollTimer->stop();
        libgpiopwn_Deinit();
        m_connected = false;
        updateConnectionState(false);
        logMessage("设备已断开");
    }
}

void MainWindow::updateConnectionState(bool connected)
{
    if (connected) {
        lblStatus->setText("已连接");
        lblStatus->setStyleSheet("color: green; font-weight: bold;");
        btnConnect->setEnabled(false);
        btnDisconnect->setEnabled(true);
    } else {
        lblStatus->setText("未连接");
        lblStatus->setStyleSheet("color: red; font-weight: bold;");
        btnConnect->setEnabled(true);
        btnDisconnect->setEnabled(false);
        lblFirmware->setText("固件版本: --");
        // 重置所有显示
        for (int i = 0; i < kGpioChannelCount; i++) {
            lblInputChannels[i]->setText(QString("IN%1: --").arg(i + 1));
            lblInputChannels[i]->setStyleSheet(
                "background-color: #444; color: white; padding: 4px; "
                "border-radius: 4px; font-weight: bold;");
            chkOutputChannels[i]->setChecked(false);
        }
    }
}

void MainWindow::updateFirmwareVersion()
{
    if (!m_connected) return;
    // 旧版固件: 版本号只有 1 个字节, 正常为 0x6E
    uint8_t ver = libgpiopwn_GetFirmwareVersion();
    QString verText = QString("0x%1 (%2)")
            .arg(QString::number(ver, 16).toUpper().rightJustified(2, QChar('0')))
            .arg((uint)ver);
    lblFirmware->setText(QString("固件版本: %1").arg(verText));
    logMessage(QString("固件版本: %1").arg(verText));
}

// ============================================================
// GPIO 输入
// ============================================================
void MainWindow::on_btnRefreshInput_clicked()
{
    if (!m_connected) {
        logMessage("请先连接设备");
        return;
    }
    uint16_t val = libgpiopwn_GPIO_GetAllInputChannelsLevel();
    updateInputChannelsDisplay(val);
    logMessage(QString("输入已刷新: 0x%1").arg(val, 4, 16, QChar('0')));
}

void MainWindow::on_inputPollTimer()
{
    if (!m_connected) {
        inputPollTimer->stop();
        chkAutoPoll->setChecked(false);
        return;
    }
    uint16_t val = libgpiopwn_GPIO_GetAllInputChannelsLevel();
    updateInputChannelsDisplay(val);
}

void MainWindow::updateInputChannelsDisplay(uint16_t value)
{
    for (int i = 0; i < kGpioChannelCount; i++) {
        bool high = (value >> i) & 1;
        QString text = QString("IN%1: %2").arg(i + 1).arg(high ? "高" : "低");
        lblInputChannels[i]->setText(text);
        if (high) {
            lblInputChannels[i]->setStyleSheet(
                "background-color: #00aa00; color: white; padding: 4px; "
                "border-radius: 4px; font-weight: bold;");
        } else {
            lblInputChannels[i]->setStyleSheet(
                "background-color: #333; color: #aaa; padding: 4px; "
                "border-radius: 4px; font-weight: bold;");
        }
    }
}

// ============================================================
// GPIO 输出
// ============================================================
void MainWindow::onOutputChannelToggle(int channel)
{
    Q_UNUSED(channel);
    // 单击单个 checkbox 时立即应用该通道
    if (!m_connected) return;
    bool level = chkOutputChannels[channel]->isChecked();
    libgpiopwn_GPIO_SetOutputChannelLevel(channel + 1, level);
    logMessage(QString("输出通道%1 -> %2").arg(channel + 1).arg(level ? "高电平" : "低电平"));
}

void MainWindow::on_btnAllOutputHigh_clicked()
{
    if (!m_connected) { logMessage("请先连接设备"); return; }
    // 旧版 API 没有 libgpiopwn_GPIO_SetAllOutputChannelsLevel()，这里逐通道设置
    for (int i = 0; i < kGpioChannelCount; i++) {
        chkOutputChannels[i]->setChecked(true);
        libgpiopwn_GPIO_SetOutputChannelLevel((uint8_t)(i + 1), true);
    }
    logMessage("所有输出通道置为高电平");
}

void MainWindow::on_btnAllOutputLow_clicked()
{
    if (!m_connected) { logMessage("请先连接设备"); return; }
    // 旧版 API 没有 libgpiopwn_GPIO_SetAllOutputChannelsLevel()，这里逐通道设置
    for (int i = 0; i < kGpioChannelCount; i++) {
        chkOutputChannels[i]->setChecked(false);
        libgpiopwn_GPIO_SetOutputChannelLevel((uint8_t)(i + 1), false);
    }
    logMessage("所有输出通道置为低电平");
}

void MainWindow::on_btnApplyOutputs_clicked()
{
    if (!m_connected) { logMessage("请先连接设备"); return; }
    uint16_t bitfield = 0;
    // 旧版 API 只能逐通道设置，这里按勾选状态依次下发
    for (int i = 0; i < kGpioChannelCount; i++) {
        bool level = chkOutputChannels[i]->isChecked();
        if (level) {
            bitfield |= (uint16_t)(1 << i);
        }
        libgpiopwn_GPIO_SetOutputChannelLevel((uint8_t)(i + 1), level);
    }
    logMessage(QString("批量输出已应用: bitfield=0x%1").arg(bitfield, 4, 16, QChar('0')));
}

void MainWindow::updateOutputChannelsDisplay(uint16_t value)
{
    for (int i = 0; i < kGpioChannelCount; i++) {
        chkOutputChannels[i]->setChecked((value >> i) & 1);
    }
}

// ============================================================
// PWM
// ============================================================
void MainWindow::on_btnPwmApply_clicked()
{
    if (!m_connected) { logMessage("请先连接设备"); return; }
    uint8_t ch = cmbPwmChannel->currentIndex() + 1;
    uint32_t freq = spinPwmFrequency->value();
    uint8_t duty = spinPwmDuty->value();
    uint16_t steps = spinPwmOntimeSteps->value();

    libgpiopwn_PWN_SetChannelFrequency(ch, freq);
    libgpiopwn_PWN_SetChannelDutyRatio(ch, duty);
    if (steps > 0) libgpiopwn_PWN_SetChannelOntimeSteps(ch, steps);

    logMessage(QString("PWM 通道%1: 频率=%2Hz, 占空比=%3/%4, 步长=%5")
               .arg(ch).arg(freq).arg(duty).arg(kPwmDutyMax).arg(steps));
}

void MainWindow::on_btnPwmStart_clicked()
{
    if (!m_connected) { logMessage("请先连接设备"); return; }
    uint8_t ch = cmbPwmChannel->currentIndex() + 1;
    libgpiopwn_PWN_EndisChannel(ch, false);  // false = 不结束 = 启动
    logMessage(QString("PWM 通道%1 已启动").arg(ch));
    lblPwmStatus->setText(QString("状态: 通道%1 运行中").arg(ch));
    lblPwmStatus->setStyleSheet("color: green; font-weight: bold;");
}

void MainWindow::on_btnPwmStop_clicked()
{
    if (!m_connected) { logMessage("请先连接设备"); return; }
    uint8_t ch = cmbPwmChannel->currentIndex() + 1;
    libgpiopwn_PWN_EndisChannel(ch, true);   // true = 结束 = 停止
    logMessage(QString("PWM 通道%1 已停止").arg(ch));
    lblPwmStatus->setText(QString("状态: 通道%1 已停止").arg(ch));
    lblPwmStatus->setStyleSheet("color: red; font-weight: bold;");
}

void MainWindow::on_btnPwmRead_clicked()
{
    if (!m_connected) { logMessage("请先连接设备"); return; }
    uint8_t ch = cmbPwmChannel->currentIndex() + 1;
    uint32_t freq = libgpiopwn_PWN_GetChannelFrequency(ch);
    uint8_t duty = libgpiopwn_PWN_GetChannelDutyRatio(ch);
    uint16_t steps = libgpiopwn_PWN_GetChannelOntimeSteps(ch);
    uint8_t endis = libgpiopwn_PWN_GetAllChannelsEndis();

    lblPwmReadFreq->setText(QString("当前频率: %1 Hz").arg(freq));
    lblPwmReadDuty->setText(QString("当前占空比: %1/%2 (%3%)")
                            .arg(duty).arg(kPwmDutyMax).arg(duty));

    bool running = !(endis & (1 << (ch - 1)));
    lblPwmStatus->setText(QString("状态: %1").arg(running ? "运行中" : "已停止"));
    lblPwmStatus->setStyleSheet(running ? "color: green; font-weight: bold;" : "color: red; font-weight: bold;");

    logMessage(QString("PWM 通道%1 读取: 频率=%2Hz, 占空比=%3/%4, 步长=%5")
               .arg(ch).arg(freq).arg(duty).arg(kPwmDutyMax).arg(steps));
}

// ============================================================
// ADC
// ============================================================
void MainWindow::on_btnAdcRead_clicked()
{
    if (!m_connected) { logMessage("请先连接设备"); return; }
    uint8_t ch = cmbAdcChannel->currentIndex() + 1;
    float voltage = libgpiopwn_ADC_GetChannelVoltage(ch);
    lblAdcVoltage->setText(QString("电压: %1 V").arg(voltage, 0, 'f', 3));
    logMessage(QString("ADC 通道%1 电压: %2 V").arg(ch).arg(voltage, 0, 'f', 3));
}

// ============================================================
// DAC
// ============================================================
void MainWindow::on_btnDacApply_clicked()
{
    if (!m_connected) { logMessage("请先连接设备"); return; }
    uint8_t ch = cmbDacChannel->currentIndex() + 1;
    uint16_t weight = spinDacWeight->value();
    float voltage = kDacVref * (float)weight / (float)kDacWeightMax;
    libgpiopwn_DAC_SetChannelOutputVoltageWeight(ch, weight);
    logMessage(QString("DAC 通道%1: 输出电压权重=%2 (%3 V)")
               .arg(ch).arg(weight).arg(voltage, 0, 'f', 3));
}

void MainWindow::on_btnDacStart_clicked()
{
    if (!m_connected) { logMessage("请先连接设备"); return; }
    uint8_t ch = cmbDacChannel->currentIndex() + 1;
    libgpiopwn_DAC_EndisChannel(ch, false);  // false = 不结束 = 启动
    logMessage(QString("DAC 通道%1 已启动").arg(ch));
    lblDacStatus->setText(QString("状态: 通道%1 运行中").arg(ch));
    lblDacStatus->setStyleSheet("color: green; font-weight: bold;");
}

void MainWindow::on_btnDacStop_clicked()
{
    if (!m_connected) { logMessage("请先连接设备"); return; }
    uint8_t ch = cmbDacChannel->currentIndex() + 1;
    libgpiopwn_DAC_EndisChannel(ch, true);   // true = 结束 = 停止
    logMessage(QString("DAC 通道%1 已停止").arg(ch));
    lblDacStatus->setText(QString("状态: 通道%1 已停止").arg(ch));
    lblDacStatus->setStyleSheet("color: red; font-weight: bold;");
}

void MainWindow::on_btnDacRead_clicked()
{
    if (!m_connected) { logMessage("请先连接设备"); return; }
    uint8_t ch = cmbDacChannel->currentIndex() + 1;
    uint16_t weight = libgpiopwn_DAC_GetChannelOutputVoltageWeight(ch);
    uint8_t endis = libgpiopwn_DAC_GetAllChannelsEndis();
    float voltage = kDacVref * (float)weight / (float)kDacWeightMax;
    lblDacReadWeight->setText(QString("当前权重: %1 (%2 V)")
                              .arg(weight).arg(voltage, 0, 'f', 3));

    bool running = !(endis & (1 << (ch - 1)));
    lblDacStatus->setText(QString("状态: %1").arg(running ? "运行中" : "已停止"));
    lblDacStatus->setStyleSheet(running ? "color: green; font-weight: bold;" : "color: red; font-weight: bold;");

    logMessage(QString("DAC 通道%1 读取: 权重=%2, 电压=%3 V")
               .arg(ch).arg(weight).arg(voltage, 0, 'f', 3));
}

// ============================================================
// 日志
// ============================================================
void MainWindow::logMessage(const QString &msg)
{
    QString timestamp = QDateTime::currentDateTime().toString("hh:mm:ss.zzz");
    txtLog->append(QString("[%1] %2").arg(timestamp, msg));
}

void MainWindow::on_btnClearLog_clicked()
{
    txtLog->clear();
}
