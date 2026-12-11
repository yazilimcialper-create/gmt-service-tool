// Uygulama genelindeki oturum durumu: CCP master, yetki modu ve işlem geçmişi.
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class HistoryLog;
class QWidget;
namespace ccp { class CcpMaster; }

class AppContext : public QObject
{
    Q_OBJECT
public:
    enum class Role { User, Admin };

    explicit AppContext(HistoryLog *history, QObject *parent = nullptr);

    ccp::CcpMaster *master() const { return m_master; }
    bool isConnected() const;
    void setMaster(ccp::CcpMaster *m);

    Role role() const { return m_role; }
    bool isAdmin() const { return m_role == Role::Admin; }
    QString roleName() const { return isAdmin() ? QStringLiteral("Admin") : QStringLiteral("User"); }
    bool requestAdmin(QWidget *parent);
    void setUser();
    static QString adminPassword() { return QStringLiteral("1234"); }

    bool requireAdmin(QWidget *parent, const QString &operation);
    bool ensureUnlocked(uint8_t resource, QString *error);

    void record(const QString &operation, bool ok, const QString &detail = QString());
    void recordDenied(const QString &operation, const QString &detail);
    HistoryLog *history() const { return m_history; }

    bool isBusy() const;
    struct BusyScope {
        explicit BusyScope(AppContext *c) : ctx(c) { ++ctx->m_busy; }
        ~BusyScope() { --ctx->m_busy; }
        AppContext *ctx;
    };

    std::function<void()> stopDaq;

signals:
    void sessionChanged(bool connected);
    void roleChanged(AppContext::Role role);

private:
    HistoryLog *m_history;
    QPointer<ccp::CcpMaster> m_master;
    Role m_role = Role::User;
    int m_busy = 0;
};
