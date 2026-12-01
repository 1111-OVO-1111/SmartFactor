#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QUuid>
#include <QTimer>

#include <QFileInfo>

/*
#include <QRegularExpression>
#include <QtCharts/QChart>
#include <QtCharts/QLineSeries>
*/


MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    server = new QTcpServer(this);
    if(server->listen(QHostAddress::Any,12345) == false)
    {
        qDebug() << "Server could not start!";
    }
    else
    {
        qDebug() << "Server started!";
    }

    connect(server,&QTcpServer::newConnection,this,&MainWindow::newConnection);

    //创建一个 Qt 的数据库连接，并指定驱动类型为 SQLite：
    db = QSqlDatabase::addDatabase("QSQLITE");
    //指定 SQLite 数据库文件的位置和名称  "th_data.db" 是相对路径，实际位置取决于程序的启动工作目录
    db.setDatabaseName("th_data.db");
    if(!db.open())
    {
        qDebug() << "Database open failed:" << db.lastError().text();
    }
    else
    {
        qDebug() << "实际数据库路径:"
                 << QFileInfo(db.databaseName()).absoluteFilePath();

        // 创建数据表
        QSqlQuery query;
        //创建温湿度数据表
        /*
        - id：每条数据的唯一编号。
        - INTEGER PRIMARY KEY：主键，不能重复。
        - AUTOINCREMENT：每插入一条记录，编号自动递增，如 1、2、3...。
        - temperature：温度，例如 26.5，REAL 表示小数。
        - humidity：湿度，例如 68.2，也是小数。
        - time：采集时间，例如 "2025-07-17 10:30:00"，用 TEXT 字符串保存。
        IF NOT EXISTS 的含义是“如果表不存在才创建”。因此程序每次启动都会执行这句，但表已经存在时不会报错、不会清空已有数据。
        */
        query.exec("CREATE TABLE IF NOT EXISTS th_data ("
                   "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                   "temperature REAL, "
                   "humidity REAL, "
                   "time TEXT)");
    }
    ui->dateEdit_history->setDate(QDate::currentDate());

    // 连接本机 Python Agent
    connectToAgent();

    // 接收本机 MCP Server 的控制请求
    startToolServer();
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::newConnection()
{
    /*
    QTcpServer：负责在 12345 端口“接客”
    QTcpSocket：负责和某一个具体客户端“聊天”

    当设备连接服务器时：
    1. QTcpServer 触发 newConnection() 信号；
    2. 服务器把这个新连接暂时放进“待处理连接队列”；
    3. nextPendingConnection() 取出队列中的一个连接；
    4. 返回一个 QTcpSocket *，保存到 clientSocket；
    5. 之后就用 clientSocket 收发数据。
    */

    /*
    //从服务器等待队列中取出刚刚连接进来的客户端，并得到与该客户端通信的 socket 对象。
    clientSocket = server->nextPendingConnection();
    connect(clientSocket,&QTcpSocket::readyRead,this,&MainWindow::readyRead);

    connect(clientSocket,&QTcpSocket::disconnected,this,[=]()
    {
        // 安全释放套接字资源
        clientSocket->deleteLater();
        qDebug()<<"Client disconnected!";
    });
    */

    //现在 Agent 回答需要等待一段时间，期间设备可能断开。你原来的 newConnection() 删除 socket 后没有清空 clientSocket，这里一起处理。
    while (server->hasPendingConnections())
    {
        QTcpSocket *socket = server->nextPendingConnection();

        // 当前阶段只接入一个设备
        if (clientSocket)
        {
            socket->abort();
            socket->deleteLater();
            continue;
        }

        clientSocket = socket;

        connect(socket, &QTcpSocket::readyRead,
                this, &MainWindow::readyRead);

        connect(socket, &QTcpSocket::disconnected,
                this, [this, socket]()
                {
                    if (ledDeviceSocket.data() == socket)
                    {
                        finishLedRequest(
                            false, "device_disconnected_state_unknown");
                    }

                    if (clientSocket == socket)
                    {
                        clientSocket = nullptr;
                        clientReceiveBuffer.clear();
                    }

                    socket->deleteLater();
                    qDebug() << "Client disconnected!";
                });
    }

}

