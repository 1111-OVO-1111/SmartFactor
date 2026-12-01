#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTcpServer>
#include <QTcpSocket>
#include <QVBoxLayout>
#include <QWidget>
#include <QMessageBox>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>

#include <QtCharts/QChart>
#include <QtCharts/QLineSeries>
#include <QtCharts/QValueAxis>
#include <QtCharts/QDateTimeAxis>

#include <QDateTime>

#include <QRegularExpression>

#include <QPointer>

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT;

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private Q_SLOTS:
    void newConnection();
    void readyRead();
    void handleClientData(const QByteArray &data);

    void on_btn_led_clicked();

    void on_btn_cur_sub_clicked();

    void on_btn_cur_add_clicked();

    void on_cb_curAutoCtl_stateChanged(int arg1);

    void on_btn_queryHistory_clicked();

    void sendAgentReply(const QString &reply);

private:
    Ui::MainWindow *ui;
    QTcpServer *server = nullptr;
    QTcpSocket *clientSocket = nullptr;

    // 接收本机 Python 的工具请求
    QTcpServer *toolServer = nullptr;

    // 当前等待回执的 LED 请求
    QString ledRequestId;
    QString ledTargetState;

    // 保存这次请求的 Python 连接和设备连接
    QPointer<QTcpSocket> ledToolSocket;
    QPointer<QTcpSocket> ledDeviceSocket;

    // 设备连接的接收缓冲区，断线时可以清空
    QByteArray clientReceiveBuffer;

    void startToolServer();
    void handleToolRequest(QTcpSocket *socket, const QByteArray &line);
    void finishLedRequest(bool ok, const QString &detail);
    void sendToolReply(QTcpSocket *socket, bool ok,
                       const QString &detail);

    // Qt server 与 Python Agent 通信使用的连接
    QTcpSocket *agentSocket = nullptr;

    // 初始化并连接 Python Agent
    void connectToAgent();

    // 接收 Agent 数据的缓冲区
    QByteArray agentReceiveBuffer;

    // 固定会话 ID，让 Agent 保留多轮聊天上下文
    QString agentSessionId = "qt-device-1";

    // 当前正在等待回答的请求
    QString pendingRequestId;
    QPointer<QTcpSocket> pendingClient;

    // 聊天消息的发送、接收和结束处理
    void sendMessageToAgent(const QString &message);
    void readAgentData();
    void finishAgentRequest(const QString &reply);

    QSqlDatabase db;
    int consecutiveLowDistanceCount = 0;        // 连续低距离计数
    const int INTRUSION_THRESHOLD = 2;      // 阈值（2次）

    void handleLedStatus(const QString &status);
    void handleDistance(int distance);
    void handleLightValue(int Value);
    void handleCurtainAngle(int angle);
    void handleTHData(double temperature,double humidity,const QString &time);


};
#endif // MAINWINDOW_H
