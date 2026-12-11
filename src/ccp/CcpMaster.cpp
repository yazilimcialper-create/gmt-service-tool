#include "CcpMaster.h"

#include <QCanBusFrame>
#include <QEventLoop>
#include <QTimer>

#include <algorithm>
#include <cstring>

namespace ccp {

CcpMaster::CcpMaster(QCanBusDevice *device, const Config &cfg, QObject *parent)
    : QObject(parent), m_dev(device), m_cfg(cfg)
{
    qRegisterMetaType<ccp::DaqValue>();
    qRegisterMetaType<QVector<ccp::DaqValue>>();
    m_clock.start();
    if (m_dev)
        connect(m_dev, &QCanBusDevice::framesReceived, this, &CcpMaster::onFramesReceived);
}

bool CcpMaster::fail(const QString &msg)
{
    m_lastError = msg;
    return false;
}

bool CcpMaster::transact(Cmd cmd, const uint8_t (&params)[6], QByteArray *crm)
{
    if (!m_dev || m_dev->state() != QCanBusDevice::ConnectedState)
        return fail(QStringLiteral("CAN cihazı bağlı değil"));
    if (m_waiting)
        return fail(QStringLiteral("Önceki komut hâlâ bekleniyor"));

    const uint8_t ctr = m_ctr++;
    QByteArray payload(FrameLen, 0);
    payload[0] = char(cmd);
    payload[1] = char(ctr);
    std::memcpy(payload.data() + 2, params, 6);

    QCanBusFrame frame(m_cfg.croId, payload);
    emit trace(QStringLiteral("CRO -> %1 %2").arg(cmdName(cmd), -16)
                   .arg(QString::fromLatin1(payload.toHex(' ')).toUpper()));

    m_waiting = true;
    m_waitCtr = ctr;
    m_crm.clear();
    m_lastErr = Err::Ack;

    if (!m_dev->writeFrame(frame)) {
        m_waiting = false;
        return fail(QStringLiteral("CAN gönderim hatası: %1").arg(m_dev->errorString()));
    }

    if (m_crm.isEmpty()) {
        QEventLoop loop;
        QTimer timer;
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
        m_loop = &loop;
        timer.start(m_cfg.timeoutMs);
        loop.exec();
        m_loop = nullptr;
    }
    m_waiting = false;

    if (m_crm.isEmpty())
        return fail(QStringLiteral("%1: zaman aşımı (%2 ms)").arg(cmdName(cmd)).arg(m_cfg.timeoutMs));

    const auto *d = reinterpret_cast<const uint8_t *>(m_crm.constData());
    emit trace(QStringLiteral("CRM <- %1 %2").arg(QString(), -16)
                   .arg(QString::fromLatin1(m_crm.toHex(' ')).toUpper()));
    m_lastErr = Err(d[1]);
    if (m_lastErr != Err::Ack)
        return fail(QStringLiteral("%1 reddedildi: 0x%2 (%3)")
                        .arg(cmdName(cmd))
                        .arg(d[1], 2, 16, QLatin1Char('0'))
                        .arg(errName(m_lastErr)));
    if (crm)
        *crm = m_crm;
    return true;
}

void CcpMaster::onFramesReceived()
{
    while (m_dev && m_dev->framesAvailable()) {
        const QCanBusFrame f = m_dev->readFrame();
        if (!f.isValid() || f.frameType() != QCanBusFrame::DataFrame)
            continue;
        if (f.frameId() != m_cfg.dtoId)
            continue;
        const QByteArray p = f.payload();
        if (p.size() < 1)
            continue;
        const uint8_t pid = uint8_t(p[0]);
        if (pid == PidCrm) {
            if (p.size() >= 3 && m_waiting && uint8_t(p[2]) == m_waitCtr && m_crm.isEmpty()) {
                m_crm = p.leftJustified(FrameLen, '\0');
                if (m_loop)
                    m_loop->quit();
            }
        } else if (pid == PidEvent) {
            emit eventMessage(p);
        } else {
            handleDto(f);
        }
    }
}

void CcpMaster::handleDto(const QCanBusFrame &f)
{
    const QByteArray p = f.payload().leftJustified(FrameLen, '\0');
    const uint8_t pid = uint8_t(p[0]);
    auto it = m_pidMap.constFind(pid);
    if (it == m_pidMap.constEnd())
        return;
    ++m_daqFrames;
    const auto *data = reinterpret_cast<const uint8_t *>(p.constData()) + 1;
    const QVector<SignalDef> defs = m_daqSignals.value(it->list);
    QVector<DaqValue> out;
    out.reserve(it->layout.size());
    for (const OdtSlot &s : it->layout) {
        const SignalDef &def = defs[s.signalIndex];
        const double raw = decodeRaw(def, data + s.offset);
        out.push_back({it->list, s.signalIndex, raw, toPhysical(def, raw)});
    }
    emit daqValues(m_clock.nsecsElapsed() / 1000, out);
}

bool CcpMaster::connectEcu()
{
    uint8_t p[6] = {};
    putLe16(p, m_cfg.stationAddress);
    if (!transact(Cmd::Connect, p))
        return false;
    m_connected = true;
    return true;
}

bool CcpMaster::disconnectEcu(bool endOfSession)
{
    uint8_t p[6] = {};
    p[0] = endOfSession ? 1 : 0;
    putLe16(p + 2, m_cfg.stationAddress);
    const bool ok = transact(Cmd::Disconnect, p);
    m_connected = false;
    m_pidMap.clear();
    m_daqSignals.clear();
    return ok;
}

bool CcpMaster::getCcpVersion(int *major, int *minor)
{
    uint8_t p[6] = {2, 1};
    QByteArray r;
    if (!transact(Cmd::GetCcpVersion, p, &r))
        return false;
    if (major) *major = uint8_t(r[3]);
    if (minor) *minor = uint8_t(r[4]);
    return true;
}

bool CcpMaster::exchangeId(QByteArray *slaveId, uint8_t *resAvailable, uint8_t *resProtection)
{
    uint8_t p[6] = {};
    QByteArray r;
    if (!transact(Cmd::ExchangeId, p, &r))
        return false;
    const int len = uint8_t(r[3]);
    if (resAvailable) *resAvailable = uint8_t(r[5]);
    if (resProtection) *resProtection = uint8_t(r[6]);
    if (slaveId) {
        slaveId->clear();
        while (slaveId->size() < len) {
            QByteArray chunk;
            if (!upload(std::min(5, int(len - slaveId->size())), &chunk))
                return false;
            slaveId->append(chunk);
        }
    }
    return true;
}

bool CcpMaster::setMta(uint8_t mta, uint8_t addrExt, uint32_t address)
{
    uint8_t p[6] = {mta, addrExt};
    putBe32(p + 2, address);
    return transact(Cmd::SetMta, p);
}

bool CcpMaster::upload(int size, QByteArray *out)
{
    if (size < 1 || size > 5)
        return fail(QStringLiteral("UPLOAD boyutu 1..5 olmalı"));
    uint8_t p[6] = {uint8_t(size)};
    QByteArray r;
    if (!transact(Cmd::Upload, p, &r))
        return false;
    if (out)
        *out = r.mid(3, size);
    return true;
}

bool CcpMaster::shortUpload(uint8_t addrExt, uint32_t address, int size, QByteArray *out)
{
    if (size < 1 || size > 5)
        return fail(QStringLiteral("SHORT_UP boyutu 1..5 olmalı"));
    uint8_t p[6] = {uint8_t(size), addrExt};
    putBe32(p + 2, address);
    QByteArray r;
    if (!transact(Cmd::ShortUp, p, &r))
        return false;
    if (out)
        *out = r.mid(3, size);
    return true;
}

bool CcpMaster::download(const QByteArray &data)
{
    if (data.isEmpty() || data.size() > 5)
        return fail(QStringLiteral("DNLOAD boyutu 1..5 olmalı"));
    uint8_t p[6] = {uint8_t(data.size())};
    std::memcpy(p + 1, data.constData(), size_t(data.size()));
    return transact(Cmd::Dnload, p);
}

bool CcpMaster::readMemory(uint8_t addrExt, uint32_t address, int size, QByteArray *out)
{
    if (!setMta(0, addrExt, address))
        return false;
    QByteArray buf;
    while (buf.size() < size) {
        QByteArray chunk;
        if (!upload(std::min(5, int(size - buf.size())), &chunk))
            return false;
        buf.append(chunk);
    }
    if (out)
        *out = buf;
    return true;
}

bool CcpMaster::writeMemory(uint8_t addrExt, uint32_t address, const QByteArray &data)
{
    if (!setMta(0, addrExt, address))
        return false;
    for (int i = 0; i < data.size(); i += 5)
        if (!download(data.mid(i, 5)))
            return false;
    return true;
}

bool CcpMaster::getDaqSize(uint8_t list, uint32_t dtoId, uint8_t *odtCount, uint8_t *firstPid)
{
    uint8_t p[6] = {list, 0};
    putBe32(p + 2, dtoId);
    QByteArray r;
    if (!transact(Cmd::GetDaqSize, p, &r))
        return false;
    if (odtCount) *odtCount = uint8_t(r[3]);
    if (firstPid) *firstPid = uint8_t(r[4]);
    return true;
}

bool CcpMaster::setDaqPtr(uint8_t list, uint8_t odt, uint8_t element)
{
    uint8_t p[6] = {list, odt, element};
    return transact(Cmd::SetDaqPtr, p);
}

bool CcpMaster::writeDaq(uint8_t size, uint8_t addrExt, uint32_t address)
{
    uint8_t p[6] = {size, addrExt};
    putBe32(p + 2, address);
    return transact(Cmd::WriteDaq, p);
}

bool CcpMaster::startStop(uint8_t mode, uint8_t list, uint8_t lastOdt, uint8_t eventChannel,
                          uint16_t prescaler)
{
    uint8_t p[6] = {mode, list, lastOdt, eventChannel};
    putBe16(p + 4, prescaler);
    return transact(Cmd::StartStop, p);
}

bool CcpMaster::startStopAll(bool start)
{
    uint8_t p[6] = {uint8_t(start ? 1 : 0)};
    return transact(Cmd::StartStopAll, p);
}

bool CcpMaster::getSeed(uint8_t resource, bool *locked, uint32_t *seed)
{
    uint8_t p[6] = {resource};
    QByteArray r;
    if (!transact(Cmd::GetSeed, p, &r))
        return false;
    const auto *d = reinterpret_cast<const uint8_t *>(r.constData());
    if (locked) *locked = d[3] != 0;
    if (seed) *seed = getBe32(d + 4);
    return true;
}

bool CcpMaster::unlock(uint32_t key, uint8_t *unlockedMask)
{
    uint8_t p[6] = {};
    putBe32(p, key);
    QByteArray r;
    if (!transact(Cmd::Unlock, p, &r))
        return false;
    if (unlockedMask) *unlockedMask = uint8_t(r[3]);
    return true;
}

bool CcpMaster::unlockResource(uint8_t resource)
{
    bool locked = true;
    uint32_t seed = 0;
    if (!getSeed(resource, &locked, &seed))
        return false;
    if (!locked)
        return true;
    return unlock(gmtKeyFromSeed(seed));
}

bool CcpMaster::clearMemory(uint32_t size)
{
    uint8_t p[6] = {};
    putBe32(p, size);
    return transact(Cmd::ClearMemory, p);
}

bool CcpMaster::program(const QByteArray &data)
{
    uint8_t p[6] = {};
    if (data.size() == 6) {
        std::memcpy(p, data.constData(), 6);
        return transact(Cmd::Program6, p);
    }
    if (data.isEmpty() || data.size() > 5)
        return fail(QStringLiteral("PROGRAM boyutu 1..6 olmalı"));
    p[0] = uint8_t(data.size());
    std::memcpy(p + 1, data.constData(), size_t(data.size()));
    return transact(Cmd::Program, p);
}

bool CcpMaster::buildChecksum(uint32_t size, uint32_t *checksum)
{
    uint8_t p[6] = {};
    putBe32(p, size);
    QByteArray r;
    if (!transact(Cmd::BuildChksum, p, &r))
        return false;
    const auto *d = reinterpret_cast<const uint8_t *>(r.constData());
    if (d[3] != 4)
        return fail(QStringLiteral("Beklenmeyen sağlama toplamı boyutu: %1").arg(d[3]));
    if (checksum) *checksum = getBe32(d + 4);
    return true;
}

bool CcpMaster::programBlock(uint8_t addrExt, uint32_t address, const QByteArray &data,
                             const std::function<bool(int, int)> &progress)
{
    if (!setMta(0, addrExt, address) || !clearMemory(uint32_t(data.size())))
        return false;
    if (!setMta(0, addrExt, address))
        return false;
    for (int i = 0; i < data.size(); i += 6) {
        if (!program(data.mid(i, 6)))
            return false;
        if (progress && (i % 600 == 0 || i + 6 >= data.size())
            && !progress(std::min(i + 6, int(data.size())), int(data.size())))
            return fail(QStringLiteral("Programlama kullanıcı tarafından iptal edildi"));
    }
    return true;
}

bool CcpMaster::setRtc(qint64 utcEpochSec, int utcOffsetMin)
{
    uint8_t p[6] = {};
    putBe32(p, uint32_t(utcEpochSec));
    putBe16(p + 4, uint16_t(int16_t(utcOffsetMin)));
    return transact(Cmd::GmtSetRtc, p);
}

bool CcpMaster::getRtc(qint64 *utcEpochSec)
{
    uint8_t p[6] = {};
    QByteArray r;
    if (!transact(Cmd::GmtGetRtc, p, &r))
        return false;
    if (utcEpochSec) *utcEpochSec = getBe32(reinterpret_cast<const uint8_t *>(r.constData()) + 3);
    return true;
}

bool CcpMaster::resetCounter(uint8_t id)
{
    uint8_t p[6] = {id};
    return transact(Cmd::GmtResetCounter, p);
}

bool CcpMaster::clearLog()
{
    uint8_t p[6] = {};
    return transact(Cmd::GmtClearLog, p);
}

bool CcpMaster::activateSoftware()
{
    uint8_t p[6] = {};
    return transact(Cmd::GmtActivateSw, p);
}

QVector<OdtSlot> CcpMaster::packOdts(const QVector<SignalDef> &signalDefs, int maxOdts,
                                     QString *error)
{
    QVector<OdtSlot> layout;
    QVector<int> used;
    for (int i = 0; i < signalDefs.size(); ++i) {
        const int sz = sizeOf(signalDefs[i].type);
        int odt = 0;
        while (odt < used.size() && used[odt] + sz > MaxOdtData)
            ++odt;
        if (odt == used.size()) {
            if (odt >= maxOdts) {
                if (error)
                    *error = QStringLiteral("Sinyaller %1 ODT'ye sığmıyor").arg(maxOdts);
                return {};
            }
            used.push_back(0);
        }
        layout.push_back({i, odt, used[odt]});
        used[odt] += sz;
    }
    return layout;
}

bool CcpMaster::configureDaq(uint8_t list, uint8_t eventChannel, uint16_t prescaler,
                             const QVector<SignalDef> &signalDefs)
{
    uint8_t odtCount = 0, firstPid = 0;
    if (!getDaqSize(list, m_cfg.dtoId, &odtCount, &firstPid))
        return false;

    QString err;
    const QVector<OdtSlot> layout = packOdts(signalDefs, odtCount, &err);
    if (layout.isEmpty() && !signalDefs.isEmpty())
        return fail(err);

    int lastOdt = 0;
    for (const OdtSlot &s : layout) {
        const SignalDef &d = signalDefs[s.signalIndex];
        if (!setDaqPtr(list, uint8_t(s.odt), uint8_t(s.offset)))
            return false;
        if (!writeDaq(uint8_t(sizeOf(d.type)), d.addrExt, d.address))
            return false;
        lastOdt = std::max(lastOdt, s.odt);
    }

    for (int i = 0; i < odtCount; ++i)
        m_pidMap.remove(uint8_t(firstPid + i));
    m_daqSignals[list] = signalDefs;
    for (const OdtSlot &s : layout) {
        PidEntry &e = m_pidMap[uint8_t(firstPid + s.odt)];
        e.list = list;
        e.layout.push_back(s);
    }

    return startStop(2, list, uint8_t(lastOdt), eventChannel, prescaler);
}

} // namespace ccp
