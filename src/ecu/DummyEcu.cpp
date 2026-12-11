#include "DummyEcu.h"
#include "EcuMemoryMap.h"
#include "SoftwareImage.h"

#include <QCanBusFrame>
#include <QRandomGenerator>

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace ccp;

namespace ecu {

namespace {
constexpr int TickMs = 10;
constexpr int CalSize = 6;

double clampd(double v, double lo, double hi) { return std::max(lo, std::min(hi, v)); }
} // namespace

void DummyEcu::DaqList::clear()
{
    for (auto &o : odts)
        o.elems.fill(std::nullopt);
    lastOdt = 0;
    eventChannel = 0;
    prescaler = 1;
    prescCounter = 0;
    prepared = false;
    running = false;
}

DummyEcu::DummyEcu(QCanBusDevice *device, const Config &cfg, QObject *parent)
    : QObject(parent), m_dev(device), m_cfg(cfg), m_mem(int(RamSize), '\0'),
      m_flash(int(FlashSize), char(0xFF))
{
    for (int i = 0; i < DaqListCount; ++i) {
        m_daq[i].firstPid = uint8_t(i * OdtsPerList);
        m_daq[i].dtoId = m_cfg.dtoId;
    }

    const QByteArray id(SlaveId());
    writeMem(AddrExt, AddrSlaveId, id.size(), reinterpret_cast<const uint8_t *>(id.constData()));

    const QByteArray sw = buildSoftwareImage(QStringLiteral("1.0.0"), 4096, 7);
    std::memcpy(m_flash.data(), sw.constData(), size_t(sw.size()));
    const QByteArray ver = QByteArray("1.0.0").leftJustified(SwVersionLen, '\0');
    writeMem(AddrExt, AddrSwVersion, SwVersionLen, reinterpret_cast<const uint8_t *>(ver.constData()));

    writeRam16(AddrCalIdleRpm, 800);
    writeRam16(AddrCalRevLimit, 6500);
    writeRam16(AddrCalFanOnTemp, uint16_t(int16_t(950)));

    const auto rtc = [this](int agoSec) { return uint32_t(m_rtcMs / 1000 - agoSec); };
    struct Seed { int ago; uint16_t code, data; };
    const Seed seeds[] = {{86400 * 3, EvEngineStart, 0}, {86400 * 3 - 900, EvFanOn, 957},
                          {86400 * 2, EvEngineStart, 0}, {86400 * 2 - 120, EvLowBattery, 11280},
                          {7200, EvEngineStart, 0}};
    for (const Seed &s : seeds) {
        appendLog(s.code, s.data);
        const uint16_t n = getLe16(reinterpret_cast<const uint8_t *>(m_mem.constData()) + (AddrLogCount - RamBase));
        writeRam32(AddrLogRecords + uint32_t(n - 1) * LogRecordSize, rtc(s.ago));
    }

    simulateStep(0);

    if (m_dev)
        connect(m_dev, &QCanBusDevice::framesReceived, this, &DummyEcu::onFramesReceived);
    m_tick.setTimerType(Qt::PreciseTimer);
    m_tick.setInterval(TickMs);
    connect(&m_tick, &QTimer::timeout, this, &DummyEcu::onTick);
}

void DummyEcu::start() { m_tick.start(); }
void DummyEcu::stop() { m_tick.stop(); }

const uint8_t *DummyEcu::memPtr(uint8_t ext, uint32_t addr, int n) const
{
    if (ext != AddrExt || n < 0)
        return nullptr;
    const uint64_t end = uint64_t(addr) + uint64_t(n);
    if (addr >= RamBase && end <= uint64_t(RamBase) + RamSize)
        return reinterpret_cast<const uint8_t *>(m_mem.constData()) + (addr - RamBase);
    if (addr >= FlashBase && end <= uint64_t(FlashBase) + FlashSize)
        return reinterpret_cast<const uint8_t *>(m_flash.constData()) + (addr - FlashBase);
    return nullptr;
}

bool DummyEcu::isFlash(uint8_t ext, uint32_t addr, int n) const
{
    return ext == AddrExt && addr >= FlashBase && uint64_t(addr) + n <= uint64_t(FlashBase) + FlashSize;
}

bool DummyEcu::isCal(uint8_t ext, uint32_t addr, int n) const
{
    return ext == AddrExt && addr >= CalBase && uint64_t(addr) + n <= uint64_t(CalBase) + CalSize;
}

bool DummyEcu::readMem(uint8_t ext, uint32_t addr, int n, uint8_t *out) const
{
    const uint8_t *p = memPtr(ext, addr, n);
    if (!p)
        return false;
    std::memcpy(out, p, size_t(n));
    return true;
}

bool DummyEcu::writeMem(uint8_t ext, uint32_t addr, int n, const uint8_t *in)
{
    auto *p = const_cast<uint8_t *>(memPtr(ext, addr, n));
    if (!p)
        return false;
    std::memcpy(p, in, size_t(n));
    return true;
}

void DummyEcu::writeRam16(uint32_t addr, uint16_t v)
{
    uint8_t b[2];
    putLe16(b, v);
    writeMem(AddrExt, addr, 2, b);
}

void DummyEcu::writeRam32(uint32_t addr, uint32_t v)
{
    const uint8_t b[4] = {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)};
    writeMem(AddrExt, addr, 4, b);
}

