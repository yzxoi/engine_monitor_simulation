#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTimer>
#include <QColor>

#include "enginesim.h"

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void onSimTick();

    void on_btnStart_clicked();
    void on_btnStop_clicked();
    void on_btnUp_clicked();
    void on_btnDown_clicked();

    void on_comboFault_currentIndexChanged(int index);

private:
    Ui::MainWindow *ui;
    QTimer *timer;
    EngineSystemSim sim;

    void initGauges();
    void initFaultCombo();
    void updateDisplays();

    QColor colorForAlarm(const QString &key);
    bool invalidForGauge(const QString &key);
};

#endif // MAINWINDOW_H
