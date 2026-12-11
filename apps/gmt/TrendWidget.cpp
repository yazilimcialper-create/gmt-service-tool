#include "TrendWidget.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

TrendWidget::TrendWidget(QWidget *parent) : QWidget(parent)
{
    setAutoFillBackground(false);
}

void TrendWidget::setSignal(const QString &name, const QString &unit)
{
    if (name == m_name)
        return;
    m_name = name;
    m_unit = unit;
    m_data.clear();
    update();
}

void TrendWidget::addSample(double tSec, double value)
{
    m_data.push_back({tSec, value});
    const double cutoff = tSec - m_window;
    int drop = 0;
    while (drop < m_data.size() && m_data[drop].x() < cutoff)
        ++drop;
    if (drop > 0)
        m_data.remove(0, drop);
}

void TrendWidget::clear()
{
    m_data.clear();
    update();
}

void TrendWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor bg(0x1e, 0x22, 0x28), grid(0x3a, 0x40, 0x4a), text(0xc8, 0xd0, 0xda),
        line(0x4f, 0xc3, 0xf7);
    p.fillRect(rect(), bg);

    const QRectF area = QRectF(rect()).adjusted(56, 28, -14, -24);
    p.setPen(text);
    QFont f = font();
    f.setBold(true);
    p.setFont(f);
    const QString title = m_name.isEmpty() ? tr("Grafik için tablodan bir sinyal seçin")
                                           : QStringLiteral("%1 [%2]").arg(m_name, m_unit);
    p.drawText(QRectF(10, 4, width() - 20, 20), Qt::AlignLeft | Qt::AlignVCenter, title);
    p.setFont(font());

    double tMax = m_data.isEmpty() ? m_window : std::max(m_window, m_data.last().x());
    double tMin = tMax - m_window;
    double vMin = 0, vMax = 1;
    if (!m_data.isEmpty()) {
        vMin = vMax = m_data.first().y();
        for (const QPointF &pt : m_data) {
            vMin = std::min(vMin, pt.y());
            vMax = std::max(vMax, pt.y());
        }
        const double pad = std::max((vMax - vMin) * 0.1, std::max(std::abs(vMax) * 0.02, 0.5));
        vMin -= pad;
        vMax += pad;
    }

    auto mapX = [&](double t) { return area.left() + (t - tMin) / (tMax - tMin) * area.width(); };
    auto mapY = [&](double v) { return area.bottom() - (v - vMin) / (vMax - vMin) * area.height(); };

    for (int i = 0; i <= 4; ++i) {
        const double v = vMin + (vMax - vMin) * i / 4.0;
        const double y = mapY(v);
        p.setPen(QPen(grid, 1, Qt::DotLine));
        p.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
        p.setPen(text);
        p.drawText(QRectF(0, y - 8, area.left() - 6, 16), Qt::AlignRight | Qt::AlignVCenter,
                   QString::number(v, 'f', std::abs(vMax - vMin) < 10 ? 2 : 0));
    }
    for (int i = 0; i <= 6; ++i) {
        const double t = tMin + m_window * i / 6.0;
        const double x = mapX(t);
        p.setPen(QPen(grid, 1, Qt::DotLine));
        p.drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
        p.setPen(text);
        p.drawText(QRectF(x - 30, area.bottom() + 4, 60, 16), Qt::AlignCenter,
                   QStringLiteral("%1 s").arg(t, 0, 'f', 0));
    }
    p.setPen(QPen(grid, 1));
    p.drawRect(area);

    if (m_data.size() < 2)
        return;
    QPainterPath path;
    path.moveTo(mapX(m_data.first().x()), mapY(m_data.first().y()));
    for (int i = 1; i < m_data.size(); ++i)
        path.lineTo(mapX(m_data[i].x()), mapY(m_data[i].y()));
    p.setClipRect(area);
    p.setPen(QPen(line, 2));
    p.drawPath(path);
}
