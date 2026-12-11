#include "SoftwareImage.h"
#include "EcuMemoryMap.h"
#include "ccp/CcpDefs.h"

#include <QDate>
#include <cstring>

namespace ecu {

namespace {
const char Magic[8] = {'G', 'M', 'T', 'S', 'W', '1', 0, 0};

quint32 getLe32(const uint8_t *p) { return quint32(p[0]) | quint32(p[1]) << 8 | quint32(p[2]) << 16 | quint32(p[3]) << 24; }
void putLe32(uint8_t *p, quint32 v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); p[2] = uint8_t(v >> 16); p[3] = uint8_t(v >> 24); }
QString cstr(const uint8_t *p, int n)
{
    int len = 0;
    while (len < n && p[len]) ++len;
    return QString::fromLatin1(reinterpret_cast<const char *>(p), len);
}
} // namespace

SoftwareImageInfo parseSoftwareImage(const QByteArray &image)
{
    SoftwareImageInfo info;
    if (image.size() < SwHeaderSize) {
        info.error = QStringLiteral("Dosya çok kısa");
        return info;
    }
    const auto *p = reinterpret_cast<const uint8_t *>(image.constData());
    if (std::memcmp(p, Magic, 8) != 0) {
        info.error = QStringLiteral("GMT yazılım paketi değil (imza hatalı)");
        return info;
    }
    info.version = cstr(p + 8, 16);
    info.payloadSize = getLe32(p + 24);
    info.payloadCrc = getLe32(p + 28);
    info.buildDate = cstr(p + 32, 16);
    if (quint64(SwHeaderSize) + info.payloadSize > quint64(image.size())) {
        info.error = QStringLiteral("Yük boyutu dosyayla uyuşmuyor");
        return info;
    }
    if (quint64(SwHeaderSize) + info.payloadSize > FlashSize) {
        info.error = QStringLiteral("Paket ECU flash'ına sığmıyor (%1 bayt)").arg(FlashSize);
        return info;
    }
    if (ccp::crc32(p + SwHeaderSize, info.payloadSize) != info.payloadCrc) {
        info.error = QStringLiteral("Yük CRC hatası");
        return info;
    }
    info.valid = true;
    return info;
}

QByteArray buildSoftwareImage(const QString &version, int payloadSize, quint32 seed)
{
    QByteArray img(SwHeaderSize + payloadSize, '\0');
    auto *p = reinterpret_cast<uint8_t *>(img.data());
    std::memcpy(p, Magic, 8);
    const QByteArray v = version.toLatin1().left(15);
    std::memcpy(p + 8, v.constData(), size_t(v.size()));
    quint32 x = seed ? seed : 1;
    for (int i = 0; i < payloadSize; ++i) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        p[SwHeaderSize + i] = uint8_t(x);
    }
    putLe32(p + 24, quint32(payloadSize));
    putLe32(p + 28, ccp::crc32(p + SwHeaderSize, size_t(payloadSize)));
    const QByteArray d = QDate::currentDate().toString(Qt::ISODate).toLatin1();
    std::memcpy(p + 32, d.constData(), size_t(qMin(15, int(d.size()))));
    return img;
}

} // namespace ecu
