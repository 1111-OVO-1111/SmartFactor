#include "mainwindow.h"
#include "ui_mainwindow.h"

int Temp_data[51] = {0};  // 温度数组
int Humi_data[51] = {0};  // 湿度数组

void init_all()
{
    led_init();
    dht11_init();
    sr04_init();
    sg90_init();
}

void MainWindow::updateChart(const THData &data)
{
    static int timeCounter = 0;
    // 更新温度数据
    tempSeries->append(timeCounter,data.temperature);

    // 更新湿度数据
    humiSeries->append(timeCounter,data.humidity);

    // 更新数值显示
    ui->lb_Temp->setText(QString("%1°C").arg(data.temperature,0,'f',1));
    ui->lb_Humi->setText(QString("%1%").arg(data.humidity,0,'f',1));

    // 更新时间轴范围
    // 图表横轴始终只显示最近 30 秒的数据
    if (timeCounter > 30)
    {
        axisX->setRange(timeCounter - 30, timeCounter);
    }

    // 更新时间戳
    QString timeStr = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    ui->lb_time->setText(QString("最后更新: %1").arg(timeStr));

    timeCounter++;
    // 通知 Qt“这个图表内容变了，请尽快重新绘制”
    chart->update();
}

void MainWindow::updateDistance(int distance)
{
    if(distance >= 0)
    {
        ui->lb_dis->setText(QString("距离： %1 cm").arg(distance));
        ui->lb_status->setText(QString("传感器状态: 正常"));
        if(distance < 10)
        {
            ui->lb_humandetect->setText(QString("有人"));
        }
        else
        {
            ui->lb_humandetect->setText(QString("没人"));
        }
    }
    else
    {
        ui->lb_dis->setText("距离读取失败");
        ui->lb_status->setText("传感器状态: 错误");
        ui->lb_humandetect->setText(QString("错误"));
    }
}

void MainWindow::updateLightValue(int value)
{
    ui->lb_lightValue->setText(QString("光线强度: %1/4095").arg(value));
}

void MainWindow::updateCurtainAngle(int angle)
{
    ui->lb_curtainAngle->setText(QString("窗帘角度: %1°").arg(angle));

    // 线性映射：将0~180°映射到0~100
    int progress = static_cast<int>((angle*100.0)/180.0);

    // 确保进度值在0~100范围内（避免计算误差导致超界）
    progress = qBound(0,progress,100);

    // 更新进度条
    ui->curtainProgressBar->setValue(progress);

    // 发送新的窗帘角度数据给服务端
    sendCurtainAngleToServer(angle);

}

void MainWindow::sendCurtainAngleToServer(int angle)
{
    if (socket && socket->state() == QAbstractSocket::ConnectedState)
    {
        socket->write(QString("CURTAIN_ANGLE:%1\n").arg(angle).toUtf8());
    }
}


void MainWindow::setupChart()
{
    // 创建图表
    chart = new QChart();
    chart->setTitle("DHT11温湿度实时监控");

    // 创建温度曲线
    tempSeries = new QLineSeries();
    tempSeries->setName("温度 (°C)");
    tempSeries->setColor(QColor(255, 107, 107)); // 红色

    // 创建湿度曲线
    humiSeries = new QLineSeries();
    humiSeries->setName("湿度 (%)");
    humiSeries->setColor(QColor(78, 205, 196)); // 蓝色

    // 添加曲线到图表
    chart->addSeries(tempSeries);
    chart->addSeries(humiSeries);

    // 创建坐标轴
    axisX = new QValueAxis();
    axisX->setLabelFormat("%d");
    axisX->setTitleText("时间 (秒)");
    axisX->setRange(0, 30); // 显示最近30秒的数据

    axisYTemp = new QValueAxis();
    axisYTemp->setTitleText("温度 (°C)");
    axisYTemp->setRange(10, 40);
    axisYTemp->setLinePenColor(tempSeries->color());

    axisYHumi = new QValueAxis();
    axisYHumi->setTitleText("湿度 (%)");
    axisYHumi->setRange(20, 100);
    axisYHumi->setLinePenColor(humiSeries->color());

    // 设置坐标轴
    chart->addAxis(axisX, Qt::AlignBottom);
    chart->addAxis(axisYTemp, Qt::AlignLeft);
    chart->addAxis(axisYHumi, Qt::AlignRight);

    tempSeries->attachAxis(axisX);
    tempSeries->attachAxis(axisYTemp);

    humiSeries->attachAxis(axisX);
    humiSeries->attachAxis(axisYHumi);

    // 设置图表样式
    chart->legend()->setVisible(true);
    chart->legend()->setAlignment(Qt::AlignTop);

    // 将图表设置到UI中已存在的QChartView
    ui->chartView->setChart(chart);
    ui->chartView->setRenderHint(QPainter::Antialiasing);

}

