// Yazılım güncelleme penceresi (Admin): .gmtsw paketini ECU flash'ına yazar.
#pragma once

#include <QByteArray>
#include <QDialog>

class AppContext;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;

class SoftwareUpdateDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SoftwareUpdateDialog(AppContext *ctx, QWidget *parent = nullptr);

    void loadFile(const QString &path);

private:
    void browse();
    void createSample();
    void startUpdate();
    QString readEcuVersion();
    void log(const QString &line);

    AppContext *m_ctx;
    QLabel *m_current;
    QLineEdit *m_path;
    QLabel *m_fileInfo;
    QProgressBar *m_progress;
    QPlainTextEdit *m_log;
    QPushButton *m_startBtn;
    QPushButton *m_closeBtn;
    QByteArray m_image;
    QString m_newVersion;
    bool m_running = false;
};
