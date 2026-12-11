#include "CanBus.h"

#include <QCanBus>
#include <QEventLoop>
#include <QTimer>
#include <QVariant>

namespace gmt {

QCanBusDevice *openCanDevice(const CanBusOptions &opt, QString *error, QObject *parent)
{
    QString err;
    QCanBusDevice *dev = QCanBus::instance()->createDevice(opt.plugin, opt.interface, &err);
    if (!dev) {
        if (error)
            *error = QStringLiteral("CAN cihazı oluşturulamadı (%1/%2): %3")
                         .arg(opt.plugin, opt.interface, err);
        return nullptr;
    }
    dev->setParent(parent);
    if (opt.plugin != QLatin1String("virtualcan"))
        dev->setConfigurationParameter(QCanBusDevice::BitRateKey, QVariant(opt.bitrate));

    if (!dev->connectDevice()) {
        if (error)
            *error = QStringLiteral("CAN cihazına bağlanılamadı: %1").arg(dev->errorString());
        delete dev;
        return nullptr;
    }

    if (dev->state() != QCanBusDevice::ConnectedState) {
        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot(true);
        QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        QObject::connect(dev, &QCanBusDevice::stateChanged, &loop,
                         [&loop](QCanBusDevice::CanBusDeviceState s) {
                             if (s == QCanBusDevice::ConnectedState
                                 || s == QCanBusDevice::UnconnectedState)
                                 loop.quit();
                         });
        timeout.start(3000);
        loop.exec();
    }
    if (dev->state() != QCanBusDevice::ConnectedState) {
        if (error)
            *error = QStringLiteral("CAN cihazı bağlı duruma geçmedi: %1").arg(dev->errorString());
        delete dev;
        return nullptr;
    }
    return dev;
}

QString frameToString(const QCanBusFrame &f)
{
    return QStringLiteral("%1 [%2] %3")
        .arg(f.frameId(), 3, 16, QLatin1Char('0'))
        .arg(f.payload().size())
        .arg(QString::fromLatin1(f.payload().toHex(' ')))
        .toUpper();
}

} // namespace gmt
