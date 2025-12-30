#include "gaugewidget.h"
#include <QPainter>
#include <QFontMetrics>

GaugeWidget::GaugeWidget(QWidget *parent)
    : QWidget(parent),
      m_min(0.0),
      m_max(100.0),
      m_value(0.0),
      m_color(Qt::white),
      m_invalid(false)
{
    setMinimumSize(120, 120);
}

void GaugeWidget::setRange(double min, double max)
{
    m_min = min;
    m_max = max;
    update();
}

void GaugeWidget::setValue(double v)
{
    m_value = v;
    update();
}

void GaugeWidget::setLabel(const QString &text)
{
    m_label = text;
    update();
}

void GaugeWidget::setUnit(const QString &text)
{
    m_unit = text;
    update();
}

void GaugeWidget::setColor(const QColor &c)
{
    m_color = c;
    update();
}

void GaugeWidget::setInvalid(bool inv)
{
    m_invalid = inv;
    update();
}

void GaugeWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    int w = width();
    int h = height();
    int size = qMin(w, h) - 10;
    int x = (w - size) / 2;
    int y = (h - size) / 2;

    QRectF rect(x, y, size, size);
    int arcMargin = 16;

    // 背景
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(20, 20, 20));
    p.drawEllipse(rect);

    // 背景刻度弧（灰色）
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(80, 80, 80), 8));
    // 从 150° 到 330°，跨度 180°
    int startAngle = (150) * 16;
    int spanAngle = -210 * 16;
    QRectF arcRect = rect.adjusted(arcMargin, arcMargin, -arcMargin, -arcMargin);
    p.drawArc(arcRect, startAngle, spanAngle);

    // 有效时画彩色弧
    if (!m_invalid) {
        double ratio = 0.0;
        if (m_max > m_min) {
            ratio = (m_value - m_min) / (m_max - m_min);
            if (ratio < 0.0) ratio = 0.0;
            if (ratio > 1.0) ratio = 1.0;
        }
        int span = int(-210.0 * ratio * 16.0);
        p.setPen(QPen(m_color, 8));
        p.drawArc(arcRect, startAngle, span);
    }

    // 显示数值 / 无效
    p.setPen(m_invalid ? Qt::white : m_color);
    QFont f = font();
    f.setPointSize(10);
    p.setFont(f);

    QString valueText;
    if (m_invalid) {
        valueText = "--";
    } else {
        valueText = QString::number(m_value, 'f', 1);
    }

    QFontMetrics fm(f);
    int textWidth = fm.horizontalAdvance(valueText);
    int textHeight = fm.height();
    QPoint center(w / 2 - textWidth / 2, h / 2 + textHeight / 4);
    p.drawText(center, valueText);

    // label 在上
    p.setPen(QColor(200, 200, 200));
    if (!m_label.isEmpty()) {
        QString t = m_label;
        int tw = fm.horizontalAdvance(t);
        int labelY = y + int(size * 0.28);
        p.drawText((w - tw) / 2, labelY, t);
    }

    // unit 在下
    if (!m_unit.isEmpty()) {
        QString t = m_unit;
        int tw = fm.horizontalAdvance(t);
        int unitY = y + int(size * 0.78);
        p.drawText((w - tw) / 2, unitY, t);
    }
}
