#include "ServicePages.h"
#include "AppContext.h"

#include "ccp/CcpMaster.h"
#include "ecu/EcuMemoryMap.h"

#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QTableWidget>
#include <QVBoxLayout>

#include <cmath>

namespace {

uint32_t le32(const QByteArray &b, int off)
{
    const auto *p = reinterpret_cast<const uint8_t *>(b.constData()) + off;
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
uint16_t le16(const QByteArray &b, int off)
{
    return ccp::getLe16(reinterpret_cast<const uint8_t *>(b.constData()) + off);
}

QTableWidget *makeTable(const QStringList &headers)
{
    auto *t = new QTableWidget(0, headers.size());
    t->setHorizontalHeaderLabels(headers);
    t->verticalHeader()->setVisible(false);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    return t;
}

QTableWidgetItem *item(const QString &t, bool right = false)
{
    auto *it = new QTableWidgetItem(t);
    if (right)
        it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return it;
}

QString adminTip() { return QObject::tr("Yalnızca Admin modunda kullanılabilir"); }

} // namespace

ServicePage::ServicePage(AppContext *ctx, QWidget *parent) : QWidget(parent), m_ctx(ctx)
{
    connect(ctx, &AppContext::sessionChanged, this, [this] { updateUi(); });
    connect(ctx, &AppContext::roleChanged, this, [this] { updateUi(); });
}

void ServicePage::registerButton(QPushButton *b, bool adminOnly)
{
    m_buttons.push_back({b, adminOnly});
    if (adminOnly)
        b->setText(QStringLiteral("🔒 ") + b->text());
}

void ServicePage::refreshButtons()
{
    const bool conn = m_ctx->isConnected();
    for (const Btn &b : m_buttons) {
        const bool needsConn = b.b->property("needsConnection").toBool();
        const bool allowed = !b.adminOnly || m_ctx->isAdmin();
        b.b->setEnabled(allowed && (!needsConn || conn));
        b.b->setToolTip(b.adminOnly && !m_ctx->isAdmin() ? adminTip() : QString());
    }
}

bool ServicePage::checkConnected()
{
    if (m_ctx->isConnected())
        return true;
    QMessageBox::information(this, tr("ECU"), tr("Önce ECU'ya bağlanın."));
    return false;
}

static QPushButton *connBtn(const QString &text, bool needsConnection = true)
{
    auto *b = new QPushButton(text);
    b->setProperty("needsConnection", needsConnection);
    return b;
}

CalibrationPage::CalibrationPage(AppContext *ctx, QWidget *parent) : ServicePage(ctx, parent)
{
    m_params = {
        {QStringLiteral("IdleRpm"), tr("Rölanti devri"), QStringLiteral("rpm"), ecu::AddrCalIdleRpm, false, 1.0, 600, 1200},
        {QStringLiteral("RevLimit"), tr("Devir sınırı"), QStringLiteral("rpm"), ecu::AddrCalRevLimit, false, 1.0, 3000, 8000},
        {QStringLiteral("FanOnTemp"), tr("Fan açma sıcaklığı"), QStringLiteral("°C"), ecu::AddrCalFanOnTemp, true, 0.1, 80, 110},
    };
    m_ecuValues.fill(qQNaN(), m_params.size());

    auto *v = new QVBoxLayout(this);
    auto *bar = new QHBoxLayout;
    auto *readBtn = connBtn(tr("ECU'dan Oku"));
    auto *loadBtn = connBtn(tr("Dosyadan Yükle…"), false);
    auto *saveBtn = connBtn(tr("Dosyaya Kaydet…"), false);
    auto *writeBtn = connBtn(tr("ECU'ya Yaz"));
    registerButton(readBtn, false);
    registerButton(loadBtn, false);
    registerButton(saveBtn, false);
    registerButton(writeBtn, true);
    bar->addWidget(readBtn);
    bar->addWidget(loadBtn);
    bar->addWidget(saveBtn);
    bar->addStretch(1);
    bar->addWidget(writeBtn);
    v->addLayout(bar);

    m_table = makeTable({tr("Parametre"), tr("ECU değeri"), tr("Yeni değer"), tr("Birim"), tr("Aralık"), tr("Adres")});
    m_table->setRowCount(m_params.size());
    for (int r = 0; r < m_params.size(); ++r) {
        const Param &p = m_params[r];
        m_table->setItem(r, 0, item(p.label));
        m_table->setItem(r, 1, item(QStringLiteral("—"), true));
        auto *sb = new QDoubleSpinBox;
        sb->setRange(p.min, p.max);
        sb->setDecimals(p.factor < 1.0 ? 1 : 0);
        sb->setSingleStep(p.factor < 1.0 ? 0.5 : 10);
        sb->setAlignment(Qt::AlignRight);
        m_edits.push_back(sb);
        m_table->setCellWidget(r, 2, sb);
        m_table->setItem(r, 3, item(p.unit));
        m_table->setItem(r, 4, item(QStringLiteral("%1 … %2").arg(p.min).arg(p.max)));
        m_table->setItem(r, 5, item(QStringLiteral("0x%1").arg(p.addr, 8, 16, QLatin1Char('0'))));
        connect(sb, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this, r](double val) {
            const bool changed = !std::isnan(m_ecuValues[r]) && std::abs(val - m_ecuValues[r]) > 1e-6;
            QFont f = m_edits[r]->font();
            f.setBold(changed);
            m_edits[r]->setFont(f);
        });
    }
    v->addWidget(m_table, 1);
    m_status = new QLabel(tr("Kalibrasyon değerlerini görmek için \"ECU'dan Oku\". Değiştirmek için Admin modu gerekir."));
    m_status->setWordWrap(true);
    v->addWidget(m_status);