MainWindow::MainWindow(QWidget *parent) :
    QMainWindow(parent),
    ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    // Agent回复显示框只用于显示
    ui->text_Agent->setReadOnly(true);

    // 客户端输入框允许编辑
    ui->text_Client->setReadOnly(false);

    // 点击输入框时，由eventFilter调用虚拟键盘
    ui->text_Client->viewport()->installEventFilter(this);

    // 虚拟键盘进程
    keyboardProcess = new QProcess(this);

    //硬件初始化
    init_all();

    //创建图表
    setupChart();

    //创建并启动DHT11线程
    dht11Thread = new DHT11Thread(this);
    connect(dht11Thread,&DHT11Thread::DHT11_dataUpdated,this,&MainWindow::updateChart);
    dht11Thread->start();

    //创建并启动SR04线程
    sr04Thread = new SR04Thread(this);
    connect(sr04Thread,&SR04Thread::distanceUpdated,this,&MainWindow::updateDistance);
    sr04Thread->start();

    //创建并启动窗帘控制线程
    curtainThread = new LightCurtainThread(this);
    connect(curtainThread,&LightCurtainThread::lightValueUpdated,this,&MainWindow::updateLightValue);
    connect(curtainThread,&LightCurtainThread::curtainAngleChanged,this,&MainWindow::updateCurtainAngle);
    curtainThread->start();

    connectToServer();

}

MainWindow::~MainWindow()
{
    if (socket)
    {
        socket->close();
        socket->deleteLater();
    }
    delete dht11Thread;
    delete sr04Thread;
    delete curtainThread;
    delete ui;
    led_close();
    sr04_close();
    dht11_close();
    sg90_close();
}

void MainWindow::connectToServer()
{
    socket = new QTcpSocket(this);
    socket->connectToHost("192.168.10.10",12345);

    if(socket->waitForConnected(3000))
    {
        qDebug()<<"Connected to server!"<<endl;

        //led数据处理
        connect(socket,&QTcpSocket::readyRead,this,&MainWindow::readyRead);
        sendLedStatus();

        //超声波数据处理
        connect(sr04Thread,&SR04Thread::sendDistanceData,this,[this](int distance)
        {
            /*  这句是在确认 socket “存在且已经连接成功”：
             *  1   表示 socket 指针不是空的，已经创建了 QTcpSocket 对象。
             * &&
             *  2   表示该 socket 当前状态是“已连接到服务端”。
            */
            if(socket != nullptr && socket->state() == QAbstractSocket::ConnectedState)
            {
                socket->write(QString("DISTANCE:%1\n").arg(distance).toUtf8());
            }
        });

        // 光线强度数据处理
        connect(curtainThread,&LightCurtainThread::sendLightValue,this,[this](int value)
        {
            if(socket != nullptr && socket->state() == QAbstractSocket::ConnectedState)
            {
                socket->write(QString("LIGHT:%1\n").arg(value).toUtf8());
            }
        });

        /*
        // 舵机角度数据处理
        connect(curtainThread,&LightCurtainThread::sendCurtainAngle,this,[this](int angle)
        {
            if(socket != nullptr && socket->state() == QAbstractSocket::ConnectedState)
            {
                socket->write(QString("CURTAIN_ANGLE:%1\n").arg(angle).toUtf8());
            }
        });
        */

        // 发送窗帘当前自动控制状态给服务端
        sendCurtainAutoCtlStatus();

        //发送温湿度数据给服务端
        connect(dht11Thread,&DHT11Thread::DHT11_dataUpdated,this,[this](const THData &data)
        {
            if (socket && socket->state() == QAbstractSocket::ConnectedState)
            {
             socket->write(QString("TEMPERATURE:%1;HUMIDITY:%2;TIME:%3\n")
                           .arg(data.temperature)
                           .arg(data.humidity)
                           .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"))
                           .toUtf8());
            }
        });
    }
    else
    {
        qDebug() << "Connection failed!";
    }

}

