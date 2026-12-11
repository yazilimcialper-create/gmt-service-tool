#include "MainWindow.h"
#include "AboutDialog.h"
#include "AppContext.h"
#include "HistoryLog.h"
#include "ServicePages.h"
#include "SoftwareUpdateDialog.h"
#include "TrendWidget.h"

#include "common/CanBus.h"
#include "ecu/DummyEcu.h"
#include "ecu/EcuMemoryMap.h"

#include <QAction>
#include <QActionGroup>
#include <QCanBus>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDockWidget>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTabWidget>
#include <QTableWidget>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>
#include <limits>

namespace {
enum Col { ColName, ColValue, ColUnit, ColMin, ColMax, ColAddr, ColType, ColCount };

QString typeName(ccp::DataType t)
{
    switch (t) {
    case ccp::DataType::U8: return QStringLiteral("UBYTE");
    case ccp::DataType::I8: return QStringLiteral("SBYTE");
    case ccp::DataType::U16: return QStringLiteral("UWORD");
    case ccp::DataType::I16: return QStringLiteral("SWORD");
    case ccp::DataType::U32: return QStringLiteral("ULONG");
    case ccp::DataType::I32: return QStringLiteral("SLONG");
    }
    return {};
}

int decimalsFor(const ccp::SignalDef &s)
{
    if (s.factor >= 1.0) return 0;
    return int(std::ceil(-std::log10(s.factor)));
}

QString ledStyle(const char *color)
{
    return QStringLiteral("QLabel{background:%1;border-radius:7px;border:1px solid #555;}")
        .arg(QLatin1String(color));
}

QString formatOffset(int minutes)
{
    const QChar sign = minutes < 0 ? QLatin1Char('-') : QLatin1Char('+');
    minutes = std::abs(minutes);
    return QStringLiteral("UTC%1%2:%3").arg(sign).arg(minutes / 60, 2, 10, QLatin1Char('0'))
        .arg(minutes % 60, 2, 10, QLatin1Char('0'));
}
} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(tr("GMT — Ground Maintenance Tool"));
    m_history = new HistoryLog(this);
    m_ctx = new AppContext(m_history, this);
    m_ctx->stopDaq = [this] {
        if (m_daqRunning)
            onDaqToggled();
    };

    m_signals = ecu::measurementSignals();
    m_last.fill(std::numeric_limits<double>::quiet_NaN(), m_signals.size());
    m_min = m_last;
    m_max = m_last;

    auto *central = new QWidget;
    auto *root = new QVBoxLayout(central);
    root->addWidget(buildConnectionBar());

    auto *split = new QSplitter(Qt::Horizontal);
    split->addWidget(buildEcuInfoPanel());
    m_tabs = new QTabWidget;
    m_calPage = new CalibrationPage(m_ctx);
    m_cntPage = new CountersPage(m_ctx);
    m_logPage = new EventLogPage(m_ctx);
    m_tabs->addTab(buildLiveTab(), tr("Canlı Veri"));
    m_tabs->addTab(m_calPage, tr("Kalibrasyon"));
    m_tabs->addTab(m_cntPage, tr("Sayaçlar"));
    m_tabs->addTab(m_logPage, tr("Kayıtlar"));
    m_tabs->addTab(buildMemoryTab(), tr("Bellek"));
    m_tabs->addTab(buildTraceTab(), tr("CAN İzleme"));
    split->addWidget(m_tabs);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({310, 900});
    root->addWidget(split, 1);
    setCentralWidget(central);

    // Geçmiş penceresi (alt kenetli; araç çubuğundan aç/kapa)
    m_historyDock = new QDockWidget(tr("Geçmiş"), this);
    m_historyDock->setObjectName(QStringLiteral("historyDock"));
    m_historyDock->setWidget(new HistoryWidget(m_history));
    addDockWidget(Qt::BottomDockWidgetArea, m_historyDock);

    buildToolBar();

    m_roleBadge = new QLabel;
    statusBar()->addPermanentWidget(m_roleBadge);

    m_uiTimer.setInterval(100);
    connect(&m_uiTimer, &QTimer::timeout, this, &MainWindow::refreshLiveTable);
    m_clockTimer.setInterval(1000);
    connect(&m_clockTimer, &QTimer::timeout, this, &MainWindow::onClockTick);
    m_clockTimer.start();

    connect(m_ctx, &AppContext::roleChanged, this, &MainWindow::onRoleChanged);

    setConnectedUi(false);
    onRoleChanged();
    onClockTick();
    m_history->add(m_ctx->roleName(), tr("Uygulama başlatıldı"), tr("Başarılı"));
    statusBar()->showMessage(tr("Hazır. Sanal ECU ile denemek için \"Bağlan\"a basın."));
    resize(1360, 900);
    resizeDocks({m_historyDock}, {170}, Qt::Vertical);
}

MainWindow::~MainWindow()
{
    if (m_master && m_master->isConnected())
        doDisconnect();
}

// ------------------------------------------------------------------ araç çubuğu

