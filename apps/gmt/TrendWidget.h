#pragma once

#include <QPointF>
#include <QString>
#include <QVector>
#include <QWidget>

class TrendWidget : public QWidget
{
    Q_OBJECT
public:
    explicit TrendWidget(QWidget *parent = nullptr);

    void setSignal(const QString &name, const QString &unit);
    void addSample(double tSec, double value);
    void clear();
    void setWindowSeconds(double s) { m_window = s; update(); }

    QSize minimumSizeHint() const override { return {300, 160}; }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QString m_name, m_unit;
    QVector<QPointF> m_data;
    double m_window = 30.0;
};
