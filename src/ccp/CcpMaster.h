// CCP master (servis aracı tarafı).
#pragma once

#include "CcpDefs.h"
#include "Measurement.h"

#include <QByteArray>
#include <QCanBusDevice>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QVector>

#include <functional>

class QEventLoop;

namespace ccp {

struct DaqValue {
    uint8_t daqList;
    int     signalIndex;
    double  raw;
    double  physical;
};

struct OdtSlot {
    int signalIndex;
    int odt;
    int offset;
};

class CcpMaster : public QObject
{
    Q_OBJECT
public:
    explicit CcpMaster(QCanBusDevice *device, const Config &cfg = {}, QObject *parent = nullptr);

    const Config &config() const { return m_cfg; }
    QString lastError() const { return m_lastError; }
    Err lastErr() const { return m_lastErr; }
    bool isConnected() const { return m_connected; }

    bool connectEcu();
    bool disconnectEcu(bool endOfSession = true);
    bool getCcpVersion(int *major, int *minor);
    bool exchangeId(QByteArray *slaveId, uint8_t *resAvailable = nullptr,
                    uint8_t *resProtection = nullptr);
    bool setMta(uint8_t mta, uint8_t addrExt, uint32_t address);
    bool upload(int size, QByteArray *out);
    bool shortUpload(uint8_t addrExt, uint32_t address, int size, QByteArray *out);
    bool download(const QByteArray &data);

    bool readMemory(uint8_t addrExt, uint32_t address, int size, QByteArray *out);
    bool writeMemory(uint8_t addrExt, uint32_t address, const QByteArray &data);

    bool getDaqSize(uint8_t list, uint32_t dtoId, uint8_t *odtCount, uint8_t *firstPid);
    bool setDaqPtr(uint8_t list, uint8_t odt, uint8_t element);
    bool writeDaq(uint8_t size, uint8_t addrExt, uint32_t address);
    bool startStop(uint8_t mode, uint8_t list, uint8_t lastOdt, uint8_t eventChannel,
                   uint16_t prescaler);
    bool startStopAll(bool start);

    // --- Erişim koruması ---
    bool getSeed(uint8_t resource, bool *locked, uint32_t *seed);
    bool unlock(uint32_t key, uint8_t *unlockedMask = nullptr);
    bool unlockResource(uint8_t resource);

    // --- Flash / yazılım ---
    bool clearMemory(uint32_t size);
    bool program(const QByteArray &data);
    bool buildChecksum(uint32_t size, uint32_t *checksum);
    bool programBlock(uint8_t addrExt, uint32_t address, const QByteArray &data,
                      const std::function<bool(int, int)> &progress = {});

    // --- GMT'ye özel komutlar ---
    bool setRtc(qint64 utcEpochSec, int utcOffsetMin);
    bool getRtc(qint64 *utcEpochSec);
    bool resetCounter(uint8_t id);
    bool clearLog();
    bool activateSoftware();

    bool isBusy() const { return m_waiting; }

    bool configureDaq(uint8_t list, uint8_t eventChannel, uint16_t prescaler,
                      const QVector<SignalDef> &signalDefs);

    static QVector<OdtSlot> packOdts(const QVector<SignalDef> &signalDefs, int maxOdts,
                                     QString *error = nullptr);

    QVector<SignalDef> daqSignals(uint8_t list) const { return m_daqSignals.value(list); }
    quint64 daqFrameCount() const { return m_daqFrames; }

signals:
    void daqValues(qint64 timestampUs, const QVector<ccp::DaqValue> &values);
    void eventMessage(const QByteArray &payload);
    void trace(const QString &line);

private slots:
    void onFramesReceived();

private:
    bool transact(Cmd cmd, const uint8_t (&params)[6], QByteArray *crm = nullptr);
    void handleDto(const QCanBusFrame &f);
    bool fail(const QString &msg);

    QPointer<QCanBusDevice> m_dev;
    Config m_cfg;
    uint8_t m_ctr = 0;
    bool m_connected = false;
    QString m_lastError;
    Err m_lastErr = Err::Ack;

    bool m_waiting = false;
    uint8_t m_waitCtr = 0;
    QByteArray m_crm;
    QEventLoop *m_loop = nullptr;

    struct PidEntry { uint8_t list; QVector<OdtSlot> layout; };
    QHash<uint8_t, QVector<SignalDef>> m_daqSignals;
    QHash<uint8_t, PidEntry> m_pidMap;
    QElapsedTimer m_clock;
    quint64 m_daqFrames = 0;
};

} // namespace ccp

Q_DECLARE_METATYPE(ccp::DaqValue)