void MainWindow::readyRead()
{
    if (clientSocket == nullptr)
        return;

    clientReceiveBuffer.append(clientSocket->readAll());

    while (clientReceiveBuffer.contains('\n'))
    {
        const auto position = clientReceiveBuffer.indexOf('\n');

        QByteArray line = clientReceiveBuffer.left(position);
        clientReceiveBuffer.remove(0, position + 1);

        if (line.endsWith('\r'))
            line.chop(1);

        if (!line.isEmpty())
            handleClientData(line);
    }
}

void MainWindow::handleClientData(const QByteArray &data)
{
    QString strData = QString::fromUtf8(data);

    if (strData.startsWith("LED_RESULT:") || strData.startsWith("CURTAIN_RESULT:"))
    {
        const QStringList parts = strData.trimmed().split(':');

        if (parts.size() != 4)
        {
            qDebug() << "[Tool] Invalid LED reply:" << strData;
            return;
        }

        // 必须同时匹配请求编号和原设备连接
        if (ledRequestId.isEmpty() ||
            parts[1] != ledRequestId ||
            ledDeviceSocket.data() != clientSocket)
        {
            qDebug() << "[Tool] Ignored unmatched reply:" << strData;
            return;
        }

        if (parts[2] == "OK" && parts[3] == ledTargetState)
        {
            finishLedRequest(true, parts[3]);
        }
        else if (parts[2] == "ERROR")
        {
            finishLedRequest(false, parts[3]);
        }
        else
        {
            finishLedRequest(false, "invalid_reply_state_unknown");
        }

        return;
    }

    if(strData == "LED_ON" || strData == "LED_OFF")
    {
        handleLedStatus(strData);
    }
    else if(strData.startsWith("DISTANCE:"))
    {
        bool ok ;
        int distance = strData.mid(9).toInt(&ok);
        if(ok)
        {
            handleDistance(distance);
        }
        else
        {
            qDebug() << "Invalid distance format:" << strData;
        }
    }
    else if(strData.startsWith("LIGHT:"))
    {
        bool ok ;
        int lightValue = strData.mid(6).toInt(&ok);
        if(ok)
        {
            handleLightValue(lightValue);
        }
        else
        {
            qDebug() << "Invalid light value format:" << strData;
        }
    }
    else if(strData.startsWith("CURTAIN_ANGLE:"))
    {
        bool ok ;
        int angle = strData.mid(14).toInt(&ok);
        if(ok)
        {
            handleCurtainAngle(angle);
        }
        else
        {
            qDebug() << "Invalid curtain angle format:" << strData;
        }
    }
    else if(strData == "AUTO_CURTAIN_ON")
    {
        ui->cb_curAutoCtl->setChecked(true);
        ui->btn_cur_sub->setEnabled(false);
        ui->btn_cur_add->setEnabled(false);
    }
    else if(strData == "AUTO_CURTAIN_OFF")
    {
        ui->cb_curAutoCtl->setChecked(false);
        ui->btn_cur_sub->setEnabled(true);
        ui->btn_cur_add->setEnabled(true);
    }
    else if(strData.startsWith("TEMPERATURE:"))
    {
        //把字符串 strData 按分号 ; 切分成多段，并存入字符串列表 parts
        //TEMPERATURE:25.6;HUMIDITY:60;TIME:2025-07-17 10:00:00
        QStringList parts = strData.split(";");
        bool tempok , humiok;
        double temperature = parts[0].mid(12).toDouble(&tempok);
        double humidity = parts[1].mid(9).toDouble(&humiok);
        QString time = parts[2].mid(5);
        if(tempok && humiok)
        {
            handleTHData(temperature,humidity,time);
        }
        else
        {
            qDebug() << "Invalid TH data format:" << strData;
        }
    }
    else if(data.startsWith("CLIENT_CHAT:"))
    {
        const QByteArray prefix =
            "CLIENT_CHAT:";

        QByteArray encodedMessage =
            data.mid(prefix.size());

        QByteArray decodedMessage =
            QByteArray::fromBase64(encodedMessage);

        QString clientMessage =
            QString::fromUtf8(decodedMessage);

        qDebug().noquote()
            << "[收到客户端对话消息]"
            << clientMessage;

        // 将客户端的问题转发给 Python Agent
        sendMessageToAgent(clientMessage);

        return;
    }
    else
    {
        qDebug() << "Unknown message:" << strData;
    }
}

