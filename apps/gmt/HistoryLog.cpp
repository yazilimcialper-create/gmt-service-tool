#include "HistoryLog.h"

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
constexpr int MaxEntries = 2000;
}

HistoryLog::HistoryLog(QObject *parent) : QObject(parent)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    m_path = dir + QStringLiteral("/gmt_gecmis.jsonl");
    load();
}

void HistoryLog::load()
{
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly))
        return;
    while (!f.atEnd()) {
        const QJsonObject o = QJsonDocument::fromJson(f.readLine()).object();
        if (o.isEmpty())
            continue;
        m_entries.push_back({QDateTime::fromString(o.value(QStringLiteral("t")).toString(), Qt::ISODate),
                             o.value(QStringLiteral("role")).toString(),
                             o.value(QStringLiteral("op")).toString(),
                             o.value(QStringLiteral("res")).toString(),
                             o.value(QStringLiteral("detail")).toString()});
    }
    if (m_entries.size() > MaxEntries)
        m_entries.remove(0, m_entries.size() - MaxEntries);
}

void HistoryLog::add(const QString &role, const QString &operation, const QString &result,
                     const QString &detail)
{
    const HistoryEntry e{QDateTime::currentDateTime(), role, operation, result, detail};
    m_entries.push_back(e);
    QFile f(m_path);
    if (f.open(QIODevice::Append)) {
        QJsonObject o;
        o.insert(QStringLiteral("t"), e.time.toString(Qt::ISODate));
        o.insert(QStringLiteral("role"), role);
        o.insert(QStringLiteral("op"), operation);
        o.insert(QStringLiteral("res"), result);
        o.insert(QStringLiteral("detail"), detail);
        f.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n');
    }
    emit added(e);
}

bool HistoryLog::exportCsv(const QString &path, QString *error) const
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) *error = f.errorString();
        return false;
    }
    QString s = QStringLiteral("Zaman;Mod;İşlem;Sonuç;Detay\n");
    auto q = [](QString v) { return QLatin1Char('"') + v.replace(QLatin1Char('"'), QStringLiteral("\"\"")) + QLatin1Char('"'); };
    for (const HistoryEntry &e : m_entries)
        s += q(e.time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))) + ';' + q(e.role) + ';'
             + q(e.operation) + ';' + q(e.result) + ';' + q(e.detail) + '\n';
    f.write("\xEF\xBB\xBF");
    f.write(s.toUtf8());
    return true;
}

HistoryWidget::HistoryWidget(HistoryLog *log, QWidget *parent) : QWidget(parent), m_log(log)
{
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(4, 4, 4, 4);
    m_table = new QTableWidget(0, 5);
    m_table->setHorizontalHeaderLabels({tr("Zaman"), tr("Mod"), tr("İşlem"), tr("Sonuç"), tr("Detay")});
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setStretchLastSection(true);
    v->addWidget(m_table, 1);

    auto *bar = new QHBoxLayout;
    m_info = new QLabel;
    auto *exportBtn = new QPushButton(tr("CSV olarak dışa aktar…"));
    bar->addWidget(m_info, 1);
    bar->addWidget(exportBtn);
    v->addLayout(bar);

    for (const HistoryEntry &e : log->entries())
        append(e);
    connect(log, &HistoryLog::added, this, &HistoryWidget::append);
    connect(exportBtn, &QPushButton::clicked, this, &HistoryWidget::exportCsv);
}

void HistoryWidget::append(const HistoryEntry &e)
{
    m_table->insertRow(0);
    const QStringList cols{e.time.toString(QStringLiteral("dd.MM.yyyy HH:mm:ss")), e.role, e.operation,
                           e.result, e.detail};
    QColor color;
    if (e.result == tr("Hata"))
        color = QColor(0xC6, 0x28, 0x28);
    else if (e.result == tr("Reddedildi"))
        color = QColor(0xB2, 0x6A, 0x00);
    for (int c = 0; c < cols.size(); ++c) {
        auto *it = new QTableWidgetItem(cols[c]);
        if (color.isValid() && c == 3)
            it->setForeground(color);
        if (c == 1 && e.role == QLatin1String("Admin"))
            it->setForeground(QColor(0xC6, 0x28, 0x28));
        m_table->setItem(0, c, it);
    }
    while (m_table->rowCount() > 2000)
        m_table->removeRow(m_table->rowCount() - 1);
    m_info->setText(tr("%1 kayıt · %2").arg(m_log->entries().size()).arg(QDir::toNativeSeparators(m_log->filePath())));
}

void HistoryWidget::exportCsv()
{
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Geçmişi dışa aktar"),
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QStringLiteral("/gmt_gecmis.csv"),
        tr("CSV (*.csv)"));
    if (path.isEmpty())
        return;
    QString err;
    if (!m_log->exportCsv(path, &err))
        QMessageBox::warning(this, tr("Dışa aktar"), err);
}
