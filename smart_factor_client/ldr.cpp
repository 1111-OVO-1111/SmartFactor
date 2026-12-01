#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <QDebug>

#include "ldr.h"


int readLightSensor()
{
    int fd4 = open("/sys/bus/iio/devices/iio:device0/in_voltage3_raw", O_RDONLY);
    if(fd4 < 0)
    {
        qDebug() << "Failed to open ADC device!";
        return -1;
    }
    char buf[20] = {0};
    int bytes = read(fd4,buf,sizeof(buf));
    close(fd4);

    if(bytes > 0)
    {
        bool ok;
        /*数据处理  QString(buf)       // 把 char 数组转成 Qt 字符串："2048\n"
                   .trimmed()         // 去掉末尾换行，得到："2048"
                   .toInt(&ok)        // 转成整数 2048，并把成功状态写进 ok
          最后同时的到ok的状态以及返回值rawValue
        */
        int rawValue = QString(buf).trimmed().toInt(&ok);
        if(ok)
        {
            // 假设ADC满量程为4095（12位ADC），进行反向计算
            // 光线越亮，返回值越大
            int brightness = 4095 - rawValue;
            return brightness;
        }
    }
    return -1;
}

int calculateCurtainAngle(int light)
{
    // 光线越强，窗帘关闭越多（角度越小）
    const int minAngle = 0;    // 窗帘完全打开（0度）
    const int maxAngle = 180;  // 窗帘完全关闭（180度）

    // 线性映射：ADC值(0-4095) → 角度(0-180)
    int angle = maxAngle - qBound(minAngle, (light * maxAngle) / 4095, maxAngle);

    // 添加防抖逻辑：避免微小波动导致频繁动作
    static int lastAngle = angle;
    if (qAbs(angle - lastAngle) < 5)
    {
        return lastAngle;
    }

    lastAngle = angle;
    return angle;
}














