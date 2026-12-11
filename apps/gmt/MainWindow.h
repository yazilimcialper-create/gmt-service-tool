// GMT — Ground Maintenance Tool ana penceresi.
#pragma once

#include "ccp/CcpMaster.h"
#include "ccp/Measurement.h"

#include <QElapsedTimer>
#include <QMainWindow>
#include <QPointer>
#include <QTimer>
#include <QVector>

#include <memory>

class AppContext;
class CalibrationPage;
class CountersPage;
class EventLogPage;
class HistoryLog;
class QAction;
class QCanBusDevice;
class QCheckBox;
class QComboBox;
class QDockWidget;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTabWidget;
class QToolButton;
class TrendWidget;

namespace ecu { class DummyEcu; }

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // Açılışta otomatik bağlanıp veri akışını başlatmak için (--auto)
    void connectNow();

private slots:
    void onConnectToggled();
    void onDaqToggled();
    void onReadMemory();
    void onDaqValues(qint64 tUs, const QVector<ccp::DaqValue> &values);
    void refreshLiveTable();
    void onSignalSelected();
    void onClockTick();
    void onUpdateRtc();
    void onSoftwareUpdate();
    void onRoleChanged();

private:
    void buildToolBar();
    QWidget *buildConnectionBar();
    QWidget *buildEcuInfoPanel();
    QWidget *buildLiveTab();
    QWidget *buildMemoryTab();
    QWidget *buildTraceTab();

    bool doConnect();
    void doDisconnect();
    void setConnectedUi(bool connected);
    void setDaqUi(bool running);
    void updateActions();
    void syncEcuClock(bool quiet);
    QString readSwVersion();
    void log(const QString &line, const QString &color = QString());
    void reportError(const QString &step);

    // Uygulama durumu
    HistoryLog *m_history = nullptr;
    AppContext *m_ctx = nullptr;

    // Araç çubuğu
    QToolButton *m_roleButton = nullptr;
    QAction *m_actUser = nullptr;
    QAction *m_actAdmin = nullptr;
    QAction *m_actConnect = nullptr;
    QAction *m_actDaq = nullptr;
    QAction *m_actReadMem = nullptr;
    QAction *m_actReadCal = nullptr;
    QAction *m_actReadCounters = nullptr;
    QAction *m_actDownloadLog = nullptr;
    QAction *m_actRtc = nullptr;
    QAction *m_actCalUpdate = nullptr;
    QAction *m_actCounterReset = nullptr;
    QAction *m_actLogDelete = nullptr;
    QAction *m_actSwUpdate = nullptr;
    QAction *m_actHistory = nullptr;
    QLabel *m_roleBadge = nullptr;

    // Bağlantı ayarları
    QComboBox *m_plugin = nullptr;
    QLineEdit *m_interface = nullptr;
    QLineEdit *m_cro = nullptr;
    QLineEdit *m_dto = nullptr;
    QLineEdit *m_station = nullptr;
    QCheckBox *m_internalEcu = nullptr;
    QPushButton *m_connectBtn = nullptr;
    QLabel *m_statusLed = nullptr;

    // ECU bilgisi
    QLabel *m_infoState = nullptr;
    QLabel *m_infoVersion = nullptr;
    QLabel *m_infoSlaveId = nullptr;
    QLabel *m_infoSw = nullptr;
    QLabel *m_infoResources = nullptr;
    QLabel *m_infoProtection = nullptr;
    QLabel *m_infoEcuTime = nullptr;
    QLabel *m_infoPcTime = nullptr;
    QLabel *m_infoTimeDiff = nullptr;
    QPushButton *m_rtcBtn = nullptr;

    // Sekmeler
    QTabWidget *m_tabs = nullptr;
    CalibrationPage *m_calPage = nullptr;
    CountersPage *m_cntPage = nullptr;
    EventLogPage *m_logPage = nullptr;
    QDockWidget *m_historyDock = nullptr;

    // Canlı veri
    QTableWidget *m_table = nullptr;
    QComboBox *m_eventCh = nullptr;
    QSpinBox *m_prescaler = nullptr;
    QPushButton *m_daqBtn = nullptr;
    QLabel *m_daqRate = nullptr;
    TrendWidget *m_trend = nullptr;

    // Bellek
    QLineEdit *m_memAddr = nullptr;
    QSpinBox *m_memLen = nullptr;
    QPushButton *m_memReadBtn = nullptr;
    QPlainTextEdit *m_memView = nullptr;

    // İzleme
    QPlainTextEdit *m_trace = nullptr;
    QCheckBox *m_traceEnabled = nullptr;
    bool m_quiet = false;

    // Çalışma zamanı nesneleri
    QPointer<QCanBusDevice> m_ecuDev;
    QPointer<QCanBusDevice> m_masterDev;
    std::unique_ptr<ecu::DummyEcu> m_ecu;
    std::unique_ptr<ccp::CcpMaster> m_master;
    bool m_daqRunning = false;

    QVector<ccp::SignalDef> m_signals;
    QVector<double> m_last, m_min, m_max;
    QTimer m_uiTimer;
    QTimer m_clockTimer;
    QElapsedTimer m_daqClock;
    quint64 m_lastFrameCount = 0;
    qint64 m_lastRateMs = 0;
    int m_trendIndex = 0;

    // ECU saati: son okunan değer + o andan beri geçen süre
    qint64 m_ecuEpochAtSync = 0;
    int m_ecuUtcOffsetMin = 0;
    QElapsedTimer m_ecuSyncClock;
    int m_clockTicks = 0;
};
