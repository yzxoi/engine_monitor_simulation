#ifndef GAUGEWIDGET_H
#define GAUGEWIDGET_H

#include <QWidget>
#include <QColor>

class GaugeWidget : public QWidget
{
    Q_OBJECT
public:
    explicit GaugeWidget(QWidget *parent = nullptr);

    void setRange(double min, double max);
    void setValue(double v);
    void setLabel(const QString &text);
    void setUnit(const QString &text);
    void setColor(const QColor &c);
    void setInvalid(bool inv);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    double m_min;
    double m_max;
    double m_value;
    QString m_label;
    QString m_unit;
    QColor m_color;
    bool m_invalid;
};

#endif // GAUGEWIDGET_H