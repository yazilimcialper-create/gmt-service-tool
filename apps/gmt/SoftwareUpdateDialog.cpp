#include "SoftwareUpdateDialog.h"
#include "AppContext.h"

#include "ccp/CcpMaster.h"
#include "ecu/EcuMemoryMap.h"
#include "ecu/SoftwareImage.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QStandardPaths>
#include <QVBoxLayout>

SoftwareUpdateDialog::SoftwareUpdateDialog(AppContext *ctx, QWidget *parent) : QDialog(parent), m_ctx(ctx)
{
    setWindowTitle(tr("Yazılım Güncelleme"));
    resize(640, 480);
    auto *v = new QVBoxLayout(this);

    auto *form = new QFormLayout;
    m_current = new QLabel(QStringLiteral("—"));
    form->addRow(tr("ECU'daki yazılım:"), m_current);
    auto *row = new QHBoxLayout;
    m_path = new QLineEdit;
    m_path->setReadOnly(true);
    m_path->setPlaceholderText(tr("Yazılım paketi seçin (*.gmtsw)"));
    auto *browseBtn = new QPushButton(tr("Gözat…"));
    auto *sampleBtn = new QPushButton(tr("Örnek paket oluştur…"));
    row->addWidget(m_path, 1);
    row->addWidget(browseBtn);
    row->addWidget(sampleBtn);
    form->addRow(tr("Paket:"), row);
    m_fileInfo = new QLabel(QStringLiteral("—"));
    m_fileInfo->setWordWrap(true);
    form->addRow(tr("Paket bilgisi:"), m_fileInfo);
    v->addLayout(form);

    m_progress = new QProgressBar;
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    v->addWidget(m_progress);
    m_log = new QPlainTextEdit;
    m_log->setReadOnly(true);
    m_log->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    v->addWidget(m_log, 1);

    auto *buttons = new QHBoxLayout;
    m_startBtn = new QPushButton(tr("Güncellemeyi Başlat"));
    m_startBtn->setEnabled(false);
    m_closeBtn = new QPushButton(tr("Kapat"));
    buttons->addStretch(1);
    buttons->addWidget(m_startBtn);
    buttons->addWidget(m_closeBtn);
    v->addLayout(buttons);

    connect(browseBtn, &QPushButton::clicked, this, &SoftwareUpdateDialog::browse);
    connect(sampleBtn, &QPushButton::clicked, this, &SoftwareUpdateDialog::createSample);
    connect(m_startBtn, &QPushButton::clicked, this, &SoftwareUpdateDialog::startUpdate);
    connect(m_closeBtn, &QPushButton::clicked, this, &QDialog::accept);

    m_current->setText(readEcuVersion());
    log(tr("Adımlar: kilit açma (PGM) → flash silme → programlama → CRC doğrulama → etkinleştirme"));
}

void SoftwareUpdateDialog::log(const QString &line)
{
    m_log->appendPlainText(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz  ")) + line);
}

QString SoftwareUpdateDialog::readEcuVersion()
{
    if (!m_ctx->isConnected())
        return tr("(ECU bağlı değil)");
    QByteArray v;
    if (!m_ctx->master()->readMemory(ecu::AddrExt, ecu::AddrSwVersion, ecu::SwVersionLen, &v))
        return tr("(okunamadı)");
    const int z = v.indexOf('\0');
    return QString::fromLatin1(z >= 0 ? v.left(z) : v);
}

void SoftwareUpdateDialog::browse()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Yazılım paketi"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
        tr("GMT yazılım paketi (*.gmtsw);;Tüm dosyalar (*)"));
    if (!path.isEmpty())
        loadFile(path);
}

