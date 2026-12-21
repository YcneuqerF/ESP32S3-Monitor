#include "SerialManager.h"

#include <QByteArray>

#if MONITOR_HAS_QSERIALPORT
#include <QSerialPortInfo>
#endif

SerialManager::SerialManager(QObject *parent)
    : QObject(parent)
{
#if MONITOR_HAS_QSERIALPORT
    connect(&serial_, &QSerialPort::readyRead, this, [this] {
        emit dataReceived(serial_.readAll());
    });
    connect(&serial_, &QSerialPort::errorOccurred, this,
            [this](QSerialPort::SerialPortError error) {
        if (error != QSerialPort::NoError) {
            emit errorOccurred(serial_.errorString());
        }
    });
#elif defined(Q_OS_WIN)
    poll_.setInterval(20);
    connect(&poll_, &QTimer::timeout, this, [this] { readAvailable(); });
#endif
}


SerialManager::~SerialManager()
{
#if !MONITOR_HAS_QSERIALPORT && defined(Q_OS_WIN)
    closeHandle();
#endif
}

#if !MONITOR_HAS_QSERIALPORT && defined(Q_OS_WIN)
void SerialManager::closeHandle()
{
    poll_.stop();
    if (handle_ != INVALID_HANDLE_VALUE) {
        CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
    }
}

void SerialManager::readAvailable()
{
    if (handle_ == INVALID_HANDLE_VALUE) {
        return;
    }
    DWORD errors = 0;
    COMSTAT state{};
    if (!ClearCommError(handle_, &errors, &state)) {
        emit errorOccurred(tr("读取串口状态失败"));
        return;
    }
    while (state.cbInQue > 0) {
        QByteArray data(static_cast<qsizetype>(qMin<DWORD>(state.cbInQue, 4096)), Qt::Uninitialized);
        DWORD read = 0;
        if (!ReadFile(handle_, data.data(), static_cast<DWORD>(data.size()), &read, nullptr)) {
            emit errorOccurred(tr("串口读取失败"));
            return;
        }
        data.resize(static_cast<qsizetype>(read));
        if (!data.isEmpty()) {
            emit dataReceived(data);
        }
        if (!ClearCommError(handle_, &errors, &state)) {
            return;
        }
    }
}
#endif

bool SerialManager::open(const QString &portName, qint32 baudRate)
{
    if (isOpen()) {
        close();
    }
#if MONITOR_HAS_QSERIALPORT
    serial_.setPortName(portName);
    serial_.setBaudRate(baudRate);
    serial_.setDataBits(QSerialPort::Data8);
    serial_.setParity(QSerialPort::NoParity);
    serial_.setStopBits(QSerialPort::OneStop);
    serial_.setFlowControl(QSerialPort::NoFlowControl);
    if (!serial_.open(QIODevice::ReadWrite)) {
        emit errorOccurred(serial_.errorString());
        return false;
    }
#elif defined(Q_OS_WIN)
    QString path = portName;
    if (!path.startsWith(QStringLiteral("\\\\.\\"))) {
        path.prepend(QStringLiteral("\\\\.\\"));
    }
    handle_ = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ | GENERIC_WRITE,
                                0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle_ == INVALID_HANDLE_VALUE) {
        emit errorOccurred(tr("无法打开串口 %1（系统错误 %2）").arg(portName).arg(GetLastError()));
        return false;
    }
    DCB dcb{};
    dcb.DCBlength = sizeof(DCB);
    if (!GetCommState(handle_, &dcb)) {
        close();
        emit errorOccurred(tr("无法读取串口参数"));
        return false;
    }
    dcb.BaudRate = static_cast<DWORD>(baudRate);
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = MAXDWORD;
    timeouts.WriteTotalTimeoutConstant = 1000;
    if (!SetCommState(handle_, &dcb) || !SetCommTimeouts(handle_, &timeouts)) {
        close();
        emit errorOccurred(tr("无法配置串口"));
        return false;
    }
    PurgeComm(handle_, PURGE_RXCLEAR | PURGE_TXCLEAR);
    poll_.start();
#endif
    emit connected();
    return true;
}

void SerialManager::close()
{
    if (!isOpen()) {
        return;
    }
#if MONITOR_HAS_QSERIALPORT
    serial_.close();
#elif defined(Q_OS_WIN)
    closeHandle();
#endif
    emit disconnected();
}

bool SerialManager::send(const QByteArray &data)
{
#if MONITOR_HAS_QSERIALPORT
    return serial_.isOpen() && serial_.write(data) == data.size();
#elif defined(Q_OS_WIN)
    if (handle_ == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    return WriteFile(handle_, data.constData(), static_cast<DWORD>(data.size()), &written, nullptr) &&
           written == static_cast<DWORD>(data.size());
#endif
}

bool SerialManager::isOpen() const
{
#if MONITOR_HAS_QSERIALPORT
    return serial_.isOpen();
#elif defined(Q_OS_WIN)
    return handle_ != INVALID_HANDLE_VALUE;
#endif
}

// static method
QStringList SerialManager::availablePorts()
{
    QStringList ports;
#if MONITOR_HAS_QSERIALPORT
    for (const QSerialPortInfo &info : QSerialPortInfo::availablePorts()) {
        ports.append(info.portName());
    }
#elif defined(Q_OS_WIN)
    wchar_t target[512];
    for (int index = 1; index <= 256; ++index) {
        const QString name = QStringLiteral("COM%1").arg(index);
        if (QueryDosDeviceW(reinterpret_cast<LPCWSTR>(name.utf16()), target, 512) != 0) {
            ports.append(name);
        }
    }
#endif
    return ports;
}
