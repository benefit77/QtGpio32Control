#include <QApplication>
#include "mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("GPIO控制工具");
    app.setApplicationVersion("1.0");

    MainWindow w;
    w.show();

    return app.exec();
}