void MainWindow::readyRead()
{
    serverReceiveBuffer.append(socket->readAll());

        while (serverReceiveBuffer.contains('\n'))
        {
            int newlinePosition =
                    serverReceiveBuffer.indexOf('\n');

            QByteArray message =
                    serverReceiveBuffer.left(newlinePosition);

            serverReceiveBuffer.remove(
                0,
                newlinePosition + 1
            );

            // 兼容Windows的\r\n
            if (message.endsWith('\r'))
            {
                message.chop(1);
            }

            if (!message.isEmpty())
            {
                handleServerMessage(message);
            }
        }
}

//解析服务端发来的控制命令，并在客户端执行对应动作。
void MainWindow::handleServerControl(const QByteArray &data)
{
    //作用是：把网络收到的二进制/字节数据 data，按照 UTF-8 编码转换成 Qt 字符串 QString
    QString strData = QString::fromUtf8(data);
    //意思是判断字符串 strData 是否以："SET_CURTAIN_ANGLE:"开头.Qt 会自动根据你提供的字符串长度进行比较
    if(strData.startsWith("SET_CURTAIN_ANGLE:"))
    {
        bool ok;
        //这行是从控制命令中取出窗帘角度，并转成整数     18的意思是跳过开头的一些内容，直接去数字部分
        const QString prefix = "SET_CURTAIN_ANGLE:";

        int angle = strData.mid(prefix.size()).toInt(&ok);
        if(ok)
        {
            if (controlCurtainManually(angle))
            {
                updateCurtainAngle(angle);
            }
        }
        else
        {
            qDebug() << "Invalid curtain angle format:" << strData;
        }
    }
    else if(strData == "AUTO_CURTAIN_ON")
    {
        setCurtainAutoEnabled(true);
        //意思是：把界面中名为 cb_curAutoCtl 的复选框设置为“不勾选”。
        ui->cb_curAutoCtl->setChecked(true);
        ui->btn_cur_sub->setEnabled(false);
        ui->btn_sur_add->setEnabled(false);
        qDebug() << "开启窗帘自动控制";
    }
    else if(strData == "AUTO_CURTAIN_OFF")
    {
        setCurtainAutoEnabled(false);
        ui->cb_curAutoCtl->setChecked(false);
        ui->btn_cur_sub->setEnabled(true);
        ui->btn_sur_add->setEnabled(true);
        qDebug() << "关闭窗帘自动控制";
    }
    else
    {
        qDebug() << "Unknown control message:" << strData;
    }
}

void MainWindow::sendLedStatus()
{
    //如果socket不为空
    if(socket != nullptr)
    {
        if(LEDSwitch)
        {
            socket->write("LED_ON\n");
        }
        else
        {
            socket->write("LED_OFF\n");
        }
        //是让 Qt 尽快把 socket->write() 暂存在发送缓冲区的数据交给操作系统发送。
        socket->flush();
    }
}

void MainWindow::sendCurtainAutoCtlStatus()
{
    if(socket != nullptr && socket->state() == QAbstractSocket::ConnectedState)
    {
        if(isCurtainAutoEnabled())
        {
            socket->write("AUTO_CURTAIN_ON\n");
        }
        else
        {
            socket->write("AUTO_CURTAIN_OFF\n");
        }
        socket->flush();
    }
}

void MainWindow::on_btn_led_clicked()
{
    LEDSwitch = !LEDSwitch;
    led_control(LEDSwitch);
    if(LEDSwitch)
    {
        ui->btn_led->setText(QString("LED_OFF"));
    }
    else
    {
        ui->btn_led->setText(QString("LED_ON"));
    }
    //向服务端发送led状态
    sendLedStatus();
}


void MainWindow::on_btn_cur_sub_clicked()
{
    QString text = ui->lb_curtainAngle->text();
    //remove会删除所有匹配到的内容。因此中文、冒号、空格和 ° 都会被删除，只保留数字
    QString cleantext = text.remove(QRegExp("[^0-9]"));
    int cur_angle = cleantext.toInt();
    int ctl_angle = cur_angle - 20;
    if(ctl_angle < 0)
    {
        ctl_angle = 0;
    }
    if (controlCurtainManually(ctl_angle))
    {
        updateCurtainAngle(ctl_angle);
    }
}