void MainWindow::buildToolBar()
{
    auto *tb = addToolBar(tr("Ana araç çubuğu"));
    tb->setObjectName(QStringLiteral("mainToolBar"));
    tb->setMovable(false);
    tb->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    tb->setIconSize(QSize(22, 22));
    QStyle *st = style();

    // Yetki menüsü
    auto *roleMenu = new QMenu(this);
    auto *group = new QActionGroup(this);
    m_actUser = roleMenu->addAction(tr("User"));
    m_actAdmin = roleMenu->addAction(tr("Admin…"));
    for (QAction *a : {m_actUser, m_actAdmin}) {
        a->setCheckable(true);
        group->addAction(a);
    }
    m_actUser->setChecked(true);
    connect(m_actUser, &QAction::triggered, this, [this] { m_ctx->setUser(); });
    connect(m_actAdmin, &QAction::triggered, this, [this] {
        if (!m_ctx->requestAdmin(this))
            m_actUser->setChecked(true);
    });
    m_roleButton = new QToolButton;
    m_roleButton->setText(tr("Yetki"));
    m_roleButton->setIcon(st->standardIcon(QStyle::SP_VistaShield).isNull()
                              ? st->standardIcon(QStyle::SP_MessageBoxWarning)
                              : st->standardIcon(QStyle::SP_VistaShield));
    m_roleButton->setMenu(roleMenu);
    m_roleButton->setPopupMode(QToolButton::InstantPopup);
    m_roleButton->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    tb->addWidget(m_roleButton);
    tb->addSeparator();

    auto add = [&](QStyle::StandardPixmap icon, const QString &text, const QString &tip) {
        QAction *a = tb->addAction(st->standardIcon(icon), text);
        a->setToolTip(tip);
        return a;
    };

    // Herkes
    m_actConnect = add(QStyle::SP_DriveNetIcon, tr("Bağlan"), tr("ECU'ya bağlan / bağlantıyı kes"));
    m_actDaq = add(QStyle::SP_MediaPlay, tr("Veri Akışı"), tr("Canlı veri akışını (DAQ) başlat / durdur"));
    m_actReadCal = add(QStyle::SP_FileDialogDetailedView, tr("Kalibrasyon Oku"), tr("Kalibrasyon değerlerini ECU'dan oku"));
    m_actReadCounters = add(QStyle::SP_FileDialogInfoView, tr("Sayaçlar"), tr("Sayaçları ECU'dan oku"));
    m_actDownloadLog = add(QStyle::SP_ArrowDown, tr("Kayıt İndir"), tr("ECU olay kayıtlarını indir ve çözümle"));
    m_actReadMem = add(QStyle::SP_DriveHDIcon, tr("Bellek Oku"), tr("ECU belleğini oku (SET_MTA + UPLOAD)"));
    m_actRtc = add(QStyle::SP_BrowserReload, tr("RTC Güncelle"), tr("Bilgisayar saatini ECU'nun gerçek zaman saatine yaz"));
    tb->addSeparator();

    // Yalnızca Admin
    m_actCalUpdate = add(QStyle::SP_DialogSaveButton, tr("Kalibrasyon Yaz"), tr("Kalibrasyon güncelle (Admin)"));
    m_actCounterReset = add(QStyle::SP_DialogResetButton, tr("Sayaç Sıfırla"), tr("Sayaç sıfırla (Admin)"));
    m_actLogDelete = add(QStyle::SP_TrashIcon, tr("Kayıt Sil"), tr("ECU olay kayıtlarını sil (Admin)"));
    m_actSwUpdate = add(QStyle::SP_ArrowUp, tr("Yazılım Güncelle"), tr("ECU yazılımını güncelle (Admin)"));
    tb->addSeparator();

    m_actHistory = m_historyDock->toggleViewAction();
    m_actHistory->setText(tr("Geçmiş"));
    m_actHistory->setIcon(st->standardIcon(QStyle::SP_FileDialogContentsView));
    tb->addAction(m_actHistory);
    QAction *about = add(QStyle::SP_MessageBoxInformation, tr("Hakkında"), tr("GMT hakkında"));

    connect(m_actConnect, &QAction::triggered, this, &MainWindow::onConnectToggled);
    connect(m_actDaq, &QAction::triggered, this, [this] { m_tabs->setCurrentIndex(0); onDaqToggled(); });
    connect(m_actReadCal, &QAction::triggered, this, [this] { m_tabs->setCurrentWidget(m_calPage); m_calPage->readFromEcu(); });
    connect(m_actReadCounters, &QAction::triggered, this, [this] { m_tabs->setCurrentWidget(m_cntPage); m_cntPage->readCounters(); });
    connect(m_actDownloadLog, &QAction::triggered, this, [this] { m_tabs->setCurrentWidget(m_logPage); m_logPage->downloadLog(); });
    connect(m_actReadMem, &QAction::triggered, this, [this] { m_tabs->setCurrentIndex(4); onReadMemory(); });
    connect(m_actRtc, &QAction::triggered, this, &MainWindow::onUpdateRtc);
    connect(m_actCalUpdate, &QAction::triggered, this, [this] { m_tabs->setCurrentWidget(m_calPage); m_calPage->writeToEcu(); });
    connect(m_actCounterReset, &QAction::triggered, this, [this] { m_tabs->setCurrentWidget(m_cntPage); m_cntPage->resetCounters(); });
    connect(m_actLogDelete, &QAction::triggered, this, [this] { m_tabs->setCurrentWidget(m_logPage); m_logPage->deleteLog(); });
    connect(m_actSwUpdate, &QAction::triggered, this, &MainWindow::onSoftwareUpdate);
    connect(about, &QAction::triggered, this, [this] {
        AboutDialog dlg(m_history->filePath(), this);
        dlg.exec();
    });
}