uint32_t DummyEcu::readRam32(uint32_t addr) const
{
    uint8_t b[4] = {};
    readMem(AddrExt, addr, 4, b);
    return uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24;
}

void DummyEcu::appendLog(uint16_t code, uint16_t data)
{
    auto *base = reinterpret_cast<uint8_t *>(m_mem.data());
    uint8_t *countPtr = base + (AddrLogCount - RamBase);
    uint8_t *recs = base + (AddrLogRecords - RamBase);
    uint16_t count = getLe16(countPtr);
    if (count >= LogMax) {
        std::memmove(recs, recs + LogRecordSize, size_t((LogMax - 1) * LogRecordSize));
        count = LogMax - 1;
    }
    uint8_t *r = recs + count * LogRecordSize;
    const uint32_t ts = uint32_t(m_rtcMs / 1000);
    r[0] = uint8_t(ts); r[1] = uint8_t(ts >> 8); r[2] = uint8_t(ts >> 16); r[3] = uint8_t(ts >> 24);
    putLe16(r + 4, code);
    putLe16(r + 6, data);
    putLe16(countPtr, uint16_t(count + 1));
}

void DummyEcu::syncCounters()
{
    writeRam32(AddrCntOperating, uint32_t(m_opSeconds));
    writeRam32(AddrCntStarts, m_starts);
    writeRam32(AddrCntFaults, m_faults);
    writeRam32(AddrCntOdometer, uint32_t(m_odoMeters));
}

