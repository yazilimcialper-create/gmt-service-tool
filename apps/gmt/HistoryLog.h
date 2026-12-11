// İşlem geçmişi: kalıcı (JSON Lines) kayıt + geçmiş penceresi.
#pragma once

#include <QDateTime>
#include <QObject>
#include <QVector>
#include <QWidget>

class QTableWidget;
class QLabel;

struct HistoryEntry {
    QDateTime time;
    QString role;
    QString operation;
    QString result;
    QString detail;
};

class HistoryLog : public QObject
{
    Q_OBJECT
public:
    explicit HistoryLog(QObject *parent = nullptr);

    void add(const QString &role, const QString &operation, const QString &result,
             const QString &detail = QString());
    const QVector<HistoryEntry> &entries() const { return m_entries; }
    QString filePath() const { return m_path; }
    bool exportCsv(const QString &path, QString *error) const;

signals:
    void added(const HistoryEntry &e);

private:
    void load();
    QVector<HistoryEntry> m_entries;
    QString m_path;
};

class HistoryWidget : public QWidget
{
    Q_OBJECT
public:
    explicit HistoryWidget(HistoryLog *log, QWidget *parent = nullptr);

private:
    void append(const HistoryEntry &e);
    void exportCsv();

    HistoryLog *m_log;
    QTableWidget *m_table;
    QLabel *m_info;
};