    connect(readBtn, &QPushButton::clicked, this, &CalibrationPage::readFromEcu);
    connect(writeBtn, &QPushButton::clicked, this, &CalibrationPage::writeToEcu);
    connect(loadBtn, &QPushButton::clicked, this, &CalibrationPage::loadFile);
    connect(saveBtn, &QPushButton::clicked, this, &CalibrationPage::saveFile);
    connect(ctx, &AppContext::sessionChanged, this, [this](bool c) { if (c) readFromEcu(); });
    updateUi();
}

void CalibrationPage::updateUi()
{
    refreshButtons();
    for (QDoubleSpinBox *e : m_edits)
        e->setEnabled(m_ctx->isAdmin());
}

bool CalibrationPage::readFromEcu()
{
    if (!checkConnected())
        return false;
    QByteArray data;
    if (!m_ctx->master()->readMemory(ecu::AddrExt, ecu::CalBase, 6, &data)) {
        m_ctx->record(tr("Kalibrasyon okuma"), false, m_ctx->master()->lastError());
        m_status->setText(m_ctx->master()->lastError());
        return false;
    }
    QStringList parts;
    for (int r = 0; r < m_params.size(); ++r) {
        const Param &p = m_params[r];
        const uint16_t raw = le16(data, int(p.addr - ecu::CalBase));
        const double val = (p.isSigned ? double(int16_t(raw)) : double(raw)) * p.factor;
        m_ecuValues[r] = val;
        m_table->item(r, 1)->setText(QString::number(val, 'f', p.factor < 1.0 ? 1 : 0));
        QSignalBlocker block(m_edits[r]);
        m_edits[r]->setValue(val);
        QFont f = m_edits[r]->font();
        f.setBold(false);
        m_edits[r]->setFont(f);
        parts << QStringLiteral("%1=%2").arg(p.name).arg(val);
    }
    m_status->setText(tr("ECU'dan okundu: %1").arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"))));
    m_ctx->record(tr("Kalibrasyon okuma"), true, parts.join(QStringLiteral(", ")));
    return true;
}

void CalibrationPage::writeToEcu()
{
    const QString op = tr("Kalibrasyon güncelleme");
    if (!m_ctx->requireAdmin(this, op) || !checkConnected())
        return;
    QByteArray data(6, '\0');
    QStringList changes;
    for (int r = 0; r < m_params.size(); ++r) {
        const Param &p = m_params[r];
        const double val = m_edits[r]->value();
        const long raw = std::lround(val / p.factor);
        ccp::putLe16(reinterpret_cast<uint8_t *>(data.data()) + (p.addr - ecu::CalBase), uint16_t(raw));
        if (std::isnan(m_ecuValues[r]) || std::abs(val - m_ecuValues[r]) > 1e-6)
            changes << QStringLiteral("%1: %2 → %3 %4").arg(p.label).arg(m_ecuValues[r]).arg(val).arg(p.unit);
    }
    if (changes.isEmpty()) {
        QMessageBox::information(this, op, tr("Değiştirilmiş bir değer yok."));
        return;
    }
    if (QMessageBox::question(this, op, tr("Aşağıdaki değerler ECU'ya yazılacak:\n\n%1\n\nDevam edilsin mi?")
                                            .arg(changes.join(QLatin1Char('\n')))) != QMessageBox::Yes)
        return;

    QString err;
    ccp::CcpMaster *m = m_ctx->master();
    if (!m_ctx->ensureUnlocked(ccp::ResCal, &err) || !m->writeMemory(ecu::AddrExt, ecu::CalBase, data)) {
        if (err.isEmpty()) err = m->lastError();
        m_ctx->record(op, false, err);
        QMessageBox::warning(this, op, err);
        return;
    }
    QByteArray back;
    const bool verified = m->readMemory(ecu::AddrExt, ecu::CalBase, 6, &back) && back == data;
    m_ctx->record(op, verified, changes.join(QStringLiteral("; ")) + (verified ? QString() : tr(" (doğrulama hatası)")));
    readFromEcu();
    m_status->setText(verified ? tr("Kalibrasyon yazıldı ve doğrulandı.") : tr("UYARI: geri okunan değerler farklı!"));
}

void CalibrationPage::loadFile()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Kalibrasyon dosyası"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation), tr("GMT kalibrasyon (*.gmtcal *.json)"));
    if (path.isEmpty())
        return;
    QFile f(path);
    const QJsonObject o = f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    if (o.value(QStringLiteral("format")).toString() != QLatin1String("gmt-cal-1")) {
        m_ctx->record(tr("Kalibrasyon dosyası yükleme"), false, path);
        QMessageBox::warning(this, tr("Kalibrasyon"), tr("Geçerli bir GMT kalibrasyon dosyası değil."));
        return;
    }
    const QJsonObject params = o.value(QStringLiteral("params")).toObject();
    for (int r = 0; r < m_params.size(); ++r)
        if (params.contains(m_params[r].name))
            m_edits[r]->setValue(params.value(m_params[r].name).toDouble());
    m_ctx->record(tr("Kalibrasyon dosyası yükleme"), true, path);
    m_status->setText(tr("Dosyadaki değerler \"Yeni değer\" sütununa yüklendi. ECU'ya göndermek için \"ECU'ya Yaz\"."));
}