void DummyEcu::simulateStep(int dtMs)
{
    m_simTimeMs += quint32(dtMs);
    m_rtcMs += dtMs;
    const double t = m_simTimeMs / 1000.0;
    const double dt = dtMs / 1000.0;
    const double c = std::fmod(t, 40.0);
    const int cycle = int(t / 40.0);

    if (cycle != m_cycle) {
        m_cycle = cycle;
        ++m_starts;
        appendLog(EvEngineStart, 0);
    }

    double speed = 0.0, throttle = 0.0;
    if (c < 2.0) {
        speed = 0.0; throttle = 0.0;
    } else if (c < 12.0) {
        speed = (c - 2.0) * 9.0; throttle = 55.0 + 10.0 * std::sin(c * 3.0);
    } else if (c < 27.0) {
        speed = 90.0 + 4.0 * std::sin(c * 0.8); throttle = 22.0 + 3.0 * std::sin(c * 1.7);
    } else if (c < 32.0) {
        speed = 90.0 * (32.0 - c) / 5.0; throttle = 0.0;
    }

    int gear = 0;
    if (speed >= 1.0) gear = 1;
    if (speed >= 15.0) gear = 2;
    if (speed >= 30.0) gear = 3;
    if (speed >= 50.0) gear = 4;
    if (speed >= 70.0) gear = 5;
    static const double ratio[] = {0.0, 110.0, 62.0, 42.0, 33.0, 27.0};

    uint8_t cal[CalSize];
    readMem(AddrExt, CalBase, CalSize, cal);
    const double idleRpm = getLe16(cal);
    const double revLimit = getLe16(cal + 2);
    const double fanOn = int16_t(getLe16(cal + 4)) * 0.1;

    double rpm = gear == 0 ? idleRpm + 15.0 * std::sin(t * 7.0) : speed * ratio[gear];
    rpm = clampd(rpm, idleRpm * 0.95, revLimit);

    const double target = 86.0 + rpm / 250.0;
    m_coolant += (target - m_coolant) * dt / 25.0;
    if (!m_fanOn && m_coolant > fanOn) {
        m_fanOn = true;
        appendLog(EvFanOn, uint16_t(std::lround(m_coolant * 10.0)));
    } else if (m_fanOn && m_coolant < fanOn - 3.0) {
        m_fanOn = false;
    }
    if (m_fanOn)
        m_coolant -= 0.6 * dt;
    const double coolant = m_coolant;

    const bool battDip = (cycle % 3 == 2) && c >= 34.0 && c < 35.0;
    double battery = rpm < 500 ? 12.45 : 14.05 + 0.04 * std::sin(t * 13.0);
    if (battDip)
        battery = 11.28;
    if (battDip && !m_lowBatt) {
        ++m_faults;
        appendLog(EvLowBattery, uint16_t(std::lround(battery * 1000.0)));
    }
    m_lowBatt = battDip;

    const double oil = clampd(0.8 + rpm / 1800.0, 0.0, 6.0);
    uint16_t faults = 0;
    if (coolant > 105.0) faults |= 0x0001;
    if (battery < 11.5) faults |= 0x0002;

    m_opSeconds += dt;
    m_odoMeters += speed / 3.6 * dt;

    writeRam16(AddrEngineSpeed, uint16_t(std::lround(rpm)));
    writeRam16(AddrCoolantTemp, uint16_t(int16_t(std::lround(coolant * 10.0))));
    writeRam16(AddrBatteryVolt, uint16_t(std::lround(battery * 1000.0)));
    const uint8_t thr = uint8_t(std::lround(clampd(throttle, 0.0, 100.0) * 2.0));
    writeMem(AddrExt, AddrThrottle, 1, &thr);
    const uint8_t g = uint8_t(gear);
    writeMem(AddrExt, AddrGear, 1, &g);
    writeRam16(AddrVehicleSpeed, uint16_t(std::lround(speed * 100.0)));
    writeRam16(AddrOilPressure, uint16_t(std::lround(oil * 100.0)));
    writeRam32(AddrUptime, m_simTimeMs);
    writeRam16(AddrFaultFlags, faults);
    writeRam32(AddrRtcEpoch, uint32_t(m_rtcMs / 1000));
    syncCounters();
}

void DummyEcu::onTick()
{
    simulateStep(TickMs);
    ++m_tickCount;
    runEventChannel(EventCh10ms);
    if (m_tickCount % 10 == 0)
        runEventChannel(EventCh100ms);
}

void DummyEcu::runEventChannel(uint8_t channel)
{
    if (!m_connected)
        return;
    for (DaqList &l : m_daq) {
        if (!l.running || l.eventChannel != channel)
            continue;
        if (++l.prescCounter < l.prescaler)
            continue;
        l.prescCounter = 0;
        for (int o = 0; o <= l.lastOdt; ++o) {
            QByteArray p(FrameLen, '\0');
            p[0] = char(l.firstPid + o);
            for (int e = 0; e < MaxOdtData; ++e) {
                const auto &entry = l.odts[o].elems[e];
                if (!entry)
                    continue;
                readMem(entry->ext, entry->addr, entry->size,
                        reinterpret_cast<uint8_t *>(p.data()) + 1 + e);
            }
            sendDtoFrame(l.dtoId, p);
        }
    }
}

