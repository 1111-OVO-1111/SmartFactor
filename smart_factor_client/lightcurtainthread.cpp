#include "lightcurtainthread.h"



LightCurtainThread::LightCurtainThread(QObject *parent) : QThread(parent)
{

}

void LightCurtainThread::run(){
    while(!isInterruptionRequested()){
        // 读取光敏电阻值（ADC范围0-4095）
        int lightValue = readLightSensor();

        // 发送光线值更新信号
        emit lightValueUpdated(lightValue);
        // 发送光线强度到服务端
        emit sendLightValue(lightValue);

        //只有开启窗帘自动控制才会根据光线强度计算窗帘角度和控制舵机
        if(isCurtainAutoEnabled())
        {
            // 根据光线强度计算窗帘角度
            int angle = calculateCurtainAngle(lightValue);

            if(controlCurtainAutomatically(angle))
            {
                emit curtainAngleChanged(angle);
            }

            /*
            // 控制舵机转动
            sg90_control(angle);

            emit curtainAngleChanged(angle);// 发送窗帘角度更新信号
            //emit sendCurtainAngle(angle);// 发送舵机角度到服务端
            */
        }
        msleep(1000);
    }
}

LightCurtainThread::~LightCurtainThread(){
    requestInterruption();
    wait();
}