void CalibrationPage::saveFile()
{
    const QString path = QFileDialog::getSaveFileName(this, tr("Kalibrasyonu kaydet"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QStringLiteral("/kalibrasyon.gmtcal"),
        tr("GMT kalibrasyon (*.gmtcal)"));
    if (path.isEmpty())
        return;
    QJsonObject params;
    for (int r = 0; r < m_params.size(); ++r)
        params.insert(m_params[r].name, m_edits[r]->value());
    QJsonObject o;
    o.insert(QStringLiteral("format"), QStringLiteral("gmt-cal-1"));
    o.insert(QStringLiteral("ecu"), QString::fromLatin1(ecu::SlaveId()));
    o.insert(QStringLiteral("saved"), QDateTime::currentDateTime().toString(Qt::ISODate));
    o.insert(QStringLiteral("params"), params);
    QFile f(path);
    const bool ok = f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(o).toJson()) > 0;
    m_ctx->record(tr("Kalibrasyon dosyası kaydetme"), ok, path);
}

namespace {
struct CounterDef { QString label, unit; double factor; int decimals; };
const QVector<CounterDef> &counterDefs()
{
    static const QVector<CounterDef> d = {
        {QObject::tr("Çalışma süresi"), QObject::tr("saat"), 1.0 / 3600.0, 1},
        {QObject::tr("Motor çalıştırma sayısı"), QObject::tr("adet"), 1.0, 0},
        {QObject::tr("Hata sayısı"), QObject::tr("adet"), 1.0, 0},
        {QObject::tr("Toplam yol"), QObject::tr("km"), 0.001, 1},
    };
    return d;
}
} // namespace