//这里的 & 表示引用传递，不复制完整字符串，而是直接引用外部传进来的 QString。加 const 是为了保证函数不能修改外部的字符串
void MainWindow::handleLedStatus(const QString &status)
{
    if(status == "LED_ON")
    {
        ui->lb_ledStatus->setText("LED Status: ON");
    }
    else
    {
       ui->lb_ledStatus->setText("LED Status: OFF");
    }
}

void MainWindow::handleDistance(int distance)
{
    ui->lb_dis->setText(QString("距离: %1 cm").arg(distance));

    // 处理距离逻辑
    if(distance < 10)
    {
        consecutiveLowDistanceCount++;
        if(consecutiveLowDistanceCount >= INTRUSION_THRESHOLD)
        {
            QMessageBox::warning(this, "入侵警告", "有人入侵！");
            consecutiveLowDistanceCount = 0;  // 重置计数
        }
    }
    else
    {
        consecutiveLowDistanceCount = 0;
    }
}

//int 是很小的基本类型，调用函数时会直接复制一份给 angle。函数里的 angle 本身就是副本，修改它不会影响外部变量 , 所以不需要 const 保护
void MainWindow::handleLightValue(int Value)
{
    ui->lb_lightValue->setText(QString("光线强度: %1/4095").arg(Value));
}

void MainWindow::handleCurtainAngle(int angle)
{
    ui->lb_curtainAngle->setText(QString("窗帘角度: %1°").arg(angle));
}

void MainWindow::handleTHData(double temperature,double humidity,const QString &time)
{
    Q_UNUSED(time);

    const QString recordTime = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");

    ui->lb_temp->setText(QString("温度: %1°C").arg(temperature));
    ui->lb_humi->setText(QString("湿度: %1%").arg(humidity));
    ui->lb_time->setText(QString("时间: %1").arg(recordTime));

    /*
    * QSqlDatabase：负责连接/打开数据库
    * QSqlQuery：负责向已打开的数据库执行 SQL
    */

    // 存入数据库
    QSqlQuery query;        //只是创建一个“执行 SQL 语句的对象”，相当于准备一个查询/操作工具；它本身不会打开数据库。

    //:temperature、:humidity、:time：占位符，现在还没有具体值。
    //使用 prepare() 加占位符的好处是：数据和 SQL 语句分开处理，格式更安全，也避免字符串拼接造成的 SQL 注入或引号错误。
    query.prepare("INSERT INTO th_data (temperature,humidity,time) VALUES (:temperature, :humidity, :time)");
    query.bindValue(":temperature",temperature);
    query.bindValue(":humidity",humidity);
    query.bindValue(":time",recordTime);
    //query.exec() 会真正执行前面准备好的 INSERT 语句,它的返回值是 bool
    if(!query.exec())
    {
        qDebug() << "Insert data failed:" << query.lastError().text();
    }
}

void MainWindow::on_btn_led_clicked()
{
    if (!ledRequestId.isEmpty())
    {
        qDebug() << "[LED] Please wait for the current tool request";
        return;
    }

    if (clientSocket != nullptr &&
        clientSocket->state() == QAbstractSocket::ConnectedState)
    {
        clientSocket->write("TOGGLE_LED\n");
    }
}

void MainWindow::on_btn_cur_sub_clicked()
{
    if(clientSocket)
    {
        QString text = ui->lb_curtainAngle->text();
        //把字符串中所有不是数字的字符删除，只保留数字
        QString cleanText = text.remove(QRegularExpression("[^0-9]"));
        int cur_angle = cleanText.toInt();
        int ctl_angle = cur_angle - 20;
        if(ctl_angle < 0)
        {
            ctl_angle = 0;
        }
        clientSocket->write(QString("SET_CURTAIN_ANGLE:%1\n").arg(ctl_angle).toUtf8());
        clientSocket->flush();
    }
}

