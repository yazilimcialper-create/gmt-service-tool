// GMT — Ground Maintenance Tool
#include "AboutDialog.h"
#include "MainWindow.h"

#include <QApplication>
#include <QLoggingCategory>
#include <QStyleFactory>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("GMT"));
    QCoreApplication::setOrganizationName(QStringLiteral("GMT"));
    QCoreApplication::setApplicationVersion(gmt::appVersion());
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QLoggingCategory::setFilterRules(QStringLiteral("qt.canbus.plugins.virtualcan.info=false"));

    MainWindow w;
    w.show();

    // --auto: açılışta sanal ECU'ya bağlan ve veri akışını başlat (demo için)
    if (app.arguments().contains(QStringLiteral("--auto")))
        QTimer::singleShot(300, &w, &MainWindow::connectNow);

    return app.exec();
}
