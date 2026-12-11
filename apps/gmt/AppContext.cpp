#include "AppContext.h"
#include "HistoryLog.h"

#include "ccp/CcpMaster.h"

#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>

AppContext::AppContext(HistoryLog *history, QObject *parent) : QObject(parent), m_history(history) {}

bool AppContext::isConnected() const { return m_master && m_master->isConnected(); }

void AppContext::setMaster(ccp::CcpMaster *m)
{
    m_master = m;
    emit sessionChanged(isConnected());
}

bool AppContext::isBusy() const { return m_busy > 0 || (m_master && m_master->isBusy()); }

bool AppContext::requestAdmin(QWidget *parent)
{
    if (isAdmin())
        return true;
    bool ok = false;
    const QString pw = QInputDialog::getText(parent, tr("Admin Girişi"),
                                             tr("Admin modu için şifreyi girin:"),
                                             QLineEdit::Password, QString(), &ok);
    if (!ok) {
        record(tr("Admin girişi"), false, tr("İptal edildi"));
        return false;
    }
    if (pw != adminPassword()) {
        record(tr("Admin girişi"), false, tr("Hatalı şifre"));
        QMessageBox::warning(parent, tr("Admin Girişi"), tr("Şifre hatalı. User modunda kalındı."));
        return false;
    }
    m_role = Role::Admin;
    record(tr("Admin girişi"), true, tr("Admin modu etkin"));
    emit roleChanged(m_role);
    return true;
}

void AppContext::setUser()
{
    if (!isAdmin())
        return;
    m_role = Role::User;
    record(tr("User moduna geçiş"), true);
    emit roleChanged(m_role);
}

bool AppContext::requireAdmin(QWidget *parent, const QString &operation)
{
    if (isAdmin())
        return true;
    recordDenied(operation, tr("Admin yetkisi gerekli"));
    QMessageBox::information(parent, tr("Yetki"),
                             tr("\"%1\" işlemi yalnızca Admin modunda yapılabilir.\n"
                                "Araç çubuğundaki Yetki menüsünden Admin'e geçin.").arg(operation));
    return false;
}

bool AppContext::ensureUnlocked(uint8_t resource, QString *error)
{
    if (!isConnected()) {
        if (error) *error = tr("ECU bağlı değil");
        return false;
    }
    if (!m_master->unlockResource(resource)) {
        if (error) *error = tr("ECU kilidi açılamadı: %1").arg(m_master->lastError());
        return false;
    }
    return true;
}

void AppContext::record(const QString &operation, bool ok, const QString &detail)
{
    m_history->add(roleName(), operation, ok ? tr("Başarılı") : tr("Hata"), detail);
}

void AppContext::recordDenied(const QString &operation, const QString &detail)
{
    m_history->add(roleName(), operation, tr("Reddedildi"), detail);
}