void MainWindow::on_btn_cur_add_clicked()
{
    if(clientSocket)
    {
        QString text = ui->lb_curtainAngle->text();
        //把字符串中所有不是数字的字符删除，只保留数字
        QString cleanText = text.remove(QRegularExpression("[^0-9]"));
        int cur_angle = cleanText.toInt();
        int ctl_angle = cur_angle + 20;
        if(ctl_angle > 180)
        {
            ctl_angle = 180;
        }
        clientSocket->write(QString("SET_CURTAIN_ANGLE:%1\n").arg(ctl_angle).toUtf8());
        clientSocket->flush();
    }
}

void MainWindow::on_cb_curAutoCtl_stateChanged(int arg1)
{
    if(clientSocket)
    {
        if(arg1 == Qt::Checked)
        {
            ui->btn_cur_sub->setEnabled(false);
            ui->btn_cur_add->setEnabled(false);
            clientSocket->write("AUTO_CURTAIN_ON\n");
            clientSocket->flush();
        }
        else
        {
            ui->btn_cur_sub->setEnabled(true);
            ui->btn_cur_add->setEnabled(true);
            clientSocket->write("AUTO_CURTAIN_OFF\n");
            clientSocket->flush();
        }
    }
}


void MainWindow::on_btn_queryHistory_clicked()
{
    // 获取用户选择的日期
    QDate selectedDate = ui->dateEdit_history->date();

    // 构建该日的开始和结束时间
    QDateTime startDateTime(selectedDate,QTime(0,0,0));
    QDateTime endDateTime(selectedDate,QTime(23,59,59));

    // 转换为SQL格式字符串
    // 前面在SQL中设置了time的格式为TEXT
    QString startTimeStr = startDateTime.toString("yyyy-MM-dd HH:mm:ss");
    QString endTimeStr = endDateTime.toString("yyyy-MM-dd HH:mm:ss");

    // 创建图表
    QChart *chart = new QChart();
    // 增大标题字体
    QFont titleFont("Arial",16);
    // setTitleFont 是 QChart 类的成员函数，用来设置图表标题的字体
    chart->setTitleFont(titleFont);
    // 设置图表顶部显示的标题文字
    chart->setTitle("历史温湿度数据");

    // 创建温度曲线
    QLineSeries *tempSeries = new QLineSeries();
    tempSeries->setName("温度 (°C)");
    tempSeries->setColor(QColor(255, 107, 107));

    // 创建湿度曲线
    QLineSeries *humiSeries = new QLineSeries();
    humiSeries->setName("湿度 (%)");
    humiSeries->setColor(QColor(78, 205, 196));

    // 查询指定日期的数据
    QSqlQuery query;
    // 按 time 字段从小到大排序
    // prepare() 是 QSqlQuery 的成员函数，用来准备一条 SQL 语句，但此时通常还没有真正执行
    // 每段字符串结空格，少空格会拼成 timeFROM、th_dataWHERE
    query.prepare("SELECT temperature,humidity,time "
                   "FROM th_data "
                   "WHERE time BETWEEN :startTime AND :endTime "
                   "ORDER BY time ASC");
    query.bindValue(":startTime",startTimeStr);
    query.bindValue(":endTime",endTimeStr);

    //执行的是 SELECT 查询，它只是按条件筛选出符合的数据，并把结果集交给 QSqlQuery query 暂时管理。
    //QSqlQuery 是 Qt 提供的一个类类型，专门用于执行和读取 SQL 语句
    if(!query.exec())
    {
        qDebug() << "Query error:" << query.lastError().text();
        return;
    }

    // 填充数据到曲线
    while(query.next())
    {
        double temperature = query.value(0).toDouble();
        double humidity = query.value(1).toDouble();
        QString timeStr = query.value(2).toString();
        //是把普通字符串时间转换成 Qt 的 QDateTime 时间对象
        QDateTime time = QDateTime::fromString(timeStr,"yyyy-MM-dd HH:mm:ss");

        tempSeries->append(time.toMSecsSinceEpoch(),temperature);
        humiSeries->append(time.toMSecsSinceEpoch(),humidity);

    }

    // 如果没有数据，显示提示
    if(tempSeries->count() == 0)
    {
        chart->setTitle("没有找到该日期的数据");

        // 创建一个空的 series 以保持图表结构
        QLineSeries *emptySeries = new QLineSeries();
        chart->addSeries(emptySeries);

        // 设置坐标轴范围
        //QtCharts::QDateTimeAxis 它用于创建“日期时间坐标轴”，特别适合把时间放在图表的 X 轴
        QDateTimeAxis *axisX = new QDateTimeAxis();
        axisX->setRange(startDateTime,endDateTime);
        //axisX 是时间轴，也就是 X 轴，应该放在图表底部
        chart->addAxis(axisX,Qt::AlignBottom);
        //把空曲线 emptySeries 绑定到时间 X 轴 axisX
        emptySeries->attachAxis(axisX);

        QValueAxis *axisY = new QValueAxis();
        axisY->setRange(10,40);
        chart->addAxis(axisY,Qt::AlignLeft);
        emptySeries->attachAxis(axisY);

    }
    else
    {
        // 添加曲线到图表
        chart->addSeries(tempSeries);
        chart->addSeries(humiSeries);

        // 创建坐标轴
        QDateTimeAxis *axisX = new QDateTimeAxis();
        axisX->setTitleText("时间");
        //setFormat() 是 QDateTimeAxis 的成员函数，用来设置日期时间坐标轴刻度文字的显示格式
        axisX->setFormat("HH:mm:ss");
        // 设置 axisX 坐标轴大约显示 5 个刻度
        axisX->setTickCount(5);
        // 增大X轴 标签 字体
        QFont axisXFont("Arial",12);
        axisX->setLabelsFont(axisXFont);
        // 增大X轴 标题 字体
        QFont axisXTitleFont("Arial", 14); // 增大X轴标题字体
        axisX->setTitleFont(axisXTitleFont);

        chart->addAxis(axisX, Qt::AlignBottom);
        tempSeries->attachAxis(axisX);
        humiSeries->attachAxis(axisX);

        // 设置X轴范围为所选日期的全天
        axisX->setRange(startDateTime,endDateTime);

        // Y轴设置
        QValueAxis *axisYTemp = new QValueAxis();
        axisYTemp->setTitleText("温度 (°C)");
        axisYTemp->setRange(10,40);

        // 设置Y轴标签字体大小  增大Y轴标签字体
        QFont axisYTempFont("Arial",12);
        axisYTemp->setLabelsFont(axisYTempFont);
        // 设置Y轴标题字体大小  增大Y轴标题字体
        QFont axisYTempTitleFont("Arial", 14);
        axisYTemp->setTitleFont(axisYTempTitleFont);

        chart->addAxis(axisYTemp,Qt::AlignLeft);
        // 把温度曲线 tempSeries 绑定到这个左侧温度 Y 轴
        tempSeries->attachAxis(axisYTemp);

        QValueAxis *axisYHumi = new QValueAxis();
        axisYHumi->setTitleText("湿度 (%)");
        axisYHumi->setRange(20, 100);

        // 设置Y轴标签字体大小
        QFont axisYHumiFont("Arial", 12); // 增大Y轴标签字体
        axisYHumi->setLabelsFont(axisYHumiFont);
        // 设置Y轴标题字体大小
        QFont axisYHumiTitleFont("Arial", 14); // 增大Y轴标题字体
        axisYHumi->setTitleFont(axisYHumiTitleFont);

        chart->addAxis(axisYHumi, Qt::AlignRight);
        humiSeries->attachAxis(axisYHumi);

    }
    // 设置图表样式
    // 设置图例字体大小
    //创建一个字体对象：Arial、12 号字
    QFont legendFont("Arial", 12);
    //设置图例文字的字体
    //图例就是用来说明每条曲线代表什么的区域
    chart->legend()->setFont(legendFont);
    //让图例显示出来
    chart->legend()->setVisible(tempSeries->count() > 0);
    //把图例放在图表顶部
    chart->legend()->setAlignment(Qt::AlignTop);

    // 将图表设置到UI中
    //把已经创建好的 chart 图表对象，交给界面上的 QChartView 控件显示
    ui->chartView->setChart(chart);
    //开启抗锯齿渲染，让折线、坐标轴等边缘更平滑，不会有明显锯齿
    ui->chartView->setRenderHint(QPainter::Antialiasing);

}