void MainWindow::updateActions()
{
    const bool conn = m_master && m_master->isConnected();
    const bool admin = m_ctx->isAdmin();
    m_actConnect->setText(conn ? tr("Bağlantıyı Kes") : tr("Bağlan"));
    m_actDaq->setText(m_daqRunning ? tr("Akışı Durdur") : tr("Veri Akışı"));
    m_actDaq->setIcon(style()->standardIcon(m_daqRunning ? QStyle::SP_MediaStop : QStyle::SP_MediaPlay));
    for (QAction *a : {m_actDaq, m_actReadCal, m_actReadCounters, m_actDownloadLog, m_actReadMem, m_actRtc})
        a->setEnabled(conn);
    for (QAction *a : {m_actCalUpdate, m_actCounterReset, m_actLogDelete, m_actSwUpdate}) {
        a->setEnabled(conn && admin);
        const QString base = a->toolTip().section(QLatin1String(" — "), 0, 0);
        a->setToolTip(admin ? base : base + tr(" — Admin modu gerekir"));
    }
    if (m_rtcBtn)
        m_rtcBtn->setEnabled(conn);
}

void MainWindow::onRoleChanged()
{
    const bool admin = m_ctx->isAdmin();
    (admin ? m_actAdmin : m_actUser)->setChecked(true);
    m_roleButton->setText(admin ? tr("Yetki: Admin") : tr("Yetki: User"));
    m_roleBadge->setText(admin ? tr("  ADMIN MODU  ") : tr("  USER MODU  "));
    m_roleBadge->setStyleSheet(admin ? QStringLiteral("QLabel{background:#c62828;color:white;font-weight:bold;border-radius:3px;}")
                                     : QStringLiteral("QLabel{background:#546e7a;color:white;font-weight:bold;border-radius:3px;}"));
    setWindowTitle(admin ? tr("GMT — Ground Maintenance Tool  [ADMIN]") : tr("GMT — Ground Maintenance Tool"));
    updateActions();
}

// ------------------------------------------------------------------ UI kurulum

QWidget *MainWindow::buildConnectionBar()
{
    auto *box = new QGroupBox(tr("Bağlantı"));
    auto *h = new QHBoxLayout(box);

    m_plugin = new QComboBox;
    m_plugin->addItem(QStringLiteral("virtualcan"));
    for (const QString &p : QCanBus::instance()->plugins())
        if (p != QLatin1String("virtualcan"))
            m_plugin->addItem(p);
    m_interface = new QLineEdit(QStringLiteral("can0"));
    m_interface->setMaximumWidth(90);
    m_cro = new QLineEdit(QStringLiteral("700"));
    m_dto = new QLineEdit(QStringLiteral("701"));
    m_station = new QLineEdit(QStringLiteral("0039"));
    for (QLineEdit *e : {m_cro, m_dto, m_station})
        e->setMaximumWidth(60);
    m_internalEcu = new QCheckBox(tr("Dahili sanal ECU"));
    m_internalEcu->setChecked(true);
    m_internalEcu->setToolTip(tr("Donanım olmadan çalışmak için dummy ECU'yu bu uygulama içinde başlatır."));
    m_connectBtn = new QPushButton(tr("Bağlan"));
    m_connectBtn->setMinimumWidth(110);
    m_statusLed = new QLabel;
    m_statusLed->setFixedSize(14, 14);

    h->addWidget(new QLabel(tr("Sürücü:")));
    h->addWidget(m_plugin);
    h->addWidget(new QLabel(tr("Kanal:")));
    h->addWidget(m_interface);
    h->addSpacing(12);
    h->addWidget(new QLabel(tr("CRO 0x")));
    h->addWidget(m_cro);
    h->addWidget(new QLabel(tr("DTO 0x")));
    h->addWidget(m_dto);
    h->addWidget(new QLabel(tr("İstasyon 0x")));
    h->addWidget(m_station);
    h->addSpacing(12);
    h->addWidget(m_internalEcu);
    h->addStretch(1);
    h->addWidget(m_statusLed);
    h->addWidget(m_connectBtn);

    connect(m_connectBtn, &QPushButton::clicked, this, &MainWindow::onConnectToggled);
    return box;
}

