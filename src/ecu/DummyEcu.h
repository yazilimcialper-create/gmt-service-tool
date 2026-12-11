// Donanımsız test için CCP slave gibi davranan sanal ECU.
#pragma once

#include "ccp/CcpDefs.h"

#include <QByteArray>
#include <QCanBusDevice>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <array>
#include <optional>

namespace ecu {

class DummyEcu : public QObject
{
    Q_OBJECT
public:
    static constexpr int DaqListCount = 2;
    static constexpr int OdtsPerList  = 8;

    explicit DummyEcu(QCanBusDevice *device, const ccp::Config &cfg = {}, QObject *parent = nullptr);

    void start();
    void stop();

    bool isConnected() const { return m_connected; }
    uint8_t unlockedResources() const { return m_unlocked; }

    bool readMem(uint8_t ext, uint32_t addr, int n, uint8_t *out) const;
    bool writeMem(uint8_t ext, uint32_t addr, int n, const uint8_t *in);

    void simulateStep(int dtMs);

signals:
    void trace(const QString &line);
    void connectionChanged(bool connected);

private slots:
    void onFramesReceived();
    void onTick();

private:
    struct OdtEntry { uint8_t size; uint8_t ext; uint32_t addr; };
    struct Odt { std::array<std::optional<OdtEntry>, ccp::MaxOdtData> elems; };
    struct DaqList {
        std::array<Odt, OdtsPerList> odts;
        uint8_t  firstPid = 0;
        uint32_t dtoId = 0;
        uint8_t  lastOdt = 0;
        uint8_t  eventChannel = 0;
        uint16_t prescaler = 1;
        uint16_t prescCounter = 0;
        bool     prepared = false;
        bool     running = false;
        void clear();
    };

    void handleCro(const QByteArray &d);
    void sendCrm(uint8_t ctr, ccp::Err err, const uint8_t *data = nullptr, int n = 0);
    void sendDtoFrame(uint32_t id, const QByteArray &payload);
    void runEventChannel(uint8_t channel);
    void writeRam16(uint32_t addr, uint16_t v);
    void writeRam32(uint32_t addr, uint32_t v);
    uint32_t readRam32(uint32_t addr) const;
    const uint8_t *memPtr(uint8_t ext, uint32_t addr, int n) const;
    bool isFlash(uint8_t ext, uint32_t addr, int n) const;
    bool isCal(uint8_t ext, uint32_t addr, int n) const;
    void appendLog(uint16_t code, uint16_t data);
    void syncCounters();
    void setSessionConnected(bool c);

    QPointer<QCanBusDevice> m_dev;
    ccp::Config m_cfg;
    QByteArray m_mem;
    QByteArray m_flash;
    bool m_connected = false;
    std::array<uint32_t, 2> m_mta{};
    std::array<uint8_t, 2> m_mtaExt{};

    uint8_t m_protection = ccp::ResCal | ccp::ResPgm;
    uint8_t m_unlocked = 0;
    uint32_t m_seed = 0;
    uint8_t m_seedRes = 0;

    std::array<DaqList, DaqListCount> m_daq;
    int m_ptrList = -1, m_ptrOdt = 0, m_ptrElem = 0;

    QTimer m_tick;
    quint32 m_simTimeMs = 0;
    quint32 m_tickCount = 0;
    double m_coolant = 20.0;
    bool m_fanOn = false;
    bool m_lowBatt = false;
    int m_cycle = -1;

    qint64 m_rtcMs = 1735689600000LL; // 2025-01-01 00:00 UTC (bilerek eski)
    double m_opSeconds = 1234567.0;
    quint32 m_starts = 1520;
    quint32 m_faults = 7;
    double m_odoMeters = 48213000.0;
};

} // namespace ecu