void MainWindow::sendAgentReply(
    const QString &reply)
{
    if (clientSocket == nullptr ||
        clientSocket->state() !=
            QAbstractSocket::ConnectedState)
    {
        qDebug() << "开发板客户端未连接，无法发送Agent回复";
        return;
    }

    QByteArray encodedReply =
        reply.toUtf8().toBase64();

    QByteArray packet =
        "AGENT_REPLY:" +
        encodedReply +
        "\n";

    qint64 written =
        clientSocket->write(packet);

    if (written < 0)
    {
        qDebug() << "Agent回复发送失败:"
                 << clientSocket->errorString();
        return;
    }

    clientSocket->flush();

    qDebug().noquote()
        << "[Agent回复已发往客户端]"
        << reply;
}

void MainWindow::connectToAgent()
{
    agentSocket = new QTcpSocket(this);

    connect(agentSocket, &QTcpSocket::readyRead,this, &MainWindow::readAgentData);

    // 连接成功
    connect(agentSocket, &QTcpSocket::connected,this, [this]()
            {
                qDebug() << "[Agent] 已连接到 127.0.0.1:12346";
            });

    // 连接断开
    connect(agentSocket, &QTcpSocket::disconnected,this, [this]()
            {
                agentReceiveBuffer.clear();

                if (!pendingRequestId.isEmpty())
                {
                    finishAgentRequest(
                        "与 Agent 的连接已断开，本次处理结果未确认。"
                        );
                }

                qDebug() << "[Agent] 连接已断开";
            });

    // 连接失败或通信错误
    connect(agentSocket, &QTcpSocket::errorOccurred,this, [this](QAbstractSocket::SocketError)
            {
                qDebug() << "[Agent] 连接错误:"
                         << agentSocket->errorString();
            });

    // 异步连接，不阻塞界面
    agentSocket->connectToHost("127.0.0.1", 12346);
}

