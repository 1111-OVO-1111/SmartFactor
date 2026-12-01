#include "sr04thread.h"

SR04Thread::SR04Thread(QObject *parent) : QThread(parent)
{

}

void SR04Thread::run(){
    while(!isInterruptionRequested()){
        int distance = -1;
        if(sr04_read(&distance) == 0)
        {
            // 发送信号到主线程
            emit distanceUpdated(distance);

            // 发送数据到服务端
            emit sendDistanceData(distance);
        }
        else
        {
            qDebug() << "Failed to read distance from SR04 sensor"<<endl;
        }
        msleep(1000);
    }
}

SR04Thread::~SR04Thread(){
    requestInterruption();
    wait();
}