CountersPage::CountersPage(AppContext *ctx, QWidget *parent) : ServicePage(ctx, parent)
{
    auto *v = new QVBoxLayout(this);
    auto *bar = new QHBoxLayout;
    auto *readBtn = connBtn(tr("Sayaçları Oku"));
    auto *resetSel = connBtn(tr("Seçili Sayacı Sıfırla"));
    auto *resetAll = connBtn(tr("Tümünü Sıfırla"));
    registerButton(readBtn, false);
    registerButton(resetSel, true);
    registerButton(resetAll, true);
    bar->addWidget(readBtn);
    bar->addStretch(1);
    bar->addWidget(resetSel);
    bar->addWidget(resetAll);
    v->addLayout(bar);

    m_table = makeTable({tr("Sayaç"), tr("Değer"), tr("Birim"), tr("Adres")});
    m_table->setRowCount(counterDefs().size());
    for (int r = 0; r < counterDefs().size(); ++r) {
        m_table->setItem(r, 0, item(counterDefs()[r].label));
        m_table->setItem(r, 1, item(QStringLiteral("—"), true));
        m_table->setItem(r, 2, item(counterDefs()[r].unit));
        m_table->setItem(r, 3, item(QStringLiteral("0x%1").arg(ecu::CounterBase + uint32_t(r) * 4, 8, 16, QLatin1Char('0'))));
    }
    v->addWidget(m_table, 1);
    m_status = new QLabel(tr("Sayaçları sıfırlamak için Admin modu gerekir."));
    v->addWidget(m_status);

    connect(readBtn, &QPushButton::clicked, this, &CountersPage::readCounters);
    connect(resetSel, &QPushButton::clicked, this, [this] {
        const int row = m_table->currentRow();
        if (row < 0) {
            QMessageBox::information(this, tr("Sayaç"), tr("Önce tablodan bir sayaç seçin."));
            return;
        }
        resetIds(uint8_t(row), counterDefs()[row].label);
    });
    connect(resetAll, &QPushButton::clicked, this, [this] { resetIds(ecu::CntAll, tr("Tüm sayaçlar")); });
    connect(ctx, &AppContext::sessionChanged, this, [this](bool c) { if (c) readCounters(); });
    updateUi();
}

void CountersPage::updateUi() { refreshButtons(); }