//第一个函数负责把问题转换成 JSON 并发送：
void MainWindow::sendMessageToAgent(const QString &message)
{
    if (message.trimmed().isEmpty())
        return;

    if (!agentSocket ||
        agentSocket->state() != QAbstractSocket::ConnectedState)
    {
        sendAgentReply("Agent 尚未连接，请先启动 Agent。");
        return;
    }

    if (!pendingRequestId.isEmpty())
    {
        sendAgentReply("上一条问题还在处理中，请等待回答后再发送。");
        return;
    }

    const QString requestId =
        QUuid::createUuid().toString(QUuid::WithoutBraces);

    QJsonObject request;
    request["type"] = "chat";
    request["request_id"] = requestId;
    request["session_id"] = agentSessionId;
    request["message"] = message;

    QByteArray packet =
        QJsonDocument(request).toJson(QJsonDocument::Compact);

    packet.append('\n');

    // 与 Python 端的请求长度限制保持一致
    if (message.size() > 16384 || packet.size() > 65536)
    {
        sendAgentReply("消息过长，请缩短后再发送。");
        return;
    }

    pendingRequestId = requestId;
    pendingClient = clientSocket;

    if (agentSocket->write(packet) != packet.size())
    {
        finishAgentRequest("消息未完整写入 Agent 连接，发送结果未确认。");
        agentSocket->abort();
        return;
    }

    qDebug().noquote() << "[发往 Agent]" << message;

    // Python 端超时为 180 秒，这里额外留出通信时间
    QTimer::singleShot(200000, this, [this, requestId]()
                       {
                           if (pendingRequestId == requestId)
                           {
                               finishAgentRequest(
                                   "等待 Agent 回答超时，处理结果未确认，请勿自动重复发送。"
                                   );
                           }
                       });
}

