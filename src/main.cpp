#include "mainwindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("maidis"));
    app.setApplicationName(QStringLiteral("rawosaurus"));
    app.setApplicationVersion(QStringLiteral("0.3.0"));

    MainWindow window;
    window.show();

    return app.exec();
}