bool CountersPage::readCounters()
{
    if (!checkConnected())
        return false;
    QByteArray d;
    if (!m_ctx->master()->readMemory(ecu::AddrExt, ecu::CounterBase, ecu::CounterCount * 4, &d)) {
        m_ctx->record(tr("Sayaç okuma"), false, m_ctx->master()->lastError());
        return false;
    }
    QStringList parts;
    for (int r = 0; r < counterDefs().size(); ++r) {
        const CounterDef &c = counterDefs()[r];
        const double v = le32(d, r * 4) * c.factor;
        const QString txt = QLocale().toString(v, 'f', c.decimals);
        m_table->item(r, 1)->setText(txt);
        parts << QStringLiteral("%1=%2").arg(c.label, txt);
    }
    m_status->setText(tr("Okundu: %1").arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"))));
    m_ctx->record(tr("Sayaç okuma"), true, parts.join(QStringLiteral(", ")));
    return true;
}

void CountersPage::resetCounters()
{
    QStringList items;
    for (const CounterDef &c : counterDefs())
        items << c.label;
    items << tr("Tüm sayaçlar");
    bool ok = false;
    const QString sel = QInputDialog::getItem(this, tr("Sayaç sıfırlama"), tr("Sıfırlanacak sayaç:"), items, 0, false, &ok);
    if (!ok)
        return;
    const int idx = int(items.indexOf(sel));
    resetIds(idx == items.size() - 1 ? uint8_t(ecu::CntAll) : uint8_t(idx), sel);
}

void CountersPage::resetIds(uint8_t id, const QString &label)
{
    const QString op = tr("Sayaç sıfırlama");
    if (!m_ctx->requireAdmin(this, op) || !checkConnected())
        return;
    if (QMessageBox::question(this, op, tr("\"%1\" sıfırlanacak. Bu işlem geri alınamaz. Devam edilsin mi?").arg(label))
        != QMessageBox::Yes)
        return;
    QString err;
    if (!m_ctx->ensureUnlocked(ccp::ResCal, &err) || !m_ctx->master()->resetCounter(id)) {
        if (err.isEmpty()) err = m_ctx->master()->lastError();
        m_ctx->record(op, false, label + QStringLiteral(": ") + err);
        QMessageBox::warning(this, op, err);
        return;
    }
    m_ctx->record(op, true, label);
    readCounters();
}

EventLogPage::EventLogPage(AppContext *ctx, QWidget *parent) : ServicePage(ctx, parent)
{
    auto *v = new QVBoxLayout(this);
    auto *bar = new QHBoxLayout;
    auto *dlBtn = connBtn(tr("Kayıtları İndir"));
    auto *csvBtn = connBtn(tr("CSV Kaydet…"), false);
    auto *delBtn = connBtn(tr("Kayıtları Sil"));
    registerButton(dlBtn, false);
    registerButton(csvBtn, false);
    registerButton(delBtn, true);
    bar->addWidget(dlBtn);
    bar->addWidget(csvBtn);
    bar->addStretch(1);
    bar->addWidget(delBtn);
    v->addLayout(bar);

    m_table = makeTable({tr("#"), tr("Zaman (ECU saati)"), tr("Kod"), tr("Tür"), tr("Açıklama")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setStretchLastSection(true);
    v->addWidget(m_table, 1);
    m_status = new QLabel(tr("ECU olay kayıtlarını görmek için \"Kayıtları İndir\"."));
    v->addWidget(m_status);

    connect(dlBtn, &QPushButton::clicked, this, &EventLogPage::downloadLog);
    connect(csvBtn, &QPushButton::clicked, this, &EventLogPage::exportCsv);
    connect(delBtn, &QPushButton::clicked, this, &EventLogPage::deleteLog);
    updateUi();
}

void EventLogPage::updateUi() { refreshButtons(); }

bool EventLogPage::downloadLog()
{
    if (!checkConnected())
        return false;
    AppContext::BusyScope busy(m_ctx);
    ccp::CcpMaster *m = m_ctx->master();
    QByteArray hdr, offs;
    if (!m->readMemory(ecu::AddrExt, ecu::AddrLogCount, 2, &hdr)
        || !m->shortUpload(ecu::AddrExt, ecu::AddrRtcUtcOffset, 2, &offs)) {
        m_ctx->record(tr("Kayıt indirme"), false, m->lastError());
        return false;
    }
    const int count = std::min<int>(le16(hdr, 0), ecu::LogMax);
    const int utcOffsetMin = int16_t(le16(offs, 0));
    QByteArray recs;
    if (count > 0 && !m->readMemory(ecu::AddrExt, ecu::AddrLogRecords, count * ecu::LogRecordSize, &recs)) {
        m_ctx->record(tr("Kayıt indirme"), false, m->lastError());
        return false;
    }
    m_table->setRowCount(count);
    int faults = 0;
    for (int i = 0; i < count; ++i) {
        const int row = count - 1 - i;
        const int off = i * ecu::LogRecordSize;
        const uint32_t ts = le32(recs, off);
        const uint16_t code = le16(recs, off + 4), data = le16(recs, off + 6);
        const bool isFault = ecu::eventIsFault(code);
        faults += isFault;
        const QDateTime t = QDateTime::fromSecsSinceEpoch(ts, Qt::UTC).addSecs(utcOffsetMin * 60);
        m_table->setItem(row, 0, item(QString::number(i + 1), true));
        m_table->setItem(row, 1, item(t.toString(QStringLiteral("dd.MM.yyyy HH:mm:ss"))));
        m_table->setItem(row, 2, item(QStringLiteral("0x%1").arg(code, 4, 16, QLatin1Char('0'))));
        m_table->setItem(row, 3, item(isFault ? tr("Hata") : tr("Bilgi")));
        m_table->setItem(row, 4, item(ecu::eventText(code, data)));
        if (isFault)
            for (int c = 0; c < 5; ++c)
                m_table->item(row, c)->setForeground(QColor(0xC6, 0x28, 0x28));
    }
    const QString summary = tr("%1 kayıt, %2 hata").arg(count).arg(faults);
    m_status->setText(tr("İndirildi: %1 (ECU saat dilimi UTC%2%3)")
                          .arg(summary, utcOffsetMin >= 0 ? QStringLiteral("+") : QString())
                          .arg(utcOffsetMin / 60.0, 0, 'f', utcOffsetMin % 60 ? 1 : 0));
    m_ctx->record(tr("Kayıt indirme"), true, summary);
    return true;
}

void EventLogPage::deleteLog()
{
    const QString op = tr("Kayıt silme");
    if (!m_ctx->requireAdmin(this, op) || !checkConnected())
        return;
    if (QMessageBox::warning(this, op, tr("ECU'daki tüm olay kayıtları silinecek. Bu işlem geri alınamaz.\nDevam edilsin mi?"),
                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    QString err;
    if (!m_ctx->ensureUnlocked(ccp::ResCal, &err) || !m_ctx->master()->clearLog()) {
        if (err.isEmpty()) err = m_ctx->master()->lastError();
        m_ctx->record(op, false, err);
        QMessageBox::warning(this, op, err);
        return;
    }
    m_ctx->record(op, true, tr("ECU olay kayıtları silindi"));
    downloadLog();
}

void EventLogPage::exportCsv()
{
    if (m_table->rowCount() == 0) {
        QMessageBox::information(this, tr("Kayıtlar"), tr("Önce kayıtları indirin."));
        return;
    }
    const QString path = QFileDialog::getSaveFileName(this, tr("Kayıtları kaydet"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
            + QStringLiteral("/ecu_kayitlari_%1.csv").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmm"))),
        tr("CSV (*.csv)"));
    if (path.isEmpty())
        return;
    QString s = QStringLiteral("No;Zaman;Kod;Tür;Açıklama\n");
    for (int r = m_table->rowCount() - 1; r >= 0; --r) {
        QStringList cols;
        for (int c = 0; c < 5; ++c)
            cols << m_table->item(r, c)->text();
        s += cols.join(QLatin1Char(';')) + QLatin1Char('\n');
    }
    QFile f(path);
    const bool ok = f.open(QIODevice::WriteOnly | QIODevice::Text) && f.write("\xEF\xBB\xBF") > 0
                    && f.write(s.toUtf8()) > 0;
    m_ctx->record(tr("Kayıtları CSV'ye aktarma"), ok, path);
}