void SoftwareUpdateDialog::createSample()
{
    bool ok = false;
    const QString ver = QInputDialog::getText(this, tr("Örnek paket"), tr("Yeni yazılım sürümü:"),
                                              QLineEdit::Normal, QStringLiteral("1.1.0"), &ok).trimmed();
    if (!ok || ver.isEmpty())
        return;
    const QString path = QFileDialog::getSaveFileName(this, tr("Örnek paketi kaydet"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QStringLiteral("/gmt_ecu_sw_%1.gmtsw").arg(ver),
        tr("GMT yazılım paketi (*.gmtsw)"));
    if (path.isEmpty())
        return;
    QFile f(path);
    const QByteArray img = ecu::buildSoftwareImage(ver, 16 * 1024, quint32(QDateTime::currentMSecsSinceEpoch()));
    if (!f.open(QIODevice::WriteOnly) || f.write(img) != img.size()) {
        QMessageBox::warning(this, tr("Örnek paket"), f.errorString());
        return;
    }
    f.close();
    m_ctx->record(tr("Örnek yazılım paketi oluşturma"), true, QStringLiteral("%1 (%2)").arg(ver, QDir::toNativeSeparators(path)));
    log(tr("Örnek paket oluşturuldu: %1").arg(QDir::toNativeSeparators(path)));
    loadFile(path);
}

void SoftwareUpdateDialog::loadFile(const QString &path)
{
    QFile f(path);
    m_image.clear();
    m_startBtn->setEnabled(false);
    m_path->setText(QDir::toNativeSeparators(path));
    if (!f.open(QIODevice::ReadOnly)) {
        m_fileInfo->setText(tr("<span style='color:#c62828'>Dosya açılamadı: %1</span>").arg(f.errorString()));
        return;
    }
    const QByteArray img = f.readAll();
    const ecu::SoftwareImageInfo info = ecu::parseSoftwareImage(img);
    if (!info.valid) {
        m_fileInfo->setText(tr("<span style='color:#c62828'>Geçersiz paket: %1</span>").arg(info.error));
        log(tr("Paket reddedildi: %1").arg(info.error));
        return;
    }
    m_image = img.left(ecu::SwHeaderSize + int(info.payloadSize));
    m_newVersion = info.version;
    m_fileInfo->setText(tr("<b>Sürüm %1</b> · %2 bayt · derleme %3 · CRC32 0x%4 <span style='color:#2e7d32'>✓ geçerli</span>")
                            .arg(info.version).arg(m_image.size()).arg(info.buildDate)
                            .arg(info.payloadCrc, 8, 16, QLatin1Char('0')));
    log(tr("Paket yüklendi: sürüm %1, %2 bayt").arg(info.version).arg(m_image.size()));
    m_startBtn->setEnabled(m_ctx->isAdmin() && m_ctx->isConnected());
}

void SoftwareUpdateDialog::startUpdate()
{
    const QString op = tr("Yazılım güncelleme");
    if (!m_ctx->requireAdmin(this, op))
        return;
    if (!m_ctx->isConnected() || m_image.isEmpty())
        return;
    const QString oldVersion = readEcuVersion();
    if (QMessageBox::warning(this, op,
                             tr("ECU yazılımı %1 → %2 olarak güncellenecek.\n"
                                "İşlem sırasında veri akışı durdurulur ve bağlantı kesilmemelidir.\n\nDevam edilsin mi?")
                                 .arg(oldVersion, m_newVersion),
                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;

    AppContext::BusyScope busy(m_ctx);
    m_running = true;
    m_startBtn->setEnabled(false);
    m_closeBtn->setEnabled(false);
    ccp::CcpMaster *m = m_ctx->master();
    auto failWith = [&](const QString &step, const QString &err) {
        log(tr("HATA (%1): %2").arg(step, err));
        m_ctx->record(op, false, QStringLiteral("%1 → %2: %3: %4").arg(oldVersion, m_newVersion, step, err));
        QMessageBox::critical(this, op, tr("%1 adımında hata:\n%2").arg(step, err));
        m_running = false;
        m_closeBtn->setEnabled(true);
        m_startBtn->setEnabled(true);
    };

    if (m_ctx->stopDaq)
        m_ctx->stopDaq();
    QElapsedTimer timer;
    timer.start();

    log(tr("1/5 ECU kilidi açılıyor (GET_SEED/UNLOCK, PGM)…"));
    QString err;
    if (!m_ctx->ensureUnlocked(ccp::ResPgm, &err))
        return failWith(tr("Kilit açma"), err);

    log(tr("2/5 Flash siliniyor (CLEAR_MEMORY) ve programlanıyor (PROGRAM_6)…"));
    const bool programmed = m->programBlock(ecu::AddrExt, ecu::FlashBase, m_image, [this](int done, int total) {
        m_progress->setValue(int(qint64(done) * 100 / total));
        QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        return true;
    });
    if (!programmed)
        return failWith(tr("Programlama"), m->lastError());
    log(tr("   %1 bayt yazıldı (%2 ms)").arg(m_image.size()).arg(timer.elapsed()));

    log(tr("3/5 Doğrulama (BUILD_CHKSUM)…"));
    uint32_t ecuCrc = 0;
    if (!m->setMta(0, ecu::AddrExt, ecu::FlashBase) || !m->buildChecksum(uint32_t(m_image.size()), &ecuCrc))
        return failWith(tr("Doğrulama"), m->lastError());
    const uint32_t localCrc = ccp::crc32(reinterpret_cast<const uint8_t *>(m_image.constData()), size_t(m_image.size()));
    if (ecuCrc != localCrc)
        return failWith(tr("Doğrulama"), tr("CRC uyuşmuyor: ECU 0x%1, paket 0x%2")
                                             .arg(ecuCrc, 8, 16, QLatin1Char('0')).arg(localCrc, 8, 16, QLatin1Char('0')));
    log(tr("   CRC32 eşleşti: 0x%1").arg(localCrc, 8, 16, QLatin1Char('0')));

    log(tr("4/5 Yazılım etkinleştiriliyor (GMT_ACTIVATE_SW)…"));
    if (!m->activateSoftware())
        return failWith(tr("Etkinleştirme"), m->lastError());

    log(tr("5/5 Sürüm kontrolü…"));
    const QString now = readEcuVersion();
    m_current->setText(now);
    m_progress->setValue(100);
    const bool ok = now == m_newVersion;
    log(ok ? tr("TAMAMLANDI: ECU yazılımı %1 (%2 s)").arg(now).arg(timer.elapsed() / 1000.0, 0, 'f', 1)
           : tr("UYARI: beklenen %1, okunan %2").arg(m_newVersion, now));
    m_ctx->record(op, ok, QStringLiteral("%1 → %2 (%3 bayt)").arg(oldVersion, now).arg(m_image.size()));
    m_running = false;
    m_closeBtn->setEnabled(true);
    if (ok)
        QMessageBox::information(this, op, tr("Yazılım başarıyla güncellendi: %1").arg(now));
}
