#pragma once

#include <QCanBusDevice>
#include <QString>

namespace gmt {

struct CanBusOptions {
    QString plugin    = QStringLiteral("virtualcan");
    QString interface = QStringLiteral("can0");
    int bitrate       = 500000;
};

QCanBusDevice *openCanDevice(const CanBusOptions &opt, QString *error, QObject *parent = nullptr);

QString frameToString(const QCanBusFrame &f);

} // namespace gmt
