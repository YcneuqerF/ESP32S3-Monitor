#include "MainWindow.h"

#include "device/DeviceManager.h"
#include "device/DeviceSession.h"
#include "communication/SerialManager.h"
#include "ui/DevicePanel.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QStatusBar>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , manager_(new DeviceManager(this))
    , devicePanel_(new DevicePanel(this))
    , portBox_(new QComboBox(this))
    , baudBox_(new QComboBox(this))
    , connectButton_(new QPushButton(tr("连接"), this))
{
    setWindowTitle(tr("ESP32-S3 状态监测"));
    resize(680, 620);

    auto *central = new QWidget(this);
    auto *root = new QVBoxLayout(central);
    auto *toolbar = new QHBoxLayout;
    auto *refreshButton = new QPushButton(tr("刷新串口"), this);
    auto *requestButton = new QPushButton(tr("立即获取状态"), this);
    toolbar->addWidget(new QLabel(tr("串口"), this));
    toolbar->addWidget(portBox_, 1);
    toolbar->addWidget(new QLabel(tr("波特率"), this));
    baudBox_->addItems({QStringLiteral("115200"), QStringLiteral("230400"), QStringLiteral("921600")});
    toolbar->addWidget(baudBox_);
    toolbar->addWidget(refreshButton);
    toolbar->addWidget(connectButton_);
    toolbar->addWidget(requestButton);
    root->addLayout(toolbar);
    root->addWidget(devicePanel_, 1);
    auto *logView = new QPlainTextEdit(this);
    logView->setReadOnly(true);
    logView->setMaximumBlockCount(200);
    logView->setPlaceholderText(tr("设备日志"));
    logView->setMinimumHeight(120);
    root->addWidget(logView);
    setCentralWidget(central);

    connect(refreshButton, &QPushButton::clicked, this, &MainWindow::refreshPorts);
    connect(connectButton_, &QPushButton::clicked, this, &MainWindow::toggleConnection);
    connect(requestButton, &QPushButton::clicked, manager_, &DeviceManager::requestStatus);
    connect(manager_, &DeviceManager::transportConnected, this, &MainWindow::setTransportConnected);
    connect(manager_, &DeviceManager::errorOccurred, this,
            [this](const QString &message) { statusBar()->showMessage(message, 5000); });
    connect(manager_->device(), &DeviceSession::statusUpdated,
            devicePanel_, &DevicePanel::updateStatus);
    connect(manager_->device(), &DeviceSession::logReceived, this,
            [logView](const QString &level, const QString &tag, const QString &message) {
                logView->appendPlainText(QStringLiteral("[%1] %2: %3")
                                             .arg(level, tag, message));
            });
    connect(manager_, &DeviceManager::alarmChanged, this,
            [this](const QString &message, bool critical) {
                if (!message.isEmpty()) {
                    statusBar()->showMessage((critical ? tr("严重：") : tr("警告：")) + message);
                } else {
                    statusBar()->showMessage(tr("运行正常"));
                }
            });

    refreshPorts();
    setTransportConnected(false);

    if (!manager_->databaseError().isEmpty()) {
        statusBar()->showMessage(manager_->databaseError());
    } else if (!manager_->databasePath().isEmpty()) {
        statusBar()->showMessage(tr("历史数据保存在 %1").arg(manager_->databasePath()), 8000);
    }
}

void MainWindow::refreshPorts()
{
    const QString current = portBox_->currentText();
    portBox_->clear();
    portBox_->addItems(SerialManager::availablePorts());
    const int previous = portBox_->findText(current);
    if (previous >= 0) {
        portBox_->setCurrentIndex(previous);
    }
}

void MainWindow::toggleConnection()
{
    if (manager_->isConnected()) {
        manager_->disconnectPort();
        return;
    }
    if (portBox_->currentText().isEmpty()) {
        statusBar()->showMessage(tr("未发现可用串口"), 3000);
        return;
    }
    manager_->connectPort(portBox_->currentText(), baudBox_->currentText().toInt());
}

void MainWindow::setTransportConnected(bool connected)
{
    portBox_->setEnabled(!connected);
    baudBox_->setEnabled(!connected);
    connectButton_->setText(connected ? tr("断开") : tr("连接"));
    if (connected) {
        statusBar()->showMessage(tr("串口已连接，等待设备状态"));
    }
}