void DummyEcu::onFramesReceived()
{
    while (m_dev && m_dev->framesAvailable()) {
        const QCanBusFrame f = m_dev->readFrame();
        if (f.isValid() && f.frameType() == QCanBusFrame::DataFrame && f.frameId() == m_cfg.croId
            && f.payload().size() == FrameLen)
            handleCro(f.payload());
    }
}

void DummyEcu::sendDtoFrame(uint32_t id, const QByteArray &payload)
{
    if (m_dev)
        m_dev->writeFrame(QCanBusFrame(id, payload));
}

void DummyEcu::sendCrm(uint8_t ctr, Err err, const uint8_t *data, int n)
{
    QByteArray p(FrameLen, '\0');
    p[0] = char(PidCrm);
    p[1] = char(err);
    p[2] = char(ctr);
    if (data && n > 0)
        std::memcpy(p.data() + 3, data, size_t(std::min(n, 5)));
    sendDtoFrame(m_cfg.dtoId, p);
}

void DummyEcu::setSessionConnected(bool c)
{
    if (m_connected == c)
        return;
    m_connected = c;
    m_unlocked = 0;
    emit connectionChanged(c);
}

void DummyEcu::handleCro(const QByteArray &frame)
{
    const auto *d = reinterpret_cast<const uint8_t *>(frame.constData());
    const Cmd cmd = Cmd(d[0]);
    const uint8_t ctr = d[1];

    if (cmd == Cmd::Connect) {
        if (getLe16(d + 2) != m_cfg.stationAddress) {
            setSessionConnected(false);
            return;
        }
        if (!m_connected) {
            setSessionConnected(true);
            emit trace(QStringLiteral("Master bağlandı (istasyon 0x%1)")
                           .arg(m_cfg.stationAddress, 4, 16, QLatin1Char('0')));
        }
        sendCrm(ctr, Err::Ack);
        return;
    }
    if (!m_connected)
        return;

    auto locked = [this](uint8_t res) { return (m_protection & res) && !(m_unlocked & res); };

    switch (cmd) {
    case Cmd::GetCcpVersion: {
        const uint8_t r[2] = {2, 1};
        sendCrm(ctr, Err::Ack, r, 2);
        break;
    }
    case Cmd::ExchangeId: {
        m_mta[0] = AddrSlaveId;
        m_mtaExt[0] = AddrExt;
        const uint8_t r[4] = {uint8_t(std::strlen(SlaveId())), 0x00,
                              uint8_t(ResCal | ResDaq | ResPgm), m_protection};
        sendCrm(ctr, Err::Ack, r, 4);
        break;
    }
    case Cmd::GetSeed: {
        const uint8_t res = d[2];
        if (res != ResCal && res != ResDaq && res != ResPgm) { sendCrm(ctr, Err::ParameterOutOfRange); break; }
        uint8_t r[5] = {uint8_t(locked(res) ? 1 : 0)};
        m_seed = QRandomGenerator::global()->generate() | 1u;
        m_seedRes = res;
        putBe32(r + 1, locked(res) ? m_seed : 0);
        sendCrm(ctr, Err::Ack, r, 5);
        break;
    }
    case Cmd::Unlock: {
        if (!m_seedRes) { sendCrm(ctr, Err::CommandSyntax); break; }
        if (getBe32(d + 2) != gmtKeyFromSeed(m_seed)) {
            m_seedRes = 0;
            sendCrm(ctr, Err::AccessDenied);
            emit trace(QStringLiteral("UNLOCK: hatalı anahtar"));
            break;
        }
        m_unlocked |= m_seedRes;
        emit trace(QStringLiteral("Kilit açıldı: %1").arg(m_seedRes == ResCal ? "CAL" : m_seedRes == ResPgm ? "PGM" : "DAQ"));
        m_seedRes = 0;
        const uint8_t r[1] = {m_unlocked};
        sendCrm(ctr, Err::Ack, r, 1);
        break;
    }
    case Cmd::SetMta: {
        const uint8_t mta = d[2];
        if (mta > 1) { sendCrm(ctr, Err::ParameterOutOfRange); break; }
        m_mtaExt[mta] = d[3];
        m_mta[mta] = getBe32(d + 4);
        sendCrm(ctr, Err::Ack);
        break;
    }
    case Cmd::Upload: {
        const int n = d[2];
        uint8_t r[5] = {};
        if (n < 1 || n > 5) { sendCrm(ctr, Err::ParameterOutOfRange); break; }
        if (!readMem(m_mtaExt[0], m_mta[0], n, r)) { sendCrm(ctr, Err::AccessDenied); break; }
        m_mta[0] += uint32_t(n);
        sendCrm(ctr, Err::Ack, r, n);
        break;
    }
    case Cmd::ShortUp: {
        const int n = d[2];
        uint8_t r[5] = {};
        if (n < 1 || n > 5) { sendCrm(ctr, Err::ParameterOutOfRange); break; }
        if (!readMem(d[3], getBe32(d + 4), n, r)) { sendCrm(ctr, Err::AccessDenied); break; }
        sendCrm(ctr, Err::Ack, r, n);
        break;
    }
    case Cmd::Dnload: {
        const int n = d[2];
        if (n < 1 || n > 5) { sendCrm(ctr, Err::ParameterOutOfRange); break; }
        if (!isCal(m_mtaExt[0], m_mta[0], n)) { sendCrm(ctr, Err::AccessDenied); break; }
        if (locked(ResCal)) { sendCrm(ctr, Err::AccessLocked); break; }
        writeMem(m_mtaExt[0], m_mta[0], n, d + 3);
        m_mta[0] += uint32_t(n);
        const uint16_t cnt = getLe16(reinterpret_cast<const uint8_t *>(m_mem.constData()) + (AddrLogCount - RamBase));
        const uint32_t lastRec = AddrLogRecords + uint32_t(std::max(0, cnt - 1)) * LogRecordSize;
        uint8_t last[8] = {};
        readMem(AddrExt, lastRec, 8, last);
        const bool dup = cnt > 0 && getLe16(last + 4) == EvCalChanged
                         && uint32_t(m_rtcMs / 1000) - readRam32(lastRec) <= 2;
        if (!dup)
            appendLog(EvCalChanged, 0);
        uint8_t r[5] = {m_mtaExt[0]};
        putBe32(r + 1, m_mta[0]);
        sendCrm(ctr, Err::Ack, r, 5);
        break;
    }
    case Cmd::ClearMemory: {
        const uint32_t size = getBe32(d + 2);
        if (!isFlash(m_mtaExt[0], m_mta[0], int(std::min<uint32_t>(size, FlashSize + 1)))) {
            sendCrm(ctr, Err::ParameterOutOfRange);
            break;
        }
        if (locked(ResPgm)) { sendCrm(ctr, Err::AccessLocked); break; }
        std::memset(m_flash.data() + (m_mta[0] - FlashBase), 0xFF, size);
        sendCrm(ctr, Err::Ack);
        emit trace(QStringLiteral("Flash silindi: %1 bayt").arg(size));
        break;
    }
    case Cmd::Program:
    case Cmd::Program6: {
        const int n = cmd == Cmd::Program6 ? 6 : d[2];
        const uint8_t *src = cmd == Cmd::Program6 ? d + 2 : d + 3;
        if (n < 1 || n > 6 || (cmd == Cmd::Program && n > 5)) { sendCrm(ctr, Err::ParameterOutOfRange); break; }
        if (!isFlash(m_mtaExt[0], m_mta[0], n)) { sendCrm(ctr, Err::AccessDenied); break; }
        if (locked(ResPgm)) { sendCrm(ctr, Err::AccessLocked); break; }
        uint8_t *dst = reinterpret_cast<uint8_t *>(m_flash.data()) + (m_mta[0] - FlashBase);
        bool erased = true;
        for (int i = 0; i < n; ++i)
            erased = erased && dst[i] == 0xFF;
        if (!erased) { sendCrm(ctr, Err::AccessDenied); break; }
        std::memcpy(dst, src, size_t(n));
        m_mta[0] += uint32_t(n);
        uint8_t r[5] = {m_mtaExt[0]};
        putBe32(r + 1, m_mta[0]);
        sendCrm(ctr, Err::Ack, r, 5);
        break;
    }
    case Cmd::BuildChksum: {
        const uint32_t size = getBe32(d + 2);
        const uint8_t *p = memPtr(m_mtaExt[0], m_mta[0], int(std::min<uint32_t>(size, 0x7FFFFFFF)));
        if (!p) { sendCrm(ctr, Err::ParameterOutOfRange); break; }
        uint8_t r[5] = {4};
        putBe32(r + 1, crc32(p, size));
        sendCrm(ctr, Err::Ack, r, 5);
        break;
    }
    case Cmd::GetDaqSize: {
        const uint8_t list = d[2];
        if (list >= DaqListCount) { sendCrm(ctr, Err::ParameterOutOfRange); break; }
        DaqList &l = m_daq[list];
        l.clear();
        l.dtoId = getBe32(d + 4);
        const uint8_t r[2] = {uint8_t(OdtsPerList), l.firstPid};
        sendCrm(ctr, Err::Ack, r, 2);
        break;
    }
    case Cmd::SetDaqPtr: {
        if (d[2] >= DaqListCount || d[3] >= OdtsPerList || d[4] >= MaxOdtData) {
            sendCrm(ctr, Err::ParameterOutOfRange);
            break;
        }
        m_ptrList = d[2]; m_ptrOdt = d[3]; m_ptrElem = d[4];
        sendCrm(ctr, Err::Ack);
        break;
    }
    case Cmd::WriteDaq: {
        const uint8_t size = d[2];
        const uint8_t ext = d[3];
        const uint32_t addr = getBe32(d + 4);
        if (m_ptrList < 0) { sendCrm(ctr, Err::CommandSyntax); break; }
        if ((size != 1 && size != 2 && size != 4) || m_ptrElem + size > MaxOdtData
            || !memPtr(ext, addr, size)) {
            sendCrm(ctr, Err::ParameterOutOfRange);
            break;
        }
        m_daq[m_ptrList].odts[m_ptrOdt].elems[m_ptrElem] = OdtEntry{size, ext, addr};
        m_ptrElem += size;
        sendCrm(ctr, Err::Ack);
        break;
    }
    case Cmd::StartStop: {
        const uint8_t mode = d[2], list = d[3], lastOdt = d[4], ev = d[5];
        const uint16_t presc = getBe16(d + 6);
        if (mode > 2 || list >= DaqListCount || lastOdt >= OdtsPerList || ev > EventCh100ms) {
            sendCrm(ctr, Err::ParameterOutOfRange);
            break;
        }
        DaqList &l = m_daq[list];
        l.lastOdt = lastOdt;
        l.eventChannel = ev;
        l.prescaler = presc == 0 ? 1 : presc;
        l.prescCounter = 0;
        l.prepared = mode == 2;
        l.running = mode == 1;
        sendCrm(ctr, Err::Ack);
        emit trace(QStringLiteral("DAQ liste %1: %2 (son ODT %3, olay %4, ön bölücü %5)")
                       .arg(list)
                       .arg(mode == 0 ? "durdu" : mode == 1 ? "başladı" : "hazır")
                       .arg(lastOdt).arg(ev).arg(l.prescaler));
        break;
    }
    case Cmd::StartStopAll: {
        const bool start = d[2] == 1;
        for (DaqList &l : m_daq) {
            if (start && l.prepared) { l.running = true; l.prepared = false; }
            if (!start) l.running = false;
        }
        sendCrm(ctr, Err::Ack);
        emit trace(start ? QStringLiteral("DAQ: tüm hazır listeler başladı")
                         : QStringLiteral("DAQ: tüm listeler durdu"));
        break;
    }
    case Cmd::Disconnect: {
        if (getLe16(d + 4) != m_cfg.stationAddress) { sendCrm(ctr, Err::ParameterOutOfRange); break; }
        const bool endSession = d[2] == 1;
        sendCrm(ctr, Err::Ack);
        if (endSession)
            for (DaqList &l : m_daq) l.clear();
        setSessionConnected(false);
        emit trace(endSession ? QStringLiteral("Master oturumu sonlandırdı")
                              : QStringLiteral("Master geçici olarak ayrıldı"));
        break;
    }
    case Cmd::GmtSetRtc: {
        const uint32_t epoch = getBe32(d + 2);
        const int16_t offset = int16_t(getBe16(d + 6));
        if (offset < -14 * 60 || offset > 14 * 60) { sendCrm(ctr, Err::ParameterOutOfRange); break; }
        m_rtcMs = qint64(epoch) * 1000;
        writeRam32(AddrRtcEpoch, epoch);
        writeRam16(AddrRtcUtcOffset, uint16_t(offset));
        appendLog(EvRtcSet, uint16_t(offset));
        sendCrm(ctr, Err::Ack);
        emit trace(QStringLiteral("RTC ayarlandı: epoch %1, UTC%2%3 dk").arg(epoch).arg(offset >= 0 ? "+" : "").arg(offset));
        break;
    }
    case Cmd::GmtGetRtc: {
        uint8_t r[4];
        putBe32(r, uint32_t(m_rtcMs / 1000));
        sendCrm(ctr, Err::Ack, r, 4);
        break;
    }
    case Cmd::GmtResetCounter: {
        const uint8_t id = d[2];
        if (id >= CounterCount && id != CntAll) { sendCrm(ctr, Err::ParameterOutOfRange); break; }
        if (locked(ResCal)) { sendCrm(ctr, Err::AccessLocked); break; }
        if (id == CntOperating || id == CntAll) m_opSeconds = 0;
        if (id == CntStarts || id == CntAll) m_starts = 0;
        if (id == CntFaults || id == CntAll) m_faults = 0;
        if (id == CntOdometer || id == CntAll) m_odoMeters = 0;
        syncCounters();
        appendLog(EvCounterReset, id);
        sendCrm(ctr, Err::Ack);
        break;
    }
    case Cmd::GmtClearLog: {
        if (locked(ResCal)) { sendCrm(ctr, Err::AccessLocked); break; }
        std::memset(m_mem.data() + (AddrLogCount - RamBase), 0, size_t(2 + LogMax * LogRecordSize));
        appendLog(EvLogCleared, 0);
        sendCrm(ctr, Err::Ack);
        break;
    }
    case Cmd::GmtActivateSw: {
        if (locked(ResPgm)) { sendCrm(ctr, Err::AccessLocked); break; }
        const SoftwareImageInfo info = parseSoftwareImage(m_flash);
        if (!info.valid) {
            emit trace(QStringLiteral("Yazılım etkinleştirilemedi: %1").arg(info.error));
            sendCrm(ctr, Err::ParameterOutOfRange);
            break;
        }
        const QByteArray ver = info.version.toLatin1().left(SwVersionLen - 1).leftJustified(SwVersionLen, '\0');
        writeMem(AddrExt, AddrSwVersion, SwVersionLen, reinterpret_cast<const uint8_t *>(ver.constData()));
        appendLog(EvSwUpdated, 0);
        for (DaqList &l : m_daq) l.clear();
        sendCrm(ctr, Err::Ack);
        emit trace(QStringLiteral("Yazılım %1 etkinleştirildi").arg(info.version));
        break;
    }
    default:
        sendCrm(ctr, Err::UnknownCommand);
        break;
    }
}

} // namespace ecu