//第二个函数负责接收 Agent 回答。TCP 数据可能分多次到达，因此先存入缓冲区，再按换行符拆出完整 JSON。
void MainWindow::readAgentData()
{
    agentReceiveBuffer.append(agentSocket->readAll());

    while (agentReceiveBuffer.contains('\n'))
    {
        const auto pos = agentReceiveBuffer.indexOf('\n');

        QByteArray line = agentReceiveBuffer.left(pos);
        agentReceiveBuffer.remove(0, pos + 1);

        if (line.trimmed().isEmpty())
            continue;

        QJsonParseError error;
        const QJsonDocument document =
            QJsonDocument::fromJson(line, &error);

        if (error.error != QJsonParseError::NoError ||
            !document.isObject())
        {
            qDebug() << "[Agent] 收到无效 JSON";
            continue;
        }

        const QJsonObject response = document.object();

        // 只处理当前请求的回答
        if (pendingRequestId.isEmpty() ||
            response.value("request_id").toString() != pendingRequestId ||
            response.value("session_id").toString() != agentSessionId)
        {
            qDebug() << "[Agent] 忽略不匹配或已过期的回答";
            continue;
        }

        const QString type = response.value("type").toString();

        if (type == "reply" && response.value("reply").isString())
        {
            finishAgentRequest(
                response.value("reply").toString()
                );
        }
        else if (type == "error")
        {
            qDebug() << "[Agent] 错误码:"
                     << response.value("code").toString();

            finishAgentRequest(
                QString("Agent 处理失败：%1")
                    .arg(response.value("message")
                             .toString("未知错误"))
                );
        }
        else
        {
            finishAgentRequest("Agent 返回的消息格式不正确。");
        }
    }
}

//第三个函数清理本次请求，并复用你的 sendAgentReply()
void MainWindow::finishAgentRequest(const QString &reply)
{
    const QPointer<QTcpSocket> target = pendingClient;

    pendingRequestId.clear();
    pendingClient.clear();

    // 原设备连接仍然有效，才发送回答
    if (target &&
        target.data() == clientSocket &&
        target->state() == QAbstractSocket::ConnectedState)
    {
        sendAgentReply(reply);
    }
    else
    {
        qDebug() << "[Agent] 原客户端已断开，未转发回答";
    }
}

//第一个函数负责监听端口、按换行符接收 Python 请求

void MainWindow::startToolServer()
{
    toolServer = new QTcpServer(this);

    connect(toolServer, &QTcpServer::newConnection, this, [this]()
            {
                while (toolServer->hasPendingConnections())
                {
                    QTcpSocket *socket = toolServer->nextPendingConnection();

                    // 每条连接拥有独立缓冲区，只处理一个请求
                    connect(socket, &QTcpSocket::readyRead, socket,
                            [this, socket, buffer = QByteArray(),
                             handled = false]() mutable
                            {
                                if (handled)
                                    return;

                                buffer.append(socket->readAll());

                                if (buffer.size() > 4096)
                                {
                                    handled = true;
                                    sendToolReply(socket, false, "request_too_large");
                                    return;
                                }

                                const auto position = buffer.indexOf('\n');

                                if (position < 0)
                                    return;

                                handled = true;
                                handleToolRequest(socket, buffer.left(position));
                            });

                    connect(socket, &QTcpSocket::disconnected, this,
                            [this, socket]()
                            {
                                if (ledToolSocket.data() == socket)
                                {
                                    // Python 已断开，但不能因此认定设备操作被取消
                                    ledToolSocket.clear();
                                    // 仍等待设备回执或超时，再释放当前请求
                                }

                                socket->deleteLater();
                            });

                    // 防止未发送完整请求的连接一直占用资源
                    QTimer::singleShot(10000, socket, [socket]()
                                       {
                                           socket->abort();
                                       });
                }
            });

    if (!toolServer->listen(QHostAddress::LocalHost, 12347))
    {
        qDebug() << "[Tool] Listen failed:"
                 << toolServer->errorString();
        return;
    }

    qDebug() << "[Tool] Listening on 127.0.0.1:12347";
}


