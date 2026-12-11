// Hakkında penceresi: uygulama, Qt ve derleyici sürümleri (derleme sırasında otomatik doldurulur).
#pragma once

#include <QDialog>
#include <QPair>
#include <QVector>

namespace gmt {
// Başlık/değer çiftleri halinde derleme ve çalışma ortamı bilgisi
QVector<QPair<QString, QString>> buildInfo();
QString buildInfoText(); // panoya kopyalamak için düz metin
QString appVersion();
}

class AboutDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AboutDialog(const QString &historyPath, QWidget *parent = nullptr);
};
