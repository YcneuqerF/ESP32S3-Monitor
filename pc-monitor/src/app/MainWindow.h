#pragma once

#include <QMainWindow>
#include <QString>

class DeviceManager;
class DevicePanel;
class QComboBox;
class QPushButton;

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    /**
     * @brief 构造监控应用主窗口并建立界面信号连接
     * @param parent Qt父窗口
     */
    explicit MainWindow(QWidget *parent = nullptr);

private slots:
    /**
     * @brief 重新扫描可用串口并刷新串口下拉列表
     */
    void refreshPorts();

    /**
     * @brief 根据当前连接状态连接或断开所选串口
     */
    void toggleConnection();

    /**
     * @brief 根据传输层连接状态更新串口控件和状态栏
     * @param connected 串口是否已成功打开
     */
    void setTransportConnected(bool connected);

private:
    DeviceManager *manager_;
    DevicePanel *devicePanel_;
    QComboBox *portBox_;
    QComboBox *baudBox_;
    QPushButton *connectButton_;
};