QWidget *MainWindow::buildEcuInfoPanel()
{
    auto *box = new QGroupBox(tr("ECU Bilgisi"));
    auto *form = new QFormLayout(box);
    auto mk = [] { auto *l = new QLabel(QStringLiteral("—")); l->setTextInteractionFlags(Qt::TextSelectableByMouse); return l; };
    m_infoState = mk();
    m_infoVersion = mk();
    m_infoSlaveId = mk();
    m_infoSw = mk();
    m_infoResources = mk();
    m_infoProtection = mk();
    m_infoEcuTime = mk();
    m_infoPcTime = mk();
    m_infoTimeDiff = mk();
    m_infoSlaveId->setWordWrap(true);
    form->addRow(tr("Durum:"), m_infoState);
    form->addRow(tr("CCP sürümü:"), m_infoVersion);
    form->addRow(tr("ECU kimliği:"), m_infoSlaveId);
    form->addRow(tr("Yazılım sürümü:"), m_infoSw);
    form->addRow(tr("Kaynaklar:"), m_infoResources);
    form->addRow(tr("Koruma:"), m_infoProtection);
    form->addRow(new QLabel(tr("<b>Gerçek Zaman Saati</b>")));
    form->addRow(tr("ECU saati:"), m_infoEcuTime);
    form->addRow(tr("PC saati:"), m_infoPcTime);
    form->addRow(tr("Fark:"), m_infoTimeDiff);
    m_rtcBtn = new QPushButton(style()->standardIcon(QStyle::SP_BrowserReload), tr("RTC'yi PC saatiyle güncelle"));
    connect(m_rtcBtn, &QPushButton::clicked, this, &MainWindow::onUpdateRtc);
    form->addRow(m_rtcBtn);
    box->setMinimumWidth(290);
    return box;
}

QWidget *MainWindow::buildLiveTab()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);

    auto *bar = new QHBoxLayout;
    m_eventCh = new QComboBox;
    m_eventCh->addItem(tr("Olay 0 — 10 ms"), int(ecu::EventCh10ms));
    m_eventCh->addItem(tr("Olay 1 — 100 ms"), int(ecu::EventCh100ms));
    m_prescaler = new QSpinBox;
    m_prescaler->setRange(1, 100);
    m_prescaler->setValue(2);
    m_daqBtn = new QPushButton(tr("▶ Veri Akışını Başlat"));
    m_daqRate = new QLabel(tr("DAQ: —"));
    bar->addWidget(new QLabel(tr("Örnekleme:")));
    bar->addWidget(m_eventCh);
    bar->addWidget(new QLabel(tr("Ön bölücü:")));
    bar->addWidget(m_prescaler);
    bar->addWidget(m_daqBtn);
    bar->addStretch(1);
    bar->addWidget(m_daqRate);
    v->addLayout(bar);

    m_table = new QTableWidget(m_signals.size(), ColCount);
    m_table->setHorizontalHeaderLabels({tr("Sinyal"), tr("Değer"), tr("Birim"), tr("Min"),
                                        tr("Maks"), tr("Adres"), tr("Tip")});
    m_table->verticalHeader()->setVisible(false);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    const QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    for (int r = 0; r < m_signals.size(); ++r) {
        const auto &s = m_signals[r];
        auto set = [&](int c, const QString &t, bool right = false) {
            auto *it = new QTableWidgetItem(t);
            if (right) {
                it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
                it->setFont(mono);
            }
            m_table->setItem(r, c, it);
        };
        set(ColName, s.name);
        set(ColValue, QStringLiteral("—"), true);
        set(ColUnit, s.unit);
        set(ColMin, QStringLiteral("—"), true);
        set(ColMax, QStringLiteral("—"), true);
        set(ColAddr, QStringLiteral("0x%1").arg(s.address, 8, 16, QLatin1Char('0')));
        set(ColType, typeName(s.type));
    }
    m_trend = new TrendWidget;

    auto *split = new QSplitter(Qt::Vertical);
    split->addWidget(m_table);
    split->addWidget(m_trend);
    split->setSizes({300, 300});
    v->addWidget(split, 1);

    connect(m_daqBtn, &QPushButton::clicked, this, &MainWindow::onDaqToggled);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, &MainWindow::onSignalSelected);
    m_table->selectRow(0);
    return w;
}

QWidget *MainWindow::buildMemoryTab()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    auto *bar = new QHBoxLayout;
    m_memAddr = new QLineEdit(QStringLiteral("00010000"));
    m_memAddr->setMaximumWidth(110);
    m_memLen = new QSpinBox;
    m_memLen->setRange(1, 1024);
    m_memLen->setValue(128);
    m_memReadBtn = new QPushButton(tr("Oku (SET_MTA + UPLOAD)"));
    bar->addWidget(new QLabel(tr("Adres 0x")));
    bar->addWidget(m_memAddr);
    bar->addWidget(new QLabel(tr("Uzunluk:")));
    bar->addWidget(m_memLen);
    bar->addWidget(m_memReadBtn);
    bar->addStretch(1);
    v->addLayout(bar);
    v->addWidget(new QLabel(tr("Bölgeler: 0x10000 ölçümler · 0x10020 sayaçlar · 0x10030 RTC · 0x10100 ECU kimliği · "
                               "0x10120 yazılım sürümü · 0x10200 kalibrasyon · 0x10400 olay kayıtları · 0x20000 program flash")));
    m_memView = new QPlainTextEdit;
    m_memView->setReadOnly(true);
    m_memView->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    v->addWidget(m_memView, 1);
    connect(m_memReadBtn, &QPushButton::clicked, this, &MainWindow::onReadMemory);
    return w;
}