void MainWindow::on_btn_sur_add_clicked()
{
    QString text = ui->lb_curtainAngle->text();
    //remove会删除所有匹配到的内容。因此中文、冒号、空格和 ° 都会被删除，只保留数字
    QString cleantext = text.remove(QRegExp("[^0-9]"));
    int cur_angle = cleantext.toInt();
    int ctl_angle = cur_angle + 20;
    if(ctl_angle > 180)
    {
        ctl_angle = 180;
    }
    if (controlCurtainManually(ctl_angle))
    {
        updateCurtainAngle(ctl_angle);
    }
}

void MainWindow::on_cb_curAutoCtl_stateChanged(int arg1)
{
    if(arg1 == Qt::Checked)
    {
        setCurtainAutoEnabled(true);
        ui->btn_cur_sub->setEnabled(false);
        ui->btn_sur_add->setEnabled(false);
        qDebug()<<"开启窗帘自动控制";
    }
    else
    {
        setCurtainAutoEnabled(false);
        ui->btn_cur_sub->setEnabled(true);
        ui->btn_sur_add->setEnabled(true);
        qDebug()<<"关闭窗帘自动控制";
    }
    sendCurtainAutoCtlStatus();
}

void MainWindow::on_btn_OK_clicked()
{
    QString message = ui->text_Client->toPlainText().trimmed();

        if (message.isEmpty())
        {
            qDebug() << "消息为空，不发送";
            return;
        }

        if (socket == nullptr ||
            socket->state() != QAbstractSocket::ConnectedState)
        {
            qDebug() << "服务器未连接，消息发送失败";
            return;
        }

        /*
         * 使用Base64编码，避免用户输入中的中文、换行符
         * 干扰现有的“每行一条消息”TCP协议。
         *
         * 实际发送格式：
         * CLIENT_CHAT:Base64内容\n
         */
        QByteArray encodedMessage =
                message.toUtf8().toBase64();

        QByteArray packet =
                "CLIENT_CHAT:" +
                encodedMessage +
                "\n";

        qint64 written = socket->write(packet);

        if (written < 0)
        {
            qDebug() << "消息写入TCP失败:"
                     << socket->errorString();
            return;
        }

        socket->flush();

        qDebug() << "客户端消息已写入TCP发送缓冲区:"
                 << message;

        // 将客户端输入显示到对话框
        ui->text_Agent->append(
            QString("我：%1")
                .arg(message.toHtmlEscaped())
        );

        // 滚动到最新消息
        ui->text_Agent->verticalScrollBar()
                ->setValue(
                    ui->text_Agent->verticalScrollBar()
                        ->maximum()
                );

        // 发送后清空输入框
        ui->text_Client->clear();

}

//实现虚拟键盘调用
bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == ui->text_Client->viewport() &&
            event->type() == QEvent::MouseButtonPress)
        {
            qDebug() << "检测到text_Client点击，准备启动虚拟键盘";

            if (keyboardProcess == nullptr)
            {
                keyboardProcess = new QProcess(this);
            }

            if (keyboardProcess->state() == QProcess::NotRunning)
            {
                keyboardProcess->start("matchbox-keyboard");

                if (!keyboardProcess->waitForStarted(2000))
                {
                    qDebug() << "虚拟键盘启动失败:"
                             << keyboardProcess->errorString();
                }
                else
                {
                    qDebug() << "虚拟键盘启动成功";
                }
            }
        }

        return QMainWindow::eventFilter(watched, event);
}

void MainWindow::handleServerMessage(
        const QByteArray &message)
{
    const QByteArray agentPrefix =
            "AGENT_REPLY:";

    if (message.startsWith(agentPrefix))
    {
        QByteArray encodedReply =
                message.mid(agentPrefix.size());

        QByteArray decodedReply =
                QByteArray::fromBase64(encodedReply);

        QString agentReply =
                QString::fromUtf8(decodedReply);

        // 显示到大文本框
        ui->text_Agent->append(
            QString("Agent：%1").arg(agentReply)
        );

        qDebug().noquote()
                << "[收到Agent回复]"
                << agentReply;

        return;
    }

    if (message == "TOGGLE_LED")
    {
        on_btn_led_clicked();
        return;
    }

    // 原有窗帘控制命令继续交给原函数
    handleServerControl(message);
}
