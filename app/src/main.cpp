#include "MainWindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName("TakDai");
    QApplication::setApplicationName("ComponentKC");
    QApplication::setApplicationVersion("0.1.0");

    MainWindow w;
    if (!w.initialize()) return 1;
    w.show();
    return app.exec();
}