QWidget *MainWindow::buildTraceTab()
{
    auto *w = new QWidget;
    auto *v = new QVBoxLayout(w);
    auto *bar = new QHBoxLayout;
    m_traceEnabled = new QCheckBox(tr("CRO/CRM çerçevelerini göster"));
    m_traceEnabled->setChecked(true);
    auto *clear = new QPushButton(tr("Temizle"));
    bar->addWidget(m_traceEnabled);
    bar->addStretch(1);
    bar->addWidget(clear);
    v->addLayout(bar);
    m_trace = new QPlainTextEdit;
    m_trace->setReadOnly(true);
    m_trace->setMaximumBlockCount(3000);
    m_trace->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    v->addWidget(m_trace, 1);
    connect(clear, &QPushButton::clicked, m_trace, &QPlainTextEdit::clear);
    return w;
}

// ------------------------------------------------------------------ yardımcılar

void MainWindow::log(const QString &line, const QString &color)
{
    const QString ts = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"));
    if (color.isEmpty())
        m_trace->appendPlainText(ts + QLatin1String("  ") + line);
    else
        m_trace->appendHtml(QStringLiteral("<span style='color:%1'>%2  %3</span>")
                                .arg(color, ts, line.toHtmlEscaped()));
}

void MainWindow::reportError(const QString &step)
{
    const QString msg = m_master ? m_master->lastError() : tr("bilinmeyen hata");
    log(QStringLiteral("HATA [%1]: %2").arg(step, msg), QStringLiteral("#e05050"));
    statusBar()->showMessage(tr("Hata: %1").arg(msg), 8000);
}

void MainWindow::setConnectedUi(bool connected)
{
    for (QWidget *wd : {static_cast<QWidget *>(m_plugin), static_cast<QWidget *>(m_interface),
                        static_cast<QWidget *>(m_cro), static_cast<QWidget *>(m_dto),
                        static_cast<QWidget *>(m_station), static_cast<QWidget *>(m_internalEcu)})
        wd->setEnabled(!connected);
    m_connectBtn->setText(connected ? tr("Bağlantıyı Kes") : tr("Bağlan"));
    m_statusLed->setStyleSheet(ledStyle(connected ? "#3ccf4e" : "#888"));
    m_daqBtn->setEnabled(connected);
    m_memReadBtn->setEnabled(connected);
    m_infoState->setText(connected ? tr("<span style='color:#2a9d3a'><b>Bağlı</b></span>")
                                   : tr("Bağlı değil"));
    if (!connected) {
        for (QLabel *l : {m_infoVersion, m_infoSlaveId, m_infoSw, m_infoResources, m_infoProtection,
                          m_infoEcuTime, m_infoTimeDiff})
            l->setText(QStringLiteral("—"));
        m_ecuSyncClock.invalidate();
        setDaqUi(false);
    }
    updateActions();
}

void MainWindow::setDaqUi(bool running)
{
    m_daqRunning = running;
    m_daqBtn->setText(running ? tr("■ Veri Akışını Durdur") : tr("▶ Veri Akışını Başlat"));
    m_eventCh->setEnabled(!running);
    m_prescaler->setEnabled(!running);
    if (running)
        m_uiTimer.start();
    else
        m_uiTimer.stop();
    updateActions();
}

QString MainWindow::readSwVersion()
{
    QByteArray v;
    if (!m_master || !m_master->readMemory(ecu::AddrExt, ecu::AddrSwVersion, ecu::SwVersionLen, &v))
        return QStringLiteral("?");
    const int z = v.indexOf('\0');
    return QString::fromLatin1(z >= 0 ? v.left(z) : v);
}

// ------------------------------------------------------------------ RTC

void MainWindow::syncEcuClock(bool quiet)
{
    if (!m_master || !m_master->isConnected() || m_ctx->isBusy())
        return;
    m_quiet = quiet;
    qint64 epoch = 0;
    QByteArray off;
    const bool ok = m_master->getRtc(&epoch)
                    && m_master->shortUpload(ecu::AddrExt, ecu::AddrRtcUtcOffset, 2, &off);
    m_quiet = false;
    if (!ok)
        return;
    m_ecuEpochAtSync = epoch;
    m_ecuUtcOffsetMin = int16_t(ccp::getLe16(reinterpret_cast<const uint8_t *>(off.constData())));
    m_ecuSyncClock.start();
}

