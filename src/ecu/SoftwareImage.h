// GMT yazılım paketi (.gmtsw): 64 bayt başlık + yük.
//   0 "GMTSW1\0\0" | 8 sürüm(16) | 24 yük boyu U32 LE | 28 yük CRC32 U32 LE | 32 tarih(16) | 48 ayrılmış(16)
#pragma once

#include <QByteArray>
#include <QString>

namespace ecu {

constexpr int SwHeaderSize = 64;

struct SoftwareImageInfo {
    bool valid = false;
    QString error;
    QString version;
    QString buildDate;
    quint32 payloadSize = 0;
    quint32 payloadCrc = 0;
};

SoftwareImageInfo parseSoftwareImage(const QByteArray &image);
QByteArray buildSoftwareImage(const QString &version, int payloadSize, quint32 seed = 1);

} // namespace ecu