//第二个函数负责解析、检查并转发命令：

void MainWindow::handleToolRequest(
    QTcpSocket *socket, const QByteArray &line)
{
    QJsonParseError error;
    const QJsonDocument document =
        QJsonDocument::fromJson(line, &error);

    if (error.error != QJsonParseError::NoError ||
        !document.isObject())
    {
        sendToolReply(socket, false, "invalid_json");
        return;
    }

    const QJsonObject request = document.object();
    const QString command = request.value("command").toString();

    QString commandPrefix;
    QString targetValue;

    if (command == "set_led")
    {
        if (!request.value("on").isBool())
        {
            sendToolReply(socket, false, "invalid_request");
            return;
        }

        commandPrefix = "SET_LED";
        targetValue = request.value("on").toBool() ? "ON" : "OFF";
    }
    else if (command == "set_curtain")
    {
        const double angle = request.value("angle").toDouble(-1);

        // 只接受 0～180 的整数角度
        if (angle < 0 || angle > 180 ||
            angle != static_cast<int>(angle))
        {
            sendToolReply(socket, false, "invalid_angle");
            return;
        }

        commandPrefix = "SET_CURTAIN";
        targetValue = QString::number(static_cast<int>(angle));
    }
    else
    {
        sendToolReply(socket, false, "invalid_request");
        return;
    }

    if (clientSocket == nullptr ||
        clientSocket->state() != QAbstractSocket::ConnectedState)
    {
        sendToolReply(socket, false, "device_offline");
        return;
    }

    // 为本次 LED 或窗帘控制生成唯一编号
    ledRequestId =QUuid::createUuid().toString(QUuid::WithoutBraces);

    ledTargetState = targetValue;

    ledToolSocket = socket;
    ledDeviceSocket = clientSocket;

    const QByteArray packet =
        QString("%1:%2:%3\n")
            .arg(commandPrefix)
            .arg(ledRequestId)
            .arg(ledTargetState)
            .toUtf8();

    if (clientSocket->write(packet) != packet.size())
    {
        finishLedRequest(false, "send_failed_state_unknown");

        // 避免不完整命令继续留在这条设备连接中
        clientSocket->abort();
        return;
    }

    qDebug().noquote() << "[Tool] Sent:" << packet.trimmed();

    const QString requestId = ledRequestId;

    // 五秒内没有收到对应回执，返回“结果未确认”
    QTimer::singleShot(5000, this, [this, requestId]()
                       {
                           if (ledRequestId == requestId)
                           {
                               finishLedRequest(false, "timeout_state_unknown");
                           }
                       });
}

//第三个函数结束当前请求，并释放保存的状态：
void MainWindow::finishLedRequest(bool ok, const QString &detail)
{
    const QPointer<QTcpSocket> replySocket = ledToolSocket;

    qDebug() << "[Tool] Finished:"
             << ledRequestId << ok << detail;

    ledRequestId.clear();
    ledTargetState.clear();
    ledToolSocket.clear();
    ledDeviceSocket.clear();

    if (replySocket)
    {
        sendToolReply(replySocket.data(), ok, detail);
    }
}

//第四个函数把结果转换成 JSON，回复 Python：
void MainWindow::sendToolReply(
    QTcpSocket *socket, bool ok, const QString &detail)
{
    if (socket == nullptr ||
        socket->state() != QAbstractSocket::ConnectedState)
    {
        return;
    }

    QJsonObject response;
    response["ok"] = ok;
    response["detail"] = detail;

    QByteArray packet =
        QJsonDocument(response).toJson(QJsonDocument::Compact);

    packet.append('\n');

    if (socket->write(packet) != packet.size())
    {
        qDebug() << "[Tool] Reply could not be fully queued";
        socket->abort();
        return;
    }

    // 等待发送缓冲区发完，然后关闭本次连接
    socket->disconnectFromHost();
}