void MainWindow::onClockTick()
{
    const QDateTime pc = QDateTime::currentDateTime();
    m_infoPcTime->setText(pc.toString(QStringLiteral("dd.MM.yyyy HH:mm:ss")) + QStringLiteral(" (")
                          + formatOffset(pc.offsetFromUtc() / 60) + QLatin1Char(')'));
    if (!m_master || !m_master->isConnected())
        return;
    if (++m_clockTicks % 30 == 0 || !m_ecuSyncClock.isValid())
        syncEcuClock(true);
    if (!m_ecuSyncClock.isValid())
        return;
    const qint64 ecuEpoch = m_ecuEpochAtSync + m_ecuSyncClock.elapsed() / 1000;
    const QDateTime ecuLocal = QDateTime::fromSecsSinceEpoch(ecuEpoch, Qt::UTC).addSecs(m_ecuUtcOffsetMin * 60);
    m_infoEcuTime->setText(ecuLocal.toString(QStringLiteral("dd.MM.yyyy HH:mm:ss")) + QStringLiteral(" (")
                           + formatOffset(m_ecuUtcOffsetMin) + QLatin1Char(')'));
    const qint64 diff = ecuEpoch - pc.toSecsSinceEpoch();
    if (std::llabs(diff) <= 2) {
        m_infoTimeDiff->setText(tr("<span style='color:#2a9d3a'>Senkron</span>"));
    } else {
        const qint64 a = std::llabs(diff);
        const QString txt = a >= 86400 ? tr("%1 gün %2 sa").arg(a / 86400).arg((a % 86400) / 3600)
                          : a >= 3600  ? tr("%1 sa %2 dk").arg(a / 3600).arg((a % 3600) / 60)
                                       : tr("%1 sn").arg(a);
        m_infoTimeDiff->setText(tr("<span style='color:#c62828'>%1 %2</span>")
                                    .arg(txt, diff < 0 ? tr("geride") : tr("ileride")));
    }
}

void MainWindow::onUpdateRtc()
{
    const QString op = tr("RTC güncelleme");
    if (!m_master || !m_master->isConnected())
        return;
    const QDateTime now = QDateTime::currentDateTime();
    const int offsetMin = now.offsetFromUtc() / 60;
    const qint64 before = m_ecuSyncClock.isValid() ? m_ecuEpochAtSync + m_ecuSyncClock.elapsed() / 1000 : 0;
    if (!m_master->setRtc(now.toSecsSinceEpoch(), offsetMin)) {
        reportError(QStringLiteral("GMT_SET_RTC"));
        m_ctx->record(op, false, m_master->lastError());
        QMessageBox::warning(this, op, m_master->lastError());
        return;
    }
    syncEcuClock(false);
    onClockTick();
    const QString oldTxt = before ? QDateTime::fromSecsSinceEpoch(before).toString(QStringLiteral("dd.MM.yyyy HH:mm:ss"))
                                  : QStringLiteral("?");
    m_ctx->record(op, true, tr("%1 → %2 (%3)").arg(oldTxt, now.toString(QStringLiteral("dd.MM.yyyy HH:mm:ss")),
                                                     formatOffset(offsetMin)));
    log(tr("ECU RTC, PC saatine ayarlandı"), QStringLiteral("#2a9d3a"));
    statusBar()->showMessage(tr("ECU saati güncellendi: %1").arg(now.toString(QStringLiteral("dd.MM.yyyy HH:mm:ss"))), 6000);
}

// ------------------------------------------------------------------ bağlantı

void MainWindow::connectNow()
{
    if (!m_master)
        onConnectToggled();
    if (m_master && m_master->isConnected() && !m_daqRunning)
        onDaqToggled();
}

void MainWindow::onConnectToggled()
{
    m_connectBtn->setEnabled(false);
    m_actConnect->setEnabled(false);
    if (m_master && m_master->isConnected()) {
        doDisconnect();
        m_ctx->record(tr("Bağlantı kesme"), true);
    } else if (!doConnect()) {
        m_ctx->record(tr("ECU bağlantısı"), false, m_master ? m_master->lastError() : tr("CAN açılamadı"));
        doDisconnect();
    }
    m_connectBtn->setEnabled(true);
    m_actConnect->setEnabled(true);
}

