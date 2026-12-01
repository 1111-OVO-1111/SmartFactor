#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QtCharts/QChart>
#include <QtCharts/QLineSeries>
#include <QtCharts/QValueAxis>
#include <QtCharts/QChartView>
#include <QDateTime>
#include <QDebug>
#include <QPixmap>
#include <QString>
#include "led.h"
#include "dht11.h"
#include "sr04.h"
#include "sg90.h"
#include "ldr.h"
#include "dht11thread.h"
#include "sr04thread.h"
#include "lightcurtainthread.h"
#include <QThread>
#include <QCheckBox>
#include <QTcpSocket>
#include "curtainstate.h"
#include <QProcess>
#include <QEvent>
#include <QScrollBar>

QT_CHARTS_USE_NAMESPACE


namespace Ui {
class MainWindow;
}

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

    bool LEDSwitch = false;

private:
    void setupChart();
    void connectToServer();
    void sendLedStatus();
    void handleServerControl(const QByteArray &data);
    void sendCurtainAutoCtlStatus();
    void sendCurtainAngleToServer(int angle);

    void handleServerMessage(const QByteArray &message);


private slots:
    void updateChart(const THData &data);
    void updateDistance(int distance);
    void updateLightValue(int value);
    void updateCurtainAngle(int angle);
    void on_btn_led_clicked();
    void readyRead();

    void on_btn_cur_sub_clicked();

    void on_btn_sur_add_clicked();

    void on_cb_curAutoCtl_stateChanged(int arg1);

    void on_btn_OK_clicked();

private:
    Ui::MainWindow *ui;

    DHT11Thread *dht11Thread;
    SR04Thread *sr04Thread;
    LightCurtainThread *curtainThread;
    QChart *chart;
    QLineSeries *tempSeries;
    QLineSeries *humiSeries;
    QValueAxis *axisX;
    QValueAxis *axisYTemp;
    QValueAxis *axisYHumi;
    QTcpSocket *socket;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QProcess *keyboardProcess = nullptr;
    QByteArray serverReceiveBuffer;
};

#endif // MAINWINDOW_H
