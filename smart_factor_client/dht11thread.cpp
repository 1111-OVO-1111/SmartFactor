#include "dht11thread.h"

DHT11Thread::DHT11Thread(QObject *parent) : QThread(parent)
{

}

void DHT11Thread::run(){
    while(!isInterruptionRequested()){
        THData data{};

        const int ret = dht11_read(&data);

        if (isInterruptionRequested())
        {
            break;
        }

        if (ret == 0)
        {
             emit DHT11_dataUpdated(data);
        }

        for (int i = 0; i < 20; ++i)
        {
              if (isInterruptionRequested())
                  break;

              msleep(50);
        }
        /*
        //DHT11数据读取
        dht11_read(&data);

        //发送数据更新信号
        emit DHT11_dataUpdated(data);

        msleep(1000);
        */
    }
}

DHT11Thread::~DHT11Thread(){
    requestInterruption();
    wait();
}