bool MainWindow::doConnect()
{
    gmt::CanBusOptions bus;
    bus.plugin = m_plugin->currentText();
    bus.interface = m_interface->text().trimmed();
    ccp::Config cfg;
    cfg.croId = m_cro->text().toUInt(nullptr, 16);
    cfg.dtoId = m_dto->text().toUInt(nullptr, 16);
    cfg.stationAddress = uint16_t(m_station->text().toUInt(nullptr, 16));

    QString err;
    statusBar()->showMessage(tr("Bağlanılıyor..."));
    log(tr("CAN açılıyor: %1/%2").arg(bus.plugin, bus.interface), QStringLiteral("#4f8fd8"));

    if (m_internalEcu->isChecked()) {
        m_ecuDev = gmt::openCanDevice(bus, &err, this);
        if (!m_ecuDev) {
            QMessageBox::warning(this, tr("CAN"), err);
            return false;
        }
        m_ecu = std::make_unique<ecu::DummyEcu>(m_ecuDev, cfg);
        connect(m_ecu.get(), &ecu::DummyEcu::trace, this,
                [this](const QString &l) { log(QStringLiteral("[ECU] ") + l, QStringLiteral("#9a7bd0")); });
        m_ecu->start();
        log(tr("Dahili sanal ECU başlatıldı"), QStringLiteral("#9a7bd0"));
    }

    m_masterDev = gmt::openCanDevice(bus, &err, this);
    if (!m_masterDev) {
        QMessageBox::warning(this, tr("CAN"), err);
        return false;
    }
    m_master = std::make_unique<ccp::CcpMaster>(m_masterDev, cfg);
    connect(m_master.get(), &ccp::CcpMaster::trace, this, [this](const QString &l) {
        if (m_traceEnabled->isChecked() && !m_quiet)
            log(l);
    });
    connect(m_master.get(), &ccp::CcpMaster::daqValues, this, &MainWindow::onDaqValues);

    if (!m_master->connectEcu()) {
        reportError(QStringLiteral("CONNECT"));
        QMessageBox::warning(this, tr("Bağlantı"),
                             tr("ECU yanıt vermedi.\n%1").arg(m_master->lastError()));
        return false;
    }
    int maj = 0, min = 0;
    if (!m_master->getCcpVersion(&maj, &min)) {
        reportError(QStringLiteral("GET_CCP_VERSION"));
        return false;
    }
    QByteArray id;
    uint8_t avail = 0, prot = 0;
    if (!m_master->exchangeId(&id, &avail, &prot)) {
        reportError(QStringLiteral("EXCHANGE_ID"));
        return false;
    }

    m_infoVersion->setText(QStringLiteral("%1.%2").arg(maj).arg(min));
    m_infoSlaveId->setText(QString::fromLatin1(id));
    QStringList res, protList;
    if (avail & ccp::ResCal) res << QStringLiteral("CAL");
    if (avail & ccp::ResDaq) res << QStringLiteral("DAQ");
    if (avail & ccp::ResPgm) res << QStringLiteral("PGM");
    if (prot & ccp::ResCal) protList << QStringLiteral("CAL");
    if (prot & ccp::ResDaq) protList << QStringLiteral("DAQ");
    if (prot & ccp::ResPgm) protList << QStringLiteral("PGM");
    m_infoResources->setText(res.join(QStringLiteral(", ")));
    m_infoProtection->setText(protList.isEmpty() ? tr("Kilit yok")
                                                 : tr("Kilitli: %1 (seed/key)").arg(protList.join(QStringLiteral(", "))));
    const QString sw = readSwVersion();
    m_infoSw->setText(sw);

    setConnectedUi(true);
    m_ctx->setMaster(m_master.get()); // sayfalar okumaya başlar
    syncEcuClock(false);
    onClockTick();

    statusBar()->showMessage(tr("Bağlandı: %1 (CCP %2.%3)").arg(QString::fromLatin1(id)).arg(maj).arg(min));
    log(tr("Bağlantı kuruldu: %1").arg(QString::fromLatin1(id)), QStringLiteral("#2a9d3a"));
    m_ctx->record(tr("ECU bağlantısı"), true, tr("%1, yazılım %2, CCP %3.%4").arg(QString::fromLatin1(id), sw).arg(maj).arg(min));
    return true;
}

void MainWindow::doDisconnect()
{
    if (m_master && m_master->isConnected()) {
        if (m_daqRunning)
            m_master->startStopAll(false);
        m_master->disconnectEcu(true);
        log(tr("Oturum kapatıldı"), QStringLiteral("#4f8fd8"));
    }
    m_ctx->setMaster(nullptr);
    m_master.reset();
    if (m_ecu) {
        m_ecu->stop();
        m_ecu.reset();
    }
    for (QPointer<QCanBusDevice> *d : {&m_masterDev, &m_ecuDev}) {
        if (*d) {
            (*d)->disconnectDevice();
            (*d)->deleteLater();
        }
        *d = nullptr;
    }
    setConnectedUi(false);
    statusBar()->showMessage(tr("Bağlantı kesildi."));
}

// ------------------------------------------------------------------ DAQ

void MainWindow::onDaqToggled()
{
    if (!m_master || !m_master->isConnected())
        return;
    m_daqBtn->setEnabled(false);
    if (m_daqRunning) {
        const bool ok = m_master->startStopAll(false);
        if (!ok)
            reportError(QStringLiteral("START_STOP_ALL"));
        setDaqUi(false);
        m_daqRate->setText(tr("DAQ: durdu"));
        m_ctx->record(tr("Veri akışı durdurma"), ok, tr("%1 çerçeve alındı").arg(m_master->daqFrameCount()));
    } else {
        const uint8_t ch = uint8_t(m_eventCh->currentData().toInt());
        const uint16_t presc = uint16_t(m_prescaler->value());
        const int periodMs = (ch == ecu::EventCh10ms ? 10 : 100) * presc;
        if (!m_master->configureDaq(0, ch, presc, m_signals)) {
            reportError(QStringLiteral("DAQ yapılandırma"));
            m_ctx->record(tr("Veri akışı başlatma"), false, m_master->lastError());
        } else if (!m_master->startStopAll(true)) {
            reportError(QStringLiteral("START_STOP_ALL"));
            m_ctx->record(tr("Veri akışı başlatma"), false, m_master->lastError());
        } else {
            m_last.fill(std::numeric_limits<double>::quiet_NaN());
            m_min = m_last;
            m_max = m_last;
            m_trend->clear();
            m_daqClock.start();
            m_lastFrameCount = m_master->daqFrameCount();
            m_lastRateMs = 0;
            setDaqUi(true);
            statusBar()->showMessage(tr("Veri akışı başladı (%1 ms periyot)").arg(periodMs));
            m_ctx->record(tr("Veri akışı başlatma"), true, tr("%1 sinyal, %2 ms periyot").arg(m_signals.size()).arg(periodMs));
        }
    }
    m_daqBtn->setEnabled(true);
}

