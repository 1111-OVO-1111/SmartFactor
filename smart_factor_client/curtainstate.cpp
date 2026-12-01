#include "curtainstate.h"
#include <QMutex>
#include <QMutexLocker>
#include "sg90.h"

namespace {

// 整个工程只有这一份标志和对应的锁
bool curtain_autoCtl = false;
QMutex curtain_mutex;

}

void setCurtainAutoEnabled(bool enabled)
{
    QMutexLocker locker(&curtain_mutex); // 加锁

    curtain_autoCtl = enabled;

} // locker 析构，自动解锁

bool isCurtainAutoEnabled()
{
    QMutexLocker locker(&curtain_mutex); // 加锁

    return curtain_autoCtl;

} // 返回值复制完成后，locker 析构并解锁




bool controlCurtainAutomatically(int angle)
{
    QMutexLocker locker(&curtain_mutex);

    if (!curtain_autoCtl || angle < 0 || angle > 180)
        return false;

    // 判断和执行之间不释放锁
    sg90_control(angle);

    return true;
}

bool controlCurtainManually(int angle)
{
    QMutexLocker locker(&curtain_mutex);

    if (curtain_autoCtl || angle < 0 || angle > 180)
        return false;

    sg90_control(angle);

    return true;
}
