#include "app/MainWindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("ESP32-S3 Monitor"));
    QApplication::setOrganizationName(QStringLiteral("ESP32 Monitor"));

    MainWindow window;
    window.show();
    return app.exec();
}