void MainWindow::onDaqValues(qint64, const QVector<ccp::DaqValue> &values)
{
    const double t = m_daqClock.isValid() ? m_daqClock.elapsed() / 1000.0 : 0.0;
    for (const ccp::DaqValue &v : values) {
        const int i = v.signalIndex;
        if (i < 0 || i >= m_last.size())
            continue;
        m_last[i] = v.physical;
        if (std::isnan(m_min[i]) || v.physical < m_min[i]) m_min[i] = v.physical;
        if (std::isnan(m_max[i]) || v.physical > m_max[i]) m_max[i] = v.physical;
        if (i == m_trendIndex)
            m_trend->addSample(t, v.physical);
    }
}

void MainWindow::refreshLiveTable()
{
    for (int r = 0; r < m_signals.size(); ++r) {
        if (std::isnan(m_last[r]))
            continue;
        const int dec = decimalsFor(m_signals[r]);
        m_table->item(r, ColValue)->setText(QString::number(m_last[r], 'f', dec));
        m_table->item(r, ColMin)->setText(QString::number(m_min[r], 'f', dec));
        m_table->item(r, ColMax)->setText(QString::number(m_max[r], 'f', dec));
    }
    m_trend->update();

    const qint64 now = m_daqClock.elapsed();
    if (now - m_lastRateMs >= 1000 && m_master) {
        const quint64 frames = m_master->daqFrameCount();
        const double rate = (frames - m_lastFrameCount) * 1000.0 / double(now - m_lastRateMs);
        m_daqRate->setText(tr("DAQ: %1 çerçeve/s · toplam %2").arg(rate, 0, 'f', 0).arg(frames));
        m_lastFrameCount = frames;
        m_lastRateMs = now;
    }
}

void MainWindow::onSignalSelected()
{
    const auto rows = m_table->selectionModel()->selectedRows();
    if (rows.isEmpty())
        return;
    m_trendIndex = rows.first().row();
    const auto &s = m_signals[m_trendIndex];
    m_trend->setSignal(s.name, s.unit);
}

// ------------------------------------------------------------------ yazılım

void MainWindow::onSoftwareUpdate()
{
    if (!m_ctx->requireAdmin(this, tr("Yazılım güncelleme")) || !m_master || !m_master->isConnected())
        return;
    SoftwareUpdateDialog dlg(m_ctx, this);
    dlg.exec();
    m_infoSw->setText(readSwVersion());
}

// ------------------------------------------------------------------ bellek

void MainWindow::onReadMemory()
{
    if (!m_master || !m_master->isConnected())
        return;
    bool ok = false;
    const uint32_t addr = m_memAddr->text().toUInt(&ok, 16);
    if (!ok) {
        statusBar()->showMessage(tr("Geçersiz adres"), 4000);
        return;
    }
    const int len = m_memLen->value();
    m_memReadBtn->setEnabled(false);
    m_quiet = true; // yüzlerce UPLOAD izlemeyi boğmasın
    QByteArray data;
    const bool success = m_master->readMemory(ecu::AddrExt, addr, len, &data);
    m_quiet = false;
    m_memReadBtn->setEnabled(true);
    const QString detail = QStringLiteral("0x%1, %2 bayt").arg(addr, 8, 16, QLatin1Char('0')).arg(len);
    if (!success) {
        reportError(QStringLiteral("UPLOAD"));
        m_memView->setPlainText(m_master->lastError());
        m_ctx->record(tr("Bellek okuma"), false, detail + QStringLiteral(": ") + m_master->lastError());
        return;
    }
    QString dump;
    for (int i = 0; i < data.size(); i += 16) {
        const QByteArray row = data.mid(i, 16);
        QString hex = QString::fromLatin1(row.toHex(' ')).toUpper();
        QString ascii;
        for (char c : row)
            ascii += (c >= 32 && c < 127) ? QChar(c) : QChar('.');
        dump += QStringLiteral("%1  %2  %3\n")
                    .arg(addr + uint32_t(i), 8, 16, QLatin1Char('0'))
                    .arg(hex, -47)
                    .arg(ascii);
    }
    m_memView->setPlainText(dump.toUpper());
    m_ctx->record(tr("Bellek okuma"), true, detail);
    statusBar()->showMessage(tr("%1 bayt okundu (0x%2)").arg(len).arg(addr, 0, 16), 4000);
}
